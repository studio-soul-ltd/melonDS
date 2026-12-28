/*
    Duotone: the Town Map (GPL-3.0, same as melonDS). docs/MENUS.md "The Town Map".
    Mock-up: build/mockups/B/town-map*.png.

    Our own page (menu screen 41) in place of the game's Town Map app: the region drawn by
    UnovaMap (whole / close-up), the cursor walking its places, and for the place under it the
    name, the game's own description and the list of what is there, whether the player has been
    there, whether they can fly there, and its wild Pokemon with the way into the route
    Pokedex's panel for that place.

    Nothing of the game's runs behind it. From the Bag (MenuBag.cpp: Use on the Town Map, after
    the game's own check said the map may be used here) it is shown OVER the Bag, whose question
    the game keeps waiting on; closing it shows the Bag again. Alone (the control port, later a
    field shortcut) it is a local screen like the route Pokedex.

    Asked by the game (2026-12-03, src/code/menu/gadget_screens.h "The Town Map"): the item
    registered to Y and the game's own Bag / party screen start the town map's proc through the
    field menu's app call, and that proc is ours: it asks screen 41 and waits. The data block
    (TownMapData): +0 part (1), +1 fly (1 = a fly point may be chosen: the game's own party
    screen's Fly, param mode 0), +2 source (1 the app call), +3 the param's mode (1 on Y),
    +4 GameData, +8 the param, +0xC serial (new per opening), +0x10 zone. Answers: Close / 40
    = the town map's Back; 41 row = fly there (the game checks the row as its own pick does and
    writes its own "fly" result: the script / the party then fly). Declined (ours off, the map
    files missing, part != 1) = the game's town map runs inside our proc.

    Data, all read at run time:
    - places: the Town Map's table in the ROM, a/0/8/5 #0 (54 bytes = 27 x u16 per place:
      0 zone, 11 kind, 12 can be flown to, 15 the arrive flag, 16 the hide flag, 17 the
      description's line, 18-23 the lines of what is there), through UnovaMap for the positions;
    - text: the Town Map's own text, system text file 377 (a/0/0/2 #377; decoded as MenuBag.cpp
      decodes the Bag's);
    - names: the zones' place names (battle_data.tsv Z lines, through RouteDex);
    - been there: RouteDex's `visited` (the same data as the route Pokedex's lit places);
    - flags: the game's event flags in RAM (the event work + 0x35E, a bit per flag: the same
      array as the trainer flags): a place can be flown to when its arrive flag is set; a hidden
      place (kind 4) shows once its hide flag is set;
    - wild Pokemon: RouteDex's tables this season; shaking grass counts once every overworld
      trainer of the place is beaten; caught / seen from the Pokedex in RAM (as MenuRouteDex).
*/
#include "MenuTownMapPage.h"
#include "MenuTownMap.h"

#include <algorithm>

#include <QJsonArray>

#include "NDS.h"
#include "IRONSAVE_reader.h"
#include "PanelStyle.h"
#include "PlaceBanner.h"
#include "PokeSprite.h"
#include "RouteDex.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "UnovaMap.h"

using namespace melonDS;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using PanelStyle::Duo::Violet;

namespace
{
bool g_wanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_TOWNMAP");
TownMap::Mode g_mode = TownMap::Browse;
TownMap::FlyChoice g_fly;
bool g_flyChosen = false;
std::string g_dexPlace;

const int TextFile = 377;         // system text: the Town Map's descriptions
const int FlagBytes = 0x180;      // the event flags read (3,072 flags: the arrive flags are 2463-2530)
const u32 FlagsAt = 0x35E;        // in the event work

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
u16 R16(const u8* p) { return u16(p[0] | p[1] << 8); }
}  // namespace

namespace TownMap
{
bool Wanted() { return g_wanted; }
void SetWanted(bool on) { g_wanted = on; }
void NoteRom(const u8* rom, u32 len) { TownMapScreen::Db().load(rom, len); }
bool Usable() { return g_wanted && TownMapScreen::Db().ok; }
void SetMode(Mode mode) { g_mode = mode; }
bool TakeFlyChoice(FlyChoice& out)
{
    if (!g_flyChosen) return false;
    g_flyChosen = false;
    out = g_fly;
    return true;
}
void AskRouteDexPlace(const std::string& place) { g_dexPlace = place; }
std::string TakeRouteDexPlace()
{
    std::string p;
    p.swap(g_dexPlace);
    return p;
}
}

