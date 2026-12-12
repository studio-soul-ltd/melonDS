/*
    Duotone: the Pokemon storage PC in the Duotone look (GPL-3.0, same as melonDS). A screen on the
    menu framework (MenuScreens.h, docs/MENUS.md "Pokemon storage"), from the lead's approved
    mock-ups (Design canvas "Duotone PC (Pokemon storage) mockups", 2026-12-03):

      the party (or, opened as Battle Box, the Battle Box's team) on the left, the 6 x 5 box in the
      middle, the picked Pokemon's details and actions always on the right (no pop-up menu);
      one tap picks, a second tap picks it up to move, a drag moves at once, a hold shows details;
      a box space shows a rarity as an outline in the tier's colour + its letter (T / G / C / L) and
      a held item as a small diamond (the tier word and the affixes: the details only);
      box options (jump / rename / wallpaper) are tabs of one window; Search dims what doesn't
      match, across every box, and the jump tiles count the matches per box;
      the PC switches on (a beam opening up) and off (an old TV) at the start and on Close.

    Store mode (MenuPCStore.h): while the Pocket Dimension's store serves the live game, the
    middle shows the store's Places in pages of 16 (then the Battle Box, then any game box still
    holding Pokemon) in place of the game's boxes; "Sort" replaces the box options. The keys,
    pages and the store steps (the game's half through the hand, then the store's) are there.

    The game's side (src/code/menu/pc_screen.h) runs our proc in place of the box app's (overlay
    255) when a PC's "Someone's PC" opens storage; every change is a command it carries out with the
    game's own box / party / Bag functions and the box app's rules. Its data (the mailbox's +0x40
    block for screen 100, PcData):
      +0x00 u8 part (1), +0x01 u8 mode (0 Deposit, 1 Withdraw, 2 Move, 3 Items, 4 Battle Box),
      +0x02 u8 boxes open, +0x03 u8 the Battle Box is locked, +0x04 GameData, +0x08 the party on the
      left (220-byte Pokemon after u32 capacity, u32 count), +0x0C the player's party, +0x10 the
      box save's block 0 (+4 names: 24 x 0x28 bytes, +0x3C4 wallpapers), +0x14 box 0's records
      (30 x 136 bytes), +0x18 the distance between boxes, +0x1C the Bag, +0x20 the Battle Box,
      +0x24 the param, +0x28 serial (a new opening), +0x2C changes (+1 each), +0x30 u8 the box on
      show, +0x31 u8 the last change's kind, +0x32 u16 the item it put in the Bag, +0x34 the
      player's info (+0x1D sex), +0x38 money / badges.
*/
#include "MenuScreens.h"

#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <optional>

#include "AffixScreens.h"
#include "GameData.h"
#include "MenuGadgets.h"
#include "MenuIcons.h"
#include "MenuPCStore.h"
#include "MenuScroll.h"
#include "NDS.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace MenuGadgets;

namespace
{
// the game's side (pc_screen.h): its commands, refusals and results are IronMailbox::Menu's (IRONMENU_reader.h)
const u32 PlaceParty = 0x400;
const int Boxes = 24, Slots = 30, Cols = 6, Rows = 5, BoxedSize = 136, PartySize = 220, Wallpapers = 16;
const int ModeBattleBox = 4;
const qint64 HoldMs = 450, OnMs = 560, OffMs = 760;

// The game's 16 standard wallpapers (their names in the box app) as two colours each
struct Wall { const char* name; QColor top, bottom; };
const Wall Walls[Wallpapers] = {
    {"Forest", QColor(46, 92, 58), QColor(24, 52, 34)},     {"City", QColor(70, 78, 96), QColor(36, 40, 54)},
    {"Desert", QColor(150, 118, 70), QColor(92, 66, 38)},   {"Savanna", QColor(132, 128, 58), QColor(74, 74, 30)},
    {"Crag", QColor(104, 86, 74), QColor(56, 46, 40)},      {"Volcano", QColor(140, 56, 40), QColor(70, 24, 22)},
    {"Snow", QColor(150, 176, 196), QColor(88, 108, 132)},  {"Cave", QColor(78, 70, 88), QColor(36, 32, 44)},
    {"Beach", QColor(196, 176, 120), QColor(70, 140, 168)}, {"Seafloor", QColor(34, 82, 128), QColor(14, 34, 66)},
    {"River", QColor(56, 120, 140), QColor(30, 70, 86)},    {"Sky", QColor(110, 160, 220), QColor(60, 104, 170)},
    {"Poke Center", QColor(196, 90, 104), QColor(110, 42, 56)}, {"Machine", QColor(86, 96, 110), QColor(40, 46, 56)},
    {"Checks", QColor(92, 92, 120), QColor(54, 54, 76)},    {"Simple", QColor(70, 70, 76), QColor(40, 40, 44)},
};
enum : int { WallForest = 0, WallPokeCenter = 12, WallSimple = 15 };   // (Walls' rows)
const char* Natures[25] = {"Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish",
                           "Lax", "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest", "Mild", "Quiet", "Bashful",
                           "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky"};
const char* MarkSymbols[6] = {"●", "▲", "■", "♥", "★", "◆"};
const char TierLetter[5] = {' ', 'T', 'G', 'C', 'L'};

u16 R16(const u8* p) { return u16(p[0] | p[1] << 8); }

struct Mon
{
    bool valid = false, egg = false, shiny = false;
    u32 pid = 0, exp = 0;
    int species = 0, form = 0, item = 0, ability = 0, nature = 0, gender = 2, level = 0, marks = 0;
    int hp = -1, maxHp = -1;   // party only
    int rarity = 0, veteranType = -1;
    std::vector<int> prefixes, suffixes;
    QString nickname;
};

// The names and icons, from the game data reader (GameData.h: loaded once for every screen)
struct PcDb
{
    std::string dir;
    void load(const std::string& romDir)
    {
        if (dir == romDir) return;
        dir = romDir;
        GameData::Open(romDir);
    }
    static QString named(const QString& n, const QString& fallback) { return n.isEmpty() ? fallback : n; }
    static QString speciesName(int sp) { return named(GameData::SpeciesName(sp), QString("#%1").arg(sp)); }
    static QString itemName(int it) { return named(GameData::ItemName(it), QString("Item %1").arg(it)); }
    static QString abilityName(int id) { return named(GameData::AbilityName(id), QString::number(id)); }
    static QString typeNamed(int t) { return named(GameData::TypeName(t), t == 17 ? QString("Fairy") : QString()); }   // (tables without a Fairy T line: still a label on the Search button)
    static std::array<int, 2> typesOf(int sp)
    {
        DuoSpeciesFacts f;
        return duo_data_species(u16(sp), &f) ? std::array<int, 2>{f.types[0], f.types[1]} : std::array<int, 2>{0, 0};
    }
    static QString affixName(const Mon& m, int id)
    {
        QString n = GameData::Text(DUO_TEXT_AFFIX_NAME, id);
        if (n.isEmpty()) return QString("Affix %1").arg(id);
        if (n.contains("%type%")) n.replace("%type%", m.veteranType >= 0 ? typeNamed(m.veteranType) : QString("?"));
        return n;
    }
    static QString affixText(int id) { return GameData::Text(DUO_TEXT_AFFIX_TEXT, id); }
    static QImage icon(int sp) { return GameData::MonIcon(sp); }
    static QImage itemIcon(int it) { return GameData::ItemIcon(it); }
};
PcDb& Db() { static PcDb db; return db; }

// A record (box form, or a party Pokemon's 220 bytes with its battle stats part) read by the game
// data reader (a box Pokemon's level from its EXP there)
Mon ReadMon(const u8* pk, bool party)
{
    Mon m;
    DuoMon d;
    if (!GameData::Decode(pk, d, party ? 220 : 136) || d.species == 0) return m;
    m.valid = true;
    m.pid = d.pid;
    m.species = d.species;
    m.item = d.item;
    m.exp = d.experience;
    m.ability = d.ability;
    m.marks = d.markings;
    m.egg = d.egg;
    m.gender = d.gender;
    m.form = d.form;
    m.nature = d.nature % 25;
    m.rarity = d.rarity;
    m.veteranType = GameData::Signed(d.veteran_type);
    m.prefixes.assign(d.prefixes, d.prefixes + std::min<int>(d.prefix_count, 4));
    m.suffixes.assign(d.suffixes, d.suffixes + std::min<int>(d.suffix_count, 4));
    m.shiny = d.shiny;
    m.nickname = GameData::Name(d.nickname, 11);
    m.level = d.level;
    if (party) { m.hp = d.hp; m.maxHp = d.stats[0]; }
    return m;
}

QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

// Hit ids (lift / the controller's focus)
enum : int { HitCell = 0, HitParty = 100, HitAction = 200, HitPrev = 300, HitNext = 301, HitSearch = 302, HitOptions = 303,
             HitClose = 304, HitName = 305, HitOv = 1000 };
enum Action : int { ActMove = 0, ActItem, ActMark, ActRelease, ActDetails, ActGame, ActCount };
const char* ActionNames[ActCount] = {"Move", "Item", "Marking", "Release", "Details", "Game's PC"};
enum Overlay : int { OvNone = 0, OvDetails, OvRelease, OvItem, OvMarks, OvOptions, OvSearch, OvSwap, OvSort };
enum OptTab : int { TabJump = 0, TabRename, TabWallpaper };

class MenuPC : public Menu
{
public:
    MenuPC() { clock.start(); }

    // ---- reading -------------------------------------------------------------------------------
    bool read(const MenuReader& r) override
    {
        if (r.d8(PcData::OffPart) != 1) return false;
        const u32 mainSave = r.d32(PcData::OffMainSave), box0 = r.d32(PcData::OffBox0), stride = r.d32(PcData::OffBoxStride), party = r.d32(PcData::OffParty);
        if (!MenuReader::ram(mainSave) || !MenuReader::ram(box0) || !MenuReader::ram(party) || stride < u32(Slots * BoxedSize)) return false;
        const int open = std::clamp<int>(r.d8(PcData::OffBoxCount), 1, Boxes);
        const u32 serialNow = r.d32(PcData::OffSerial), changesNow = r.d32(PcData::OffChanges);
        mode = r.d8(PcData::OffMode);
        locked = r.d8(PcData::OffLocked) != 0;
        bag = r.d32(PcData::OffBag);
        playerInfo = r.d32(PcData::OffPlayerInfo);
        if (serialNow != serial)
        {
            // a new opening: everything fresh, the PC switches on
            serial = serialNow;
            boxCount = open;
            curBox = std::clamp<int>(r.d8(PcData::OffCurBox), 0, open - 1);
            selected = -1; held = -1; overlay = OvNone; focus = HitCell; message.clear(); queue.clear();
            onAt = clock.elapsed(); offAt = -1; leaving = false; lastChanges = changesNow;
            dirty = true;
            inFlight.reset(); confirmed = false; storeDirty = true; curPage = 0; handHeld = false; closeWanted = false;
        }
        hand = r.d32(PcData::OffHand);
        battleBox = mode == ModeBattleBox ? 0 : r.d32(PcData::OffBattleBox);
        boxCount = open;
        if (changesNow != lastChanges)
        {
            lastChanges = changesNow;
            if (inFlight && MenuReader::ram(hand))
            {
                // the game carried out the step's half: the hand as it left it (tick does the store's)
                handAfter.assign(PcStore::RecordBytes, 0);
                r.read(hand, handAfter.data(), PcStore::RecordBytes);
                confirmed = true;
            }
            const int kind = r.d8(PcData::OffLastKind), item = r.d16(PcData::OffLastItem);
            message = doneLine;
            if ((kind == 2 || kind == 3 || kind == 4) && item) message += QString(" The %1 went into the Bag.").arg(Db().itemName(item));
            doneLine.clear();
            dirty = true;
        }
        if (dirty || ++refresh >= 30)
        {
            refresh = 0;
            dirty = false;
            std::vector<u8> raw(Slots * BoxedSize);
            for (int b = 0; b < Boxes; b++)
            {
                if (b >= open) { for (Mon& m : boxes[b]) m = Mon(); continue; }
                r.read(box0 + u32(b) * stride, raw.data(), int(raw.size()));
                for (int s = 0; s < Slots; s++) boxes[b][s] = ReadMon(raw.data() + s * BoxedSize, false);
                u16 name[20];
                r.read(mainSave + 4 + u32(b) * 0x28, name, 40);
                const QString n = GameData::Name(name, 20);
                names[b] = n.isEmpty() ? QString("Box %1").arg(b + 1) : n;
                walls[b] = r.rd8(mainSave + 0x3C4 + b) % Wallpapers;
            }
            const int count = std::min<int>(r.rd32(party + 4), 6);
            std::vector<u8> pr(PartySize);
            for (int i = 0; i < 6; i++)
            {
                if (i >= count) { left[i] = Mon(); continue; }
                r.read(party + 8 + u32(i) * PartySize, pr.data(), PartySize);
                left[i] = ReadMon(pr.data(), true);
            }
            leftCount = count;
            for (int s = 0; s < PcStore::BattleBoxSlots; s++)
            {
                if (!MenuReader::ram(battleBox)) { bbMons[s] = Mon(); continue; }
                r.read(battleBox + u32(s) * BoxedSize, raw.data(), BoxedSize);
                bbMons[s] = ReadMon(raw.data(), false);
            }
            storePagesWanted = true;
            // a Pokemon picked up that isn't there any more (released, moved by an answer) is let go
            if (held >= 0 && !monAt(held)) held = -1;
            readBag(r);
            if (MenuReader::ram(playerInfo)) playerName = r.name(playerInfo);
            redrawWanted = true;
        }
        return true;
    }
    void readBag(const MenuReader& r)
    {
        bagItems.clear();
        if (!MenuReader::ram(bag)) return;
        // the pockets a Pokemon can hold from: items (0x000, 310), medicine (0x7D8, 48), berries (0x898, 64)
        const u32 off[3] = {0x000, 0x7D8, 0x898};
        const int pocketSlots[3] = {310, 48, 64};
        for (int k = 0; k < 3; k++)
        {
            std::vector<u8> raw(pocketSlots[k] * 4);
            r.read(bag + off[k], raw.data(), int(raw.size()));
            for (int i = 0; i < pocketSlots[k]; i++)
            {
                const int it = R16(&raw[i * 4]), n = R16(&raw[i * 4 + 2]);
                if (it == 0 || n == 0) continue;
                if ((it >= 137 && it <= 148) || (it >= 492 && it <= 500)) continue;   // Mail; the ones nothing can hold
                bagItems.push_back({it, n});
            }
        }
    }
    void opened() override {}
    void tick(MenuHost& host) override
    {
        Db().load(host.dataDir());
        if (redrawWanted) { redrawWanted = false; host.redraw(); }
        // the switch-off finished: close (the game ends the box app, back to the map)
        if (offAt >= 0 && clock.elapsed() - offAt >= OffMs && !leaving)
        {
            leaving = true;
            host.answer(IronMailbox::Menu::CmdClose);
            return;
        }
        storeTick(host);
        if (closeWanted && !stepsPending()) { closeWanted = false; if (handHeld) close(host); else if (offAt < 0) offAt = clock.elapsed(); }
        if (!queue.empty() && offAt < 0 && !inFlight)
        {
            const Answer a = queue.front();
            if ((a.cmd == CmdPcGame || a.cmd == CmdPcBack) && handHeld)
            {
                // (leaving would end our page: the next opening clears the hand)
                queue.pop_front();
                message = "A Pokemon is held in the PC: it can't close now. Please report this.";
                redrawWanted = true;
                return;
            }
            queue.pop_front();
            if (a.step && a.step->kind == PcStore::StepKind::Store) { finishStep(host, *a.step, {}, false); return; }
            if (a.step && handHeld)
            {
                message = "A Pokemon is held in the PC: nothing more can be moved now.";
                redrawWanted = true;
                return;
            }
            if (a.step)
            {
                // a step: the hand gets its record first (writeRam goes before the answer)
                if (!a.step->lend.empty() && MenuReader::ram(hand)) host.writeRam(hand, a.step->lend);
                inFlight = a.step;
            }
            if (a.cmd == CmdPcGame || a.cmd == CmdPcBack) { leaving = true; if (a.cmd == CmdPcGame) host.showGameScreen(); }
            host.answer(a.cmd, a.a0, a.a1, a.a2);
        }
    }
    bool keepWhileWaiting() const override { return !leaving; }
    bool animating() override
    {
        const qint64 now = clock.elapsed();
        return (onAt >= 0 && now - onAt < OnMs + 40) || offAt >= 0 || held >= 0 || pressOn || (overlay == OvItem && itemScroll.moving());
    }

