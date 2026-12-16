/*
    Duotone: the Bag in the Duotone look (GPL-3.0, same as melonDS). A screen on the menu
    framework (MenuScreens.h, docs/MENUS.md "The Bag"), from mock-up A (build/mockups/A/bag.html):
    a full page with the pockets down the left (Items, Medicine, TMs & HMs, Berries, Key Items,
    Free Space, and Materials while the Pocket Dimension's store serves), the pocket's items in the middle (a grid of cards; a list for TMs & HMs and Key
    Items) and on the right the selected item's details with the actions the game offers for it.

    X -> Bag in our X menu opens this instead of the game's Bag (overlay 142): the field menu
    keeps holding the field and the game's side (src/code/menu/bag_screen.h) only changes the
    mailbox's screen to 10. The bag itself is read straight from the save in RAM; every action is a
    command the game's side carries out with the game's own functions and rules:

      Toss (how many), To / from the Free Space, Register / Deselect (Y), moving an item within
      its pocket (Select), sorting a pocket (moves), Use for what the game's Bag answers inside the
      Bag (Repels, "not now", our own items) happen in place: the bag stays up.
      Use on a Pokemon / Teach / Give, and key items that open a screen or act on the map
      (Bicycle, Town Map, Escape Rope ...) leave: the game's own screens follow (the party screen
      on the touch screen, shown meanwhile), then this Bag comes back by itself.

    The game's data (the mailbox's +0x40 block for screen 10, bag_screen.h BagData):
      +0x00 the bag in the save, +0x04 the party, +0x08 the money / badges block, +0x0C the
      player's info, +0x10 u8 mode (0 here), +0x11 cycling, +0x12 dowsing, +0x13 key items off,
      +0x14 u16 result (1 done, 2 a message, 3 Use would leave), +0x16 u16 the message's line in
      the bag's text, +0x18 u16 item, +0x1A u16 count / leave kind, +0x1C u32 results (+1 each),
      +0x20 u8[12] key item slots registered to Y, +0x2C u8[12] the map's item-use checks.
    The bag (ARM9 0x20080FC): pockets of {u16 item, u16 count}: 0 Items +0x000 x310, 1 Medicine
    +0x7D8 x48, 2 TMs & HMs +0x624 x109, 3 Berries +0x898 x64, 4 Key Items +0x4D8 x83; an item
    whose bit is set at +0x998 (u32[20]) shows in the Free Space instead of its pocket.

    What an item offers is worked out here from its data in the ROM (a/0/2/4, 36 bytes: +8 u16
    bit 5 important, bit 6 can be registered, bits 7-10 pocket; +10 field use; +12 == 1 and +17
    bit 3: an evolution item), the same facts the game's Bag reads (overlay 142 0x219BF58); the
    game's side checks each command again and refuses what the game wouldn't offer.

    The Materials tab (Pocket 4c-3b branch 2, Duotone docs/POCKET_DIMENSION.md, Answer 1c): the
    Pocket Dimension's Materials (wood, stone, ... 999 each), which are the store's and not the
    game's, so they aren't in the save's bag. Read from the store (MenuHost::storeMaterials) in
    tick() when its revision moves on; shown only while the store serves this game (storeHead's
    `serving`). Look only: no actions (they go to and from the island's Crates at the Crate
    Terminal, MenuPCIslandCrates.h); no moving or sorting.
*/
#include "MenuScreens.h"
#include "MenuTownMap.h"

#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>

#include "GameData.h"
#include "MenuIcons.h"
#include "MenuScroll.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PokeSprite.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