namespace TownMapScreen
{
void MapDb::load(const u8* r, u32 len)
{
    if (r == rom) return;
    rom = r;
    rows.clear(); text.clear(); rawText.clear();
    ok = false;
    if (!r) return;
    PokeSprite ps;
    ps.setRom(r, len);
    u32 n = 0;
    const bool pictures = ps.romFile("a/0/8/4", n) != nullptr;
    if (const u8* narc = ps.romFile("a/0/8/5", n))
    {
        const std::vector<u8> t = PokeSprite::NarcMember(narc, n, 0);
        for (size_t at = 0, i = 0; t.size() % 54 == 0 && at + 54 <= t.size(); at += 54, i++)
        {
            const u8* d = t.data() + at;
            Row row;
            row.row = int(i);
            row.zone = R16(d);
            row.kind = R16(d + 22);
            row.fly = R16(d + 24) != 0;
            row.arrive = R16(d + 30);
            row.hide = R16(d + 32);
            row.desc = R16(d + 34);
            for (int k = 0; k < 6; k++) row.there[k] = R16(d + 36 + 2 * k);
            rows.emplace(row.zone, row);
        }
    }
    // the text file (GameData::TextLines: 0xFFFE = a new line)
    if (const u8* narc = ps.romFile("a/0/0/2", n))
    {
        for (QString s : GameData::TextLines(narc, n, TextFile))
        {
            rawText.push_back(s);
            text.push_back(s.replace('\n', ' ').simplified());
        }
    }
    ok = pictures && rows.size() >= 20 && text.size() >= 100;
}

MapDb& Db()
{
    static MapDb db;
    return db;
}

// (RouteDex's friend: it reads the zones, the wild tables and the places walked through)

// ---- emulator thread ------------------------------------------------------------------------
bool MenuTownMap::read(const MenuReader& r)
{
    if (r.asked)   // the game's town map is waiting on us (the Y button, the game's own Bag / Fly)
    {
        if (!TownMap::Usable() || r.d8(TownMapData::OffPart) != 1) return false;   // (the game's own town map)
        const u32 serial = r.d32(TownMapData::OffSerial);
        if (serial != askedSerial)   // a new opening: the page as opened() sets it, in its mode
        {
            askedSerial = serial;
            askedSource = r.d8(TownMapData::OffSource);
            askedModeByte = r.d8(TownMapData::OffMode);
            askedNext = r.d8(TownMapData::OffFly) ? TownMap::Fly : TownMap::Browse;
            askedPending = true;
            startPage(askedNext, true);
        }
        asked = true;
    }
    look = UiLook::For(UiLook::Screen::TownMap, TouchControls::PhoneLayout());
    if (!r.nds || !dexData) return true;   // (nothing to read yet: paint says so)
    RouteDex& rd = *dexData;
    auto* cart = r.nds->NDSCartSlot.GetCart();
    rom = cart ? cart->GetROM() : nullptr;
    romLen = cart ? cart->GetROMLength() : 0;
    const u32 ps = rd.playerState(r.nds);
    const u32 ew = MenuReader::ram(ps) ? r.rd32(ps - 0x114 + 0x1AC) : 0;
    std::vector<u8> fl(FlagBytes, 0);
    const bool gotFlags = MenuReader::ram(ew);
    if (gotFlags) r.read(ew + FlagsAt, fl.data(), FlagBytes);
    std::bitset<2048> caught, seen;
    readDex(r, ew, caught, seen);
    const int season = RouteDex::Season();
    const bool changed = fl != flags || gotFlags != flagsOk || caught != dexCaught || seen != dexSeen || rd.curZone != zoneNow
                         || rd.visited.size() != visitedCount || season != seasonNow || rom != builtRom || rd.riftZone != riftZone;
    if (!changed && built) return true;
    flags = fl; flagsOk = gotFlags; dexCaught = caught; dexSeen = seen; zoneNow = rd.curZone; seasonNow = season;
    riftZone = rd.riftZone;
    visitedCount = rd.visited.size();
    build(rd);
    if (hostNow) hostNow->redraw();
    return true;
}

void MenuTownMap::opened()
{
    // (asked by the game: read() came first and set the opening's mode; else the opener's SetMode)
    if (askedPending) { askedPending = false; startPage(askedNext, true); return; }
    const TownMap::Mode m = g_mode;
    g_mode = TownMap::Browse;
    startPage(m, false);
}

void MenuTownMap::startPage(TownMap::Mode m, bool byGame)
{
    mode = m;
    asked = byGame;
    if (mode == TownMap::Fly && !byGame) g_flyChosen = false;
    zoom = true;                   // (starts zoomed on the places reached: UnovaMap::reachedArea)
    cursor = viewFocus = -1;       // -> where the player is, once the places are known
    built = false;
    listOpen = false;
    message.clear();
    targets.lost();
    pull.reset();
}

void MenuTownMap::refused(int why)
{
    if (why == WhyTownMapFly) message = "You can't fly there now.";
    if (hostNow) hostNow->redraw();
}

void MenuTownMap::pad(MenuHost& h, const MenuPad& p)
{
    hostNow = &h;
    askedPending = false;   // (opened() has run, or the page was up already)
    if (p.start || p.x) { h.close(); return; }
    if (p.b) { back(h); return; }
    if ((p.dx || p.dy) && cursor >= 0) { moveTo(map.step(cursor, p.dx, p.dy, marks(true))); message.clear(); }
    if (p.l || p.r) zoom = !zoom;
    if (p.y && here >= 0 && pickable(here)) { moveTo(here); message.clear(); }
    follow();   // (the controller's place comes into view; a tap leaves the map where it is)
    if (p.a) { if (mode == TownMap::Fly) fly(h); else wild(h); }
    if (p.select && look) turnList();
    else if (p.select && mode != TownMap::Fly) wild(h);
    h.redraw();
}

void MenuTownMap::paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    hostNow = &h;
    askedPending = false;
    dexData = h.routeDex();
    if (look) paintLook(p, c, h, keep);
    else paintToday(p, c, h, keep);
}