    // ---- places ------------------------------------------------------------------------------------
    static int cellPlace(int box, int slot) { return box * 32 + slot; }
    static bool isParty(int place) { return PcStore::isParty(place); }
    const Mon* monAt(int place) const
    {
        if (place < 0 || PcStore::isSeat(place)) return nullptr;
        if (PcStore::isMember(place)) { auto it = storeMons.find(PcStore::memberId(place)); return it == storeMons.end() ? nullptr : &it->second.mon; }
        if (PcStore::isBattleBox(place)) { const Mon& m = bbMons[place - PcStore::PlaceBattleBox]; return m.valid ? &m : nullptr; }
        if (place >= int(PcStore::PlaceBattleBox)) return nullptr;
        if (isParty(place)) { const int i = place - PlaceParty; return i < 6 && left[i].valid ? &left[i] : nullptr; }
        const int b = place >> 5, s = place & 31;
        return b < Boxes && s < Slots && boxes[b][s].valid ? &boxes[b][s] : nullptr;
    }
    QString monName(const Mon& m) const
    {
        if (m.egg) return "Egg";
        return m.nickname.isEmpty() ? Db().speciesName(m.species) : m.nickname;
    }
    int placeOfHit(int hit) const
    {
        if (hit >= HitCell && hit < HitCell + Slots) return store ? storeCell(hit - HitCell) : cellPlace(curBox, hit - HitCell);
        if (hit >= HitParty && hit < HitParty + 6) return int(PlaceParty) + hit - HitParty;
        return -1;
    }
    void send(u16 cmd, u32 a0 = 0, u32 a1 = 0, u32 a2 = 0) { queue.push_back({cmd, a0, a1, a2, std::nullopt}); }
    void sendStep(PcStore::Step st) { queue.push_back({st.cmd, st.a0, st.a1, st.a2, std::move(st)}); }

    // ---- search ------------------------------------------------------------------------------------
    bool searching() const { return !searchText.isEmpty() || searchTier >= 0 || searchType >= 0; }
    bool matches(const Mon& m) const
    {
        if (!m.valid) return false;
        if (searchTier >= 0 && m.rarity != searchTier) return false;
        if (searchType >= 0)
        {
            if (m.egg) return false;
            const auto t = Db().typesOf(m.species);
            if (t[0] != searchType && t[1] != searchType) return false;
        }
        if (!searchText.isEmpty() && !monName(m).contains(searchText, Qt::CaseInsensitive)
            && !Db().speciesName(m.species).contains(searchText, Qt::CaseInsensitive))
            return false;
        return true;
    }
    int matchesIn(int b) const { int n = 0; for (const Mon& m : boxes[b]) n += matches(m) ? 1 : 0; return n; }
    int monsIn(int b) const { int n = 0; for (const Mon& m : boxes[b]) n += m.valid ? 1 : 0; return n; }


    // ---- Store mode (MenuPCStore.h) ------------------------------------------------------------
    // Whether to show the store (its head: twice a second, and after each step), and what it
    // holds again when its revision moved. The store shows only while the link serves the live
    // game, its file can be written (else nothing on the page could change it: review B2) and
    // the game publishes the hand (a ROM without it can't carry out a step).
    void storeTick(MenuHost& host)
    {
        if (confirmed && inFlight)
        {
            const PcStore::Step st = *inFlight;
            inFlight.reset();
            confirmed = false;
            finishStep(host, st, handAfter, ReadMon(handAfter.data(), false).valid);
        }
        if (++storeRefresh >= 30) { storeRefresh = 0; storeDirty = true; }
        if (storeDirty)
        {
            storeDirty = false;
            const QJsonObject h = host.storeHead();
            const bool show = h["serving"].toBool() && h["writable"].toBool() && MenuReader::ram(hand);
            const u32 rev = u32(h["revision"].toDouble());
            if (show != store || (show && (rev != storeRevision || places.empty()))) readStore(show ? host.storeView() : QJsonObject{});
            storeRevision = rev;
        }
        if (storePagesWanted) { storePagesWanted = false; buildStorePages(); }
    }
    // `v` = duo_pocket_view's JSON; empty: the game's boxes again
    void readStore(const QJsonObject& v)
    {
        const bool was = store;
        store = !v.isEmpty();
        if (!store) { storeMons.clear(); places.clear(); pages.clear(); if (was) selected = held = -1; return; }
        if (!was) { selected = held = -1; curPage = 0; }
        order = PcStore::orderNamed(v["order"].toString());
        membersMax = v["members_max"].toInt();
        places.clear();
        for (const auto& pv : v["places"].toArray())
        {
            const QJsonObject o = pv.toObject();
            places.push_back({o["kind"].toString(), o["capacity"].toInt(), o["count"].toInt()});
        }
        storeMons.clear();
        int arrival = 0;
        for (const auto& mv : v["members"].toArray())
        {
            const QJsonObject o = mv.toObject();
            StoreMon sm;
            sm.place = o["place"].toInt();
            sm.arrival = arrival++;
            sm.rec = PcStore::unhex(o["mon"].toString());
            if (int(sm.rec.size()) != BoxedSize) continue;
            sm.mon = ReadMon(sm.rec.data(), false);
            storeMons[u32(o["id"].toDouble())] = std::move(sm);
        }
        // a Pokemon picked up that left the store is let go
        if (held >= 0 && !monAt(held)) held = -1;
        storePagesWanted = true;
        redrawWanted = true;
    }
    // Each Place's members in the order shown (the order never moves anyone in the store)
    void buildStorePages()
    {
        if (!store) return;
        placeKeys.assign(places.size(), {});
        for (const auto& [id, sm] : storeMons)
            if (sm.place < int(places.size())) placeKeys[sm.place].push_back(PcStore::memberKey(id));
        auto smOf = [&](int key) -> const StoreMon& { return storeMons.at(PcStore::memberId(key)); };
        for (auto& keys : placeKeys)
            std::stable_sort(keys.begin(), keys.end(), [&](int a, int b) {
                const StoreMon &x = smOf(a), &y = smOf(b);
                switch (order)
                {
                case PcStore::Order::Dex: if (x.mon.species != y.mon.species) return x.mon.species < y.mon.species; break;
                case PcStore::Order::Level: if (x.mon.level != y.mon.level) return x.mon.level > y.mon.level; break;
                case PcStore::Order::Type:
                {
                    const int tx = x.mon.egg ? 99 : Db().typesOf(x.mon.species)[0], ty = y.mon.egg ? 99 : Db().typesOf(y.mon.species)[0];
                    if (tx != ty) return tx < ty;
                    if (x.mon.species != y.mon.species) return x.mon.species < y.mon.species;
                    break;
                }
                case PcStore::Order::Name:
                {
                    const int c = monName(x.mon).compare(monName(y.mon), Qt::CaseInsensitive);
                    if (c != 0) return c < 0;
                    break;
                }
                default: break;
                }
                return x.arrival < y.arrival;
            });
        std::vector<int> waiting;
        for (int b = 0; b < boxCount; b++) if (monsIn(b) > 0) waiting.push_back(b);
        const PcStore::Page was = curPage < int(pages.size()) ? pages[curPage] : PcStore::Page{};
        pages = PcStore::buildPages(places, mode != ModeBattleBox && MenuReader::ram(battleBox), waiting);
        // the same page stays up when the pages change around it (a Place grew a page, a box emptied)
        int keep = -1;
        for (int i = 0; i < int(pages.size()); i++) if (pages[i].same(was)) keep = i;
        curPage = keep >= 0 ? keep : std::clamp(curPage, 0, std::max(0, int(pages.size()) - 1));
        redrawWanted = true;
    }
    const PcStore::Page* page() const { return curPage < int(pages.size()) ? &pages[curPage] : nullptr; }
    // the key in a cell of the page shown (-1: none, or a seat past the Place's capacity)
    int storeCell(int cell) const
    {
        const PcStore::Page* pg = page();
        if (!pg || cell >= pg->cells()) return -1;
        switch (pg->kind)
        {
        case PcStore::PageKind::Place: return PcStore::placeCell(*pg, places[pg->which], placeKeys[pg->which], cell);
        case PcStore::PageKind::BattleBox: return int(PcStore::PlaceBattleBox) + cell;
        case PcStore::PageKind::GameBox: return cellPlace(pg->which, cell);
        }
        return -1;
    }
    // the Place a key lives in (-1: not the store's)
    int placeOfKey(int key) const
    {
        if (PcStore::isSeat(key)) return PcStore::seatPlace(key);
        if (PcStore::isMember(key)) { auto it = storeMons.find(PcStore::memberId(key)); return it == storeMons.end() ? -1 : it->second.place; }
        return -1;
    }
    bool placeHasRoom(int p) const { return p >= 0 && p < int(places.size()) && places[p].count < places[p].capacity; }
    QString placeLabel(int p) const { return p >= 0 && p < int(places.size()) ? PcStore::placeName(places[p].kind) : QString("That Place"); }
    // A step's end: the store's half of what the game carried out (MenuPCStore.h). A refusal is
    // said as it is; a Pokemon the game left in the hand always gets a home (the store, or back
    // to the game: GiveBack).
    void finishStep(MenuHost& host, const PcStore::Step& st, const std::vector<u8>& handNow, bool handHolds)
    {
        storeDirty = true;
        redrawWanted = true;
        if (st.kind == PcStore::StepKind::GiveBack)
        {
            message = QString("The Pocket Dimension couldn't take it: it went back where it came from.");
            return;
        }
        const QJsonObject change = PcStore::storeHalf(st, handNow, handHolds);
        if (change.isEmpty())
        {
            if (st.kind == PcStore::StepKind::Edit)
            {
                fprintf(stderr, "Duotone: pc page: the hand didn't hold member %u after the game's change: the store left as it was\n", st.id);
                message = "That change reached only the game's copy: the Pocket Dimension kept its own as it was.";
                doneLine.clear();
            }
            return;
        }
        const QJsonObject a = host.storeChange(change);
        if (a["ok"].toBool())
        {
            if (st.kind == PcStore::StepKind::Store) message = st.done;
            if (st.kind == PcStore::StepKind::In && a.contains("id")) selected = PcStore::memberKey(u32(a["id"].toDouble()));
            return;
        }
        const QString why = a["error"].toString();
        fprintf(stderr, "Duotone: pc page: the store refused %s: %s\n", QJsonDocument(change).toJson(QJsonDocument::Compact).constData(), why.toUtf8().constData());
        doneLine.clear();
        switch (st.kind)
        {
        case PcStore::StepKind::In:
            // (the page checked for room first: the store's absolute limit, or it can't be written now)
            giveBack(st);
            break;
        case PcStore::StepKind::Out:
            if (handHolds)
            {
                // the swap refused: the party's Pokemon in the hand goes into the Place all the same
                PcStore::Step in;
                in.kind = PcStore::StepKind::In;
                in.place = st.place;
                in.back = st.back;
                const QJsonObject r = host.storeChange(PcStore::storeHalf(in, handNow, true));
                if (!r["ok"].toBool()) giveBack(in, true);   // (the swap undone: T itself, the stored record back in the hand: a copy)
                message = QString("The swap went only halfway (%1): both are kept, nothing was lost.").arg(why);
            }
            else message = QString("It came out, but the Pocket Dimension still lists it (%1).").arg(why);
            break;
        case PcStore::StepKind::Release: message = QString("Released, but the Pocket Dimension still lists it (%1).").arg(why); break;
        case PcStore::StepKind::Edit: message = QString("That change reached only the game's copy (%1).").arg(why); break;
        case PcStore::StepKind::Store: message = why == "no_room" ? QString("%1 has no room.").arg(placeLabel(st.place)) : QString("That didn't work (%1).").arg(why); break;
        case PcStore::StepKind::GiveBack: break;
        }
    }
    // The hand's Pokemon back to an empty game place, as a step of its own (MenuPCStore.h
    // GiveBack): the party's end, the Battle Box's first free slot (it is kept packed), or the
    // box space it left
    // `undo` = an Out swap's own place T (the stored Pokemon's record comes back into the hand: it
    // is still in the store, a copy)
    void giveBack(const PcStore::Step& in, bool undo = false)
    {
        int bbCount = 0;
        for (const Mon& m : bbMons) bbCount += m.valid ? 1 : 0;
        const int back = undo ? in.back
                       : PcStore::isParty(in.back) ? int(PlaceParty) + leftCount
                       : PcStore::isBattleBox(in.back) ? int(PcStore::PlaceBattleBox) + bbCount : in.back;
        PcStore::Step gb;
        gb.kind = PcStore::StepKind::GiveBack;
        gb.back = back;
        gb.cmd = CmdPcMove; gb.a0 = PcStore::PlaceHand; gb.a1 = u32(back);
        queue.push_front({gb.cmd, gb.a0, gb.a1, gb.a2, std::move(gb)});
    }
    // A command on the picked Pokemon: a stored one goes through the hand (Edit / Release)
    void sendOn(u16 cmd, int key, u32 a1 = 0, u32 a2 = 0)
    {
        if (!PcStore::isMember(key)) { send(cmd, u32(key), a1, a2); return; }
        const auto it = storeMons.find(PcStore::memberId(key));
        if (it == storeMons.end()) return;
        PcStore::Step st;
        st.kind = cmd == CmdPcRelease ? PcStore::StepKind::Release : PcStore::StepKind::Edit;
        st.id = it->first;
        st.cmd = cmd; st.a0 = PcStore::PlaceHand; st.a1 = a1; st.a2 = a2;
        st.lend = it->second.rec;
        sendStep(std::move(st));
    }
    // A move in Store mode (the steps: MenuPCStore.h). false = refused (message says why).
    bool storeMove(int from, int to)
    {
        const int toPlace = placeOfKey(to), fromPlace = placeOfKey(from);
        if (PcStore::isMember(from))
        {
            if (PcStore::isGame(to))
            {
                // out to the party / the Battle Box (a Pokemon there comes back in its place)
                PcStore::Step st;
                st.kind = PcStore::StepKind::Out;
                st.id = PcStore::memberId(from);
                st.cmd = CmdPcMove; st.a0 = PcStore::PlaceHand; st.a1 = u32(to);
                st.lend = storeMons.at(st.id).rec;
                st.place = storeMons.at(st.id).place;
                st.back = to;
                sendStep(std::move(st));
                return true;
            }
            if (toPlace < 0 || toPlace == fromPlace) return false;
            if (!placeHasRoom(toPlace)) { message = QString("%1 has no room.").arg(placeLabel(toPlace)); return false; }
            PcStore::Step st;
            st.id = PcStore::memberId(from);
            st.place = toPlace;
            st.change = {{"do", "move"}, {"id", double(st.id)}, {"place", toPlace}};
            st.done = doneLine;
            doneLine.clear();
            sendStep(std::move(st));
            return true;
        }
        if (!PcStore::isGame(from)) return false;
        if (PcStore::isMember(to)) return storeMove(to, from);   // a swap with a stored Pokemon: it comes out
        if (PcStore::isSeat(to))
        {
            // (what the store would refuse, checked before the game's half: review B1)
            if (!placeHasRoom(toPlace)) { message = QString("%1 has no room.").arg(placeLabel(toPlace)); return false; }
            if (int(storeMons.size()) >= membersMax) { message = "The Pocket Dimension is full."; return false; }
            PcStore::Step st;
            st.kind = PcStore::StepKind::In;
            st.place = toPlace;
            st.back = from;
            st.cmd = CmdPcMove; st.a0 = u32(from); st.a1 = PcStore::PlaceHand;
            sendStep(std::move(st));
            return true;
        }
        if (PcStore::isGame(to)) { send(CmdPcMove, u32(from), u32(to)); return true; }
        return false;
    }
    void changePage(MenuHost& host, int to)
    {
        const int n = std::max(1, int(pages.size()));
        curPage = ((to % n) + n) % n;
        host.redraw();
    }
    void setOrder(PcStore::Order o)
    {
        PcStore::Step st;
        st.change = {{"do", "order"}, {"order", PcStore::OrderKeys[int(o)]}};
        st.done = QString("Sorted by %1.").arg(PcStore::OrderNames[int(o)]);
        sendStep(std::move(st));
    }

