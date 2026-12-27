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
    The bag (ARM9 0x20080FC; its layout and the items' facts: GameBag.h, shared with the party and
    the PC): pockets of {u16 item, u16 count}: 0 Items +0x000 x310, 1 Medicine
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
#include "MenuBagPage.h"
#include "MenuBagArt.h"
#include "MenuTownMap.h"

#include <QJsonArray>
#include <QLocale>
#include <algorithm>
#include <cstring>
#include <numeric>

#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "TouchControls.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

namespace
{
// the game's side (bag_screen.h): its commands, refusals and results are IronMailbox::Menu's (IRONMENU_reader.h)

// the save's pockets, the Free Space bits, Mail, the items nothing can hold: GameBag.h
using GameBag::BagBytes;
using GameBag::FreeBits;
using GameBag::PocketOffset;
using GameBag::PocketSlots;
const int VanillaItems = 639;
const u32 TMTable = 0x2090C84;        // ARM9: u16 move per TM01-92, HM01-06, TM93-95
const u32 ShortcutTable = 0x20929F8;  // ARM9: 13 x u16, low 10 bits = an item that can be registered
const int ItemBicycle = 450;

// the screen is turned off (the game's Bag opens from our X menu): a test window's switch, and
// menu_act {"act": "bag_screen", "on": false}
bool g_bagWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_BAG");

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
}  // namespace

bool MenuPartyWanted();   // MenuParty.cpp: Use / Give / Teach pick on our party screen (CmdBagPick)

// The X menu asks: is the Bag ours? (MenuXMenu.cpp)
bool MenuBagWanted() { return g_bagWanted; }
void MenuBagSetWanted(bool on) { g_bagWanted = on; }

namespace BagScreen
{
void BagDb::loadRom(const u8* r, u32 len)
{
    GameBag::Items().loadRom(r, len);   // (first: another screen may have let go of them, this ROM's or not)
    if (r == rom) return;
    rom = r;
    bagText.clear(); tmCompat.clear();
    if (!r) return;
    PokeSprite ps;
    ps.setRom(r, len);
    u32 n = 0;
    // base data: TM / HM compatibility at +40 (13 bytes)
    if (const u8* narc = ps.romFile("a/0/1/6", n))
        PokeSprite::EachNarcMember(narc, n, [&](int, const u8* d, u32 size) {
            std::array<u8, 13> bits{};
            if (size >= 53) std::copy(d + 40, d + 53, bits.begin());
            tmCompat.push_back(bits);
        });
    // the bag's text: system text file 6 (GameData::TextFile; expand fills its codes)
    if (const u8* narc = ps.romFile("a/0/0/2", n)) bagText = GameData::TextFile(narc, n, 6);
}

QString BagDb::expand(int line, const QStringList& words, QChar newline) const
{
    if (line < 0 || line >= int(bagText.size())) return {};
    const QString out = GameData::Plain(bagText[line], newline, [&](u16 code, const u16* params, int n) {
        return (code >> 8) != 0xBE && (code >> 8) != 0xBD && n >= 1 && params[0] < words.size() ? words[params[0]] : QString();
    });
    if (newline == ' ') return out.simplified();
    QStringList lines;
    for (const QString& l : out.split(newline, Qt::SkipEmptyParts)) lines << l.simplified();
    return lines.join(newline);
}

BagDb& Db()
{
    static BagDb db;
    return db;
}

// ---- reading (emulator thread) -------------------------------------------------------------
bool MenuBag::read(const MenuReader& r)
{
    look = UiLook::For(UiLook::Screen::Bag, TouchControls::PhoneLayout());
    const u32 bag = r.d32(BagData::OffBag);
    if (!g_bagWanted || r.d8(BagData::OffMode) != 0 || !MenuReader::ram(bag)) return false;
    BagDb& db = Db();
    if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr)
    {
        db.loadRom(cart->GetROM(), cart->GetROMLength());
        TownMap::NoteRom(cart->GetROM(), cart->GetROMLength());   // (can our Town Map be drawn from this ROM?)
    }
    if (GameBag::Items().empty()) return false;   // (not our ROM's layout: the game's Bag)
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
            d.whole[s.inFree ? FreeSpace : p].push_back(s);
        }
    if (u32 tc = r.d32(BagData::OffTrainerCard); MenuReader::ram(tc)) d.money = r.rd32(tc);
    if (u32 pi = r.d32(BagData::OffPlayerInfo); MenuReader::ram(pi))
    {
        d.name = r.name(pi);
        d.rosa = r.rd8(pi + 0x1D) == 1;
    }
    if (u32 party = r.d32(BagData::OffParty); MenuReader::ram(party))
    {
        for (const DuoMon& g : GameData::Party(r.nds, party))
        {
            if (!g.species || g.egg) continue;
            d.party.push_back({g.species, g.nicknamed ? GameData::Name(g.nickname, 12) : QString()});
        }
    }
    d.results = r.d32(BagData::OffResults);
    d.whole[Materials] = materials;   // (the store's, as tick() last read them)
    filter(d);
    data = std::move(d);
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
        comesBack = leaveKind != LeaveMap && leaveKind != LeaveIsland;
        if ((leaveKind == LeaveParty || leaveKind == LeaveMonUse) && MenuPartyWanted()) host->answer(CmdBagPick, u32(leaveItem), 2);   // our party picks (MenuParty.cpp)
        else
        {
            // (the Pal Pad 437, the Xtransceiver 621 / 626 and the Medal Box 627 open OUR screens:
            // MenuPalPad.cpp ..., no touch screen)
            const bool gadget = MenuGadgetsWanted() && (leaveItem == 437 || leaveItem == 621 || leaveItem == 626 || leaveItem == 627);
            // (the Pocket Key's door: the PC's page comes up over the map, on the island)
            // (a currency item or a candy without our party screen: the game only says its line, in the Bag)
            if (leaveKind != LeaveMap && leaveKind != LeaveIsland && leaveKind != LeaveMonUse && !gadget) host->showGameScreen();
            host->answer(CmdBagUse, u32(leaveItem), 1);
        }
    }
    // a sort under way: the next moves
    if (!sortMoves.empty() && sortWait > 0 && --sortWait == 0 && host) sendSortMoves();
    return true;
}