// ---- the new look (MenuTownMapLook.h) --------------------------------------------------------------
// The map as it is seen now, what the picked place is, and what the page says
TownMapView MenuTownMap::viewNow(const TownMapLook::Places& at)
{
    TownMapView v;
    v.flying = mode == TownMap::Fly;
    v.closeUp = zoom;
    if (!built || spots.empty() || !map.ok())
    {
        v.said = !dexData ? "No map data (battle_data.tsv)." : built ? "The map isn't in this ROM." : "Reading the map…";
        return v;
    }
    placeCursor();
    const std::vector<UnovaMap::Mark> drawn = marks();
    GameMapView& m = v.map;
    m.map = map.gameMap(drawn);
    m.town = townMark;
    const UnovaMap::Place &focus = map.places()[viewFocus], &picked = map.places()[cursor];
    m.shown = QRect(TownMapLook::ViewAt(at, zoom, QPoint(focus.x, focus.y), QPoint(picked.x, picked.y), map.reachedArea(drawn), pull), at.seen(zoom));
    int been = 0;
    for (size_t i = 0; i < spots.size(); i++)
    {
        const Spot& s = spots[i];
        if (s.name.empty() || !s.visited) continue;
        const UnovaMap::Place& place = map.places()[i];
        been++;
        if (int(i) == cursor) m.picked = int(m.marks.size());
        m.marks.push_back({QPoint(place.x, place.y), place.kind, s.ours, s.canFly, s.rift});
        v.rift = v.rift || s.rift;
        if (s.here) { m.youThere = true; m.you = QPoint(place.x, place.y); }
    }
    v.been = QString("Been to %1 place%2").arg(been).arg(been == 1 ? "" : "s");
    if (here >= 0)
    {
        const QString name = QString::fromStdString(spots[here].name);
        v.youAre = QString("You're %1 %2").arg(name.startsWith("Route") ? "on" : "in", name);
    }
    v.said = !message.isEmpty() ? message : v.flying ? "Fly to where?" : "Look where?";
    const Spot* s = spot();
    if (!s) return v;
    v.name = QString::fromStdString(s->name);
    v.words = s->desc;
    v.canFly = s->canFly;
    v.there = listOf(*s);
    v.shaking = shakingOf(*s);
    v.list = listShown();
    v.can = v.flying ? s->canFly : s->visited && s->hasWild;
    v.wild = !s->visited ? TownMapView::Wild::NotYet : s->hasWild ? TownMapView::Wild::Some : TownMapView::Wild::None;
    v.caught = s->caught;
    v.all = int(s->kinds.size());
    for (int i = 0; i < v.all && i < TownMapLook::Kinds; i++)
    {
        const int status = statusOf(s->kinds[i]);
        v.kinds.push_back({status > 0, status == 2, status ? Db().monIcon({}, s->kinds[i]) : QImage()});
    }
    return v;
}