namespace
{
// the game's side (bag_screen.h): its commands, refusals and results are IronMailbox::Menu's (IRONMENU_reader.h)

const int PocketCount = 7, FreeSpace = 5, PocketTMs = 2, PocketKey = 4, Materials = 6;
const char* PocketNames[PocketCount] = {"Items", "Medicine", "TMs & HMs", "Berries", "Key Items", "Free Space", "Materials"};
const char* PocketKeys[PocketCount] = {"items", "medicine", "tms", "berries", "key", "free", "materials"};
// The pockets' icons (2026-12-03): our own vector pictures, drawn in code (not copied from any
// game; the game's Bag shows its pockets as sides of the bag drawn from many cells (a/0/8/7), with
// no small icon per pocket to read). Each icon sits in a 24 x 24 grid scaled to the badge: a dark
// outline, a fill in the pocket's colour and a pale highlight, like the game's icon style.
// Items = a satchel in the player's colour, Medicine = a bottle with a cross (Duo Green), TMs & HMs
// = a disc (Duo Blue), Berries = a berry with a leaf (Duo Pink), Key Items = a key (Duo Amber),
// Free Space = a star (Duo Pastel), Materials = a wooden crate (Duo Dim). Unselected pockets draw
// it a little dimmer.
QColor PocketColour(int pocket, const Theme& t)
{
    switch (pocket)
    {
        case 0: return t.you;
        case 1: return Duo::Green;
        case 2: return Duo::Blue;
        case 3: return Duo::Pink;
        case 4: return Duo::Amber;
        case 6: return Duo::Dim;
        default: return Duo::Pastel;
    }
}
void DrawPocketIcon(QPainter& p, const QRectF& box, int pocket, const Theme& t, bool sel)
{
    const QColor fill = PocketColour(pocket, t);
    const QColor light = QColor::fromRgbF(fill.redF() + (1 - fill.redF()) * 0.55, fill.greenF() + (1 - fill.greenF()) * 0.55,
                                          fill.blueF() + (1 - fill.blueF()) * 0.55);
    const QColor ink(Duo::Edge);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.translate(box.topLeft());
    p.scale(box.width() / 24.0, box.height() / 24.0);
    if (!sel) p.setOpacity(p.opacity() * 0.8);
    QPen pen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    auto shape = [&](const QPainterPath& path, const QColor& c) { p.setPen(pen); p.setBrush(c); p.drawPath(path); };
    auto shine = [&](const QPainterPath& path) { p.setPen(Qt::NoPen); p.setBrush(light); p.drawPath(path); };
    QPainterPath a, b, c;
    switch (pocket)
    {
        case 0:   // Items: a satchel with a flap and a clasp
            b.moveTo(8, 8); b.cubicTo(8, 3.5, 16, 3.5, 16, 8);   // the handle
            p.setPen(QPen(ink, 3.6, Qt::SolidLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush); p.drawPath(b);
            p.setPen(QPen(fill, 1.6, Qt::SolidLine, Qt::RoundCap)); p.drawPath(b);
            a.addRoundedRect(QRectF(3.5, 8, 17, 12.5), 3, 3);
            shape(a, fill);
            c.moveTo(3.5, 11); c.lineTo(20.5, 11); c.lineTo(20.5, 13); c.quadTo(12, 16.5, 3.5, 13); c.closeSubpath();
            shape(c, fill.darker(125));
            { QPainterPath k; k.addRoundedRect(QRectF(10.3, 13.2, 3.4, 3.4), 0.8, 0.8); shape(k, light); }
            { QPainterPath h; h.addRoundedRect(QRectF(5.2, 9.0, 6, 1.2), 0.6, 0.6); shine(h); }
            break;
        case 1:   // Medicine: a bottle with a cross
            a.addRoundedRect(QRectF(9, 2.5, 6, 3.5), 1, 1);
            shape(a, light);
            b.moveTo(9.5, 6); b.lineTo(14.5, 6); b.lineTo(14.5, 8); b.quadTo(19.5, 9.5, 19.5, 13);
            b.lineTo(19.5, 19); b.quadTo(19.5, 21.5, 17, 21.5); b.lineTo(7, 21.5); b.quadTo(4.5, 21.5, 4.5, 19);
            b.lineTo(4.5, 13); b.quadTo(4.5, 9.5, 9.5, 8); b.closeSubpath();
            shape(b, fill);
            c.addRect(QRectF(10.6, 11.5, 2.8, 8)); c.addRect(QRectF(8, 14.1, 8, 2.8));
            p.setPen(Qt::NoPen); p.setBrush(QColor(255, 255, 255)); p.drawPath(c.simplified());
            { QPainterPath h; h.addRoundedRect(QRectF(6.2, 12, 1.4, 6.5), 0.7, 0.7); shine(h); }
            break;
        case 2:   // TMs & HMs: a disc with its hole
            a.addEllipse(QPointF(12, 12), 9.5, 9.5);
            shape(a, fill);
            { QPainterPath r; r.addEllipse(QPointF(12, 12), 5.2, 5.2); p.setPen(Qt::NoPen); p.setBrush(fill.darker(120)); p.drawPath(r); }
            b.moveTo(12, 3.8); b.arcTo(QRectF(3.8, 3.8, 16.4, 16.4), 90, 70); b.lineTo(12, 12); b.closeSubpath();
            c.addEllipse(QPointF(12, 12), 5.6, 5.6);
            shine(b.subtracted(c));
            { QPainterPath h; h.addEllipse(QPointF(12, 12), 2.3, 2.3); shape(h, QColor(t.surfaceBand)); }
            break;
        case 3:   // Berries: a round berry with a stalk and a leaf
            a.addEllipse(QRectF(4, 7.5, 16, 14.5));
            shape(a, fill);
            b.moveTo(12, 8); b.quadTo(11.5, 5, 13, 3);
            p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush); p.drawPath(b);
            c.moveTo(12.6, 5.6); c.quadTo(16, 1.8, 20.5, 3.8); c.quadTo(17.5, 8, 12.6, 5.6); c.closeSubpath();
            shape(c, Duo::Green);
            { QPainterPath h; h.addEllipse(QRectF(6.8, 10.5, 3.6, 3)); shine(h); }
            break;
        case 4:   // Key Items: a key
            a.addEllipse(QPointF(8, 9), 5.5, 5.5);
            b.addRect(QRectF(11.5, 7.6, 10, 3.2)); b.addRect(QRectF(16.3, 10.3, 2.4, 3.6)); b.addRect(QRectF(19.4, 10.3, 2.4, 5));
            shape(a.united(b).simplified(), fill);
            { QPainterPath h; h.addEllipse(QPointF(8, 9), 2.2, 2.2); shape(h, QColor(t.surfaceBand)); }
            { QPainterPath h; h.addRoundedRect(QRectF(12.5, 8.4, 7.5, 1), 0.5, 0.5); shine(h); }
            break;
        case 6:   // Materials: a crate, its boards and a cross brace
            a.addRoundedRect(QRectF(3.5, 6, 17, 14.5), 1.5, 1.5);
            shape(a, fill);
            p.setPen(QPen(ink, 1.3, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(3.5, 10.8), QPointF(20.5, 10.8));
            p.drawLine(QPointF(3.5, 15.7), QPointF(20.5, 15.7));
            p.setPen(QPen(fill.darker(140), 2.2, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(5.5, 18.8), QPointF(18.5, 7.7));
            { QPainterPath h; h.addRoundedRect(QRectF(5.2, 7.2, 6, 1.2), 0.6, 0.6); shine(h); }
            break;
        default:  // Free Space: a five-pointed star
            for (int i = 0; i < 10; i++)
            {
                const qreal r = i % 2 ? 4.2 : 9.5, ang = -1.5707963 + i * 0.6283185;
                const QPointF q(12 + r * std::cos(ang), 13 + r * std::sin(ang));
                if (i == 0) a.moveTo(q); else a.lineTo(q);
            }
            a.closeSubpath();
            shape(a, fill);
            break;
    }
    p.restore();
}

// the save's pockets (bag + offset, slots), by pocket number
const u32 PocketOffset[5] = {0x000, 0x7D8, 0x624, 0x898, 0x4D8};
const int PocketSlots[5] = {310, 48, 109, 64, 83};
const u32 FreeBits = 0x998, BagBytes = 0x998 + 80;
const int VanillaItems = 639;
const u32 TMTable = 0x2090C84;        // ARM9: u16 move per TM01-92, HM01-06, TM93-95
const u32 ShortcutTable = 0x20929F8;  // ARM9: 13 x u16, low 10 bits = an item that can be registered
const int ItemBicycle = 450, MailFirst = 137, MailLast = 148, BallsNoHoldFirst = 492, BallsNoHoldLast = 500;

// the screen is turned off (the game's Bag opens from our X menu): a test window's switch, and
// menu_act {"act": "bag_screen", "on": false}
bool g_bagWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_BAG");

struct ItemFacts
{
    int price = 0, pocket = 0, fieldUse = 0, sortRank = 0;
    bool important = false, registrable = false, evolves = false;
};
// What doesn't change while a ROM runs: the items' data and the bag's own text (the ROM in
// memory). Names, descriptions and pictures come from the game data reader (GameData.h).
struct BagDb
{
    const u8* rom = nullptr;
    std::vector<ItemFacts> facts;
    std::vector<std::vector<u16>> bagText;        // system text 6, as units (expand fills its codes)
    std::vector<std::array<u8, 13>> tmCompat;     // per species: bit n = TM index n
    QImage catIcons[3];

    void loadRom(const u8* r, u32 len)
    {
        if (r == rom) return;
        rom = r;
        facts.clear(); bagText.clear(); tmCompat.clear();
        if (!r) return;
        PokeSprite ps;
        ps.setRom(r, len);
        u32 n = 0;
        // the items' data: a NARC of 36-byte files, read in place (FATB: start / end per member)
        if (const u8* narc = ps.romFile("a/0/2/4", n))
            eachMember(narc, n, [&](int, const u8* d, u32 size) {
                ItemFacts f;
                if (size >= 18)
                {
                    const u16 flags = d[8] | d[9] << 8;
                    f.price = (d[0] | d[1] << 8) * 10;
                    f.important = flags & 0x20;
                    f.registrable = flags & 0x40;
                    f.pocket = (flags >> 7) & 0xF;
                    f.fieldUse = d[10];
                    f.sortRank = d[15];
                    f.evolves = d[12] == 1 && (d[17] & 0x08);
                }
                facts.push_back(f);
            });
        // base data: TM / HM compatibility at +40 (13 bytes)
        if (const u8* narc = ps.romFile("a/0/1/6", n))
            eachMember(narc, n, [&](int, const u8* d, u32 size) {
                std::array<u8, 13> bits{};
                if (size >= 53) std::copy(d + 40, d + 53, bits.begin());
                tmCompat.push_back(bits);
            });
        // the bag's text: system text file 6 (GameData::TextFile; expand fills its codes)
        if (const u8* narc = ps.romFile("a/0/0/2", n)) bagText = GameData::TextFile(narc, n, 6);
    }

    // each member of a NARC, in place: fn(index, data, size)
    template <typename F> static void eachMember(const u8* narc, u32 len, F fn)
    {
        auto u32at = [&](u32 o) { return o + 3 < len ? u32(narc[o] | narc[o + 1] << 8 | narc[o + 2] << 16 | u32(narc[o + 3]) << 24) : 0u; };
        if (len < 0x20 || std::memcmp(narc, "NARC", 4) != 0) return;
        const u32 fatb = 0x10, count = u32at(fatb + 8);
        const u32 fntb = fatb + u32at(fatb + 4), fimg = fntb + u32at(fntb + 4) + 8;
        for (u32 i = 0; i < count && i < 4096; i++)
        {
            const u32 a = u32at(fatb + 12 + 8 * i), b = u32at(fatb + 16 + 8 * i);
            if (b < a || fimg + b > len) break;
            fn(int(i), narc + fimg + a, b - a);
        }
    }

    const ItemFacts& fact(int item) const
    {
        static const ItemFacts none;
        return item >= 0 && item < int(facts.size()) ? facts[item] : none;
    }
    static QString name(int item)
    {
        const QString n = GameData::ItemName(item);
        return n.isEmpty() ? QString("Item %1").arg(item) : n;
    }
    // A line of the bag's text with its words filled in (0xF000, code, count, params: a word by
    // number; 0xBE00 / 0xBE01 = the text box scrolls / a new page; 0xFFFE a new line)
    QString expand(int line, const QStringList& words) const
    {
        if (line < 0 || line >= int(bagText.size())) return {};
        const QString out = GameData::Plain(bagText[line], ' ', [&](u16 code, const u16* params, int n) {
            return (code >> 8) != 0xBE && (code >> 8) != 0xBD && n >= 1 && params[0] < words.size() ? words[params[0]] : QString();
        });
        return out.simplified();
    }
};

BagDb& Db()
{
    static BagDb db;
    return db;
}

// "Great Ball" -> "Great Balls" (the game's own plural names aren't in battle_data.tsv)
QString Plural(const QString& name, int count)
{
    if (count == 1 || name.endsWith('s') || name.endsWith("MCHN")) return name;
    if (name.endsWith("Berry")) return name.left(name.size() - 1) + "ies";
    if (name.endsWith('x') || name.endsWith("ch") || name.endsWith("sh")) return name + "es";
    return name + "s";
}

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
}  // namespace

bool MenuPartyWanted();   // MenuParty.cpp: Use / Give / Teach pick on our party screen (CmdBagPick)

// The X menu asks: is the Bag ours? (MenuXMenu.cpp)
bool MenuBagWanted() { return g_bagWanted; }
void MenuBagSetWanted(bool on) { g_bagWanted = on; }

class MenuBag : public Menu
{
public:
    // ---- reading (emulator thread) -------------------------------------------------------------
    bool read(const MenuReader& r) override
    {
        const u32 bag = r.d32(BagData::OffBag);
        if (!g_bagWanted || r.d8(BagData::OffMode) != 0 || !MenuReader::ram(bag)) return false;
        BagDb& db = Db();
        if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr)
        {
            db.loadRom(cart->GetROM(), cart->GetROMLength());
            TownMap::NoteRom(cart->GetROM(), cart->GetROMLength());   // (can our Town Map be drawn from this ROM?)
        }
        if (db.facts.empty()) return false;   // (not our ROM's layout: the game's Bag)
        if (tmMoves.empty())
        {
            for (int i = 0; i < 101; i++) tmMoves.push_back(r.rd16(TMTable + 2 * i));
            for (int i = 0; i < 13; i++) registrable.push_back(r.rd16(ShortcutTable + 2 * i) & 0x3FF);
        }
        Data d;
        d.cycling = r.d8(BagData::OffCycling);
        d.dowsing = r.d8(BagData::OffDowsing);
        d.keyItemsOff = r.d8(BagData::OffKeyItemsOff);
        std::vector<u8> raw(BagBytes);
        r.read(bag, raw.data(), int(raw.size()));
        auto freeBit = [&](int item) { return item < VanillaItems && (raw[FreeBits + (item >> 3)] >> (item & 7)) & 1; };
        for (int p = 0; p < 5; p++)
            for (int i = 0; i < PocketSlots[p]; i++)
            {
                const u8* e = &raw[PocketOffset[p] + 4 * i];
                const int item = e[0] | e[1] << 8, count = e[2] | e[3] << 8;
                if (item == 0 || count == 0) continue;
                Slot s{item, count, p, i, false, false};
                if (p == PocketKey) s.registered = (r.d8(BagData::OffRegistered + (i >> 3)) >> (i & 7)) & 1;
                s.inFree = freeBit(item);
                d.view[s.inFree ? FreeSpace : p].push_back(s);
            }
        if (u32 tc = r.d32(BagData::OffTrainerCard); MenuReader::ram(tc)) d.money = r.rd32(tc);
        if (u32 pi = r.d32(BagData::OffPlayerInfo); MenuReader::ram(pi)) d.name = r.name(pi);
        if (u32 party = r.d32(BagData::OffParty); MenuReader::ram(party))
        {
            for (const DuoMon& g : GameData::Party(r.nds, party))
            {
                if (!g.species || g.egg) continue;
                d.party.push_back({g.species, g.nicknamed ? GameData::Name(g.nickname, 12) : QString()});
            }
        }
        d.results = r.d32(BagData::OffResults);
        d.view[Materials] = materials;   // (the store's, as tick() last read them)
        data = d;
        for (int p = 0; p < PocketCount; p++) clampCursor(p, false);   // (every frame: never pulls the view to the focus)

        // the last command's result, once
        if (!resultsKnown) { resultsKnown = true; lastResults = d.results; }
        else if (d.results != lastResults)
        {
            lastResults = d.results;
            takeResult(r.d16(BagData::OffResult), r.d16(BagData::OffLine), r.d16(BagData::OffItem),
                       r.d16(BagData::OffCount));
        }
        // Use that leaves the Bag: said so first (the result above), now go (a frame later: the
        // new question has to be attached before it can be answered)
        if (leaveWait > 0 && --leaveWait == 0 && host)
        {
            if (leaveKind == LeaveParty && MenuPartyWanted()) host->answer(CmdBagPick, u32(leaveItem), 2);   // our party picks (MenuParty.cpp)
            else
            {
                // (the Pal Pad 437, the Xtransceiver 621 / 626 and the Medal Box 627 open OUR screens:
                // MenuPalPad.cpp ..., no touch screen)
                const bool gadget = MenuGadgetsWanted() && (leaveItem == 437 || leaveItem == 621 || leaveItem == 626 || leaveItem == 627);
                // (the Pocket Key's door: the PC's page comes up over the map, on the island)
                if (leaveKind != LeaveMap && leaveKind != LeaveIsland && !gadget) host->showGameScreen();
                host->answer(CmdBagUse, u32(leaveItem), 1);
            }
        }
        // a sort under way: the next moves
        if (!sortMoves.empty() && sortWait > 0 && --sortWait == 0 && host) sendSortMoves();
        return true;
    }

    // The Materials tab follows the store (emulator thread, as read()): its Materials read again
    // when the store's revision moves on; the tab hidden while it doesn't serve this game
    void tick(MenuHost& h) override
    {
        host = &h;
        const QJsonObject head = h.storeHead();
        const bool on = head["serving"].toBool();
        const int revision = head["revision"].toInt(-1);
        if (on == materialsOn && (!on || revision == materialsRevision)) return;
        materialsOn = on;
        materialsRevision = revision;
        materials.clear();
        if (on)
        {
            const QJsonObject answer = h.storeMaterials();
            materialsMost = answer["most"].toInt();
            for (const auto& v : answer["materials"].toArray())
            {
                const QJsonObject m = v.toObject();
                Slot s{0, m["count"].toInt(), Materials, int(materials.size()), false, false};
                s.material = m["id"].toInt();
                s.name = m["name"].toString();
                materials.push_back(s);
            }
        }
        if (!on && pocket == Materials) setPocket(0);
        h.redraw();
    }

    void opened() override
    {
        // (the pocket and the cursor stay where the player left them, like the game's own Bag)
        zone = Grid;
        modal = NoModal;
        moving = -1;
        sortMoves.clear();
        leaveWait = 0;
    }

    // ---- the buttons (emulator thread) ---------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override
    {
        host = &h;
        if (!sortMoves.empty() || leaveWait > 0) return;   // (something is being carried out)
        if (!message.isEmpty() && p.any() && modal == NoModal) { message.clear(); h.redraw(); }
        if (modal == TossCount)
        {
            const Slot* s = selected();
            if (!s || p.b) { modal = NoModal; h.redraw(); return; }
            // the game's count: up / down 1, left / right 10, wrapping at the ends
            int n = tossCount + (p.dy < 0 ? 1 : p.dy > 0 ? -1 : 0) + p.dx * 10;
            if (p.dy || p.dx)
            {
                if (n > s->count) n = tossCount == s->count ? 1 : s->count;
                if (n < 1) n = tossCount == 1 ? s->count : 1;
                tossCount = n;
            }
            if (p.a) { modal = TossConfirm; confirmYes = false; }
            h.redraw();
            return;
        }
        if (modal == TossConfirm)
        {
            if (p.dx || p.dy) confirmYes = !confirmYes;
            if (p.b || (p.a && !confirmYes)) modal = NoModal;
            else if (p.a) toss(h);
            h.redraw();
            return;
        }
        if (modal == SortMenu)
        {
            if (p.dy) sortFocus = (sortFocus + (p.dy > 0 ? 1 : SortCount - 1)) % SortCount;
            if (p.b) modal = NoModal;
            else if (p.a) startSort(h, sortFocus);
            h.redraw();
            return;
        }
        if (moving >= 0)   // Select-move: the picked item travels with the cursor
        {
            if (p.b) { moving = -1; h.redraw(); return; }
            if (p.a || p.select) { dropMove(h); return; }
            stepCursor(p);
            h.redraw();
            return;
        }
        if (zone == Actions)
        {
            const std::vector<Action> acts = actions();
            if (acts.empty() || p.b || p.dx < 0) { zone = Grid; h.redraw(); return; }
            if (p.dy) actionFocus = (actionFocus + (p.dy > 0 ? 1 : int(acts.size()) - 1)) % int(acts.size());
            if (p.a) perform(h, acts[std::clamp(actionFocus, 0, int(acts.size()) - 1)].key);
            h.redraw();
            return;
        }
        // the grid / the list
        if (p.b) { h.answer(CmdBagBack); return; }
        if (p.start || p.x) { h.close(); return; }
        if (p.l || p.r) { setPocket(nextPocket(p.r ? 1 : -1)); h.redraw(); return; }
        if (p.dx || p.dy) { stepCursor(p); h.redraw(); return; }
        const Slot* s = selected();
        if (p.a && s) { zone = Actions; actionFocus = 0; h.redraw(); return; }
        if (p.select && s && canArrange(pocket)) { moving = cursor[pocket]; h.redraw(); return; }
        if (p.y && s)
        {
            // Y: register / deselect a key item (the game's checkbox); elsewhere the sort menu
            if (canRegister(*s)) { perform(h, s->registered ? "deselect" : "register"); return; }
            if (canArrange(pocket)) { modal = SortMenu; sortFocus = 0; h.redraw(); }
        }
    }

    // ---- drawing (GUI thread) ------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        host = &h;
        const Theme& t = h.theme();
        BagDb& db = Db();
        extraU = c.extraH();
        const Layout L = layout(c);
        Hits hits;
        p.setRenderHint(QPainter::Antialiasing);
        MenuStyle::Dim(p, c);
        MenuStyle::Panel(p, c, L.panel, t);

        // header: the title in the player's colour, the pocket (phone), the name and the money
        Font(p, c, 24);
        Text(p, L.title, Qt::AlignLeft | Qt::AlignVCenter, "Bag", t.title);
        Font(p, c, 12);
        const QString money = QString("₽ %L1").arg(data.money);
        if (c.phone) Text(p, L.title.adjusted(c.u(52), 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, QString("%1 · %2").arg(PocketNames[pocket], money), t.textDim);
        else Text(p, L.title, Qt::AlignRight | Qt::AlignVCenter, data.name.isEmpty() ? money : QString("%1 · %2").arg(data.name, money), t.textDim);

        // the pocket rail
        for (int i = 0, at = 0; i < PocketCount; i++)
        {
            if (!pocketShown(i)) continue;
            const QRectF r = L.tab(at++);
            hits.tabs[i] = r;
            const bool sel = i == pocket;
            MenuStyle::Tile(p, c, r, c.u(14), t, true, sel);
            const qreal bs = c.u(c.phone ? 30 : 28);
            const QRectF badge(r.left() + c.u(16), r.center().y() - bs / 2, bs, bs);
            QPainterPath bp;
            bp.addRoundedRect(badge, c.u(5), c.u(5));
            p.fillPath(bp, QColor(0, 0, 0, 70));
            QColor rim = PocketColour(i, t);
            if (!sel) rim.setAlpha(110);
            p.setPen(QPen(rim, std::max<qreal>(1, c.u(sel ? 2 : 1.5))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(bp);
            DrawPocketIcon(p, badge.adjusted(bs * 0.1, bs * 0.1, -bs * 0.1, -bs * 0.1), i, t, sel);
            Font(p, c, c.phone ? 17 : 15);
            Text(p, QRectF(badge.right() + c.u(10), r.top(), r.width(), r.height()), Qt::AlignLeft | Qt::AlignVCenter, PocketNames[i], t.text);
            Font(p, c, 11);
            Text(p, r.adjusted(0, 0, -c.u(14), 0), Qt::AlignRight | Qt::AlignVCenter, QString::number(data.view[i].size()), sel ? t.text : t.textDim);
        }

        // the pocket's items
        const std::vector<Slot>& view = data.view[pocket];
        const bool list = listLayout(pocket);
        const int cols = list ? 1 : L.cols, rows = list ? L.listRows : L.rows;
        MenuScroll& sc = scroll[pocket];
        sc.layout(L.rowStep(list), rows, (int(view.size()) + cols - 1) / cols);
        sc.step();
        const int first = sc.top() * cols;
        if (view.empty())
        {
            Font(p, c, 14);
            const QString empty = pocket == Materials ? QString("No Materials yet. What you find goes here;\nbuilding on your island takes them after its Crates.")
                                  : db.expand(135, {}).isEmpty() ? QString("It's empty.") : db.expand(135, {});
            Text(p, L.items, Qt::AlignCenter | Qt::TextWordWrap, empty, t.textDim);
        }
        p.save();
        p.setClipRect(L.items.adjusted(-c.u(6), 0, c.u(6), 0));   // (rows half scrolled out are cut at the edges)
        for (int i = first; i < int(view.size()) && i < first + cols * sc.drawCount(); i++)
        {
            const Slot& s = view[i];
            const QRectF r = (list ? L.row(i - first) : L.card((i - first) % cols, (i - first) / cols)).translated(0, -sc.offsetPx());
            hits.cards.push_back({i, r.intersected(L.items)});
            const bool sel = i == cursor[pocket], carried = moving == i;
            p.save();
            if (moving >= 0 && !carried && !sel) p.setOpacity(0.6);
            MenuStyle::Tile(p, c, r, c.u(list ? 12 : 14), t, true, sel || carried);
            if (list) paintRow(p, c, t, r, s);
            else paintCard(p, c, t, r, s);
            p.restore();
        }
        p.restore();
        // more above / below: the page indicator (a tap = the next page)
        const int pages = std::max(1, (int(view.size()) + cols * rows - 1) / (cols * rows));
        const int page = std::min(pages, sc.top() / std::max(1, rows) + 1 + (sc.top() % std::max(1, rows) ? 1 : 0));
        hits.pageRect = L.page;
        if (pages > 1)
        {
            Font(p, c, 11);
            Text(p, L.page, Qt::AlignLeft | Qt::AlignVCenter, QString("%1 / %2 ▾").arg(page).arg(pages), t.textDim);
        }

        // the selected item: its details and what the game offers for it
        const Slot* s = selected();
        paintDetails(p, c, t, L, s);
        const std::vector<Action> acts = actions();
        for (size_t i = 0; i < acts.size(); i++)
        {
            const QRectF r = L.action(int(i));
            hits.actions.push_back({acts[i].key, r});
            // the first thing the game offers is the primary button (the player's colour), as the mock-up
            const Style style = i == 0 && acts[i].style == StNeutral ? StPrimary : acts[i].style;
            paintButton(p, c, t, r, acts[i].label, style, zone == Actions && int(i) == actionFocus && modal == NoModal);
        }

        // the bottom row: hints, the message, Close (a phone: the X at the top right)
        if (!c.phone)
        {
            Font(p, c, 10);
            const QString hint = moving >= 0 ? "A: put it here · B: cancel"
                                 : !canArrange(pocket) ? "L R pocket"
                                 : list ? "L R / ◀ ▶ pocket · Select: move · Y: sort" : "L R pocket · Select: move · Y: sort";
            Text(p, L.hint, Qt::AlignLeft | Qt::AlignVCenter, hint, t.textDim);
            MenuStyle::Strip(p, c, L.strip, t, stripText(s));
            paintButton(p, c, t, L.close, "Close", StFlat, false, true);
        }
        else
        {
            if (!message.isEmpty()) MenuStyle::Strip(p, c, L.strip, t, message);
            MenuStyle::Flat(p, c, L.close, c.u(14), t);
            p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
            const QRectF x = L.close.adjusted(L.close.width() * 0.32, L.close.height() * 0.32, -L.close.width() * 0.32, -L.close.height() * 0.32);
            p.drawLine(x.topLeft(), x.bottomRight());
            p.drawLine(x.topRight(), x.bottomLeft());
        }
        hits.close = L.close;
        hits.panel = L.panel;
        hits.items = L.items;
        hits.rowStep = list ? L.rowStep(true) : L.rowStep(false);

        if (modal != NoModal) paintModal(p, c, t, L, s, hits);
        if (keep) lastHits = hits;
    }

    // ---- touch (GUI thread) --------------------------------------------------------------------
    // the items follow the finger (MenuScroll: docs/MENUS.md "Scrolling")
    void press(MenuHost& h, QPointF at) override
    {
        if (modal == NoModal && sortMoves.empty() && scroll[pocket].press(at, lastHits.items)) h.redraw();
    }
    void drag(MenuHost& h, QPointF, QPointF to) override
    {
        if (scroll[pocket].drag(to)) h.redraw();
    }
    void wheel(MenuHost& h, int steps) override
    {
        if (modal == NoModal) { scroll[pocket].wheel(steps); h.redraw(); }
    }
    bool animating() override { return scroll[pocket].moving(); }

    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        host = &h;
        if (scroll[pocket].lift(to)) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
        if (!sortMoves.empty() || leaveWait > 0) return;
        const Hits& H = lastHits;
        auto same = [&](const QRectF& r) { return r.contains(from) && r.contains(to); };
        if (modal != NoModal)
        {
            for (const auto& [key, r] : H.modal)
                if (same(r)) { modalTap(h, key); return; }
            if (!H.modalBox.contains(from) && !H.modalBox.contains(to)) { modal = NoModal; h.redraw(); }
            return;
        }
        message.clear();
        // (a drag over the items scrolled them: MenuScroll, above) a tap picks
        for (int i = 0; i < PocketCount; i++)
            if (same(H.tabs[i])) { setPocket(i); h.redraw(); return; }
        for (const auto& [index, r] : H.cards)
            if (same(r))
            {
                if (moving >= 0) { cursor[pocket] = index; dropMove(h); return; }
                cursor[pocket] = index;
                zone = Grid;
                h.redraw();
                return;
            }
        for (const auto& [key, r] : H.actions)
            if (same(r)) { perform(h, key); return; }
        if (same(H.pageRect)) { nextPage(); h.redraw(); return; }
        if (same(H.close)) { h.answer(CmdBagBack); return; }
        if (!H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to)) h.answer(CmdBagBack);
    }

    bool key(MenuHost& h, int qtKey, const QString&) override
    {
        host = &h;
        if (qtKey == Qt::Key_Escape)
        {
            if (modal != NoModal) { modal = NoModal; h.redraw(); }
            else if (moving >= 0) { moving = -1; h.redraw(); }
            else h.answer(CmdBagBack);
            return true;
        }
        return false;
    }

    void refused(int why) override
    {
        leaveWait = 0;
        sortMoves.clear();
        message = why == WhyBagNoItem ? QString("You don't have that any more.")
                  : why == WhyBagRule ? QString("That can't be done with this item.")
                  : QString("The game didn't take that (reason %1).").arg(why);
    }

    // ---- control port --------------------------------------------------------------------------
    QJsonObject state() const override
    {
        const BagDb& db = Db();
        QJsonArray pockets, items, acts, party, modalRects;
        for (int i = 0; i < PocketCount; i++)
            if (pocketShown(i))
                pockets.append(QJsonObject{{"key", PocketKeys[i]}, {"name", PocketNames[i]}, {"count", int(data.view[i].size())},
                                           {"rect", RectJson(lastHits.tabs[i])}});
        const std::vector<Slot>& view = data.view[pocket];
        for (int i = 0; i < int(view.size()); i++)
        {
            const Slot& s = view[i];
            QJsonObject o{{"item", s.item}, {"name", nameOf(s)}, {"count", s.count}, {"pocket", s.pocket}, {"slot", s.slot},
                          {"registered", s.registered}, {"index", i}};
            if (s.material >= 0) o["material"] = s.material;
            for (const auto& [index, r] : lastHits.cards) if (index == i) o["rect"] = RectJson(r);
            items.append(o);
        }
        for (const Action& a : actions())
        {
            QJsonObject o{{"key", a.key}, {"label", a.label}};
            for (const auto& [key, r] : lastHits.actions) if (key == a.key) o["rect"] = RectJson(r);
            acts.append(o);
        }
        for (const auto& [key, r] : lastHits.modal) modalRects.append(QJsonObject{{"key", key}, {"rect", RectJson(r)}});
        for (const Mon& m : data.party) party.append(QJsonObject{{"species", m.species}});
        const Slot* s = selected();
        return QJsonObject{{"pocket", PocketKeys[pocket]}, {"pockets", pockets}, {"items", items}, {"cursor", cursor[pocket]},
                           {"scroll", scroll[pocket].top()}, {"scroller", scroll[pocket].json()}, {"scroll_list", RectJson(lastHits.items)}, {"selected", s ? s->item : 0}, {"selected_name", s ? nameOf(*s) : QString()},
                           {"actions", acts}, {"action_focus", actionFocus},
                           {"zone", zone == Actions ? "actions" : "items"},
                           {"modal", modal == TossCount ? "toss" : modal == TossConfirm ? "confirm" : modal == SortMenu ? "sort" : ""},
                           {"modal_rects", modalRects}, {"toss_count", tossCount}, {"moving", moving}, {"message", message},
                           {"money", int(data.money)}, {"name", data.name}, {"party", party}, {"cycling", data.cycling},
                           {"busy", !sortMoves.empty() || leaveWait > 0}, {"results", int(data.results)},
                           {"last_result", lastResult}, {"last_line", lastLine},
                           {"panel", RectJson(lastHits.panel)}, {"close", RectJson(lastHits.close)},
                           {"list", listLayout(pocket)}, {"texts", int(db.bagText.size())}, {"materials_on", materialsOn}};
    }

    // menu_act: {"act": "pocket", "to": n | key}, {"act": "select", "item": id}, {"act": "action",
    // "key": "use" ..., "count": n (toss)}, {"act": "move", "item": id, "to": index}, {"act":
    // "sort", "by": "name" ...}, {"act": "back"}, {"act": "bag_screen", "on": false}
    QString act(MenuHost& h, const QJsonObject& a) override
    {
        host = &h;
        const QString what = a["act"].toString();
        if (what == "bag_screen") { g_bagWanted = a["on"].toBool(true); return {}; }
        if (what == "townmap_screen") { TownMap::SetWanted(a["on"].toBool(true)); return {}; }   // our Town Map on / off (off: the game's app)
        if (!sortMoves.empty() || leaveWait > 0) return "the last action is still being carried out";
        if (what == "back") { h.answer(CmdBagBack); return {}; }
        if (what == "pocket")
        {
            const QJsonValue v = a["to"];
            for (int i = 0; i < PocketCount; i++)
                if (pocketShown(i) && ((v.isDouble() && v.toInt() == i) || (v.isString() && v.toString() == PocketKeys[i]))) { setPocket(i); h.redraw(); return {}; }
            return "no such pocket";
        }
        if (what == "select")
        {
            const int item = a["item"].toInt();
            for (int p = 0; p < Materials; p++)
                for (int i = 0; i < int(data.view[p].size()); i++)
                    if (data.view[p][i].item == item) { setPocket(p); cursor[p] = i; clampCursor(p); h.redraw(); return {}; }
            return "that item isn't in the bag";
        }
        if (what == "action")
        {
            const QString key = a["key"].toString();
            for (const Action& x : actions())
                if (x.key == key)
                {
                    if (key == "toss" && a.contains("count")) { tossCount = a["count"].toInt(1); toss(h); return {}; }
                    perform(h, key);
                    return {};
                }
            return "the game doesn't offer that for this item";
        }
        if (what == "move")
        {
            const std::vector<Slot>& view = data.view[pocket];
            for (int i = 0; i < int(view.size()); i++)
                if (view[i].item == a["item"].toInt())
                {
                    moving = i;
                    cursor[pocket] = std::clamp(a["to"].toInt(), 0, int(view.size()) - 1);
                    dropMove(h);
                    return {};
                }
            return "that item isn't in this pocket";
        }
        if (what == "sort")
        {
            static const char* keys[SortCount] = {"type", "name", "most", "fewest", "number"};
            for (int i = 0; i < SortCount; i++) if (a["by"].toString() == keys[i]) { startSort(h, i); return {}; }
            return "sort by type, name, most, fewest or number";
        }
        return "unknown act (pocket, select, action, move, sort, back, close, bag_screen)";
    }

private:
    // an item of the save's bag; a material of the store's (Materials: `material` its id, `name`
    // the store's, `item` 0)
    struct Slot { int item, count, pocket, slot; bool registered, inFree; int material = -1; QString name; };
    struct Mon { int species; QString nickname; };
    struct Data
    {
        std::vector<Slot> view[PocketCount];   // what each pocket shows, in the save's order
        std::vector<Mon> party;
        u32 money = 0, results = 0;
        QString name;
        bool cycling = false, dowsing = false, keyItemsOff = false;
    };
    enum Zone { Grid, Actions };
    enum Modal { NoModal, TossCount, TossConfirm, SortMenu };
    enum Style { StNeutral, StDanger, StGrey, StFlat, StPrimary };
    enum { SortCount = 5 };
    struct Action { QString key, label; Style style; };
    struct Hits
    {
        QRectF tabs[PocketCount], close, panel, items, pageRect, modalBox;
        std::vector<std::pair<int, QRectF>> cards;
        std::vector<std::pair<QString, QRectF>> actions, modal;
        qreal rowStep = 1;
    };

    // The page on the 1024 x 576 canvas (a phone: 1280 x 576), from the mock-up
    struct Layout
    {
        const Canvas* c;
        qreal ox, oy;   // the canvas's origin in window pixels
        bool phone;
        QRectF panel, title, items, details, strip, close, hint, page;
        int cols, rows, listRows;
        qreal E = 0, cardPitch = 0, cardH = 0, listPitch = 0, listH = 0;   // (units: E = height past the 576 design, to more / taller rows)
        QRectF at(qreal x, qreal y, qreal w, qreal h) const { return QRectF(ox + c->u(x), oy + c->u(y), c->u(w), c->u(h)); }
        bool seven = false;   // (the Materials tab shows: seven tabs, closer together)
        QRectF tab(int i) const
        {
            return phone ? (seven ? at(86, 102 + 60 * i, 200, 52) : at(86, 102 + 70 * i, 200, 60))
                         : (seven ? at(42, 86 + 58 * i, 180, 50) : at(42, 86 + 68 * i, 180, 58));
        }
        QRectF card(int col, int row) const { return phone ? at(310 + 122 * col, 102 + cardPitch * row, 112, cardH) : at(238 + 90 * col, 86 + cardPitch * row, 80, cardH); }
        QRectF row(int i) const { return phone ? at(310, 102 + listPitch * i, 590, listH) : at(238, 86 + listPitch * i, 450, listH); }
        qreal actionsY = 0;   // (canvas units: under the details)
        QRectF action(int i) const { return phone ? at(926, actionsY + 52 * i, 300, 44) : at(708, actionsY + 52 * i, 262, 44); }
        qreal rowStep(bool list) const { return c->u(list ? listPitch : cardPitch); }
    };
    Layout layout(const Canvas& c) const
    {
        Layout L;
        L.c = &c;
        L.phone = c.phone;
        L.seven = materialsOn;
        const bool list = listLayout(pocket);
        L.ox = c.area.center().x() - c.u(c.phone ? 640 : 512);
        L.oy = c.top576();
        const qreal E = L.E = c.extraH();
        if (c.phone)
        {
            L.panel = L.at(64, 16, 1200, 544 + E);
            L.title = L.at(84, 40, 1080, 36);
            L.close = L.at(1186, 32, 56, 56);
            L.items = L.at(310, 102, 600, 448 + E);
            // (taller than the desk's: the phone's bigger text gets its description's lines)
            L.details = L.at(926, 102, 316, list ? 186 : 168);
            L.actionsY = 102 + (list ? 186 : 168) + 10;
            L.strip = L.at(310, 496 + E, 590, 48);
            L.page = L.at(926, 510 + E, 120, 30);
            L.cols = 4; L.rows = 3; L.listRows = 7;
        }
        else
        {
            L.panel = L.at(18, 18, 988, 540 + E);
            L.title = L.at(41, 38, 941, 34);
            L.close = L.at(872, 490 + E, 110, 46);
            L.items = L.at(238, 86, 450, 390 + E);
            L.details = L.at(708, 86, 278, list ? 156 : 130);
            L.actionsY = 86 + (list ? 156 : 130) + 10;
            L.strip = L.at(238, 490 + E, 450, 46);
            L.hint = L.at(44, 500 + E, 190, 26);
            L.page = L.at(707, 500 + E, 100, 26);
            L.cols = 5; L.rows = 4; L.listRows = 7;
        }
        // the extra height: whole rows where they fit, the rest spread over the rows (taller cards)
        const qreal gp = c.phone ? 122 : 90, gh = c.phone ? 112 : 80, lp = c.phone ? 56 : 52, lh = c.phone ? 48 : 44;
        const int moreCards = int(E / gp), moreRows = int(E / lp);
        L.rows += moreCards;
        L.listRows += moreRows;
        L.cardPitch = gp + (E - moreCards * gp) / L.rows;
        L.cardH = gh + (L.cardPitch - gp);
        L.listPitch = lp + (E - moreRows * lp) / L.listRows;
        L.listH = lh + (L.listPitch - lp) * 0.5;
        return L;
    }

    static bool listLayout(int pocket) { return pocket == PocketTMs || pocket == PocketKey; }
    // moving and sorting: the game's pockets (not the Free Space, not the store's Materials)
    static bool canArrange(int pocket) { return pocket != FreeSpace && pocket != Materials; }
    bool pocketShown(int p) const { return p != Materials || materialsOn; }
    // the shown pocket `dir` (+1 / -1) along from this one, round the rail
    int nextPocket(int dir) const
    {
        int p = pocket;
        do p = (p + dir + PocketCount) % PocketCount;
        while (!pocketShown(p));
        return p;
    }
    static QString nameOf(const Slot& s) { return s.material >= 0 ? s.name : Db().name(s.item); }
    const Slot* selected() const
    {
        const std::vector<Slot>& v = data.view[pocket];
        return cursor[pocket] >= 0 && cursor[pocket] < int(v.size()) ? &v[cursor[pocket]] : nullptr;
    }
    int visibleRows(int p) const { return (listLayout(p) ? 7 + int(extraU / ((host && host->phone()) ? 56 : 52)) : (host && host->phone() ? 3 : 4) + int(extraU / ((host && host->phone()) ? 122 : 90))); }
    qreal extraU = 0;   // (the canvas's extra height, from the last paint: Canvas::extraH)
    int columns(int p) const { return listLayout(p) ? 1 : (host && host->phone() ? 4 : 5); }
    void clampCursor(int p, bool show = true)
    {
        const int n = int(data.view[p].size()), cols = columns(p);
        cursor[p] = std::clamp(cursor[p], 0, std::max(0, n - 1));
        if (show) scroll[p].show(cursor[p] / cols);   // (the view moves only when the focus would leave it)
    }
    void setPocket(int p)
    {
        pocket = p;
        zone = Grid;
        moving = -1;
        message.clear();
        clampCursor(p);
    }
    void stepCursor(const MenuPad& p)
    {
        const int n = int(data.view[pocket].size()), cols = columns(pocket);
        if (cols == 1 && p.dx) { if (moving < 0) setPocket(nextPocket(p.dx > 0 ? 1 : -1)); return; }
        if (n == 0) return;
        int i = cursor[pocket];
        if (!scroll[pocket].visible(i / cols))   // (a focus a drag left out of view: to the nearest row in view first)
        {
            cursor[pocket] = std::min(n - 1, scroll[pocket].nearestVisible(i / cols) * cols + i % cols);
            clampCursor(pocket);
            return;
        }
        if (p.dx > 0 && i % cols < cols - 1 && i + 1 < n) i++;
        if (p.dx < 0 && i % cols > 0) i--;
        if (p.dy > 0) i = i + cols < n ? i + cols : (i / cols < (n - 1) / cols ? n - 1 : i);
        if (p.dy < 0 && i - cols >= 0) i -= cols;
        cursor[pocket] = i;
        clampCursor(pocket);
    }
    void nextPage()
    {
        // the page indicator: a page further (eased), back to the top after the last; the selection
        // goes along into view
        const int n = int(data.view[pocket].size()), cols = columns(pocket), rows = visibleRows(pocket), total = (n + cols - 1) / cols;
        MenuScroll& sc = scroll[pocket];
        const int before = sc.top(), to = before >= total - rows ? 0 : std::min(before + rows, std::max(0, total - rows));
        sc.wheel(to - before);
        const int row = std::clamp(cursor[pocket] / cols, to, to + rows - 1);
        cursor[pocket] = std::clamp(row * cols + cursor[pocket] % cols, 0, std::max(0, n - 1));
    }

    // ---- what the game offers for an item (overlay 142 0x219BF58, in its order) ----------------
    bool canRegister(const Slot& s) const
    {
        return Db().fact(s.item).registrable && std::find(registrable.begin(), registrable.end(), s.item) != registrable.end();
    }
    std::vector<Action> actions() const
    {
        std::vector<Action> out;
        const Slot* s = selected();
        if (!s || moving >= 0 || s->material >= 0) return out;   // (a material: look only)
        const ItemFacts& f = Db().fact(s->item);
        const bool mail = s->item >= MailFirst && s->item <= MailLast;
        if (f.fieldUse != 0 && !(data.keyItemsOff && f.pocket == PocketKey))
            out.push_back({"use", mail ? "Check" : s->pocket == PocketTMs ? "Teach" : s->item == ItemBicycle && data.cycling ? "Walk" : "Use", StNeutral});
        if (!f.important && !(s->item >= BallsNoHoldFirst && s->item <= BallsNoHoldLast)) out.push_back({"give", "Give", StNeutral});
        if (!f.important && f.pocket != PocketTMs) out.push_back({"toss", "Trash", StDanger});
        if (canRegister(*s)) out.push_back(s->registered ? Action{"deselect", "Deselect", StNeutral} : Action{"register", "Register to Y", StNeutral});
        if (s->item < VanillaItems) out.push_back(s->inFree ? Action{"unfree", QString("Back to %1").arg(PocketNames[s->pocket]), StGrey} : Action{"free", "To Free Space", StGrey});
        out.push_back({"cancel", "Cancel", StFlat});
        return out;
    }

    void perform(MenuHost& h, const QString& key)
    {
        const Slot* s = selected();
        if (!s) return;
        message.clear();
        sent = {key, s->item, 0};
        if (key == "cancel") { zone = Grid; }
        else if (key == "use") h.answer(CmdBagUse, u32(s->item), 0);
        else if (key == "give" && MenuPartyWanted() && !(s->item >= MailFirst && s->item <= MailLast)) h.answer(CmdBagPick, u32(s->item), 1);   // our party picks (MenuParty.cpp)
        else if (key == "give") { h.showGameScreen(); h.answer(CmdBagGive, u32(s->item)); }
        else if (key == "toss") { modal = TossCount; tossCount = 1; }
        else if (key == "register" || key == "deselect") h.answer(CmdBagRegister, u32(s->item), key == "register");
        else if (key == "free" || key == "unfree") h.answer(CmdBagFreeSpace, u32(s->item), key == "free");
        h.redraw();
    }
    void toss(MenuHost& h)
    {
        const Slot* s = selected();
        modal = NoModal;
        if (!s) return;
        tossCount = std::clamp(tossCount, 1, s->count);
        sent = {"toss", s->item, tossCount};
        h.answer(CmdBagToss, u32(s->item), u32(tossCount));
    }
    void modalTap(MenuHost& h, const QString& key)
    {
        const Slot* s = selected();
        if (key == "cancel" || !s) modal = NoModal;
        else if (key == "minus") tossCount = tossCount > 1 ? tossCount - 1 : s->count;
        else if (key == "plus") tossCount = tossCount < s->count ? tossCount + 1 : 1;
        else if (key == "ok") { if (modal == TossCount) { modal = TossConfirm; confirmYes = true; } else toss(h); }
        else if (key.startsWith("sort")) startSort(h, key.mid(4).toInt());
        h.redraw();
    }

    // Select-move: the item at `moving` goes to where the cursor is (the save's slots)
    void dropMove(MenuHost& h)
    {
        const std::vector<Slot>& view = data.view[pocket];
        const int from = moving, to = cursor[pocket];
        moving = -1;
        if (from < 0 || from >= int(view.size()) || to < 0 || to >= int(view.size()) || from == to || !canArrange(pocket)) { h.redraw(); return; }
        sent = {"move", view[from].item, 0};
        h.answer(CmdBagMove, u32(view[from].pocket) << 24 | u32(view[from].slot) << 12 | u32(view[to].slot), ~0u, ~0u);
    }

    // Sorting a pocket (the game's green button: by type, name, most, fewest, number): the order is
    // worked out here and made with the game's side's moves, three a command
    void startSort(MenuHost& h, int by)
    {
        modal = NoModal;
        if (!canArrange(pocket)) return;
        const BagDb& db = Db();
        std::vector<Slot> want = data.view[pocket];
        std::stable_sort(want.begin(), want.end(), [&](const Slot& a, const Slot& b) {
            switch (by)
            {
            case 0: { const int ka = db.fact(a.item).sortRank, kb = db.fact(b.item).sortRank; return ka != kb ? ka < kb : a.item < b.item; }
            case 1: return db.name(a.item).compare(db.name(b.item), Qt::CaseInsensitive) < 0;
            case 2: return a.count > b.count;
            case 3: return a.count < b.count;
            default: return a.item < b.item;
            }
        });
        // the moves that turn the pocket's order into `want` (an insertion at a time; slots are
        // the save's, and every item of this view sits at a slot of its own)
        std::vector<Slot> now = data.view[pocket];
        std::vector<int> slotsOf;
        for (const Slot& s : now) slotsOf.push_back(s.slot);
        sortMoves.clear();
        for (size_t i = 0; i < want.size(); i++)
        {
            size_t j = i;
            while (j < now.size() && now[j].item != want[i].item) j++;
            if (j == i || j >= now.size()) continue;
            sortMoves.push_back(u32(now[j].pocket) << 24 | u32(slotsOf[j]) << 12 | u32(slotsOf[i]));
            const Slot moved = now[j];
            now.erase(now.begin() + j);
            now.insert(now.begin() + i, moved);
        }
        sortBy = by;
        if (sortMoves.empty()) { message = sortDone(by); h.redraw(); return; }
        sent = {"sort", 0, by};
        sendSortMoves();
        h.redraw();
    }
    void sendSortMoves()
    {
        u32 a[3] = {~0u, ~0u, ~0u};
        for (int i = 0; i < 3 && !sortMoves.empty(); i++) { a[i] = sortMoves.front(); sortMoves.erase(sortMoves.begin()); }
        sortLast = sortMoves.empty();
        host->answer(CmdBagMove, a[0], a[1], a[2]);
    }
    QString sortDone(int by) const
    {
        static const int lines[SortCount] = {140, 141, 142, 143, 158};   // the game's "Sorted items by ...!"
        const QString s = Db().expand(lines[by], {});
        return s.isEmpty() ? QString("Sorted.") : s;
    }

    // ---- a command's result (bag_screen.h BagResult) -------------------------------------------
    void takeResult(int result, int line, int item, int count)
    {
        const BagDb& db = Db();
        lastResult = result;
        lastLine = line;
        if (result == ResultLeave)
        {
            // the Town Map: our own page over the Bag (MenuTownMap.cpp) once the game's check has
            // said the map may be used here; the game's own app when ours is off / can't be drawn
            if (item == TownMap::ItemId && TownMap::Usable() && host && host->openOver(TownMap::ScreenId)) return;
            leaveItem = item; leaveKind = count; leaveWait = 2;
            return;
        }
        zone = Grid;
        if (result == ResultMessage) { message = db.expand(line, {data.name, db.name(item)}); return; }
        if (result != ResultDone) return;
        if (sent.key == "toss") message = db.expand(54, {Plural(db.name(sent.item), sent.count), QString::number(sent.count)});
        else if (sent.key == "free") message = db.expand(149, {PocketNames[FreeSpace], db.name(sent.item)});
        else if (sent.key == "unfree") message = db.expand(150, {PocketNames[std::clamp(db.fact(sent.item).pocket, 0, 4)], db.name(sent.item)});
        else if (sent.key == "register") message = QString("%1 is registered to Y.").arg(db.name(sent.item));
        else if (sent.key == "deselect") message = QString("%1 is no longer registered.").arg(db.name(sent.item));
        else if (sent.key == "sort")
        {
            if (!sortMoves.empty()) sortWait = 2;   // (the next batch once the new question is attached)
            else message = sortDone(sortBy);
        }
        // after a move the cursor stays on the moved item
        if (sent.key == "move")
            for (int i = 0; i < int(data.view[pocket].size()); i++) if (data.view[pocket][i].item == sent.item) { cursor[pocket] = i; clampCursor(pocket); }
    }

    // ---- drawing helpers -----------------------------------------------------------------------
    QString stripText(const Slot* s) const
    {
        if (!message.isEmpty()) return message;
        if (!sortMoves.empty()) return "Sorting...";
        if (moving >= 0) return "Where should it go?";
        if (!s) return {};
        if (s->material >= 0) return QString("%1 ×%2 · for building on your island").arg(s->name).arg(s->count);
        const BagDb& db = Db();
        const ItemFacts& f = db.fact(s->item);
        if (s->pocket == PocketTMs) return s->item >= 420 && s->item <= 425 ? "HMs can be used again and again." : "TMs can be used again and again.";
        if (s->registered) return QString("%1 is registered to Y.").arg(db.name(s->item));
        if (f.fieldUse == 0 && !f.important) return QString("%1: give it to a Pokémon to hold.").arg(db.name(s->item));
        return QString("%1 ×%2").arg(db.name(s->item)).arg(s->count);
    }
    int tmIndex(int item) const
    {
        // the game's own numbering (ARM9 0x2026B40): TM01-92 = items 328-419, TM93-95 = 618-620,
        // HM01-06 = 420-425; the move table has the HMs before TM93
        if (item >= 328 && item <= 419) return item - 328;
        if (item >= 420 && item <= 425) return 92 + item - 420;
        if (item >= 618 && item <= 620) return 98 + item - 618;
        return -1;
    }
    // a TM's move (false when it isn't a TM or the tables don't know the move)
    bool tmMove(int item, GameData::MoveInfo& out) const
    {
        const int i = tmIndex(item);
        return i >= 0 && i < int(tmMoves.size()) && GameData::Move(tmMoves[i], out);
    }
    // the party's Pokemon that can learn a TM (the base data's bits: TM01-95 then the HMs)
    QStringList learners(int item) const
    {
        QStringList out;
        const BagDb& db = Db();
        const int bit = item >= 328 && item <= 419 ? item - 328 : item >= 618 && item <= 620 ? 92 + item - 618 : item >= 420 && item <= 425 ? 95 + item - 420 : -1;
        if (bit < 0) return out;
        for (const Mon& m : data.party)
        {
            if (m.species <= 0 || m.species >= int(db.tmCompat.size())) continue;
            if (!((db.tmCompat[m.species][bit >> 3] >> (bit & 7)) & 1)) continue;
            const QString species = GameData::SpeciesName(m.species);
            out << (!m.nickname.isEmpty() ? m.nickname : !species.isEmpty() ? species : QString("?"));
        }
        return out;
    }
    // a material's picture: the Materials pocket's crate (the store's materials have no game icon)
    void paintMaterialIcon(QPainter& p, const Theme& t, const QRectF& box)
    {
        const qreal side = std::min(box.width(), box.height()) * 0.8;
        DrawPocketIcon(p, QRectF(box.center().x() - side / 2, box.center().y() - side / 2, side, side), Materials, t, true);
    }
    void paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Slot& s)
    {
        Font(p, c, 9);
        Text(p, r.adjusted(0, c.u(6), -c.u(8), 0), Qt::AlignRight | Qt::AlignTop, QString("×%1").arg(s.count), t.textDim);
        const QRectF pic(r.left(), r.top() + r.height() * 0.14, r.width(), r.height() * 0.52);
        if (s.material >= 0) paintMaterialIcon(p, t, pic);
        else MenuIcons::Draw(p, pic, GameData::ItemIcon(s.item));
        Font(p, c, c.phone ? 11 : 9);
        const QRectF nameBox(r.left() + c.u(3), r.bottom() - r.height() * 0.30, r.width() - c.u(6), r.height() * 0.26);
        Text(p, nameBox, Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextWordWrap, p.fontMetrics().elidedText(nameOf(s), Qt::ElideRight, int(nameBox.width() * 1.9)), t.text);
        if (s.registered) paintY(p, c, t, QRectF(r.left() + c.u(6), r.top() + c.u(6), c.u(14), c.u(14)));
    }
    void paintRow(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Slot& s)
    {
        BagDb& db = Db();
        const QString name = db.name(s.item);
        qreal x = r.left() + c.u(14);
        if (s.pocket == PocketTMs && !s.inFree)
        {
            // TM number, the move's type (the game's own type icon), the move, its PP
            Font(p, c, 12);
            Text(p, QRectF(x, r.top(), c.u(56), r.height()), Qt::AlignLeft | Qt::AlignVCenter, name, t.textDim);
            x += c.u(62);
            GameData::MoveInfo mv;
            if (tmMove(s.item, mv))
            {
                MenuIcons::Draw(p, QRectF(x, r.top() + c.u(6), c.u(76), r.height() - c.u(12)), GameData::TypeIcon(mv.type));
                x += c.u(86);
                Font(p, c, 16);
                Text(p, QRectF(x, r.top(), r.right() - x - c.u(70), r.height()), Qt::AlignLeft | Qt::AlignVCenter, mv.name, t.text);
                Font(p, c, 10);
                Text(p, r.adjusted(0, 0, -c.u(16), 0), Qt::AlignRight | Qt::AlignVCenter, QString("PP %1").arg(mv.pp), t.textDim);
            }
            return;
        }
        // a key item (or a Free Space row): icon, name, the Y mark / the count
        MenuIcons::Draw(p, QRectF(x, r.top() + c.u(4), c.u(36), r.height() - c.u(8)), GameData::ItemIcon(s.item));
        x += c.u(46);
        Font(p, c, 16);
        Text(p, QRectF(x, r.top(), r.right() - x - c.u(60), r.height()), Qt::AlignLeft | Qt::AlignVCenter, name, t.text);
        if (s.registered) paintY(p, c, t, QRectF(r.right() - c.u(38), r.center().y() - c.u(11), c.u(22), c.u(22)));
        else if (canRegister(s))
        {
            // the game's empty checkbox: can be registered
            QPainterPath box;
            box.addRoundedRect(QRectF(r.right() - c.u(38), r.center().y() - c.u(11), c.u(22), c.u(22)), c.u(5), c.u(5));
            p.setPen(QPen(t.textDim, std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(box);
        }
        else if (s.count > 1)
        {
            Font(p, c, 10);
            Text(p, r.adjusted(0, 0, -c.u(16), 0), Qt::AlignRight | Qt::AlignVCenter, QString("×%1").arg(s.count), t.textDim);
        }
    }
    // the "registered to Y" chip
    void paintY(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r)
    {
        QPainterPath path;
        path.addRoundedRect(r, c.u(5), c.u(5));
        p.fillPath(path, t.you);
        Font(p, c, r.height() / c.k * 0.62);
        Text(p, r, Qt::AlignCenter, "Y", t.onAccent);
    }
    void paintDetails(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, const Slot* s)
    {
        BagDb& db = Db();
        const QRectF r = L.details;
        QPainterPath path;
        path.addRoundedRect(r, c.u(14), c.u(14));
        p.fillPath(path, t.surfaceBand);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        if (!s) return;
        const qreal pad = c.u(14);
        GameData::MoveInfo mv;
        if (s->pocket == PocketTMs && tmMove(s->item, mv))
        {
            // a TM: the move's type and name, its numbers, what it does, who in the party can learn it
            MenuIcons::Draw(p, QRectF(r.left() + pad, r.top() + c.u(8), c.u(66), c.u(34)), GameData::TypeIcon(mv.type));
            Font(p, c, 17);
            Text(p, QRectF(r.left() + pad + c.u(76), r.top() + c.u(10), r.width() - 2 * pad - c.u(76), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, mv.name, t.text);
            Font(p, c, 10);
            const QString nums = QString("POW %1    ACC %2    PP %3").arg(mv.power ? QString::number(mv.power) : QString("—"),
                                                                         mv.accuracy ? QString::number(mv.accuracy) : QString("—")).arg(mv.pp);
            Text(p, QRectF(r.left() + pad, r.top() + c.u(44), r.width() - 2 * pad, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, nums, t.textDim);
            const QString cat = mv.category.isEmpty() ? QString() : mv.category.left(1).toUpper() + mv.category.mid(1) + ". ";
            Text(p, QRectF(r.left() + pad, r.top() + c.u(64), r.width() - 2 * pad, r.height() - c.u(64 + 30)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, cat + mv.description, t.textDim);
            const QStringList who = learners(s->item);
            Text(p, QRectF(r.left() + pad, r.bottom() - c.u(26), r.width() - 2 * pad, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
                 who.isEmpty() ? QString("Nobody in the party can learn it.") : "Can learn: " + who.join(", "), who.isEmpty() ? t.textDim : Duo::Green);
            return;
        }
        // an item (a material): its picture, name, how many, what it is
        const QRectF pic(r.left() + pad, r.top() + c.u(12), c.u(56), c.u(56));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 60));
        p.drawEllipse(pic);
        const bool material = s->material >= 0;
        if (material) paintMaterialIcon(p, t, pic);
        else MenuIcons::Draw(p, pic.adjusted(c.u(4), c.u(4), -c.u(4), -c.u(4)), GameData::ItemIcon(s->item));
        Font(p, c, 16);
        Text(p, QRectF(pic.right() + c.u(12), r.top() + c.u(16), r.right() - pic.right() - c.u(20), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, material ? s->name : db.name(s->item), t.text);
        Font(p, c, 10);
        Text(p, QRectF(pic.right() + c.u(12), r.top() + c.u(42), r.right() - pic.right() - c.u(20), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
             material ? QString("×%1 of %2 in the Bag").arg(s->count).arg(materialsMost) : QString("×%1 in the Bag").arg(s->count), t.textDim);
        const QString desc = material ? QString("A material for building on your island. Put it in your island's Crates at the Crate Terminal; "
                                                "building takes from the Crates first, then from here.")
                                      : GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, s->item);
        if (!desc.isEmpty())
            Text(p, QRectF(r.left() + pad, pic.bottom() + c.u(6), r.width() - 2 * pad, r.bottom() - pic.bottom() - c.u(12)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, desc, t.textDim);
    }
    void paintButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, Style style, bool focused, bool centre = false)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const qreal rad = c.u(12);
        QPainterPath path;
        path.addRoundedRect(r, rad, rad);
        QPainterPath edge;
        edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3), rad + c.u(3));
        p.fillPath(edge, t.edge);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        QColor rim = t.frame.lighter(135);   // (a button's rim reads a little brighter than a card's)
        if ((focused && style != StDanger) || style == StPrimary) { g = MenuStyle::SelectionFill(r, t); rim = t.you; }
        else if (style == StDanger) { g.setColorAt(0, QColor(0x4a, 0x12, 0x18)); g.setColorAt(1, QColor(0x2e, 0x0a, 0x0e)); rim = QColor(0xff, 0x3b, 0x30); }   // (darker than the player's coral, with a trash can: Rosa's #ff4a63 Give and Trash looked the same)
        else if (style == StGrey) { g.setColorAt(0, QColor(0x6a, 0x6c, 0x74)); g.setColorAt(1, QColor(0x45, 0x47, 0x4f)); rim = MenuStyle::Grey; }
        else if (style == StFlat) { g.setColorAt(0, t.surfaceRaised); g.setColorAt(1, t.surfaceBand); rim = t.frame; }
        else { g.setColorAt(0, t.surfaceHigh); g.setColorAt(1, t.surfaceRaised); }
        p.fillPath(path, g);
        if (focused) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
        else { p.setPen(QPen(rim, std::max<qreal>(1, c.u(style == StFlat ? 2 : 3)))); p.setBrush(Qt::NoBrush); p.drawPath(path); }
        Font(p, c, 15);
        QRectF textR = centre ? r : r.adjusted(c.u(18), 0, -c.u(10), 0);
        if (style == StDanger)
        {
            // a small trash can before the word, drawn (no picture needed)
            const qreal ic = std::min(c.u(18), r.height() * 0.5);
            QFontMetricsF fm(p.font());
            const qreal tw = fm.horizontalAdvance(label);
            const qreal gap = c.u(8);
            const qreal x0 = centre ? r.center().x() - (ic * 0.8 + gap + tw) / 2 : r.left() + c.u(14);
            const QRectF can(x0, r.center().y() - ic / 2, ic * 0.8, ic);
            p.setPen(QPen(QColor(0xff, 0x8a, 0x80), std::max<qreal>(1.5, c.u(2)), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawLine(QPointF(can.left() - ic * 0.05, can.top() + ic * 0.2), QPointF(can.right() + ic * 0.05, can.top() + ic * 0.2));
            p.drawLine(QPointF(can.center().x() - ic * 0.15, can.top()), QPointF(can.center().x() + ic * 0.15, can.top()));
            p.drawLine(QPointF(can.center().x() - ic * 0.15, can.top()), QPointF(can.center().x() - ic * 0.15, can.top() + ic * 0.2));
            p.drawLine(QPointF(can.center().x() + ic * 0.15, can.top()), QPointF(can.center().x() + ic * 0.15, can.top() + ic * 0.2));
            QPainterPath body;
            body.moveTo(can.left() + ic * 0.08, can.top() + ic * 0.3);
            body.lineTo(can.left() + ic * 0.16, can.bottom());
            body.lineTo(can.right() - ic * 0.16, can.bottom());
            body.lineTo(can.right() - ic * 0.08, can.top() + ic * 0.3);
            p.drawPath(body);
            textR = QRectF(can.right() + gap, r.top(), r.right() - can.right() - gap - c.u(6), r.height());
            Text(p, textR, Qt::AlignLeft | Qt::AlignVCenter, label, QColor(0xff, 0xd8, 0xd4));
        }
        else
            Text(p, textR, (centre ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter, label, t.text);
        p.restore();
    }
    void paintModal(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, const Slot* s, Hits& hits)
    {
        Layout M = L;
        M.oy += c.u(L.E / 2);   // (the box in the middle of a taller page)
        const BagDb& db = Db();
        MenuStyle::Shade(p, L.panel.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), 0.5);
        const qreal cx = c.phone ? 640 : 512;
        if (modal == SortMenu)
        {
            static const int lines[SortCount] = {152, 153, 154, 155, 156};   // By Type ... By Number
            static const char* own[SortCount] = {"By Type", "By Name", "From Most", "From Fewest", "By Number"};
            const QRectF box = M.at(cx - 170, 110, 340, 356);
            hits.modalBox = box;
            MenuStyle::Panel(p, c, box, t);
            Font(p, c, 15);
            const QString title = db.expand(151, {});
            Text(p, M.at(cx - 150, 124, 300, 30), Qt::AlignLeft | Qt::AlignVCenter, title.isEmpty() ? QString("How do you want to sort items?") : title, t.text);
            for (int i = 0; i < SortCount; i++)
            {
                const QRectF r = M.at(cx - 150, 164 + 50 * i, 300, 42);
                const QString label = db.expand(lines[i], {});
                paintButton(p, c, t, r, label.isEmpty() ? QString(own[i]) : label, StNeutral, i == sortFocus);
                hits.modal.push_back({QString("sort%1").arg(i), r});
            }
            const QRectF cancel = M.at(cx - 150, 164 + 50 * SortCount, 300, 42);
            paintButton(p, c, t, cancel, "Cancel", StFlat, false);
            hits.modal.push_back({"cancel", cancel});
            return;
        }
        if (!s) return;
        const QRectF box = M.at(cx - 209, 170, 418, 236);
        hits.modalBox = box;
        MenuStyle::Panel(p, c, box, t);
        const QString plural = Plural(db.name(s->item), modal == TossCount ? 2 : tossCount);
        Font(p, c, 15);
        const QString title = modal == TossCount ? QString("Trash how many %1?").arg(plural)
                                                 : db.expand(55, {plural, QString::number(tossCount)});
        Text(p, M.at(cx - 187, 188, 374, 34), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, title, t.text);
        Font(p, c, 10);
        Text(p, M.at(cx - 187, 220, 374, 18), Qt::AlignLeft | Qt::AlignVCenter, QString("You have ×%1.").arg(s->count), t.textDim);
        const QRectF minus = M.at(cx - 156, 258, 56, 56), count = M.at(cx - 88, 256, 124, 60), plus = M.at(cx + 48, 258, 56, 56);
        if (modal == TossCount)
        {
            paintButton(p, c, t, minus, "–", StFlat, false, true);
            paintButton(p, c, t, plus, "+", StFlat, false, true);
            hits.modal.push_back({"minus", minus});
            hits.modal.push_back({"plus", plus});
            Font(p, c, 9);
            Text(p, M.at(cx + 114, 262, 80, 48), Qt::AlignLeft | Qt::AlignVCenter, "▲▼ ±1\n◀▶ ±10", t.textDim);
        }
        paintButton(p, c, t, count, QString("×%1").arg(tossCount), StFlat, modal == TossCount, true);
        const QRectF ok = M.at(cx - 187, 334, 180, 46), cancel = M.at(cx + 7, 334, 180, 46);
        paintButton(p, c, t, ok, "Trash", StDanger, false, true);
        paintButton(p, c, t, cancel, "Cancel", StFlat, false, true);
        if (modal == TossConfirm)
        {
            QPainterPath f;
            const QRectF on = confirmYes ? ok : cancel;
            f.addRoundedRect(on, c.u(12), c.u(12));
            MenuStyle::DrawSelection(p, f, std::max<qreal>(1, c.u(3)), t, true);
        }
        hits.modal.push_back({"ok", ok});
        hits.modal.push_back({"cancel", cancel});
    }

    Data data;
    MenuHost* host = nullptr;            // the framework (set by the first paint / pad)
    std::vector<int> tmMoves, registrable;
    int pocket = 0, cursor[PocketCount] = {};
    MenuScroll scroll[PocketCount];   // each pocket's scroll (rows; MenuScroll.h)
    Zone zone = Grid;
    Modal modal = NoModal;
    int actionFocus = 0, tossCount = 1, moving = -1, sortFocus = 0, sortBy = 0;
    bool confirmYes = false;
    QString message;
    struct Sent { QString key; int item = 0, count = 0; } sent;
    bool resultsKnown = false;
    u32 lastResults = 0;
    int lastResult = 0, lastLine = 0;
    int leaveItem = 0, leaveKind = 0, leaveWait = 0;
    std::vector<u32> sortMoves;
    int sortWait = 0;
    bool sortLast = false;
    Hits lastHits;
    // the Materials tab (tick()): whether the store serves, its revision when last read, what it held
    bool materialsOn = false;
    int materialsRevision = -1, materialsMost = 0;   // (most: each material's, the store's)
    std::vector<Slot> materials;
};

DUO_MENU_SCREEN(ScreenBag, "bag", MenuBag);