// The Materials tab follows the store (emulator thread, as read()): its Materials read again
// when the store's revision moves on; the tab hidden while it doesn't serve this game
void MenuBag::tick(MenuHost& h)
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

void MenuBag::opened()
{
    // (the pocket and the cursor stay where the player left them, like the game's own Bag)
    zone = Grid;
    modal = NoModal;
    moving = -1;
    sortMoves.clear();
    leaveWait = 0;
    for (int p = 0; p < PocketCount; p++)   // (nothing on in a Bag that is opened; they stay for what comes back to it)
    {
        if (!comesBack) filters[p].clear();
        filters[p].leave();
        filters[p].offer(MenuFilters::Of(BagPocket(p)));
    }
    comesBack = false;
    filterAgain();
}

// ---- the buttons (emulator thread) ---------------------------------------------------------
void MenuBag::pad(MenuHost& h, const MenuPad& p)
{
    host = &h;
    if (carriedOut()) return;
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
        const std::vector<int> choices = sortChoices();
        const int n = int(choices.size());
        if (p.dy) sortFocus = (sortFocus + (p.dy > 0 ? 1 : n - 1)) % n;
        if (p.b) modal = NoModal;
        else if (p.a) chooseSort(h, choices[std::clamp(sortFocus, 0, n - 1)]);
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
    // the filters over the list (X, and the cursor on them), then the list
    if (look && filtersNow().pad(p)) { filterAgain(); h.redraw(); return; }
    if (p.b) { h.answer(CmdBagBack); return; }
    if (p.start || (p.x && !look)) { h.close(); return; }   // (in the new look X is the filters': it never closes the Bag)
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
void MenuBag::paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    host = &h;
    if (look) paintLook(p, c, h, keep);
    else paintToday(p, c, h, keep);
}

// ---- touch (GUI thread) --------------------------------------------------------------------
// the items follow the finger (MenuScroll: docs/MENUS.md "Scrolling")
void MenuBag::press(MenuHost& h, QPointF at)
{
    targets.press(at);
    const bool list = modal == NoModal && sortMoves.empty() && !(look && zone == Actions) && !asksTypes();   // (what the new look asks lies over it)
    if (list && scroll[pocket].press(at, lastHits.items, lastHits.scrollBar)) h.redraw();
}

void MenuBag::drag(MenuHost& h, QPointF, QPointF to)
{
    targets.drag(to);
    if (!scroll[pocket].drag(to)) return;
    targets.lost();   // (the list follows the finger: no tap)
    h.redraw();
}

void MenuBag::lost(MenuHost&)
{
    targets.lost();
    scroll[pocket].letGo();
}

void MenuBag::wheel(MenuHost& h, int steps)
{
    if (modal == NoModal && !(look && zone == Actions) && !asksTypes()) { scroll[pocket].wheel(steps); h.redraw(); }
}

void MenuBag::lift(MenuHost& h, QPointF from, QPointF to)
{
    host = &h;
    const bool scrolled = scroll[pocket].lift(to);
    const QString tapped = look ? tappedInLook(from, to) : tappedToday(from, to);
    if (scrolled) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    if (!carriedOut() && !tapped.isEmpty()) tap(h, tapped);
}