std::vector<UiPrompt> MenuTownMap::prompts() const
{
    using namespace UiButton;
    const bool flying = mode == TownMap::Fly;
    std::vector<UiPrompt> tips = {{{A}, flying ? "FLY HERE" : "WILD POKÉMON"}};
    const bool list = listShown();
    if (hasList()) tips.push_back({{Select}, list ? "CLOSE LIST" : "WHAT'S HERE"});
    tips.push_back({{L, R}, "ZOOM"});
    if (here >= 0 && pickable(here)) tips.push_back({{Y}, "BACK TO YOU"});
    tips.push_back({{B}, flying && !list ? "CANCEL" : "BACK"});
    return tips;
}

void MenuTownMap::paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    UiPage page(p, c.room(UiPage::Low), *look, h.theme().rosa, targets, keep);
    const TownMapLook::Places at(page.high());
    const TownMapView v = viewNow(at);
    const QRectF onWindow = page.toWindow(at.map);
    map.placed(onWindow, v.map.shown);
    TownMapLook::Paint(page, *look, v, UiPrompts([&](int a) { return h.controlHint(a); }, prompts()));
    if (!keep) return;
    Hits H;
    H.panel = targets.rect("townmap.window");
    H.close = targets.rect("townmap.back");
    H.map = onWindow;
    H.wild = targets.rect("townmap.wild");
    H.fly = targets.rect("townmap.fly");
    H.zoom = targets.rect("townmap.zoom");
    H.reach = page.unit() * (c.phone ? 52 : 28);
    hits = H;
}

// ---- touch ------------------------------------------------------------------------------------------
QString MenuTownMap::tappedToday(QPointF from, QPointF to) const
{
    const Hits& H = hits;
    auto same = [&](const QRectF& r) { return !r.isEmpty() && r.contains(from) && r.contains(to); };
    if (same(H.close)) return "townmap.back";
    if (same(H.wild)) return "townmap.wild";
    if (same(H.fly)) return "townmap.fly";
    if (same(H.zoom)) return "townmap.zoom";
    if (H.map.contains(from) && H.map.contains(to)) return "townmap.map";
    return !H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to) ? "townmap.away" : QString();
}

QString MenuTownMap::tappedInLook(QPointF from, QPointF to)
{
    const bool beside = targets.at(from).isEmpty() && targets.at(to).isEmpty();
    const QString tapped = targets.lift(to);
    return beside ? "townmap.away" : tapped;
}

void MenuTownMap::press(MenuHost& h, QPointF at)
{
    targets.press(at);
    if (!look) return;
    if (targets.pressed() == "townmap.map") pull.press(at, hits.map, map.shown().toRect());
    h.redraw();
}

void MenuTownMap::drag(MenuHost& h, QPointF, QPointF to)
{
    targets.drag(to);
    if (!pull.drag(to)) return;
    targets.lost();   // (the map follows the finger: no tap)
    h.redraw();
}

void MenuTownMap::lift(MenuHost& h, QPointF from, QPointF to)
{
    hostNow = &h;
    if (pull.lift(to)) { targets.lost(); h.redraw(); return; }
    const QString name = look ? tappedInLook(from, to) : tappedToday(from, to);
    // (a map that is all in view, or that a button moved meanwhile, didn't follow the finger: still no tap)
    if (look && name == "townmap.map" && TownMapLook::MapPull::swiped(from, to, hits.map)) { h.redraw(); return; }
    if (!name.isEmpty()) tap(h, name, to);
}

void MenuTownMap::tap(MenuHost& h, const QString& name, QPointF at)
{
    if (name == "townmap.close" || name == "townmap.away") { h.close(); return; }
    if (name == "townmap.back") { back(h); return; }
    if (name == "townmap.list") turnList();
    else if (name == "townmap.wild") wild(h);
    else if (name == "townmap.fly") fly(h);
    else if (name == "townmap.zoom") { zoom = !zoom; follow(); }
    else if (name == "townmap.map")
    {
        const int place = placeNear(at, std::max<qreal>(hits.reach, map.scale() * 6));
        if (place < 0) return;
        pull.tapped();
        if (place != cursor) { moveTo(place); message.clear(); }
        else if (mode == TownMap::Fly) fly(h);   // (a second tap chooses it)
    }
    else return;
    h.redraw();
}

void MenuTownMap::wheel(MenuHost& h, int steps)
{
    if (steps) { zoom = steps < 0; follow(); }
    h.redraw();
}