    // ---- layout ------------------------------------------------------------------------------------
    struct Layout
    {
        Frame f;
        QRectF leftPanel, mid, right, header, prev, next, name, search, options, grid;
        QRectF party[6], cells[Slots], actions[ActCount], details;
        QRectF dialog;
        int cellCount = Slots;
    };
    Layout layout(const Canvas& c) const
    {
        Layout L;
        L.f = MakeFrame(c);
        const QRectF b = L.f.body;
        const qreal leftW = c.u(c.phone ? 236 : 196), rightW = c.u(c.phone ? 330 : 268), gap = c.u(16);
        L.leftPanel = QRectF(b.left(), b.top(), leftW, b.height());
        L.right = QRectF(b.right() - rightW, b.top(), rightW, b.height());
        L.mid = QRectF(L.leftPanel.right() + gap, b.top(), L.right.left() - gap - L.leftPanel.right() - gap, b.height());
        const qreal hh = c.u(c.phone ? 48 : 40);
        L.header = QRectF(L.mid.left(), L.mid.top(), L.mid.width(), hh);
        const qreal bw = c.u(c.phone ? 50 : 42), ow = c.u(c.phone ? 92 : 80);
        L.options = QRectF(L.header.right() - ow, L.header.top(), ow, hh);
        L.search = QRectF(L.options.left() - c.u(8) - ow, L.header.top(), ow, hh);
        L.prev = QRectF(L.header.left(), L.header.top(), bw, hh);
        L.next = QRectF(L.search.left() - c.u(8) - bw, L.header.top(), bw, hh);
        L.name = QRectF(L.prev.right() + c.u(6), L.header.top(), L.next.left() - c.u(6) - L.prev.right() - c.u(6), hh);
        L.grid = QRectF(L.mid.left(), L.header.bottom() + c.u(10), L.mid.width(), L.mid.bottom() - L.header.bottom() - c.u(10));
        // the grid's shape: a game box's 6 x 5, or the Store mode page's (MenuPCStore.h Page)
        const PcStore::Page* pg = store ? page() : nullptr;
        const int cols = pg ? pg->cols() : Cols, rows = pg ? pg->rows() : Rows;
        L.cellCount = cols * rows;
        const qreal cw = L.grid.width() / cols, ch = L.grid.height() / rows, inset = c.u(4);
        for (int s = 0; s < L.cellCount; s++)
            L.cells[s] = QRectF(L.grid.left() + (s % cols) * cw + inset, L.grid.top() + (s / cols) * ch + inset, cw - 2 * inset, ch - 2 * inset);
        // the party: a title row, then six rows
        const qreal top = L.leftPanel.top() + c.u(34), rh = (L.leftPanel.bottom() - top) / 6;
        for (int i = 0; i < 6; i++) L.party[i] = QRectF(L.leftPanel.left() + c.u(6), top + i * rh + c.u(3), L.leftPanel.width() - c.u(12), rh - c.u(6));
        // the right: details on top, the actions (2 columns x 3) at the bottom
        const qreal bh = c.u(c.phone ? 52 : 40), bg = c.u(8);
        const qreal actTop = L.right.bottom() - 3 * bh - 2 * bg - c.u(10);
        const qreal aw = (L.right.width() - c.u(20) - bg) / 2;
        for (int i = 0; i < ActCount; i++)
            L.actions[i] = QRectF(L.right.left() + c.u(10) + (i % 2) * (aw + bg), actTop + (i / 2) * (bh + bg), aw, bh);
        L.details = QRectF(L.right.left(), L.right.top(), L.right.width(), actTop - c.u(10) - L.right.top());
        const qreal dw = std::min(L.f.panel.width() - c.u(80), c.u(c.phone ? 760 : 640)), dh = std::min(L.f.panel.height() - c.u(60), c.u(c.phone ? 440 : 400));
        L.dialog = QRectF(L.f.panel.center().x() - dw / 2, L.f.panel.center().y() - dh / 2, dw, dh);
        return L;
    }

    // ---- painting ----------------------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override
    {
        Db().load(host.dataDir());
        const Theme& t = host.theme();
        const Layout L = layout(c);
        const qint64 now = clock.elapsed();
        if (keep) { lastCanvas = c; kept = L; hits.clear(); keptSize = c.screen.size().toSize(); }

        // the CRT: on = a beam opening into the picture; off = the picture squeezed to a line, then a dot
        qreal sy = 1, sx = 1, flash = 0, beam = 0;
        bool crt = false;
        if (offAt >= 0)
        {
            const qreal tt = (now - offAt) / 1000.0;
            crt = true;
            if (tt < 0.28) { const qreal k = tt / 0.28; sy = std::max(0.006, 1 - k * k); flash = k * 0.6; }
            else if (tt < 0.50) { sy = 0.006; sx = std::max(0.02, 1 - (tt - 0.28) / 0.22); flash = 0.8; beam = 1; }
            else { sy = 0.006; sx = 0.02 * std::max(0.0, 1 - (tt - 0.50) / 0.26); beam = std::max(0.0, 1 - (tt - 0.50) / 0.26); flash = 0; }
        }
        else if (onAt >= 0 && now - onAt < OnMs)
        {
            const qreal tt = (now - onAt) / 1000.0;
            crt = true;
            if (tt < 0.16) { sy = 0.006; sx = std::max(0.02, tt / 0.16); beam = 1; }
            else { const qreal k = std::min(1.0, (tt - 0.16) / 0.30); sy = std::max(0.006, 1 - (1 - k) * (1 - k)); flash = std::max(0.0, 0.9 - (tt - 0.16) / 0.40); }
        }
        if (crt)
        {
            const qreal dimK = offAt >= 0 ? std::max(0.0, 1 - (now - offAt) / qreal(OffMs)) : std::min(1.0, (now - onAt) / 200.0);
            MenuStyle::Dim(p, c, 0.8 * dimK);
            if (sy <= 0.01)
            {
                // just the beam: a thin line in the Duotone blue -> pink, glowing
                const QPointF mid = L.f.panel.center();
                const qreal w = L.f.panel.width() * sx;
                QLinearGradient g(mid.x() - w / 2, 0, mid.x() + w / 2, 0);
                g.setColorAt(0, QColor(Duo::Blue.red(), Duo::Blue.green(), Duo::Blue.blue(), int(255 * beam)));
                g.setColorAt(0.5, QColor(255, 255, 255, int(255 * beam)));
                g.setColorAt(1, QColor(Duo::Pink.red(), Duo::Pink.green(), Duo::Pink.blue(), int(255 * beam)));
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                for (int i = 3; i >= 0; i--)
                {
                    const qreal h = c.u(2) + i * c.u(5);
                    p.setOpacity((i == 0 ? 1.0 : 0.18) * beam);
                    p.fillRect(QRectF(mid.x() - w / 2, mid.y() - h / 2, w, h), g);
                }
                p.restore();
                return;
            }
            p.save();
            const QPointF mid = L.f.panel.center();
            p.translate(mid);
            p.scale(sx, sy);
            p.translate(-mid);
        }
        paintPage(p, c, host, t, L, keep && !crt);
        if (crt)
        {
            // scanlines and the flash
            p.save();
            p.setClipRect(L.f.panel);
            for (qreal y = L.f.panel.top(); y < L.f.panel.bottom(); y += c.u(4)) p.fillRect(QRectF(L.f.panel.left(), y, L.f.panel.width(), c.u(1.5)), QColor(0, 0, 0, 60));
            if (flash > 0) p.fillRect(L.f.panel, QColor(235, 240, 255, int(200 * flash)));
            p.restore();
            p.restore();
        }
    }