std::vector<std::pair<QString, QRectF>> MenuBag::todaysTargets() const
{
    const Hits& H = lastHits;
    std::vector<std::pair<QString, QRectF>> at;
    if (modal != NoModal)
    {
        for (const auto& [key, r] : H.modal) at.emplace_back("bag.ask." + key, r);
        return at;
    }
    const std::vector<Slot>& view = data.view[pocket];
    for (int i = 0; i < PocketCount; i++) at.emplace_back(QString("bag.pocket.") + PocketKeys[i], H.tabs[i]);
    for (const auto& [index, r] : H.cards)
        if (index < int(view.size())) at.emplace_back(targetOf(view[index]), r);
    for (const auto& [key, r] : H.actions) at.emplace_back("bag.action." + key, r);
    at.emplace_back("bag.page", H.pageRect);
    at.emplace_back("bag.back", H.close);
    return at;
}

QString MenuBag::tappedToday(QPointF from, QPointF to) const
{
    for (const auto& [name, r] : todaysTargets())
        if (r.contains(from) && r.contains(to)) return name;
    const QRectF& around = modal != NoModal ? lastHits.modalBox : lastHits.panel;
    const bool asks = modal != NoModal;
    return !asks && around.isEmpty() ? QString() : around.contains(from) || around.contains(to) ? QString("bag.window") : Beside;
}

QString MenuBag::tappedInLook(QPointF from, QPointF to)
{
    const bool beside = targets.at(from).isEmpty() && targets.at(to).isEmpty();
    const QString tapped = targets.lift(to);
    return beside ? Beside : tapped;
}

QRectF MenuBag::placeOf(const QString& name) const
{
    if (look) return targets.rect(name);
    for (const auto& [key, r] : todaysTargets())
        if (key == name) return r;
    return QRectF();
}

// A tap, by its name, whichever look it was on
void MenuBag::tap(MenuHost& h, const QString& name)
{
    auto rest = [&](const char* start) { return name.startsWith(start) ? name.mid(int(strlen(start))) : QString(); };
    if (look && modal == NoModal && zone == Grid && moving < 0 && filtersNow().tap(Names, name, name == Beside))
    {
        message.clear();
        filterAgain();
        h.redraw();
        return;
    }
    if (const QString key = rest("bag.ask."); !key.isEmpty()) { modalTap(h, key); return; }
    if (modal != NoModal)
    {
        if (name == Beside) { modal = NoModal; h.redraw(); }
        return;
    }
    message.clear();
    h.redraw();
    if (const QString key = rest("bag.action."); !key.isEmpty()) { perform(h, key); return; }
    if (look && zone == Actions)   // (the new look's stack of actions asks: beside it is no)
    {
        if (name == Beside) zone = Grid;
        return;
    }
    if (const QString key = rest("bag.pocket."); !key.isEmpty())
    {
        for (int i = 0; i < PocketCount; i++)
            if (key == PocketKeys[i]) setPocket(i);
        return;
    }
    const std::vector<int> order = shownOrder();
    for (int at = 0; at < int(order.size()); at++)
    {
        if (targetOf(data.view[pocket][order[at]]) != name) continue;
        filtersNow().leave();
        cursor[pocket] = at;
        if (moving >= 0) { dropMove(h); return; }
        zone = look && !actions().empty() ? Actions : Grid;   // (the new look has the actions only once an item is picked, as the game's)
        actionFocus = 0;
        return;
    }
    if (name == "bag.page") nextPage();
    else if (name == "bag.prev" || name == "bag.next") setPocket(nextPocket(name == "bag.next" ? 1 : -1));
    else if (name == "bag.close") { if (moving < 0) h.close(); }
    else if (moving >= 0 && look && (name == Beside || name == "bag.back")) moving = -1;
    else if (name == Beside || name == "bag.back") h.answer(CmdBagBack);
}

bool MenuBag::key(MenuHost& h, int qtKey, const QString&)
{
    host = &h;
    if (qtKey == Qt::Key_Escape)
    {
        if (modal != NoModal) { modal = NoModal; h.redraw(); }
        else if (moving >= 0) { moving = -1; h.redraw(); }
        else if (look && zone == Actions) { zone = Grid; h.redraw(); }
        else if (asksTypes()) { filtersNow().tap(Names, Beside, true); h.redraw(); }
        else h.answer(CmdBagBack);
        return true;
    }
    return false;
}