bool MenuTownMap::key(MenuHost& h, int qtKey, const QString&)
{
    if (qtKey == Qt::Key_Escape) { back(h); return true; }
    if (qtKey == Qt::Key_Plus || qtKey == Qt::Key_Equal) { zoom = true; follow(); h.redraw(); return true; }
    if (qtKey == Qt::Key_Minus) { zoom = false; follow(); h.redraw(); return true; }
    return false;
}

// ---- control port ---------------------------------------------------------------------------
QJsonObject MenuTownMap::state() const
{
    QJsonObject o;
    o["mode"] = mode == TownMap::Fly ? "fly" : "browse";
    o["asked"] = asked;   // the game's town map waits on this page (the Y button, the game's own Bag / Fly)
    o["asked_source"] = askedSource == 1 ? "app" : "";   // (the field menu's app call: the only way in)
    o["asked_mode"] = askedModeByte;
    o["asked_serial"] = int(askedSerial);
    o["built"] = built;
    o["map_ok"] = map.ok();
    o["text_lines"] = int(Db().text.size());
    o["flags_ok"] = flagsOk;
    o["zoom"] = zoom;
    o["zone"] = zoneNow;
    o["rift_zone"] = riftZone;   // where today's Rift is open (RouteDex::riftZone), -1: nowhere
    o["cursor"] = cursor;
    o["here"] = here;
    o["panel"] = RectJson(hits.panel);
    o["close"] = RectJson(look ? targets.rect("townmap.close") : hits.close);
    o["map_rect"] = RectJson(hits.map);
    o["wild_rect"] = RectJson(hits.wild);
    o["fly_rect"] = RectJson(hits.fly);
    o["zoom_rect"] = RectJson(hits.zoom);
    // the fog / the start zoom (map pixels): how close the view is (1 = the whole region), what
    // it shows, the reached places' area it fits; per place `shown` = drawn (reached)
    o["map_zoom"] = map.zoom();
    const QRectF sh = map.shown(), ar = map.reachedArea(marks());
    o["map_shown"] = QJsonArray{sh.x(), sh.y(), sh.width(), sh.height()};
    o["reached_area"] = QJsonArray{ar.x(), ar.y(), ar.width(), ar.height()};
    o["fog"] = true;
    o["message"] = message;
    o["look"] = look != nullptr;
    o["list"] = listShown();
    o["list_rect"] = RectJson(look ? targets.rect("townmap.list") : QRectF());
    o["held"] = targets.pressed();
    o["back"] = RectJson(look ? targets.rect("townmap.back") : hits.close);
    o["fly_chosen"] = g_flyChosen ? QString::fromStdString(g_fly.name) : QString();
    QJsonArray places;
    for (size_t i = 0; i < spots.size(); i++)
    {
        const Spot& s = spots[i];
        if (s.name.empty()) continue;
        places.append(spotJson(int(i), s));
    }
    o["places"] = places;
    if (cursor >= 0 && cursor < int(spots.size())) o["place"] = spotJson(cursor, spots[cursor]);
    return o;
}

QString MenuTownMap::act(MenuHost& h, const QJsonObject& a)
{
    const QString what = a["act"].toString();
    if (what == "townmap_screen") { g_wanted = a["on"].toBool(true); return {}; }
    if (what == "place")   // the cursor onto a place (by name or index)
    {
        int at = a["i"].toInt(-1);
        const std::string name = a["name"].toString().toStdString();
        if (!name.empty()) for (size_t i = 0; i < spots.size(); i++) if (spots[i].name == name) at = int(i);
        if (at < 0 || at >= int(spots.size()) || spots[at].name.empty()) return "no such place";
        if (!pickable(at)) return "that place can't be picked now";
        moveTo(at);
        follow();
        message.clear();
    }
    else if (what == "zoom") { zoom = a["on"].toBool(!zoom); follow(); }
    else if (what == "list" && look) turnList();
    else if (what == "wild") { if (!wild(h)) return message; }
    else if (what == "fly") { if (!fly(h)) return message; }
    else return "unknown act (place, zoom, list, wild, fly, close, townmap_screen)";
    h.redraw();
    return {};
}