    void paintPage(QPainter& p, const Canvas& c, MenuHost& host, const Theme& t, const Layout& L, bool keep)
    {
        const Mon* sel = monAt(selected);
        const QString who = playerName.isEmpty() ? QString("Someone's PC") : playerName + "'s Pokemon";
        const QString sub = mode == ModeBattleBox ? QString("Battle Box%1").arg(locked ? " · locked" : "")
                            : store ? QString("%1 · the Pocket Dimension · page %2 of %3").arg(who).arg(curPage + 1).arg(std::max<int>(1, pages.size()))
                                    : QString("%1 · %2 of %3 boxes").arg(who).arg(curBox + 1).arg(boxCount);
        QString msg = message;
        if (msg.isEmpty())
        {
            if (held >= 0) { const Mon* h = monAt(held); msg = h ? QString("Moving %1. Pick where it goes.").arg(monName(*h)) : QString(); }
            else if (sel) msg = QString("%1 is picked. Tap it again to move it.").arg(monName(*sel));
            else msg = "Pick a Pokemon.";
        }
        PaintFrame(p, c, t, L.f, "Pokemon Storage", t.title, sub, msg,
                   c.phone ? QString() : "Tap: pick · again: move · drag: move · hold: details · L/R box · Y search · START options",
                   focus == HitClose && padShown);
        if (keep) hits.push_back({HitClose, L.f.close});

        // ---- the party / the Battle Box
        Card(p, c, L.leftPanel, t);
        Font(p, c, 13);
        Text(p, QRectF(L.leftPanel.left() + c.u(12), L.leftPanel.top() + c.u(6), L.leftPanel.width() - c.u(24), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter,
             mode == ModeBattleBox ? "BATTLE BOX" : "PARTY", t.textDim);
        Text(p, QRectF(L.leftPanel.left() + c.u(12), L.leftPanel.top() + c.u(6), L.leftPanel.width() - c.u(24), c.u(24)), Qt::AlignRight | Qt::AlignVCenter,
             QString("%1/6").arg(leftCount), t.textDim);
        for (int i = 0; i < 6; i++)
        {
            const int place = int(PlaceParty) + i;
            const QRectF r = L.party[i];
            if (keep) hits.push_back({HitParty + i, r});
            paintSlot(p, c, t, r, place, true, HitParty + i);
        }

        // ---- the box
        const Wall& wall = Walls[store ? storeWall() : walls[curBox]];
        Button(p, c, L.prev, t, "◀", true, focus == HitPrev && padShown);
        Button(p, c, L.next, t, "▶", true, focus == HitNext && padShown);
        Button(p, c, L.search, t, searching() ? "Search •" : "Search", true, (focus == HitSearch && padShown) || overlay == OvSearch, false, 15);
        Button(p, c, L.options, t, store ? "Sort ▾" : "Box ▾", true, (focus == HitOptions && padShown) || overlay == OvOptions, false, 15);
        {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath path;
            path.addRoundedRect(L.name, c.u(10), c.u(10));
            QLinearGradient g(L.name.topLeft(), L.name.topRight());
            g.setColorAt(0, wall.top);
            g.setColorAt(1, wall.bottom);
            p.fillPath(path, g);
            p.setPen(QPen(t.frame, c.u(1.5)));
            p.drawPath(path);
            p.restore();
            Font(p, c, 18);
            if (store) paintPageName(p, c, L.name);
            else Text(p, L.name, Qt::AlignCenter, QString("%1  ·  %2/30").arg(names[curBox]).arg(monsIn(curBox)), White);
            if (focus == HitName && padShown) Focus(p, c, L.name, c.u(10), t);
        }
        if (keep) { hits.push_back({HitPrev, L.prev}); hits.push_back({HitNext, L.next}); hits.push_back({HitName, L.name});
                    hits.push_back({HitSearch, L.search}); hits.push_back({HitOptions, L.options}); }
        {
            // the wallpaper
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath path;
            path.addRoundedRect(L.grid, c.u(16), c.u(16));
            QLinearGradient g(L.grid.topLeft(), L.grid.bottomLeft());
            g.setColorAt(0, wall.top);
            g.setColorAt(1, wall.bottom);
            p.fillPath(path, g);
            p.setClipPath(path);
            // a soft pattern: diagonal light bands
            p.setPen(Qt::NoPen);
            for (qreal x = L.grid.left() - L.grid.height(); x < L.grid.right(); x += c.u(46))
            {
                QPainterPath band;
                band.moveTo(x, L.grid.bottom());
                band.lineTo(x + c.u(18), L.grid.bottom());
                band.lineTo(x + c.u(18) + L.grid.height(), L.grid.top());
                band.lineTo(x + L.grid.height(), L.grid.top());
                p.fillPath(band, QColor(255, 255, 255, 12));
            }
            p.restore();
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(t.frame, c.u(2)));
            p.drawPath(path);
            p.restore();
        }
        for (int s = 0; s < L.cellCount; s++)
        {
            if (keep) hits.push_back({HitCell + s, L.cells[s]});
            const int key = store ? storeCell(s) : cellPlace(curBox, s);
            if (key < 0) { paintPastCapacity(p, c, L.cells[s]); continue; }
            paintSlot(p, c, t, L.cells[s], key, false, HitCell + s);
        }

        // ---- the details and the actions
        Card(p, c, L.right, t);
        paintDetailsShort(p, c, t, L.details, sel);
        for (int i = 0; i < ActCount; i++)
        {
            const bool en = actionEnabled(i);
            const bool danger = i == ActRelease;
            Button(p, c, L.actions[i], t, i == ActMove && held >= 0 ? QString("Put down") : QString(ActionNames[i]), en,
                   focus == HitAction + i && padShown, i == ActMove && en, c.phone ? 16 : 14, danger && en ? QColor(120, 36, 40) : QColor());
            if (keep) hits.push_back({HitAction + i, L.actions[i]});
        }

        // the Pokemon being moved, following the finger / the focus
        if (held >= 0)
        {
            const Mon* h = monAt(held);
            QPointF at = dragAt;
            if (!pressOn)
            {
                const int fp = placeOfHit(focus);
                QRectF r = fp >= 0 ? rectOf(L, fp) : QRectF();
                at = r.isEmpty() ? QPointF(-1, -1) : QPointF(r.center().x(), r.top() - c.u(6));
            }
            if (h && at.x() >= 0)
            {
                const qreal bob = std::sin(clock.elapsed() / 180.0) * c.u(3);
                const qreal sz = c.u(c.phone ? 64 : 56);
                p.save();
                p.setOpacity(0.92);
                const QImage& img = Db().icon(h->species);
                if (!h->egg && !img.isNull()) MenuIcons::Draw(p, QRectF(at.x() - sz / 2, at.y() - sz / 2 + bob, sz, sz), img);
                else drawEgg(p, QRectF(at.x() - sz / 4, at.y() - sz / 3 + bob, sz / 2, sz * 0.6));
                p.restore();
            }
        }

        if (overlay != OvNone) paintOverlay(p, c, host, t, L, keep);
    }

    QRectF rectOf(const Layout& L, int place) const
    {
        if (isParty(place)) return L.party[place - PlaceParty];
        if (store)
        {
            for (int s = 0; s < L.cellCount; s++) if (storeCell(s) == place) return L.cells[s];
            return QRectF();
        }
        if ((place >> 5) != curBox) return QRectF();
        return L.cells[place & 31];
    }