void MenuBag::refused(int why)
{
    leaveWait = 0;
    comesBack = false;
    sortMoves.clear();
    message = why == WhyBagNoItem ? QString("You don't have that any more.")
              : why == WhyBagRule ? QString("That can't be done with this item.")
              : QString("The game didn't take that (reason %1).").arg(why);
}

// ---- control port --------------------------------------------------------------------------
QJsonObject MenuBag::state() const
{
    const BagDb& db = Db();
    QJsonArray pockets, items, acts, party, modalRects;
    for (int i = 0; i < PocketCount; i++)
        if (pocketShown(i))
            pockets.append(QJsonObject{{"key", PocketKeys[i]}, {"name", PocketNames[i]}, {"count", int(data.whole[i].size())},
                                       {"rect", RectJson(placeOf(QString("bag.pocket.") + PocketKeys[i]))}});
    const std::vector<Slot>& view = data.view[pocket];
    for (int i = 0; i < int(view.size()); i++)
    {
        const Slot& s = view[i];
        QJsonObject o{{"item", s.item}, {"name", nameOf(s)}, {"count", s.count}, {"pocket", s.pocket}, {"slot", s.slot},
                      {"registered", s.registered}, {"index", i}};
        if (s.material >= 0) o["material"] = s.material;
        if (const QRectF at = placeOf(targetOf(s)); !at.isEmpty()) o["rect"] = RectJson(at);
        items.append(o);
    }
    for (const Action& a : actions())
    {
        QJsonObject o{{"key", a.key}, {"label", a.label}};
        if (const QRectF at = placeOf("bag.action." + a.key); !at.isEmpty()) o["rect"] = RectJson(at);
        acts.append(o);
    }
    for (const QString& key : {"minus", "plus", "ok", "cancel", "sort0", "sort1", "sort2", "sort3", "sort4"})
        if (const QRectF at = placeOf("bag.ask." + key); !at.isEmpty()) modalRects.append(QJsonObject{{"key", key}, {"rect", RectJson(at)}});
    for (const Mon& m : data.party) party.append(QJsonObject{{"species", m.species}});
    const Slot* s = selected();
    return QJsonObject{{"pocket", PocketKeys[pocket]}, {"pockets", pockets}, {"items", items}, {"cursor", cursor[pocket]},
                       {"scroll", scroll[pocket].top()}, {"scroller", scroll[pocket].json()}, {"scroll_list", RectJson(lastHits.items)}, {"selected", s ? s->item : 0}, {"selected_name", s ? nameOf(*s) : QString()},
                       {"actions", acts}, {"action_focus", actionFocus},
                       {"zone", zone == Actions ? "actions" : "items"},
                       {"modal", modal == TossCount ? "toss" : modal == TossConfirm ? "confirm" : modal == SortMenu ? "sort" : ""},
                       {"modal_rects", modalRects}, {"toss_count", tossCount}, {"moving", moving}, {"message", message},
                       {"money", int(data.money)}, {"name", data.name}, {"party", party}, {"cycling", data.cycling},
                       {"busy", carriedOut()}, {"results", int(data.results)},
                       {"last_result", lastResult}, {"last_line", lastLine},
                       {"panel", RectJson(look ? targets.rect("bag.window") : lastHits.panel)}, {"close", RectJson(placeOf("bag.back"))},
                       {"look", look != nullptr}, {"held", targets.pressed()}, {"scroll_bar", RectJson(lastHits.scrollBar)},
                       {"out", RectJson(placeOf("bag.close"))}, {"prev", RectJson(placeOf("bag.prev"))}, {"next", RectJson(placeOf("bag.next"))},
                       {"list", listLayout(pocket)}, {"texts", int(db.bagText.size())}, {"materials_on", materialsOn},
                       {"filters", filtersNow().state(Names, [&](const QString& name) { return placeOf(name); })}};
}