// Caught / seen for every species (as MenuRouteDex::readDex): our save block's record 1 when
// it is loaded (the mailbox "IRONSAVE": state, block (src/mailboxes/IRONSAVE.json); records from +40, record 1
// = caught + four seen arrays of 256 bytes), else the game's arrays (the event work + 0x1500:
// +8 caught, four seen arrays, 84 bytes each)
void MenuTownMap::readDex(const MenuReader& r, u32 ew, std::bitset<2048>& caught, std::bitset<2048>& seen)
{
    auto live = [&](u32 a) { return MenuReader::ram(a) && r.rd32(a) == IronMailbox::Save::MagicA && r.rd32(a + 4) == IronMailbox::Save::MagicB && r.rd32(a + IronMailbox::Save::OffState) != 0; };
    if (!live(saveBox))
    {
        saveBox = 0;
        if (--saveScan <= 0)
        {
            saveScan = 120;
            const u32 size = r.nds->MainRAMMask + 1;
            for (u32 o = 0; o + IronMailbox::Save::Size <= size; o += 4)
                if (r.nds->MainRAM[o] == 'I' && live(0x02000000 + o)) { saveBox = 0x02000000 + o; break; }
        }
    }
    if (saveBox)
    {
        const u32 block = r.rd32(saveBox + IronMailbox::Save::OffBlock), used = MenuReader::ram(block) ? r.rd32(block + 0x14) : 0;
        for (u32 at = 40; used <= 0x10000 && at + 8 <= used;)
        {
            const u32 id = r.rd16(block + at), len = r.rd32(block + at + 4);
            if (id == 1 && len >= 5 * 256)
            {
                u8 rec[5 * 256];
                r.read(block + at + 8, rec, sizeof rec);
                for (int bit = 0; bit < 2047; bit++)
                {
                    if (rec[bit >> 3] >> (bit & 7) & 1) caught[bit + 1] = true;
                    for (int k = 1; k <= 4; k++) if (rec[k * 256 + (bit >> 3)] >> (bit & 7) & 1) seen[bit + 1] = true;
                }
                return;
            }
            at += 8 + ((len + 3) & ~3u);
        }
    }
    if (!MenuReader::ram(ew)) return;
    const u32 dex = ew + 0x1500;
    static const u32 SeenAt[4] = {0x5C, 0x104, 0xB0, 0x158};
    for (u32 b = 0; b < 84; b++)
    {
        const u8 cb = r.rd8(dex + 8 + b);
        u8 sb = 0;
        for (u32 at : SeenAt) sb |= r.rd8(dex + at + b);
        for (int k = 0; k < 8; k++)
        {
            if (cb >> k & 1) caught[b * 8 + k + 1] = true;
            if (sb >> k & 1) seen[b * 8 + k + 1] = true;
        }
    }
}

void MenuTownMap::build(RouteDex& rd)
{
    builtRom = rom;
    MapDb& db = Db();
    db.load(rom, romLen);
    if (rom) map.load(rom, romLen);
    townMark = QImage();
    for (size_t i = 0; i < map.places().size() && townMark.isNull(); i++)
        if (map.places()[i].kind == UnovaMap::Town) townMark = map.markOf(int(i));
    rd.addOurPlaces(map);
    spots.assign(map.places().size(), Spot());
    here = -1;
    std::vector<std::string> names(spots.size());
    std::vector<bool> game(spots.size(), false);
    for (size_t i = 0; i < spots.size(); i++)
    {
        Spot& s = spots[i];
        const UnovaMap::Place& pl = map.places()[i];
        s.zone = pl.zone;
        s.kind = pl.kind;
        s.ours = pl.ours;
        auto z = rd.zones.find(pl.zone);
        if (z == rd.zones.end()) continue;   // (the name stays empty: not shown)
        auto rw = db.rows.find(pl.zone);
        const Row* row = !pl.ours && rw != db.rows.end() ? &rw->second : nullptr;
        if (row)
        {
            // a hidden place shows once its flag is set; a place the game hides by its own
            // check (a "flag" of 0xF000+: Unity Tower ...) once the player has arrived there
            const bool special = row->hide != NoLine && row->hide >= 0xF000;
            if (special && !(row->arrive != NoLine && flag(row->arrive))) continue;
            if (row->kind == UnovaMap::Hidden && !special && !flag(row->hide)) continue;
            s.row = row->row;
            s.desc = db.line(row->desc);
            for (int k : row->there)
                if (k != NoLine && !db.line(k).isEmpty()) s.there.push_back(db.line(k));
            s.flyPoint = row->fly;
            s.canFly = row->fly && row->arrive != NoLine && flag(row->arrive);
        }
        else if (pl.kind == UnovaMap::Hidden) continue;
        else if (pl.ours) s.desc = "A wild place found only in Duotone. Its Pokémon change with every visit.";
        s.name = z->second.name;
        // the game's own record of it (the arrive flag; a trainer of the place beaten): the
        // fog of war's rule is RouteDex::reached below, shared with the route Pokedex and the
        // Pokedex's Area tab
        names[i] = s.name;
        game[i] = rd.gameRecord(row && row->arrive != NoLine ? row->arrive : 0, s.name, flags);
        wildOf(rd, s);
    }
    const std::vector<bool> reached = rd.reached(map, names, game, lastHere, here);
    visitedCount = rd.visitedCount();
    const auto rift = rd.zones.find(riftZone);
    for (size_t i = 0; i < spots.size(); i++)
    {
        spots[i].visited = reached[i];
        spots[i].here = int(i) == here;
        spots[i].rift = rift != rd.zones.end() && !spots[i].name.empty() && spots[i].name == rift->second.name;
    }
    built = true;
}