    // Store mode: the page's name on the pill ("Meadow · 2 of 4"), its count against the room
    // (in the warning colour when over: decision 3)
    void paintPageName(QPainter& p, const Canvas& c, const QRectF& r)
    {
        const PcStore::Page* pg = page();
        if (!pg) { Text(p, r, Qt::AlignCenter, "The Pocket Dimension", White); return; }
        QString name, count;
        bool over = false;
        if (pg->kind == PcStore::PageKind::Place)
        {
            const PcStore::Place& pl = places[pg->which];
            name = pg->of > 1 ? QString("%1 · %2 of %3").arg(PcStore::placeName(pl.kind)).arg(pg->index + 1).arg(pg->of) : PcStore::placeName(pl.kind);
            count = QString("%1 / %2").arg(pl.count).arg(pl.capacity);
            over = pl.count > pl.capacity;
        }
        else if (pg->kind == PcStore::PageKind::BattleBox)
        {
            int n = 0;
            for (const Mon& m : bbMons) n += m.valid ? 1 : 0;
            name = locked ? QString("Battle Box · locked") : QString("Battle Box");
            count = QString("%1 / 6").arg(n);
        }
        else
        {
            name = QString("%1 · waiting to move in").arg(names[pg->which]);
            count = QString("%1").arg(monsIn(pg->which));
        }
        const QRectF in = r.adjusted(c.u(14), 0, -c.u(14), 0);
        Text(p, in, Qt::AlignLeft | Qt::AlignVCenter, name, White);
        Text(p, in, Qt::AlignRight | Qt::AlignVCenter, count, over ? Duo::Amber : White);
    }
    // the wallpaper of the page shown: a Place's kind has its own (the Meadow: Forest)
    int storeWall() const
    {
        const PcStore::Page* pg = page();
        if (!pg) return WallSimple;
        if (pg->kind == PcStore::PageKind::GameBox) return walls[pg->which];
        if (pg->kind == PcStore::PageKind::BattleBox) return WallPokeCenter;
        return places[pg->which].kind == "meadow" ? WallForest : WallSimple;
    }
    // a seat past a Place's capacity (its page goes on to a multiple of 16): greyed
    void paintPastCapacity(QPainter& p, const Canvas& c, const QRectF& r)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.fillPath(path_(r, c.u(12)), QColor(6, 8, 12, 150));
        p.setPen(QPen(QColor(255, 255, 255, 30), c.u(1), Qt::DashLine));
        p.drawPath(path_(r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), c.u(10)));
        p.restore();
    }

    static void drawEgg(QPainter& p, const QRectF& r)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(60, 60, 60), std::max<qreal>(1, r.width() / 14)));
        p.setBrush(QColor(240, 236, 214));
        p.drawEllipse(r);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(120, 190, 120));
        p.drawEllipse(QRectF(r.left() + r.width() * 0.2, r.top() + r.height() * 0.3, r.width() * 0.22, r.height() * 0.16));
        p.drawEllipse(QRectF(r.left() + r.width() * 0.55, r.top() + r.height() * 0.55, r.width() * 0.25, r.height() * 0.17));
        p.restore();
    }

    // one place: a box space or a party row
    void paintSlot(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int place, bool row, int hit)
    {
        const Mon* m = monAt(place);
        const bool isSel = place == selected, isHeld = place == held;
        const bool dim = searching() && !(m && matches(*m));
        p.save();
        if (dim && m) p.setOpacity(0.28);
        if (row)
        {
            MenuStyle::Tile(p, c, r, c.u(12), t, m != nullptr, isSel);
        }
        else if (m || isSel)
        {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath path;
            path.addRoundedRect(r, c.u(12), c.u(12));
            p.fillPath(path, QColor(10, 12, 18, m ? 110 : 60));
            p.restore();
            if (isSel) DrawSelection(p, path_(r, c.u(12)), c.u(3), t);
        }
        if (m)
        {
            // the rarity outline + its letter
            if (m->rarity > 0)
            {
                const QColor tc = AffixScreens::TierColor(m->rarity);
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(tc, c.u(2.5)));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), c.u(10), c.u(10));
                const QRectF tag(r.left() + c.u(3), r.top() + c.u(3), c.u(16), c.u(16));
                QPainterPath tp;
                tp.addRoundedRect(tag, c.u(5), c.u(5));
                p.fillPath(tp, tc);
                p.restore();
                Font(p, c, 11);
                Text(p, tag, Qt::AlignCenter, QString(QChar(TierLetter[m->rarity])), QColor(16, 18, 24));
            }
            const qreal isz = row ? std::min(r.height() - c.u(4), c.u(48)) : std::min(r.width(), r.height()) * 0.86;
            const QRectF ib = row ? QRectF(r.left() + c.u(4), r.center().y() - isz / 2, isz, isz)
                                  : QRectF(r.center().x() - isz / 2, r.center().y() - isz / 2, isz, isz);
            if (!isHeld || pressOn == false)
            {
                p.save();
                if (isHeld) p.setOpacity(p.opacity() * 0.3);
                const QImage& img = Db().icon(m->species);
                if (m->egg || img.isNull()) drawEgg(p, QRectF(ib.center().x() - isz * 0.22, ib.center().y() - isz * 0.3, isz * 0.44, isz * 0.56));
                else MenuIcons::Draw(p, ib, img);
                p.restore();
            }
            if (m->item)
            {
                // the held item: a small diamond
                const qreal d = c.u(6);
                const QPointF cpt(r.right() - c.u(9), r.bottom() - c.u(9));
                QPainterPath dp;
                dp.moveTo(cpt.x(), cpt.y() - d);
                dp.lineTo(cpt.x() + d, cpt.y());
                dp.lineTo(cpt.x(), cpt.y() + d);
                dp.lineTo(cpt.x() - d, cpt.y());
                dp.closeSubpath();
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                p.fillPath(dp, Duo::Amber);
                p.setPen(QPen(QColor(30, 24, 10), c.u(1)));
                p.drawPath(dp);
                p.restore();
            }
            if (row)
            {
                const QRectF tr(ib.right() + c.u(6), r.top() + c.u(4), r.right() - ib.right() - c.u(12), r.height() - c.u(8));
                Font(p, c, c.phone ? 15 : 14);
                Text(p, QRectF(tr.left(), tr.top(), tr.width(), tr.height() / 2), Qt::AlignLeft | Qt::AlignVCenter, monName(*m), t.text);
                Font(p, c, 11);
                QString line = m->egg ? QString() : QString("Lv. %1").arg(m->level);
                if (m->maxHp > 0 && !m->egg) line += QString("   %1/%2").arg(m->hp).arg(m->maxHp);
                Text(p, QRectF(tr.left(), tr.center().y(), tr.width(), tr.height() / 2), Qt::AlignLeft | Qt::AlignVCenter, line,
                     m->hp == 0 ? Danger : t.textDim);
            }
        }
        else if (row)
        {
            Font(p, c, 12);
            Text(p, r, Qt::AlignCenter, "—", t.textDim);
        }
        p.restore();
        if (padShown && focus == hit) Focus(p, c, r, c.u(12), t);
    }
    static QPainterPath path_(const QRectF& r, qreal rad) { QPainterPath pp; pp.addRoundedRect(r, rad, rad); return pp; }

    bool actionEnabled(int a) const
    {
        const Mon* m = monAt(selected);
        if (a == ActGame) return true;
        if (a == ActMove) return m != nullptr || held >= 0;
        if (!m) return false;
        if (a == ActRelease) return !m->egg;
        if (a == ActItem) return !m->egg;
        return true;
    }

    void paintTypes(QPainter& p, const Canvas& c, QPointF at, const Mon& m, qreal r)
    {
        if (m.egg) return;
        const auto ty = Db().typesOf(m.species);
        TypeBadge(p, at, r, ty[0]);
        if (ty[1] != ty[0]) TypeBadge(p, at + QPointF(r * 2.4, 0), r, ty[1]);
        (void)c;
    }

    // the right-hand column's head: the picked Pokemon at a glance
    void paintDetailsShort(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Mon* m)
    {
        const qreal pad = c.u(14);
        const QRectF in = r.adjusted(pad, pad, -pad, -pad);
        if (!m)
        {
            Font(p, c, 14);
            Text(p, in, Qt::AlignCenter | Qt::TextWordWrap, held >= 0 ? "Pick a space to put it in." : "Nothing picked.", t.textDim);
            return;
        }
        const qreal isz = c.u(c.phone ? 84 : 72);
        const QRectF ib(in.left(), in.top(), isz, isz);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.fillPath(path_(ib, c.u(14)), QColor(10, 12, 18, 120));
        if (m->rarity > 0) { p.setPen(QPen(AffixScreens::TierColor(m->rarity), c.u(2.5))); p.drawPath(path_(ib, c.u(14))); }
        p.restore();
        const QImage& img = Db().icon(m->species);
        if (m->egg || img.isNull()) drawEgg(p, QRectF(ib.center().x() - isz * 0.22, ib.center().y() - isz * 0.3, isz * 0.44, isz * 0.56));
        else MenuIcons::Draw(p, ib, img);
        const qreal x = ib.right() + c.u(10), w = in.right() - x;
        Font(p, c, c.phone ? 20 : 18);
        Text(p, QRectF(x, in.top(), w, c.u(24)), Qt::AlignLeft | Qt::AlignVCenter, monName(*m) + (m->shiny ? " ✦" : ""), t.text);
        Font(p, c, 12);
        const QString g = m->egg ? QString() : m->gender == 0 ? QString(" ♂") : m->gender == 1 ? QString(" ♀") : QString();
        Text(p, QRectF(x, in.top() + c.u(24), w, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
             m->egg ? QString("An Egg") : QString("%1 · Lv. %2%3").arg(Db().speciesName(m->species)).arg(m->level).arg(g), t.textDim);
        if (m->rarity > 0)
        {
            Font(p, c, 13);
            Text(p, QRectF(x, in.top() + c.u(44), w, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, AffixScreens::TierName(m->rarity).toUpper(),
                 AffixScreens::TierColor(m->rarity));
        }
        qreal y = ib.bottom() + c.u(12);
        if (!m->egg)
        {
            paintTypes(p, c, QPointF(in.left() + c.u(10), y + c.u(10)), *m, c.u(9));
            Font(p, c, 12);
            const auto ty = Db().typesOf(m->species);
            Text(p, QRectF(in.left() + c.u(26) + (ty[1] != ty[0] ? c.u(22) : 0), y, w + isz, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
                 Db().typeNamed(ty[0]) + (ty[1] != ty[0] ? " / " + Db().typeNamed(ty[1]) : QString()), t.textDim);
            y += c.u(26);
            auto row = [&](const QString& k, const QString& v) {
                if (y + c.u(20) > in.bottom()) return;
                Row(p, c, QRectF(in.left(), y, in.width(), c.u(20)), t, k, v);
                y += c.u(22);
            };
            row("Item", m->item ? Db().itemName(m->item) : QString("None"));
            row("Ability", Db().abilityName(m->ability));
            row("Nature", Natures[m->nature]);
            QString marks;
            for (int i = 0; i < 6; i++) if (m->marks & (1 << i)) marks += MarkSymbols[i];
            row("Marks", marks.isEmpty() ? QString("—") : marks);
            const int na = int(m->prefixes.size() + m->suffixes.size());
            if (na) row("Affixes", QString("%1 · hold or Details").arg(na));
        }
    }

    // ---- the windows over the page ---------------------------------------------------------------
    void ovButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int id, const QString& label, bool enabled = true,
                  bool primary = false, bool keep = true, const QColor& fill = QColor())
    {
        Button(p, c, r, t, label, enabled, padShown && ovFocus == id, primary, c.phone ? 16 : 14, fill);
        if (keep) hits.push_back({HitOv + id, r});
    }
    void paintOverlay(QPainter& p, const Canvas& c, MenuHost& host, const Theme& t, const Layout& L, bool keep)
    {
        (void)host;
        p.fillRect(L.f.panel, QColor(6, 8, 12, 150));
        QRectF d = L.dialog;
        if (overlay == OvRelease || overlay == OvSwap)
            d = QRectF(L.dialog.center().x() - c.u(220), L.dialog.center().y() - c.u(100), c.u(440), c.u(200));
        MenuStyle::Panel(p, c, d, t);
        const qreal pad = c.u(20);
        const QRectF in = d.adjusted(pad, pad, -pad, -pad);
        const Mon* m = monAt(selected);
        const qreal bh = c.u(c.phone ? 50 : 40);
        auto bottomButtons = [&](std::vector<std::pair<int, QString>> bs, int primary) {
            const qreal bw = c.u(c.phone ? 150 : 130);
            qreal x = in.right() - bs.size() * bw - (bs.size() - 1) * c.u(10);
            for (auto& [id, label] : bs) { ovButton(p, c, t, QRectF(x, in.bottom() - bh, bw, bh), id, label, true, id == primary, keep); x += bw + c.u(10); }
        };
        if (overlay == OvRelease && m)
        {
            Font(p, c, 18);
            Text(p, QRectF(in.left(), in.top(), in.width(), c.u(60)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                 QString("Release %1? It won't come back.%2").arg(monName(*m)).arg(m->item ? QString(" Its %1 goes into the Bag.").arg(Db().itemName(m->item)) : QString()), t.text);
            bottomButtons({{1, "Keep it"}, {2, "Release"}}, 1);
            return;
        }
        if (overlay == OvSwap && m)
        {
            Font(p, c, 18);
            Text(p, QRectF(in.left(), in.top(), in.width(), c.u(80)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                 QString("%1 is holding the %2. Swap it for the %3?").arg(monName(*m)).arg(Db().itemName(m->item)).arg(Db().itemName(giveItem)), t.text);
            bottomButtons({{1, "No"}, {2, "Swap"}}, 2);
            return;
        }
        if (overlay == OvDetails && m)
        {
            paintDetailsLong(p, c, t, in.adjusted(0, 0, 0, -bh - c.u(10)), *m);
            bottomButtons({{1, "Back"}}, 1);
            return;
        }
        if (overlay == OvMarks && m)
        {
            Font(p, c, 20);
            Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, QString("Markings for %1").arg(monName(*m)), t.title);
            const qreal s = c.u(c.phone ? 76 : 64);
            const qreal x0 = in.center().x() - (6 * s + 5 * c.u(10)) / 2;
            for (int i = 0; i < 6; i++)
            {
                const QRectF r(x0 + i * (s + c.u(10)), in.top() + c.u(60), s, s);
                const bool on = markDraft & (1 << i);
                MenuStyle::Tile(p, c, r, c.u(12), t, true, padShown && ovFocus == 10 + i);
                Font(p, c, 28);
                Text(p, r, Qt::AlignCenter, MarkSymbols[i], on ? t.you : t.textDim);
                if (keep) hits.push_back({HitOv + 10 + i, r});
            }
            bottomButtons({{1, "Cancel"}, {2, "OK"}}, 2);
            return;
        }
        if (overlay == OvItem && m)
        {
            Font(p, c, 20);
            Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter,
                 m->item ? QString("%1 holds the %2.").arg(monName(*m)).arg(Db().itemName(m->item)) : QString("%1 holds nothing. Give it:").arg(monName(*m)), t.title);
            const QRectF list(in.left(), in.top() + c.u(40), in.width(), in.height() - c.u(40) - bh - c.u(12));
            Card(p, c, list, t);
            const int cols = c.phone ? 5 : 6;
            const qreal cw = (list.width() - c.u(16)) / cols, ch = c.u(c.phone ? 58 : 48);
            const int rows = std::max(1, int((list.height() - c.u(16)) / ch));
            const int n = int(bagItems.size());
            // (MenuScroll: the items follow the finger; docs/MENUS.md "Scrolling")
            itemScroll.layout(ch, rows, (n + cols - 1) / cols);
            itemScroll.step();
            keptItemList = list;
            const int itemTop = itemScroll.top();
            p.save();
            p.setClipRect(list);
            for (int k = itemTop * cols; k < n && k < (itemTop + itemScroll.drawCount()) * cols; k++)
            {
                const int row = k / cols - itemTop, col = k % cols;
                const QRectF r(list.left() + c.u(8) + col * cw + c.u(3), list.top() + c.u(8) + row * ch + c.u(3) - itemScroll.offsetPx(), cw - c.u(6), ch - c.u(6));
                MenuStyle::Tile(p, c, r, c.u(10), t, true, padShown && ovFocus == 100 + k);
                const QImage& ic = Db().itemIcon(bagItems[k].first);
                if (!ic.isNull()) MenuIcons::Draw(p, QRectF(r.left() + c.u(2), r.top(), r.height(), r.height()), ic);
                Font(p, c, 11);
                Text(p, QRectF(r.left() + r.height(), r.top() + c.u(2), r.width() - r.height() - c.u(4), r.height() * 0.55), Qt::AlignLeft | Qt::AlignVCenter,
                     Db().itemName(bagItems[k].first), t.text);
                Text(p, QRectF(r.left() + r.height(), r.center().y(), r.width() - r.height() - c.u(4), r.height() * 0.45), Qt::AlignLeft | Qt::AlignVCenter,
                     QString("×%1").arg(bagItems[k].second), t.textDim);
                if (keep) hits.push_back({HitOv + 100 + k, r.intersected(list)});
            }
            if (n == 0) { Font(p, c, 14); Text(p, list, Qt::AlignCenter, "Nothing in the Bag a Pokemon can hold.", t.textDim); }
            p.restore();
            std::vector<std::pair<int, QString>> bs;
            if (n > cols * rows) { bs.push_back({3, "▲"}); bs.push_back({4, "▼"}); }
            if (m->item) bs.push_back({2, "Take"});
            bs.push_back({1, "Back"});
            bottomButtons(bs, m->item ? 2 : 1);
            return;
        }
        if (overlay == OvOptions)
        {
            const char* tabs[3] = {"Jump", "Rename", "Wallpaper"};
            const qreal tw = c.u(c.phone ? 150 : 130);
            for (int i = 0; i < 3; i++)
            {
                const QRectF r(in.left() + i * (tw + c.u(8)), in.top(), tw, bh);
                Button(p, c, r, t, tabs[i], true, (padShown && ovFocus == 20 + i) || optTab == i, optTab == i, c.phone ? 16 : 14);
                if (keep) hits.push_back({HitOv + 20 + i, r});
            }
            const QRectF body(in.left(), in.top() + bh + c.u(12), in.width(), in.height() - 2 * bh - c.u(24));
            if (optTab == TabJump)
            {
                const int cols = 6;
                const qreal cw = body.width() / cols, ch = std::min(c.u(c.phone ? 70 : 60), body.height() / 4);
                for (int b = 0; b < boxCount; b++)
                {
                    const QRectF r(body.left() + (b % cols) * cw + c.u(3), body.top() + (b / cols) * ch + c.u(3), cw - c.u(6), ch - c.u(6));
                    const Wall& w = Walls[walls[b]];
                    p.save();
                    p.setRenderHint(QPainter::Antialiasing);
                    QLinearGradient g(r.topLeft(), r.bottomLeft());
                    g.setColorAt(0, w.top); g.setColorAt(1, w.bottom);
                    p.fillPath(path_(r, c.u(10)), g);
                    p.setPen(QPen(b == curBox ? t.you : t.frame, c.u(b == curBox ? 2.5 : 1.5)));
                    p.drawPath(path_(r, c.u(10)));
                    p.restore();
                    Font(p, c, 12);
                    Text(p, QRectF(r.left() + c.u(6), r.top() + c.u(2), r.width() - c.u(12), r.height() * 0.55), Qt::AlignLeft | Qt::AlignVCenter, names[b], White);
                    Font(p, c, 11);
                    Text(p, QRectF(r.left() + c.u(6), r.center().y(), r.width() - c.u(12), r.height() * 0.45), Qt::AlignLeft | Qt::AlignVCenter,
                         QString("%1/30").arg(monsIn(b)), QColor(230, 230, 230));
                    if (searching())
                    {
                        const int n = matchesIn(b);
                        if (n)
                        {
                            const QRectF chip(r.right() - c.u(30), r.top() + c.u(4), c.u(26), c.u(18));
                            Chip(p, c, chip, QString::number(n), t.you, t.onAccent);
                        }
                    }
                    if (padShown && ovFocus == 200 + b) Focus(p, c, r, c.u(10), t);
                    if (keep) hits.push_back({HitOv + 200 + b, r});
                }
            }
            else if (optTab == TabRename)
            {
                const QRectF field(body.left(), body.top(), body.width(), c.u(40));
                Card(p, c, field, t);
                Font(p, c, 20);
                Text(p, field.adjusted(c.u(12), 0, -c.u(12), 0), Qt::AlignLeft | Qt::AlignVCenter, nameDraft + "_", t.text);
                Font(p, c, 11);
                Text(p, field.adjusted(c.u(12), 0, -c.u(12), 0), Qt::AlignRight | Qt::AlignVCenter, QString("%1/8").arg(nameDraft.size()), t.textDim);
                const QString rows[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM .'"};
                const qreal kh = std::min(c.u(c.phone ? 46 : 38), (body.height() - c.u(52)) / 4 - c.u(4));
                const qreal kw = body.width() / 10;
                for (int rr = 0; rr < 4; rr++)
                    for (int k = 0; k < 10; k++)
                    {
                        QChar ch = rows[rr][k];
                        if (lower && ch.isLetter()) ch = ch.toLower();
                        const QRectF r(body.left() + k * kw + c.u(2), body.top() + c.u(50) + rr * (kh + c.u(4)), kw - c.u(4), kh);
                        const int id = 300 + rr * 10 + k;
                        Button(p, c, r, t, ch == ' ' ? QString("␣") : QString(ch), true, padShown && ovFocus == id, false, 15);
                        if (keep) hits.push_back({HitOv + id, r});
                    }
            }
            else
            {
                const int cols = 8;
                const qreal cw = body.width() / cols, ch = std::min(c.u(c.phone ? 90 : 80), body.height() / 2);
                for (int w = 0; w < Wallpapers; w++)
                {
                    const QRectF r(body.left() + (w % cols) * cw + c.u(4), body.top() + (w / cols) * ch + c.u(4), cw - c.u(8), ch - c.u(8));
                    p.save();
                    p.setRenderHint(QPainter::Antialiasing);
                    QLinearGradient g(r.topLeft(), r.bottomLeft());
                    g.setColorAt(0, Walls[w].top); g.setColorAt(1, Walls[w].bottom);
                    p.fillPath(path_(r, c.u(10)), g);
                    p.setPen(QPen(w == walls[curBox] ? t.you : t.frame, c.u(w == walls[curBox] ? 3 : 1.5)));
                    p.drawPath(path_(r, c.u(10)));
                    p.restore();
                    Font(p, c, 11);
                    Text(p, QRectF(r.left(), r.bottom() - c.u(20), r.width(), c.u(18)), Qt::AlignCenter, Walls[w].name, White);
                    if (padShown && ovFocus == 400 + w) Focus(p, c, r, c.u(10), t);
                    if (keep) hits.push_back({HitOv + 400 + w, r});
                }
            }
            std::vector<std::pair<int, QString>> bs;
            if (optTab == TabRename) { bs.push_back({5, lower ? "ABC" : "abc"}); bs.push_back({6, "Delete"}); bs.push_back({7, "Save name"}); }
            bs.push_back({1, "Done"});
            bottomButtons(bs, optTab == TabRename ? 7 : 1);
            return;
        }
        if (overlay == OvSort)
        {
            Font(p, c, 20);
            Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, "Show each Place by", t.title);
            const qreal ow = (in.width() - 4 * c.u(8)) / 5;
            for (int o = 0; o < int(PcStore::Order::Count); o++)
            {
                const QRectF r(in.left() + o * (ow + c.u(8)), in.top() + c.u(40), ow, bh);
                Button(p, c, r, t, PcStore::OrderNames[o], true, (padShown && ovFocus == 500 + o) || int(order) == o, int(order) == o, c.phone ? 16 : 14);
                if (keep) hits.push_back({HitOv + 500 + o, r});
            }
            Font(p, c, 12);
            Text(p, QRectF(in.left(), in.top() + c.u(48) + bh, in.width(), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
                 "Only how they're shown: nobody moves.", t.textDim);
            // the pages, to jump to
            const QRectF body(in.left(), in.top() + c.u(80) + bh, in.width(), in.height() - c.u(90) - 2 * bh);
            const int cols = 6;
            const qreal cw = body.width() / cols, ch = std::min(c.u(c.phone ? 60 : 50), body.height() / 4);
            for (int i = 0; i < int(pages.size()) && i < 24; i++)
            {
                const PcStore::Page& pg = pages[i];
                const QRectF r(body.left() + (i % cols) * cw + c.u(3), body.top() + (i / cols) * ch + c.u(3), cw - c.u(6), ch - c.u(6));
                const QString label = pg.kind == PcStore::PageKind::Place ? (pg.of > 1 ? QString("%1 %2").arg(PcStore::placeName(places[pg.which].kind)).arg(pg.index + 1) : PcStore::placeName(places[pg.which].kind))
                                      : pg.kind == PcStore::PageKind::BattleBox ? QString("Battle Box") : names[pg.which];
                Button(p, c, r, t, label, true, (padShown && ovFocus == 600 + i) || i == curPage, false, 12);
                if (keep) hits.push_back({HitOv + 600 + i, r});
            }
            bottomButtons({{1, "Done"}}, 1);
            return;
        }
        if (overlay == OvSearch)
        {
            Font(p, c, 20);
            Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, "Search every box", t.title);
            int total = 0;
            for (int b = 0; b < boxCount; b++) total += matchesIn(b);
            Font(p, c, 13);
            Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignRight | Qt::AlignVCenter,
                 searching() ? QString("%1 found").arg(total) : QString(), t.textDim);
            qreal y = in.top() + c.u(40);
            if (!c.phone)
            {
                const QRectF field(in.left(), y, in.width(), c.u(36));
                Card(p, c, field, t);
                Font(p, c, 16);
                Text(p, field.adjusted(c.u(12), 0, -c.u(12), 0), Qt::AlignLeft | Qt::AlignVCenter,
                     searchText.isEmpty() ? QString("Type a name…") : searchText + "_", searchText.isEmpty() ? t.textDim : t.text);
                y += c.u(46);
            }
            Caption(p, c, QRectF(in.left(), y, in.width(), c.u(18)), t, "RARITY");
            y += c.u(22);
            const qreal chw = c.u(c.phone ? 118 : 104), chh = c.u(c.phone ? 44 : 34);
            for (int k = 0; k < 5; k++)
            {
                const QRectF r(in.left() + k * (chw + c.u(8)), y, chw, chh);
                const bool on = searchTier == (k == 0 ? -1 : k);
                Button(p, c, r, t, k == 0 ? QString("Any") : AffixScreens::TierName(k), true, padShown && ovFocus == 30 + k, on, 13,
                       k > 0 && on ? AffixScreens::TierColor(k).darker(260) : QColor());
                if (keep) hits.push_back({HitOv + 30 + k, r});
            }
            y += chh + c.u(14);
            Caption(p, c, QRectF(in.left(), y, in.width(), c.u(18)), t, "TYPE");
            y += c.u(22);
            const int tcols = 9;
            const qreal tw = (in.width() + c.u(6)) / tcols, th = c.u(c.phone ? 40 : 32);
            for (int ty = 0; ty < 18; ty++)
            {
                const QRectF r(in.left() + (ty % tcols) * tw, y + (ty / tcols) * (th + c.u(6)), tw - c.u(6), th);
                const bool on = searchType == ty;
                Button(p, c, r, t, Db().typeNamed(ty).left(c.phone ? 4 : 5), true, padShown && ovFocus == 40 + ty, false, 11,
                       on ? TypeColour(ty).darker(200) : QColor());
                if (keep) hits.push_back({HitOv + 40 + ty, r});
            }
            bottomButtons({{3, "Clear"}, {1, "Done"}}, 1);
            return;
        }
        overlay = OvNone;
    }

    void paintDetailsLong(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Mon& m)
    {
        const qreal isz = c.u(c.phone ? 120 : 104);
        const QRectF ib(r.left(), r.top(), isz, isz);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.fillPath(path_(ib, c.u(16)), QColor(10, 12, 18, 140));
        if (m.rarity > 0) { p.setPen(QPen(AffixScreens::TierColor(m.rarity), c.u(3))); p.drawPath(path_(ib, c.u(16))); }
        p.restore();
        const QImage& img = Db().icon(m.species);
        if (m.egg || img.isNull()) drawEgg(p, QRectF(ib.center().x() - isz * 0.22, ib.center().y() - isz * 0.3, isz * 0.44, isz * 0.56));
        else MenuIcons::Draw(p, ib, img);
        const qreal x = ib.right() + c.u(16), w = r.right() - x;
        Font(p, c, 24);
        Text(p, QRectF(x, r.top(), w, c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, monName(m) + (m.shiny ? " ✦" : ""), t.text);
        Font(p, c, 14);
        if (m.egg) { Text(p, QRectF(x, r.top() + c.u(34), w, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, "An Egg. Keep it in the party to hatch it.", t.textDim); return; }
        // "Prefix Species Suffix" in the tier colour, as the summary card
        QString full = Db().speciesName(m.species);
        if (!m.prefixes.empty()) full = Db().affixName(m, m.prefixes[0]) + " " + full;
        if (!m.suffixes.empty()) full += " " + Db().affixName(m, m.suffixes[0]);
        Text(p, QRectF(x, r.top() + c.u(32), w, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
             QString("%1 · Lv. %2 · %3").arg(full).arg(m.level).arg(Natures[m.nature]), t.textDim);
        if (m.rarity > 0)
        {
            Font(p, c, 16);
            Text(p, QRectF(x, r.top() + c.u(56), w, c.u(22)), Qt::AlignLeft | Qt::AlignVCenter, AffixScreens::TierName(m.rarity).toUpper(), AffixScreens::TierColor(m.rarity));
        }
        paintTypes(p, c, QPointF(x + c.u(10), r.top() + c.u(92)), m, c.u(10));
        qreal y = ib.bottom() + c.u(14);
        Row(p, c, QRectF(r.left(), y, r.width() / 2 - c.u(8), c.u(20)), t, "Item", m.item ? Db().itemName(m.item) : QString("None"));
        Row(p, c, QRectF(r.center().x() + c.u(8), y, r.width() / 2 - c.u(8), c.u(20)), t, "Ability", Db().abilityName(m.ability));
        y += c.u(30);
        Caption(p, c, QRectF(r.left(), y, r.width(), c.u(18)), t, "AFFIXES");
        y += c.u(22);
        std::vector<int> all = m.prefixes;
        all.insert(all.end(), m.suffixes.begin(), m.suffixes.end());
        if (all.empty()) { Font(p, c, 13); Text(p, QRectF(r.left(), y, r.width(), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, "None: a plain Pokemon.", t.textDim); }
        for (int id : all)
        {
            if (y + c.u(36) > r.bottom()) break;
            Font(p, c, 14);
            Text(p, QRectF(r.left(), y, r.width(), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, Db().affixName(m, id), AffixScreens::TierColor(std::max(1, m.rarity)));
            Font(p, c, 11);
            QString tx = Db().affixText(id);
            tx.replace("%type%", m.veteranType >= 0 ? Db().typeNamed(m.veteranType) : QString("?"));
            Text(p, QRectF(r.left(), y + c.u(18), r.width(), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter, tx, t.textDim);
            y += c.u(38);
        }
    }

    // ---- doing things ------------------------------------------------------------------------------
    void tapPlace(MenuHost& host, int place)
    {
        message.clear();
        if (held >= 0)
        {
            if (place == held) { held = -1; host.redraw(); return; }
            moveTo(held, place);
            held = -1;
            host.redraw();
            return;
        }
        const Mon* m = monAt(place);
        if (place == selected && m) held = place;   // the second tap: pick it up
        else selected = place;
        host.redraw();
    }
    void moveTo(int from, int to)
    {
        const Mon* m = monAt(from);
        if (!m || from == to) return;
        const Mon* other = monAt(to);
        doneLine = other ? QString("%1 and %2 swapped places.").arg(monName(*m)).arg(monName(*other))
                         : PcStore::isSeat(to) || (PcStore::isMember(from) && !PcStore::isGame(to)) ? QString("%1 went to %2.").arg(monName(*m)).arg(placeLabel(placeOfKey(to)))
                                                 : QString("Moved %1.").arg(monName(*m));
        if (store) { if (!storeMove(from, to)) { doneLine.clear(); return; } }
        else send(CmdPcMove, u32(from), u32(to));
        // the one moved stays picked where it lands (into an empty party row: the party's end)
        selected = isParty(to) && !other ? int(PlaceParty) + std::min(isParty(from) ? leftCount - 1 : leftCount, 5) : to;
    }
    void action(MenuHost& host, int a)
    {
        if (!actionEnabled(a)) return;
        const Mon* m = monAt(selected);
        message.clear();
        ovFocus = 1;
        if (a == ActMove) { held = held >= 0 ? -1 : selected; }
        else if (a == ActItem) { overlay = OvItem; itemScroll.reset(); }
        else if (a == ActMark && m) { overlay = OvMarks; markDraft = m->marks; }
        else if (a == ActRelease) overlay = OvRelease;
        else if (a == ActDetails) overlay = OvDetails;
        else if (a == ActGame) send(CmdPcGame);
        host.redraw();
    }
    void changeBox(MenuHost& host, int b)
    {
        if (store) { changePage(host, b); return; }
        curBox = ((b % boxCount) + boxCount) % boxCount;
        send(CmdPcBox, u32(curBox));
        host.redraw();
    }
    // Close: never while the hand holds the only copy of a Pokemon, and only once every step has
    // ended (a give-back may still be queued: the next opening clears the hand; review R1)
    void close(MenuHost& host)
    {
        overlay = OvNone;
        held = -1;
        if (handHeld) { message = "A Pokemon is held in the PC: it can't close now. Please report this."; host.redraw(); return; }
        if (stepsPending()) closeWanted = true;
        else if (offAt < 0) offAt = clock.elapsed();
        host.redraw();
    }
    bool stepsPending() const
    {
        if (inFlight) return true;
        for (const Answer& a : queue) if (a.step && a.step->kind != PcStore::StepKind::Store) return true;
        return false;
    }
    void overlayHit(MenuHost& host, int id)
    {
        const Mon* m = monAt(selected);
        if (overlay == OvRelease)
        {
            if (id == 2 && m) { doneLine = QString("%1 was released. Bye-bye, %1!").arg(monName(*m)); sendOn(CmdPcRelease, selected); }
            if (id == 1 || id == 2) overlay = OvNone;
        }
        else if (overlay == OvSwap)
        {
            if (id == 2 && m) { doneLine = QString("Gave %1 the %2.").arg(monName(*m)).arg(Db().itemName(giveItem)); sendOn(CmdPcGive, selected, u32(giveItem), 1); }
            if (id == 1 || id == 2) overlay = OvNone;
        }
        else if (overlay == OvDetails) { if (id == 1) overlay = OvNone; }
        else if (overlay == OvMarks)
        {
            if (id >= 10 && id < 16) markDraft ^= 1 << (id - 10);
            if (id == 2 && m) { doneLine = "Markings changed."; sendOn(CmdPcMark, selected, u32(markDraft)); }
            if (id == 1 || id == 2) overlay = OvNone;
        }
        else if (overlay == OvItem)
        {
            if (id == 1) overlay = OvNone;
            if (id == 2 && m && m->item) { doneLine = QString("Took the %1 from %2.").arg(Db().itemName(m->item)).arg(monName(*m)); sendOn(CmdPcTake, selected); overlay = OvNone; }
            if (id == 3) itemScroll.wheel(-1);
            if (id == 4) itemScroll.wheel(1);
            if (id >= 100 && id - 100 < int(bagItems.size()) && m)
            {
                giveItem = bagItems[id - 100].first;
                doneLine = QString("Gave %1 the %2.").arg(monName(*m)).arg(Db().itemName(giveItem));
                sendOn(CmdPcGive, selected, u32(giveItem), 0);
                overlay = OvNone;
            }
        }
        else if (overlay == OvOptions)
        {
            if (id == 1) overlay = OvNone;
            if (id >= 20 && id < 23) { optTab = id - 20; if (optTab == TabRename) nameDraft = names[curBox].left(8); }
            if (id >= 200 && id < 200 + boxCount) { changeBox(host, id - 200); overlay = OvNone; }
            if (id >= 400 && id < 400 + Wallpapers) { doneLine = "Wallpaper changed."; send(CmdPcWallpaper, u32(curBox), u32(id - 400)); walls[curBox] = id - 400; }
            if (id >= 300 && id < 340)
            {
                const QString rows[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM .'"};
                QChar ch = rows[(id - 300) / 10][(id - 300) % 10];
                if (lower && ch.isLetter()) ch = ch.toLower();
                if (nameDraft.size() < 8) nameDraft += ch;
            }
            if (id == 5) lower = !lower;
            if (id == 6) nameDraft.chop(1);
            if (id == 7) saveName();
        }
        else if (overlay == OvSort)
        {
            if (id == 1) overlay = OvNone;
            if (id >= 500 && id < 500 + int(PcStore::Order::Count)) { setOrder(PcStore::Order(id - 500)); overlay = OvNone; }
            if (id >= 600 && id < 600 + int(pages.size())) { changePage(host, id - 600); overlay = OvNone; }
        }
        else if (overlay == OvSearch)
        {
            if (id == 1) overlay = OvNone;
            if (id == 3) { searchText.clear(); searchTier = -1; searchType = -1; }
            if (id >= 30 && id < 35) searchTier = id == 30 ? -1 : id - 30;
            if (id >= 40 && id < 58) searchType = searchType == id - 40 ? -1 : id - 40;
        }
        host.redraw();
    }
    void saveName()
    {
        const QString n = nameDraft.trimmed().left(8);
        if (n.isEmpty()) { message = "A box needs a name."; return; }
        u16 ch[8];
        for (int i = 0; i < 8; i++) ch[i] = i < n.size() ? n[i].unicode() : 0xFFFF;
        doneLine = QString("Box renamed %1.").arg(n);
        send(CmdPcRename, u32(curBox), ch[0] | u32(ch[1]) << 16, ch[2] | u32(ch[3]) << 16);
        send(CmdPcRename, u32(curBox) | 1u << 8, ch[4] | u32(ch[5]) << 16, ch[6] | u32(ch[7]) << 16);
        names[curBox] = n;
    }

    // ---- input -------------------------------------------------------------------------------------
    int hitAt(QPointF pt) const
    {
        for (auto it = hits.rbegin(); it != hits.rend(); ++it)
            if (it->second.contains(pt)) return it->first;
        return -1;
    }
    void press(MenuHost& host, QPointF at) override
    {
        if (overlay == OvItem && itemScroll.press(at, keptItemList)) host.redraw();
        pressOn = true;
        dragAt = at;
        pressMs = clock.elapsed();
        dragging = false;
        (void)host;
    }
    void drag(MenuHost& host, QPointF from, QPointF to) override
    {
        dragAt = to;
        if (overlay == OvItem && itemScroll.drag(to)) { host.redraw(); return; }
        if (!dragging && QLineF(from, to).length() > lastCanvas.u(14) && overlay == OvNone && offAt < 0)
        {
            const int place = placeOfHit(hitAt(from));
            if (place >= 0 && monAt(place)) { dragging = true; held = place; selected = place; }
        }
        if (dragging) host.redraw();
    }
    void lift(MenuHost& host, QPointF from, QPointF to) override
    {
        pressOn = false;
        if (itemScroll.lift(to)) { host.redraw(); return; }   // (a scroll of the Give list: no tap)
        padShown = false;
        if (offAt >= 0 || (onAt >= 0 && clock.elapsed() - onAt < OnMs)) { dragging = false; return; }
        const int a = hitAt(from), b = hitAt(to);
        lastTap = QString("hit %1/%2 overlay %3 held %4 dragging %5 hits %6").arg(a).arg(b).arg(overlay).arg(held).arg(dragging).arg(hits.size());
        if (dragging)
        {
            dragging = false;
            const int target = placeOfHit(b);
            if (target >= 0 && target != held) moveTo(held, target);
            held = -1;
            host.redraw();
            return;
        }
        if (a < 0 || a != b)
        {
            if (overlay != OvNone && a < 0 && b < 0 && !kept.dialog.contains(to)) { overlay = OvNone; host.redraw(); }
            return;
        }
        if (overlay != OvNone) { if (a >= HitOv) overlayHit(host, a - HitOv); return; }
        const int place = placeOfHit(a);
        if (place >= 0)
        {
            if (clock.elapsed() - pressMs >= HoldMs && monAt(place) && held < 0) { selected = place; overlay = OvDetails; ovFocus = 1; host.redraw(); return; }
            tapPlace(host, place);
            return;
        }
        if (a >= HitAction && a < HitAction + ActCount) { action(host, a - HitAction); return; }
        if (a == HitPrev) changeBox(host, (store ? curPage : curBox) - 1);
        else if (a == HitNext) changeBox(host, (store ? curPage : curBox) + 1);
        else if (store && (a == HitName || a == HitOptions)) { overlay = OvSort; ovFocus = 500 + int(order); }
        else if (a == HitName) { overlay = OvOptions; optTab = TabJump; ovFocus = 200 + curBox; }
        else if (a == HitSearch) { overlay = OvSearch; ovFocus = 1; }
        else if (a == HitOptions) { overlay = OvOptions; ovFocus = 20 + optTab; if (optTab == TabRename) nameDraft = names[curBox].left(8); }
        else if (a == HitClose) close(host);
        host.redraw();
    }
    void wheel(MenuHost& host, int steps) override
    {
        if (overlay == OvItem) itemScroll.wheel(steps);
        else if (overlay == OvNone) changeBox(host, (store ? curPage : curBox) + (steps > 0 ? 1 : -1));
        host.redraw();
    }
    bool key(MenuHost& host, int qtKey, const QString& text) override
    {
        if (qtKey == Qt::Key_Escape)
        {
            if (overlay != OvNone) overlay = OvNone;
            else if (held >= 0) held = -1;
            else close(host);
            host.redraw();
            return true;
        }
        const bool typing = (overlay == OvOptions && optTab == TabRename) || overlay == OvSearch;
        if (!typing) return false;
        QString& s = overlay == OvSearch ? searchText : nameDraft;
        if (qtKey == Qt::Key_Backspace) { s.chop(1); host.redraw(); return true; }
        if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter)
        {
            if (overlay == OvOptions) saveName();
            else overlay = OvNone;
            host.redraw();
            return true;
        }
        if (text.size() == 1 && text[0].isPrint() && s.size() < (overlay == OvSearch ? 12 : 8)) { s += text; host.redraw(); return true; }
        return false;
    }

    // the controller: the focus walks the rects on screen (MenuGadgets::Navigate)
    void pad(MenuHost& host, const MenuPad& pd) override
    {
        if (!pd.any() || offAt >= 0) return;
        if (onAt >= 0 && clock.elapsed() - onAt < OnMs) return;
        if (overlay != OvNone)
        {
            std::vector<QRectF> rects;
            std::vector<int> ids;
            for (const auto& [id, r] : hits) if (id >= HitOv) { ids.push_back(id - HitOv); rects.push_back(r); }
            int at = int(std::find(ids.begin(), ids.end(), ovFocus) - ids.begin());
            if (pd.dx || pd.dy)
            {
                if (!padShown) padShown = true;
                else if (!ids.empty()) ovFocus = ids[Navigate(rects, at < int(ids.size()) ? at : 0, pd.dx, pd.dy)];
                if (overlay == OvItem && ovFocus >= 100) itemScroll.show((ovFocus - 100) / (lastCanvas.phone ? 5 : 6));   // (a half-shown row comes into view)
            }
            if (pd.a) { padShown = true; overlayHit(host, ovFocus); }
            if (pd.b) overlay = OvNone;
            host.redraw();
            return;
        }
        if (pd.l || pd.r) { changeBox(host, (store ? curPage : curBox) + (pd.r ? 1 : -1)); return; }
        if (pd.y) { overlay = OvSearch; ovFocus = 1; host.redraw(); return; }
        if (pd.start) { if (store) { overlay = OvSort; ovFocus = 500 + int(order); } else { overlay = OvOptions; ovFocus = 20 + optTab; } host.redraw(); return; }
        if (pd.x) { if (monAt(selected)) { overlay = OvDetails; ovFocus = 1; } host.redraw(); return; }
        if (pd.select) { send(CmdPcGame); return; }
        if (pd.b)
        {
            if (held >= 0) held = -1;
            else close(host);
            host.redraw();
            return;
        }
        if (pd.dx || pd.dy)
        {
            if (!padShown) padShown = true;
            else
            {
                std::vector<QRectF> rects;
                std::vector<int> ids;
                for (const auto& [id, r] : hits) if (id < HitOv) { ids.push_back(id); rects.push_back(r); }
                int at = int(std::find(ids.begin(), ids.end(), focus) - ids.begin());
                if (!ids.empty()) focus = ids[Navigate(rects, at < int(ids.size()) ? at : 0, pd.dx, pd.dy)];
                const int place = placeOfHit(focus);
                if (place >= 0 && held < 0) selected = place;
            }
            host.redraw();
            return;
        }
        if (pd.a)
        {
            padShown = true;
            const int place = placeOfHit(focus);
            if (place >= 0)
            {
                if (held >= 0) { if (place != held) moveTo(held, place); held = -1; }
                else if (monAt(place)) { selected = place; held = place; }
                else selected = place;
            }
            else if (focus >= HitAction && focus < HitAction + ActCount) action(host, focus - HitAction);
            else if (focus == HitPrev) changeBox(host, (store ? curPage : curBox) - 1);
            else if (focus == HitNext) changeBox(host, (store ? curPage : curBox) + 1);
            else if (focus == HitSearch) { overlay = OvSearch; ovFocus = 1; }
            else if (store && (focus == HitOptions || focus == HitName)) { overlay = OvSort; ovFocus = 500 + int(order); }
            else if (focus == HitOptions || focus == HitName) { overlay = OvOptions; ovFocus = 20 + optTab; }
            else if (focus == HitClose) close(host);
            host.redraw();
        }
    }

    void refused(int why) override
    {
        doneLine.clear();
        const bool gaveBack = inFlight && inFlight->kind == PcStore::StepKind::GiveBack;
        inFlight.reset();   // (the game did nothing: the store does nothing)
        confirmed = false;
        if (gaveBack)
        {
            // (never seen: the place it goes back to is empty and was just its own) the hand keeps
            // the only copy: nothing may write it, and the player is told not to close the PC
            handHeld = true;
            fprintf(stderr, "Duotone: pc page: a give-back was refused (%d): the hand holds a Pokemon nothing else does\n", why);
            message = "A Pokemon is held in the PC: please don't close it, and report this.";
            redrawWanted = true;
            return;
        }
        const Mon* m = monAt(selected);
        switch (why)
        {
        case WhyPcPartyFull: message = "Your party's full!"; break;
        case WhyPcLastMon: message = "That's your last Pokemon that can fight!"; break;
        case WhyPcBagFull: message = "The Bag is full."; break;
        case WhyPcMail: message = "Please remove the Mail first (the game's own PC can)."; break;
        case WhyPcEgg: message = m && m->egg ? "That can't be done with an Egg." : "Eggs can't go in the Battle Box."; break;
        case WhyPcKyurem: message = "You can't release the fused Kyurem."; break;
        case WhyPcLocked: message = "Your Battle Box is locked. You cannot move your Pokemon."; break;
        case WhyPcHolding: overlay = OvSwap; ovFocus = 2; message.clear(); break;
        case WhyPcNoItem: message = "That item can't be held here."; break;
        case WhyPcName: message = "That name can't be used."; break;
        default: message = QString("The game didn't take that (reason %1).").arg(why); break;
        }
        redrawWanted = true;
    }

    // ---- the control port --------------------------------------------------------------------------
    QJsonObject state() const override
    {
        QJsonObject o{{"mode", mode}, {"box", curBox}, {"boxes", boxCount}, {"locked", locked}, {"selected", selected}, {"held", held},
                      {"overlay", overlay}, {"message", message}, {"focus", focus}, {"ov_focus", ovFocus}, {"scroller", itemScroll.json()}, {"queue", int(queue.size())},
                      {"search", QJsonObject{{"text", searchText}, {"tier", searchTier}, {"type", searchType}}}, {"party_count", leftCount},
                      {"crt", offAt >= 0 ? "off" : (onAt >= 0 && clock.elapsed() - onAt < OnMs) ? "on" : "none"}, {"serial", int(serial)}, {"last_tap", lastTap}};
        auto monJson = [&](const Mon& m) {
            QJsonArray pre, suf;
            for (int a : m.prefixes) pre.append(a);
            for (int a : m.suffixes) suf.append(a);
            return QJsonObject{{"species", m.species}, {"name", monName(m)}, {"level", m.level}, {"item", m.item}, {"egg", m.egg},
                               {"rarity", m.rarity}, {"marks", m.marks}, {"pid", double(m.pid)}, {"hp", m.hp}, {"prefixes", pre}, {"suffixes", suf}};
        };
        QJsonArray party, cells, names_, counts;
        for (int i = 0; i < 6; i++) party.append(left[i].valid ? QJsonValue(monJson(left[i])) : QJsonValue());
        for (int s = 0; s < Slots; s++) cells.append(boxes[curBox][s].valid ? QJsonValue(monJson(boxes[curBox][s])) : QJsonValue());
        for (int b = 0; b < boxCount; b++) { names_.append(names[b]); counts.append(monsIn(b)); }
        o["party"] = party;
        o["cells"] = cells;
        o["names"] = names_;
        o["counts"] = counts;
        o["wallpaper"] = walls[curBox];
        QJsonArray matchCounts;
        for (int b = 0; b < boxCount; b++) matchCounts.append(matchesIn(b));
        o["matches"] = matchCounts;
        QJsonObject rects;
        for (const auto& [id, r] : hits) rects[QString::number(id)] = RectJson(r);
        o["rects"] = rects;
        QJsonArray bagJ;
        for (const auto& [it, n] : bagItems) bagJ.append(QJsonArray{it, n});
        o["bag"] = bagJ;
        o["store"] = storeState(monJson);
        return o;
    }
    // Store mode for tests: the page shown (its cells' keys and Pokemon), the Places, the pages,
    // every member (id, Place, Pokemon) and the step in flight
    template <class MonJson> QJsonValue storeState(const MonJson& monJson) const
    {
        if (!store) return QJsonValue();
        QJsonObject o{{"page", curPage}, {"order", PcStore::OrderKeys[int(order)]}, {"in_flight", inFlight.has_value()}, {"hand_held", handHeld}};
        QJsonArray pl, pg, cellsJ, members;
        for (const auto& p : places) pl.append(QJsonObject{{"kind", p.kind}, {"capacity", p.capacity}, {"count", p.count}});
        const char* kinds[3] = {"place", "battle_box", "game_box"};
        for (const auto& p : pages) pg.append(QJsonObject{{"kind", kinds[int(p.kind)]}, {"which", p.which}, {"index", p.index}, {"of", p.of}});
        if (const PcStore::Page* now = page())
            for (int s = 0; s < now->cells(); s++)
            {
                const int key = storeCell(s);
                const Mon* m = monAt(key);
                cellsJ.append(QJsonObject{{"key", key}, {"mon", m ? QJsonValue(monJson(*m)) : QJsonValue()}});
            }
        for (const auto& [id, sm] : storeMons)
            members.append(QJsonObject{{"id", double(id)}, {"key", PcStore::memberKey(id)}, {"place", sm.place}, {"mon", monJson(sm.mon)}});
        o["places"] = pl;
        o["pages"] = pg;
        o["cells"] = cellsJ;
        o["members"] = members;
        return o;
    }
    // menu_act: {"act": "tap", "id": hit id} (as a tap, through the same code), {"act": "move", "from", "to"},
    // {"act": "release" | "take", "place"}, {"act": "give", "place", "item", "swap"}, {"act": "mark", "place", "marks"},
    // {"act": "rename", "box", "name"}, {"act": "wallpaper", "box", "wallpaper"}, {"act": "box", "to"},
    // {"act": "search", "text", "tier", "type"}, {"act": "close" | "back" | "game"};
    // Store mode (places are keys: MenuPCStore.h; state's "store"): {"act": "page", "to"},
    // {"act": "order", "order": "arrival" | "dex" | "level" | "type" | "name"}
    QString act(MenuHost& host, const QJsonObject& a) override
    {
        const QString w = a["act"].toString();
        auto place = [&](const char* k) { return u32(a[k].toInt()); };
        // taps go where the page is drawn now: a window that isn't shown (a headless test window)
        // paints only for pictures, so the places kept could be an older page's (an overlay since
        // closed). Paint once off screen at the window's size first, keeping the places.
        if ((w == "tap" || w == "hold" || w == "drag") && !keptSize.isEmpty())
        {
            QImage img(keptSize, QImage::Format_ARGB32_Premultiplied);
            QPainter p(&img);
            paint(p, lastCanvas, host, true);
        }
        if (w == "tap")
        {
            const int id = a["id"].toInt();
            QRectF r;
            for (const auto& [hid, hr] : hits) if (hid == id) r = hr;
            if (r.isEmpty()) return "no such tap target on screen";
            press(host, r.center());
            lift(host, r.center(), r.center());
            return {};
        }
        if (w == "hold")
        {
            const int id = a["id"].toInt();
            QRectF r;
            for (const auto& [hid, hr] : hits) if (hid == id) r = hr;
            if (r.isEmpty()) return "no such target";
            press(host, r.center());
            pressMs -= HoldMs + 10;
            lift(host, r.center(), r.center());
            return {};
        }
        if (w == "drag")
        {
            QRectF r1, r2;
            for (const auto& [hid, hr] : hits) { if (hid == a["from"].toInt()) r1 = hr; if (hid == a["to"].toInt()) r2 = hr; }
            if (r1.isEmpty() || r2.isEmpty()) return "no such targets";
            press(host, r1.center());
            drag(host, r1.center(), r2.center());
            lift(host, r1.center(), r2.center());
            return {};
        }
        // (Store mode: keys, MenuPCStore.h; a move goes through the store steps as a drag would)
        if (w == "move") { if (store) { moveTo(a["from"].toInt(), a["to"].toInt()); return {}; } send(CmdPcMove, place("from"), place("to")); return {}; }
        // (these pick the place first, as a tap would: a refusal's question (the swap) is about it)
        if (w == "release") { selected = int(place("place")); held = -1; sendOn(CmdPcRelease, selected); return {}; }
        if (w == "take") { selected = int(place("place")); sendOn(CmdPcTake, selected); return {}; }
        if (w == "give")
        {
            selected = int(place("place"));
            giveItem = a["item"].toInt();
            sendOn(CmdPcGive, selected, u32(giveItem), a["swap"].toBool() ? 1 : 0);
            return {};
        }
        if (w == "mark") { sendOn(CmdPcMark, int(place("place")), u32(a["marks"].toInt())); return {}; }
        if (w == "page") { changePage(host, a["to"].toInt()); return {}; }
        if (w == "order") { const PcStore::Order o = PcStore::orderNamed(a["order"].toString()); if (!store || PcStore::OrderKeys[int(o)] != a["order"].toString()) return "no Store, or no such order"; setOrder(o); return {}; }
        if (w == "rename") { curBox = std::clamp(a["box"].toInt(curBox), 0, boxCount - 1); nameDraft = a["name"].toString(); saveName(); return {}; }
        if (w == "wallpaper") { send(CmdPcWallpaper, u32(a["box"].toInt(curBox)), u32(a["wallpaper"].toInt())); return {}; }
        if (w == "box") { changeBox(host, a["to"].toInt()); return {}; }
        if (w == "search") { searchText = a["text"].toString(); searchTier = a["tier"].toInt(-1); searchType = a["type"].toInt(-1); host.redraw(); return {}; }
        if (w == "overlay") { overlay = a["which"].toInt(); optTab = a["tab"].toInt(optTab); host.redraw(); return {}; }
        if (w == "close") { close(host); return {}; }
        if (w == "back") { send(CmdPcBack); return {}; }
        if (w == "game") { send(CmdPcGame); return {}; }
        return "unknown act (tap, hold, drag, move, release, take, give, mark, rename, wallpaper, box, page, order, search, overlay, close, back, game)";
    }

private:
    struct Answer { u16 cmd; u32 a0, a1, a2; std::optional<PcStore::Step> step; };
    std::array<std::array<Mon, Slots>, Boxes> boxes{};
    std::array<Mon, 6> left{};
    std::array<QString, Boxes> names{};
    std::array<int, Boxes> walls{};
    std::vector<std::pair<int, int>> bagItems;
    int leftCount = 0, boxCount = 8, curBox = 0, mode = 0;
    bool locked = false;
    u32 bag = 0, playerInfo = 0, serial = 0xFFFFFFFF, lastChanges = 0;
    QString playerName, message, doneLine;
    bool dirty = true, redrawWanted = false;
    int refresh = 0;
    int selected = -1, held = -1, focus = HitCell, ovFocus = 1;
    int overlay = OvNone, optTab = TabJump, markDraft = 0, giveItem = 0;
    MenuScroll itemScroll;   // the Give list's scroll (rows; MenuScroll.h)
    QRectF keptItemList;
    QString nameDraft, searchText;
    bool lower = false;
    int searchTier = -1, searchType = -1;
    bool padShown = false, pressOn = false, dragging = false, leaving = false;
    QPointF dragAt;
    qint64 pressMs = 0, onAt = -1, offAt = -1;
    QString lastTap;       // (tests: what the last lift met)
    QSize keptSize;        // the window's size (logical) at the last painting that kept its places (act's repaint)
    QElapsedTimer clock;
    std::deque<Answer> queue;
    // Store mode (MenuPCStore.h)
    struct StoreMon { Mon mon; int place = 0, arrival = 0; std::vector<u8> rec; };
    bool store = false;                    // the store's Places are shown (duo_pocket_view's serving)
    std::map<u32, StoreMon> storeMons;     // by member id
    std::vector<PcStore::Place> places;
    std::vector<std::vector<int>> placeKeys;   // each Place's members' keys, in the order shown
    std::vector<PcStore::Page> pages;
    int curPage = 0, storeRefresh = 0, membersMax = 0;
    PcStore::Order order = PcStore::Order::Arrival;
    u32 storeRevision = 0;
    bool handHeld = false;
    bool closeWanted = false;              // Close pressed while a step ran: the switch-off waits for it                 // a give-back was refused: the hand holds a Pokemon nothing else does (no step uses it)
    bool storeDirty = true, storePagesWanted = false, confirmed = false;
    std::optional<PcStore::Step> inFlight; // the step the game is carrying out (one at a time: the hand)
    std::vector<u8> handAfter;             // the hand when the game's half went through (read())
    u32 hand = 0, battleBox = 0;
    std::array<Mon, PcStore::BattleBoxSlots> bbMons{};
    std::vector<std::pair<int, QRectF>> hits;
    Canvas lastCanvas;
    Layout kept;
};
}  // namespace

DUO_MENU_SCREEN(ScreenPC, "pc", MenuPC);