// menu_act: {"act": "pocket", "to": n | key}, {"act": "select", "item": id}, {"act": "action",
// "key": "use" ..., "count": n (toss)}, {"act": "move", "item": id, "to": index}, {"act":
// "sort", "by": "name" ...}, {"act": "back"}, {"act": "bag_screen", "on": false}
QString MenuBag::act(MenuHost& h, const QJsonObject& a)
{
    host = &h;
    const QString what = a["act"].toString();
    if (what == "bag_screen") { g_bagWanted = a["on"].toBool(true); return {}; }
    if (what == "townmap_screen") { TownMap::SetWanted(a["on"].toBool(true)); return {}; }   // our Town Map on / off (off: the game's app)
    if (carriedOut()) return "the last action is still being carried out";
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
        {
            auto holds = [&](const std::vector<Slot>& in) { return std::any_of(in.begin(), in.end(), [&](const Slot& s) { return s.item == item; }); };
            if (!holds(data.whole[p])) continue;
            if (!holds(data.view[p])) { filters[p].clear(); filter(data); }   // (a filter hid it)
            setPocket(p);
            for (int i = 0; i < int(data.view[p].size()); i++) if (data.view[p][i].item == item) cursor[p] = i;
            clampCursor(p);
            h.redraw();
            return {};
        }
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

// the shown pocket `dir` (+1 / -1) along from this one, round the rail
int MenuBag::nextPocket(int dir) const
{
    int p = pocket;
    do p = (p + dir + PocketCount) % PocketCount;
    while (!pocketShown(p));
    return p;
}

const MenuBag::Slot* MenuBag::selected() const
{
    const std::vector<Slot>& v = data.view[pocket];
    return cursor[pocket] >= 0 && cursor[pocket] < int(v.size()) ? &v[cursor[pocket]] : nullptr;
}

void MenuBag::clampCursor(int p, bool show)
{
    const int n = int(data.view[p].size()), cols = columns(p);
    cursor[p] = std::clamp(cursor[p], 0, std::max(0, n - 1));
    if (show) scroll[p].show(cursor[p] / cols);   // (the view moves only when the focus would leave it)
}

void MenuBag::setPocket(int p)
{
    filtersNow().leave();
    pocket = p;
    zone = Grid;
    moving = -1;
    message.clear();
    clampCursor(p);
}

// Does pocket `p` show this one, with what is on now?
bool MenuBag::shows(int p, const Slot& s) const
{
    GameData::MoveInfo mv;
    const bool move = p == PocketTMs && tmMove(s.item, mv);
    return filters[p].shows(MenuFilters::KindOf(BagPocket(p), s.item, BagPocket(s.pocket), move ? mv.category : QString()), move ? mv.type : -1);
}

void MenuBag::filter(Data& d) const
{
    for (int p = 0; p < PocketCount; p++)
    {
        d.view[p].clear();
        if (!look || !filters[p].any()) d.view[p] = d.whole[p];
        else std::copy_if(d.whole[p].begin(), d.whole[p].end(), std::back_inserter(d.view[p]), [&](const Slot& s) { return shows(p, s); });
    }
}

void MenuBag::filterAgain()
{
    const Slot* s = selected();
    const int item = s ? s->item : 0;
    filter(data);
    if (const Slot* now = selected(); now && now->item == item && item) return;
    cursor[pocket] = 0;
    for (int i = 0; i < int(data.view[pocket].size()); i++)
        if (item && data.view[pocket][i].item == item) cursor[pocket] = i;
    clampCursor(pocket);
}

void MenuBag::stepCursor(const MenuPad& p)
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

void MenuBag::nextPage()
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
bool MenuBag::canRegister(const Slot& s) const
{
    return Db().fact(s.item).registrable && std::find(registrable.begin(), registrable.end(), s.item) != registrable.end();
}

std::vector<MenuBag::Action> MenuBag::actions() const
{
    std::vector<Action> out;
    const Slot* s = selected();
    if (!s || moving >= 0 || s->material >= 0) return out;   // (a material: look only)
    const ItemFacts& f = Db().fact(s->item);
    const bool mail = GameBag::IsMail(s->item);
    if (f.fieldUse != 0 && !(data.keyItemsOff && f.pocket == PocketKey))
        out.push_back({"use", mail ? "Check" : s->pocket == PocketTMs ? "Teach" : s->item == ItemBicycle && data.cycling ? "Walk" : "Use", StNeutral});
    if (!f.important && GameBag::CanBeHeld(s->item)) out.push_back({"give", "Give", StNeutral});
    if (!f.important && f.pocket != PocketTMs) out.push_back({"toss", "Trash", StDanger});
    if (canRegister(*s)) out.push_back(s->registered ? Action{"deselect", "Deselect", StNeutral} : Action{"register", "Register to Y", StNeutral});
    if (s->item < VanillaItems) out.push_back(s->inFree ? Action{"unfree", QString("Back to %1").arg(PocketNames[s->pocket]), StGrey} : Action{"free", "To Free Space", StGrey});
    out.push_back({"cancel", "Cancel", StFlat});
    return out;
}

void MenuBag::perform(MenuHost& h, const QString& key)
{
    const Slot* s = selected();
    if (!s) return;
    message.clear();
    sent = {key, s->item, 0};
    comesBack = key == "give";
    if (key == "cancel") { zone = Grid; }
    else if (key == "use") h.answer(CmdBagUse, u32(s->item), 0);
    else if (key == "give" && MenuPartyWanted() && !GameBag::IsMail(s->item)) h.answer(CmdBagPick, u32(s->item), 1);   // our party picks (MenuParty.cpp)
    else if (key == "give") { h.showGameScreen(); h.answer(CmdBagGive, u32(s->item)); }
    else if (key == "toss") { modal = TossCount; tossCount = 1; }
    else if (key == "register" || key == "deselect") h.answer(CmdBagRegister, u32(s->item), key == "register");
    else if (key == "free" || key == "unfree") h.answer(CmdBagFreeSpace, u32(s->item), key == "free");
    h.redraw();
}

void MenuBag::toss(MenuHost& h)
{
    const Slot* s = selected();
    modal = NoModal;
    if (!s) return;
    tossCount = std::clamp(tossCount, 1, s->count);
    sent = {"toss", s->item, tossCount};
    h.answer(CmdBagToss, u32(s->item), u32(tossCount));
}

void MenuBag::modalTap(MenuHost& h, const QString& key)
{
    const Slot* s = selected();
    if (key == "cancel" || !s) modal = NoModal;
    else if (key == "minus") tossCount = tossCount > 1 ? tossCount - 1 : s->count;
    else if (key == "plus") tossCount = tossCount < s->count ? tossCount + 1 : 1;
    else if (key == "ok") { if (modal == TossCount) { modal = TossConfirm; confirmYes = true; } else toss(h); }
    else if (key.startsWith("sort")) startSort(h, key.mid(4).toInt());
    h.redraw();
}

std::vector<int> MenuBag::sortChoices() const
{
    if (!look) return {0, 1, 2, 3, 4};
    if (pocket == PocketTMs) return {0, 1, 2, 3, 4, -1};   // (by number: the TMs', as in the game)
    return {0, 1, 2, 3, -1};
}

void MenuBag::chooseSort(MenuHost& h, int choice)
{
    if (choice < 0) modal = NoModal;
    else startSort(h, choice);
}

std::vector<int> MenuBag::shownOrder() const
{
    std::vector<int> order(data.view[pocket].size());
    std::iota(order.begin(), order.end(), 0);
    if (!look || moving < 0 || moving >= int(order.size())) return order;
    order.erase(order.begin() + moving);
    order.insert(order.begin() + std::clamp(cursor[pocket], 0, int(order.size())), moving);
    return order;
}

// Select-move: the item at `moving` goes to where the cursor is (the save's slots)
void MenuBag::dropMove(MenuHost& h)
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
void MenuBag::startSort(MenuHost& h, int by)
{
    modal = NoModal;
    if (!canArrange(pocket)) return;
    const BagDb& db = Db();
    std::vector<Slot> want = data.whole[pocket];   // (all of it, whatever is shown)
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
    std::vector<Slot> now = data.whole[pocket];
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

void MenuBag::sendSortMoves()
{
    u32 a[3] = {~0u, ~0u, ~0u};
    for (int i = 0; i < 3 && !sortMoves.empty(); i++) { a[i] = sortMoves.front(); sortMoves.erase(sortMoves.begin()); }
    sortLast = sortMoves.empty();
    host->answer(CmdBagMove, a[0], a[1], a[2]);
}

QString MenuBag::sortDone(int by) const
{
    static const int lines[SortCount] = {140, 141, 142, 143, 158};   // the game's "Sorted items by ...!"
    const QString s = Db().expand(lines[by], {});
    return s.isEmpty() ? QString("Sorted.") : s;
}

// ---- a command's result (bag_screen.h BagResult) -------------------------------------------
void MenuBag::takeResult(int result, int line, int item, int count)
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

// ---- the new look (MenuBagLook.h) ----------------------------------------------------------
BagRow MenuBag::rowOf(const Slot& s) const
{
    const QLocale plain = QLocale(QLocale::English);
    BagRow row;
    row.target = targetOf(s);
    row.name = nameOf(s);
    row.icon = s.material >= 0 ? BagArt::Material(s.material) : GameData::ItemIcon(s.item);
    if (GameData::MoveInfo mv; s.pocket == PocketTMs && tmMove(s.item, mv))
    {
        row.number = row.name;
        row.name = mv.name;
        row.value = QString("PP %1").arg(mv.pp);
    }
    else if (s.registered) row.mark = BagRow::Mark::On;
    else if (s.pocket == PocketKey && canRegister(s)) row.mark = BagRow::Mark::Can;
    else if (s.pocket != PocketKey || s.count > 1) row.value = QString("×%1").arg(plain.toString(s.count));
    return row;
}

void MenuBag::tell(BagView& v, const Slot& s) const
{
    v.title = nameOf(s);
    v.icon = rowOf(s).icon;
    if (s.material >= 0)
    {
        v.words = QString("Used on your island in the Pocket Dimension. You can hold up to %1 of each.").arg(materialsMost);
        return;
    }
    GameData::MoveInfo mv;
    v.isMove = s.pocket == PocketTMs && tmMove(s.item, mv);
    if (!v.isMove)
    {
        v.words = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, s.item).simplified();
        return;
    }
    constexpr int NeverMisses = 101;
    auto number = [](int n) { return n > 0 && n != NeverMisses ? QString::number(n) : QString("--"); };
    v.title = QString("No. %1 %2").arg(v.title.mid(2), mv.name);
    v.words = mv.description.simplified();
    v.move = {mv.type, mv.category, number(mv.power), number(mv.accuracy), QString::number(mv.pp)};
}

// What the page asks: the picked item's actions, how to sort, how many to throw away, whether to
BagAsk MenuBag::asked() const
{
    const BagDb& db = Db();
    const Slot* s = selected();
    auto game = [&](int line, const QStringList& words, const QString& own) { const QString t = db.expand(line, words, '\n'); return t.isEmpty() ? own : t; };
    BagAsk ask;
    ask.name = "bag.ask";
    if (modal == SortMenu)
    {
        static const char* const own[SortCount] = {"By Type", "By Name", "From Most", "From Fewest", "By Number"};
        ask.kind = BagAsk::Kind::Choices;
        ask.words = game(151, {}, "How do you want\nto sort items?");
        for (int by : sortChoices())
        {
            if (by < 0) ask.answers.push_back({"bag.ask.cancel", "CANCEL", true});
            else ask.answers.push_back({QString("bag.ask.sort%1").arg(by), game(152 + by, {}, own[by]), false});
        }
        ask.picked = sortFocus;
    }
    else if (!s) return BagAsk();
    else if (modal == TossCount)
    {
        const QString many = Plural(db.name(s->item), 2);
        ask.kind = BagAsk::Kind::Count;
        ask.words = game(53, {many, QString()}, QString("Throw away how\nmany %1?").arg(many));
        ask.count = QString("×%1").arg(tossCount);
    }
    else if (modal == TossConfirm)
    {
        const QString them = Plural(db.name(s->item), tossCount);
        ask.kind = BagAsk::Kind::YesNo;
        ask.words = game(55, {them, QString::number(tossCount)}, QString("Is it OK to throw away\n%1 %2?").arg(tossCount).arg(them));
        ask.answers = {{"bag.ask.ok", "YES"}, {"bag.ask.cancel", "NO"}};
        ask.picked = confirmYes ? 0 : 1;
    }
    else if (zone == Actions)
    {
        ask.kind = BagAsk::Kind::Choices;
        GameData::MoveInfo mv;
        const QString what = s->pocket == PocketTMs && tmMove(s->item, mv) ? mv.name : nameOf(*s);
        ask.words = QString("%1 is\nselected.").arg(what);
        for (const Action& a : actions())
        {
            // (two pockets' names are too long behind BACK TO)
            const QString back = QString("%1 ").arg(s->pocket == PocketTMs || s->pocket == PocketKey ? "TO" : "BACK TO");
            const QString words = a.key == "unfree" ? back + (s->pocket == PocketTMs ? PocketNames[PocketTMs] : QString(PocketNames[s->pocket]).toUpper()) : a.label.toUpper();
            ask.answers.push_back({"bag.action." + a.key, words, a.key == "cancel"});
        }
        ask.picked = actionFocus;
    }
    return ask;
}

// (nothing is named that does nothing now)
std::vector<UiPrompt> MenuBag::prompts() const
{
    using namespace UiButton;
    if (modal == TossCount) return {{{Up, Down}, "HOW MANY"}, {{A}, "OK"}, {{B}, "BACK"}};
    if (modal != NoModal || zone == Actions) return {{{A}, "CHOOSE"}, {{B}, "BACK"}};
    if (moving >= 0) return {{{A}, "PUT IT HERE"}, {{B}, "CANCEL"}};
    if (std::vector<UiPrompt> theirs = filtersNow().prompts(); !theirs.empty())
    {
        if (!asksTypes()) theirs.push_back({{B}, "BACK"});
        return theirs;
    }
    const Slot* s = selected();
    std::vector<UiPrompt> tips;
    if (s && !actions().empty()) tips.push_back({{A}, "CHOOSE"});
    tips.push_back({{L, R}, "POCKET"});
    if (!filtersNow().empty()) tips.push_back({{X}, "FILTER"});
    if (s && canArrange(pocket)) tips.push_back({{Select}, "MOVE"});
    if (s && s->material < 0 && canRegister(*s)) tips.push_back({{Y}, s->registered ? "DESELECT" : "REGISTER"});
    else if (s && canArrange(pocket)) tips.push_back({{Y}, "SORT"});
    tips.push_back({{B}, "BACK"});
    return tips;
}

void MenuBag::paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    UiPage page(p, c.phone ? c.safe : c.window, *look, data.rosa, targets, keep);
    const std::vector<Slot>& view = data.view[pocket];
    const std::vector<int> order = shownOrder();
    BagView v;
    for (int i = 0; i < PocketCount; i++)
        if (pocketShown(i)) v.pockets.push_back({PocketKeys[i], BagView::Pocket(i)});
    v.pocket = BagView::Pocket(pocket);
    v.pocketName = pocket == PocketTMs ? QString(PocketNames[pocket]) : QString(PocketNames[pocket]).toUpper();
    v.name = data.name;
    v.money = QString("₽%1").arg(QLocale(QLocale::English).toString(data.money));

    constexpr int Columns = BagShapes::Columns;
    const MenuFilters& f = filtersNow();
    v.filters = f.view(Names, c.phone);
    MenuScroll& sc = scroll[pocket];
    v.all = (int(view.size()) + Columns - 1) / Columns;
    sc.layout(BagShapes::RowStep * page.unit(), FilterLook::RowsOf(!f.empty()), v.all);
    sc.step();
    v.top = sc.top();
    v.pushed = sc.offsetPx() / (BagShapes::RowStep * page.unit());
    for (int i = v.top * Columns; i < int(order.size()) && i < (v.top + sc.drawCount()) * Columns; i++)
    {
        if (i == cursor[pocket] && !f.inRow()) v.picked = int(v.rows.size());
        v.rows.push_back(rowOf(view[order[i]]));
    }
    v.moving = moving >= 0;
    const Slot* s = moving >= 0 && moving < int(view.size()) ? &view[moving] : selected();
    if (const ItemFilter* t = f.told(); t && moving < 0)
    {
        v.title = t->title;
        v.icon = MenuFilters::IconOf(*t);
        v.words = t->says;
    }
    else if (s) tell(v, *s);
    else if (pocket == Materials) v.words = "What you find goes in here.\nBuilding on your island takes Materials from its Crates first, then from here.";

    if (!message.isEmpty()) v.said = message;
    else if (!sortMoves.empty()) v.said = "Sorting...";
    else if (moving >= 0) v.said = "Where should it go?";
    else if (f.inRow()) v.said = "Choose what to show.";
    else if (!s && f.any()) v.said = "Nothing of that kind here.";
    else if (pocket == Materials) v.said = s ? "These are for your island." : "No Materials yet.";
    else if (!s) { const QString empty = Db().expand(135, {}); v.said = empty.isEmpty() ? QString("It's empty.") : empty; }
    else if (v.isMove)
    {
        const QStringList who = learners(s->item);
        v.said = who.isEmpty() ? QString("Nobody in the party can learn it.") : QString("Can learn: ");
        v.names = who.join(", ");
    }
    else v.said = "Choose an item.";
    v.ask = asksTypes() ? f.ask(Names) : asked();

    BagLook::Paint(p, page, *look, data.rosa, v, UiPrompts([&](int a) { return h.controlHint(a); }, prompts()));
    if (!keep) return;
    lastHits.items = page.toWindow(FilterLook::ListAt(!f.empty()));
    lastHits.scrollBar = page.toWindow(FilterLook::BarFeltAt(!f.empty()));
}

// ---- drawing helpers -----------------------------------------------------------------------
QString MenuBag::stripText(const Slot* s) const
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

int MenuBag::tmIndex(int item) const
{
    // the game's own numbering (ARM9 0x2026B40): TM01-92 = items 328-419, TM93-95 = 618-620,
    // HM01-06 = 420-425; the move table has the HMs before TM93
    if (item >= 328 && item <= 419) return item - 328;
    if (item >= 420 && item <= 425) return 92 + item - 420;
    if (item >= 618 && item <= 620) return 98 + item - 618;
    return -1;
}

// a TM's move (false when it isn't a TM or the tables don't know the move)
bool MenuBag::tmMove(int item, GameData::MoveInfo& out) const
{
    const int i = tmIndex(item);
    return i >= 0 && i < int(tmMoves.size()) && GameData::Move(tmMoves[i], out);
}

// the party's Pokemon that can learn a TM (the base data's bits: TM01-95 then the HMs)
QStringList MenuBag::learners(int item) const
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
}  // namespace BagScreen

using BagScreen::MenuBag;
DUO_MENU_SCREEN(ScreenBag, "bag", MenuBag);