// A place's wild Pokemon this season (every zone of that name; the shaking grass's only once
// every overworld trainer of the place is beaten: RouteDex::revealed)
void MenuTownMap::wildOf(RouteDex& rd, Spot& s) const
{
    auto pf = rd.placeFiles.find(s.name);
    if (pf == rd.placeFiles.end()) return;
    for (int id : rd.trainersOf(s.name)) if (!flag(0x5F0 + id)) s.trainersLeft++;
    const bool revealed = rd.revealed(s.name, flags);
    bool shaking = false;
    for (int f : pf->second)
        for (const RouteDex::Entry& e : rd.entriesFor(f))
        {
            s.hasWild = true;
            if (e.method == 2) { shaking = true; if (!revealed) continue; }
            if (std::find(s.kinds.begin(), s.kinds.end(), e.species) == s.kinds.end()) s.kinds.push_back(e.species);
        }
    s.locked = shaking && !revealed;
    for (int sp : s.kinds) if (statusOf(sp) == 2) s.caught++;
}

// ---- the model's helpers -----------------------------------------------------------------------
// (choosing where to fly: only the places that can be flown to are picked)
bool MenuTownMap::pickable(int i) const
{
    if (i < 0 || i >= int(spots.size()) || spots[i].name.empty() || !spots[i].visited) return false;
    return mode != TownMap::Fly || spots[i].canFly || !anyFly();
}

bool MenuTownMap::anyFly() const
{
    for (const Spot& s : spots) if (!s.name.empty() && s.canFly) return true;
    return false;
}

// before the page is drawn: the cursor on a place that can be picked, the close-up on one
void MenuTownMap::placeCursor()
{
    if (cursor < 0 || cursor >= int(spots.size()) || !pickable(cursor))
    {
        moveTo(here >= 0 && pickable(here) ? here : firstPickable());
        follow();
    }
    if (viewFocus < 0 || viewFocus >= int(spots.size())) viewFocus = cursor;
}

int MenuTownMap::firstPickable() const
{
    for (size_t i = 0; i < spots.size(); i++) if (pickable(int(i))) return int(i);
    return 0;
}

// `forStep`: what the cursor may land on (in Fly mode the others are left out)
std::vector<UnovaMap::Mark> MenuTownMap::marks(bool forStep) const
{
    std::vector<UnovaMap::Mark> m(spots.size());
    for (size_t i = 0; i < spots.size(); i++)
    {
        // (a place not reached yet isn't drawn at all: no spot, no name, no road)
        m[i].hidden = spots[i].name.empty() || !spots[i].visited || (forStep && !pickable(int(i)));
        m[i].seen = spots[i].visited;
        m[i].here = spots[i].here;
        if (spots[i].rift) m[i].rift = Violet;
        if (spots[i].ours) m[i].dungeon = PlaceBanner::DungeonAccent(spots[i].zone);
    }
    return m;
}

int MenuTownMap::placeNear(QPointF at, qreal reach) const
{
    int best = -1;
    qreal bestD = reach * reach;
    for (size_t i = 0; i < spots.size(); i++)
    {
        if (!pickable(int(i))) continue;
        const QPointF d = map.placePoint(int(i)) - at;
        const qreal dd = d.x() * d.x() + d.y() * d.y();
        if (dd <= bestD) { bestD = dd; best = int(i); }
    }
    return best;
}

// Another place: its card shows its wild Pokemon first
void MenuTownMap::moveTo(int place)
{
    if (place != cursor) listOpen = false;
    cursor = place;
}

// B, Esc and the back sign: what the card has turned to goes first, then the page
void MenuTownMap::back(MenuHost& h)
{
    if (!listShown()) { h.close(); return; }
    listOpen = false;
    h.redraw();
}

// What is at the place on the card, or its wild Pokemon again
void MenuTownMap::turnList()
{
    if (!hasList()) { message = "Nothing to list here."; return; }
    listOpen = !listOpen;
    message.clear();
}

QStringList MenuTownMap::listOf(const Spot& s)
{
    QStringList lines;
    if (s.ours) lines << kindName(s);
    if (s.rift) lines << "Today's Rift";
    for (const QString& line : s.there) lines << line;
    return lines;
}

QString MenuTownMap::shakingOf(const Spot& s)
{
    return s.visited && s.locked ? QString("Shaking grass: beat %1 more Trainer%2").arg(s.trainersLeft).arg(s.trainersLeft == 1 ? "" : "s") : QString();
}

// "Wild Pokemon here": the route Pokedex's panel for this place, over this page
bool MenuTownMap::wild(MenuHost& h)
{
    const Spot* s = spot();
    if (!s) return false;
    const QString n = QString::fromStdString(s->name);
    if (!s->visited) { message = QString("You haven't been to %1 yet.").arg(n); return false; }
    if (!s->hasWild) { message = QString("No wild Pokémon live in %1.").arg(n); return false; }
    TownMap::AskRouteDexPlace(s->name);
    if (!h.openOver(40)) { TownMap::TakeRouteDexPlace(); message = "The Route Pokédex can't open now."; return false; }
    message.clear();
    return true;
}

// Fly mode: this place is the choice; the page closes
bool MenuTownMap::fly(MenuHost& h)
{
    const Spot* s = spot();
    if (!s || mode != TownMap::Fly) { message = "Fly isn't being used."; return false; }
    if (!s->canFly) { message = QString("You can't fly to %1.").arg(QString::fromStdString(s->name)); return false; }
    if (asked)   // the game's town map is waiting: its own "fly there" result for this row
    {
        if (s->row < 0) { message = QString("You can't fly to %1.").arg(QString::fromStdString(s->name)); return false; }
        h.answer(CmdTownMapFly, u32(s->row));
        return true;
    }
    g_fly.zone = s->zone;
    g_fly.row = s->row;
    g_fly.name = s->name;
    g_flyChosen = true;
    h.close();
    return true;
}

QJsonObject MenuTownMap::spotJson(int i, const Spot& s) const
{
    const QPointF at = map.placePoint(i);
    QJsonArray there, kinds;
    for (const QString& l : s.there) there.append(l);
    QStringList lines = listOf(s);
    if (const QString shaking = shakingOf(s); !shaking.isEmpty()) lines << shaking;
    for (int sp : s.kinds) kinds.append(sp);
    return QJsonObject{{"i", i}, {"name", QString::fromStdString(s.name)}, {"zone", s.zone}, {"row", s.row}, {"kind", s.kind},
                       {"ours", s.ours}, {"desc", s.desc}, {"there", there}, {"lines", QJsonArray::fromStringList(lines)}, {"visited", s.visited}, {"here", s.here}, {"rift", s.rift},
                       {"fly_point", s.flyPoint}, {"fly", s.canFly}, {"wild", s.hasWild}, {"locked", s.locked}, {"kinds", kinds},
                       {"caught", s.caught}, {"trainers_left", s.trainersLeft}, {"pickable", pickable(i)},
                       {"at", QJsonArray{int(at.x()), int(at.y())}}, {"shown", s.visited},
                       {"dungeon_mark", s.visited && s.ours && PlaceBanner::DungeonAccent(s.zone).isValid()},
                       {"map_xy", QJsonArray{map.places()[i].x, map.places()[i].y}}};
}

QString MenuTownMap::kindName(const Spot& s)
{
    const QString n = QString::fromStdString(s.name);
    if (s.ours) return "Dungeon";
    if (s.kind == UnovaMap::Route) return n.contains("Bridge") ? "Bridge" : "Route";
    if (s.kind == UnovaMap::Town) return n.contains("City") ? "City" : "Town";
    if (n.contains("Ranch")) return "Ranch";
    if (n.contains("Cave") || n.contains("Tunnel")) return "Cave";
    if (n.contains("Forest") || n.contains("Woods")) return "Forest";
    return "Place";
}
}  // namespace TownMapScreen

using TownMapScreen::MenuTownMap;
DUO_MENU_SCREEN(TownMap::ScreenId, "townmap", MenuTownMap);
