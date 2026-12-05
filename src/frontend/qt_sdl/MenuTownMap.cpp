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
#include "MenuTownMap.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <vector>

#include <QFile>
#include <QJsonArray>
#include <QPainterPath>

#include "MenuIcons.h"
#include "MenuScreens.h"
#include "NDS.h"
#include "PanelStyle.h"
#include "PlaceBanner.h"
#include "PokeSprite.h"
#include "RouteDex.h"
#include "UnovaMap.h"

using namespace melonDS;
using namespace MenuStyle;
using PanelStyle::Duo::Amber;
using PanelStyle::Duo::Green;


namespace
{
bool g_wanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_TOWNMAP");
TownMap::Mode g_mode = TownMap::Browse;
TownMap::FlyChoice g_fly;
bool g_flyChosen = false;
std::string g_dexPlace;

// Asked by the game (gadget_screens.h): the commands / refusals (append-only)
const u16 CmdTownMapFly = 41;      // args[0] = the row (a/0/8/5 #0)
const int WhyTownMapFly = 40;      // not a fly point reached / this opening can't fly
const int AskedPart = 0, AskedFly = 1, AskedSource = 2, AskedMode = 3, AskedSerial = 0xC;   // TownMapData

const int TextFile = 377;         // system text: the Town Map's descriptions
const int FlagBytes = 0x180;      // the event flags read (3,072 flags: the arrive flags are 2463-2530)
const u32 FlagsAt = 0x35E;        // in the event work
const int NoLine = 0xFFFF;

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t, a.blueF() + (b.blueF() - a.blueF()) * t);
}
u16 R16(const u8* p) { return u16(p[0] | p[1] << 8); }
// The legend's dungeon: a diamond in the dungeons' colours (Woods Green / Grotto Pink) in a thin ring
void DungeonKey(QPainter& p, QPointF at, qreal r, const QColor& edge)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(Green, std::max<qreal>(1, r * 0.22)));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(at, r * 1.05, r * 1.05);
    QPainterPath d;
    const qreal k = r * 0.62;
    d.moveTo(at.x(), at.y() - k); d.lineTo(at.x() + k, at.y()); d.lineTo(at.x(), at.y() + k); d.lineTo(at.x() - k, at.y());
    d.closeSubpath();
    p.setPen(QPen(edge, std::max<qreal>(1, r * 0.15)));
    p.setBrush(Green);
    p.drawPath(d);
    p.restore();
}

// One row of the Town Map's table
struct Row
{
    int row = -1, zone = 0, kind = 0;
    bool fly = false;
    int arrive = NoLine, hide = NoLine;
    int desc = NoLine;
    int there[6] = {NoLine, NoLine, NoLine, NoLine, NoLine, NoLine};
};

// What the ROM holds for the page (read once per ROM)
struct MapDb
{
    const u8* rom = nullptr;
    std::map<int, Row> rows;        // by the table's zone (the first row of a zone stays)
    std::vector<QString> text;      // the Town Map's text, lines joined with spaces
    std::vector<QString> rawText;   // ... as the game breaks them
    std::string dir;
    std::map<int, QImage> monIcons;
    bool ok = false;                // the table, the text and the map's pictures are in this ROM

    void load(const u8* r, u32 len)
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
        // the text file (tools/data/text.py: per line an XOR key that turns; 0xFFFE = a new line)
        if (const u8* narc = ps.romFile("a/0/0/2", n))
        {
            const std::vector<u8> t = PokeSprite::NarcMember(narc, n, TextFile);
            if (t.size() > 16)
            {
                auto u16at = [&](size_t o) { return o + 1 < t.size() ? u16(t[o] | t[o + 1] << 8) : u16(0); };
                auto u32at = [&](size_t o) { return u32(u16at(o)) | u32(u16at(o + 2)) << 16; };
                const int lines = u16at(2);
                const size_t base = u32at(12);
                for (int i = 0; i < lines && i < 4096; i++)
                {
                    const size_t off = base + u32at(base + 4 + 8 * i);
                    const int units = u16at(base + 4 + 8 * i + 4);
                    u16 key = u16(0x7C89 + i * 0x2983);
                    std::vector<u16> u;
                    for (int k = 0; k < units && off + 2 * k + 1 < t.size(); k++)
                    {
                        u.push_back(u16at(off + 2 * k) ^ key);
                        key = u16(key << 3 | key >> 13);
                    }
                    QString s;
                    for (size_t k = 0; k < u.size() && u[k] != 0xFFFF; k++)
                    {
                        // a control code: 0xF000, its kind, the count of its values, the values
                        if (u[k] == 0xF000) { k += 2 + (k + 2 < u.size() ? u[k + 2] : 0); continue; }
                        s += u[k] == 0xFFFE ? QChar('\n') : QChar(u[k]);
                    }
                    rawText.push_back(s);
                    text.push_back(s.replace('\n', ' ').simplified());
                }
            }
        }
        ok = pictures && rows.size() >= 20 && text.size() >= 100;
    }
    QString line(int i) const { return i >= 0 && i < int(text.size()) ? text[i] : QString(); }

    // the PC icon's first frame (<ROM dir>/icons)
    const QImage& monIcon(const std::string& romDir, int sp)
    {
        if (romDir != dir) { dir = romDir; monIcons.clear(); }
        auto it = monIcons.find(sp);
        if (it == monIcons.end())
        {
            QImage img(QString::fromStdString(dir) + QString("/icons/%1.png").arg(sp));
            if (!img.isNull() && img.height() >= 64) img = img.copy(0, 0, img.width(), img.height() / 2);
            it = monIcons.emplace(sp, img).first;
        }
        return it->second;
    }
};
MapDb& Db()
{
    static MapDb db;
    return db;
}
}  // namespace

namespace TownMap
{
bool Wanted() { return g_wanted; }
void SetWanted(bool on) { g_wanted = on; }
void NoteRom(const u8* rom, u32 len) { Db().load(rom, len); }
bool Usable() { return g_wanted && Db().ok; }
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

// (RouteDex's friend: it reads the zones, the wild tables and the places walked through)
class MenuTownMap : public MenuScreen
{
    struct Spot   // a place of the map (one per UnovaMap place)
    {
        std::string name;                 // empty = not shown
        int zone = 0, row = -1, kind = 0;
        bool ours = false;
        QString desc;
        std::vector<QString> there;       // what is there (the game's lines)
        bool visited = false, here = false;
        bool flyPoint = false;            // the table says it can be flown to
        bool canFly = false;              // ... and the player has arrived there
        bool hasWild = false, locked = false;   // locked: its shaking grass is still hidden
        std::vector<int> kinds;           // the species the player may know of
        int caught = 0, trainersLeft = 0;
    };

public:
    // ---- emulator thread ------------------------------------------------------------------------
    bool read(const MenuReader& r) override
    {
        if (r.asked)   // the game's town map is waiting on us (the Y button, the game's own Bag / Fly)
        {
            if (!TownMap::Usable() || r.d8(AskedPart) != 1) return false;   // (the game's own town map)
            const u32 serial = r.d32(AskedSerial);
            if (serial != askedSerial)   // a new opening: the page as opened() sets it, in its mode
            {
                askedSerial = serial;
                askedSource = r.d8(AskedSource);
                askedModeByte = r.d8(AskedMode);
                askedNext = r.d8(AskedFly) ? TownMap::Fly : TownMap::Browse;
                askedPending = true;
                startPage(askedNext, true);
            }
            asked = true;
        }
        if (!r.nds || !dexData) return true;   // (nothing to read yet: paint says so)
        RouteDex& rd = *dexData;
        if (auto* cart = r.nds->NDSCartSlot.GetCart())
        {
            rom = cart->GetROM();
            romLen = cart->GetROMLength();
        }
        const u32 ps = rd.playerState(r.nds);
        const u32 ew = MenuReader::ram(ps) ? r.rd32(ps - 0x114 + 0x1AC) : 0;
        std::vector<u8> fl(FlagBytes, 0);
        const bool gotFlags = MenuReader::ram(ew);
        if (gotFlags) r.read(ew + FlagsAt, fl.data(), FlagBytes);
        std::bitset<2048> caught, seen;
        readDex(r, ew, caught, seen);
        const int season = RouteDex::Season();
        const bool changed = fl != flags || gotFlags != flagsOk || caught != dexCaught || seen != dexSeen || rd.curZone != zoneNow
                             || rd.visited.size() != visitedCount || season != seasonNow || rom != builtRom;
        if (!changed && built) return true;
        flags = fl; flagsOk = gotFlags; dexCaught = caught; dexSeen = seen; zoneNow = rd.curZone; seasonNow = season;
        visitedCount = rd.visited.size();
        build(rd);
        if (hostNow) hostNow->redraw();
        return true;
    }

    void opened() override
    {
        // (asked by the game: read() came first and set the opening's mode; else the opener's SetMode)
        if (askedPending) { askedPending = false; startPage(askedNext, true); return; }
        const TownMap::Mode m = g_mode;
        g_mode = TownMap::Browse;
        startPage(m, false);
    }
    void startPage(TownMap::Mode m, bool byGame)
    {
        mode = m;
        asked = byGame;
        if (mode == TownMap::Fly && !byGame) g_flyChosen = false;
        zoom = true;                   // (starts zoomed on the places reached: UnovaMap::reachedArea)
        cursor = viewFocus = -1;       // -> where the player is, once the places are known
        built = false;
        message.clear();
    }

    void refused(int why) override
    {
        if (why == WhyTownMapFly) message = "You can't fly there now.";
        if (hostNow) hostNow->redraw();
    }

    void pad(MenuHost& h, const MenuPad& p) override
    {
        hostNow = &h;
        askedPending = false;   // (opened() has run, or the page was up already)
        if (p.start || p.x || p.b) { h.close(); return; }
        if ((p.dx || p.dy) && cursor >= 0) { cursor = map.step(cursor, p.dx, p.dy, marks(true)); message.clear(); }
        if (p.l || p.r) zoom = !zoom;
        if (p.y && here >= 0 && pickable(here)) { cursor = here; message.clear(); }
        viewFocus = cursor;   // (the close-up follows the controller; a tap leaves the map where it is)
        if (p.a) { if (mode == TownMap::Fly) fly(h); else wild(h); }
        if (p.select && mode != TownMap::Fly) wild(h);
        h.redraw();
    }

    // ---- GUI thread -----------------------------------------------------------------------------
    qreal ex = 0;   // units of height past the 576 design (Canvas::extraH), from the last paint
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        hostNow = &h;
        askedPending = false;
        dexData = h.routeDex();
        const Theme& t = h.theme();
        p.setRenderHint(QPainter::Antialiasing);
        MenuStyle::Dim(p, QRectF(0, 0, p.device()->width(), p.device()->height()));
        Hits H;
        const qreal pw = c.phone ? c.safe.width() : c.u(984), ph = c.u(536 + c.extraH());   // (a phone: the safe rect, clear of the cutout and corners)
        ex = c.extraH();   // (a taller area: the panel and its map / lists grow, the strip stays on the bottom)
        H.panel = QRectF(c.area.center().x() - pw / 2, c.area.center().y() - ph / 2, pw, ph);
        MenuStyle::Panel(p, c, H.panel, t);
        if (!built || spots.empty() || !map.ok())
        {
            Font(p, c, 16);
            Text(p, H.panel, Qt::AlignCenter, !dexData ? "No map data (battle_data.tsv)." : built ? "The map isn't in this ROM." : "Reading the map…", t.textDim);
            closeButton(p, c, t, H);
            if (keep) hits = H;
            return;
        }
        if (cursor < 0 || cursor >= int(spots.size()) || !pickable(cursor))
        {
            cursor = here >= 0 && pickable(here) ? here : firstPickable();
            viewFocus = cursor;
        }
        if (viewFocus < 0 || viewFocus >= int(spots.size())) viewFocus = cursor;
        paintPage(p, c, t, h, H);
        if (keep) hits = H;
    }

    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        hostNow = &h;
        const Hits& H = hits;
        auto same = [&](const QRectF& r) { return !r.isEmpty() && r.contains(from) && r.contains(to); };
        if (same(H.close)) { h.close(); return; }
        if (same(H.wild)) { wild(h); h.redraw(); return; }
        if (same(H.fly)) { fly(h); h.redraw(); return; }
        if (same(H.zoom)) { zoom = !zoom; viewFocus = cursor; h.redraw(); return; }
        if (H.map.contains(from) && H.map.contains(to))
        {
            const int at = placeNear(to, std::max<qreal>(H.reach, map.scale() * 6));
            if (at >= 0)
            {
                if (at != cursor) { cursor = at; message.clear(); }
                else if (mode == TownMap::Fly) fly(h);   // (a second tap chooses it)
                h.redraw();
            }
            return;
        }
        if (!H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to)) h.close();
    }

    void wheel(MenuHost& h, int steps) override
    {
        if (steps) { zoom = steps < 0; viewFocus = cursor; }
        h.redraw();
    }

    bool key(MenuHost& h, int qtKey, const QString&) override
    {
        if (qtKey == Qt::Key_Escape) { h.close(); return true; }
        if (qtKey == Qt::Key_Plus || qtKey == Qt::Key_Equal) { zoom = true; viewFocus = cursor; h.redraw(); return true; }
        if (qtKey == Qt::Key_Minus) { zoom = false; viewFocus = cursor; h.redraw(); return true; }
        return false;
    }

    // ---- control port ---------------------------------------------------------------------------
    QJsonObject state() const override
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
        o["cursor"] = cursor;
        o["here"] = here;
        o["panel"] = RectJson(hits.panel);
        o["close"] = RectJson(hits.close);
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

    QString act(MenuHost& h, const QJsonObject& a) override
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
            cursor = viewFocus = at;
            message.clear();
        }
        else if (what == "zoom") { zoom = a["on"].toBool(!zoom); viewFocus = cursor; }
        else if (what == "wild") { if (!wild(h)) return message; }
        else if (what == "fly") { if (!fly(h)) return message; }
        else return "unknown act (place, zoom, wild, fly, close, townmap_screen)";
        h.redraw();
        return {};
    }

private:
    struct Hits
    {
        QRectF panel, close, map, wild, fly, zoom;
        qreal reach = 12;
    };

    // ---- reading ---------------------------------------------------------------------------------
    bool flag(int f) const { return f >= 0 && f / 8 < int(flags.size()) && (flags[f / 8] >> (f & 7) & 1); }

    // Caught / seen for every species (as MenuRouteDex::readDex): our save block's record 1 when
    // it is loaded (the mailbox "IRONSAVE": +8 state, +0x30 the block; records from +40, record 1
    // = caught + four seen arrays of 256 bytes), else the game's arrays (the event work + 0x1500:
    // +8 caught, four seen arrays, 84 bytes each)
    void readDex(const MenuReader& r, u32 ew, std::bitset<2048>& caught, std::bitset<2048>& seen)
    {
        auto live = [&](u32 a) { return MenuReader::ram(a) && r.rd32(a) == 0x4E4F5249 && r.rd32(a + 4) == 0x45564153 && r.rd32(a + 8) != 0; };
        if (!live(saveBox))
        {
            saveBox = 0;
            if (--saveScan <= 0)
            {
                saveScan = 120;
                const u32 size = r.nds->MainRAMMask + 1;
                for (u32 o = 0; o + 0x60 <= size; o += 4)
                    if (r.nds->MainRAM[o] == 'I' && live(0x02000000 + o)) { saveBox = 0x02000000 + o; break; }
            }
        }
        if (saveBox)
        {
            const u32 block = r.rd32(saveBox + 0x30), used = MenuReader::ram(block) ? r.rd32(block + 0x14) : 0;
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

    void build(RouteDex& rd)
    {
        builtRom = rom;
        MapDb& db = Db();
        db.load(rom, romLen);
        if (rom) map.load(rom, romLen);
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
            const bool arrived = row && row->arrive != NoLine && flag(row->arrive);
            bool beat = false;
            for (int id : rd.trainersOf(s.name)) if (flag(0x5F0 + id)) beat = true;
            names[i] = s.name;
            game[i] = arrived || beat;
            wildOf(rd, s);
        }
        const std::vector<bool> reached = rd.reached(map, names, game, lastHere, here);
        visitedCount = rd.visitedCount();
        for (size_t i = 0; i < spots.size(); i++)
        {
            spots[i].visited = reached[i];
            spots[i].here = int(i) == here;
        }
        built = true;
    }

    // A place's wild Pokemon this season (every zone of that name; the shaking grass's only once
    // every overworld trainer of the place is beaten: trainer flag 0x5F0 + id)
    void wildOf(RouteDex& rd, Spot& s) const
    {
        auto pf = rd.placeFiles.find(s.name);
        if (pf == rd.placeFiles.end()) return;
        for (int id : rd.trainersOf(s.name)) if (!flag(0x5F0 + id)) s.trainersLeft++;
        bool shaking = false;
        for (int f : pf->second)
            for (const RouteDex::Entry& e : rd.entriesFor(f))
            {
                s.hasWild = true;
                if (e.method == 2) { shaking = true; if (s.trainersLeft > 0) continue; }
                if (std::find(s.kinds.begin(), s.kinds.end(), e.species) == s.kinds.end()) s.kinds.push_back(e.species);
            }
        s.locked = shaking && s.trainersLeft > 0;
        for (int sp : s.kinds) if (statusOf(sp) == 2) s.caught++;
    }
    // 2 caught, 1 seen, 0 not seen
    int statusOf(int sp) const { return sp <= 0 || sp >= 2048 ? 0 : dexCaught[sp] ? 2 : dexSeen[sp] ? 1 : 0; }

    // ---- the model's helpers -----------------------------------------------------------------------
    // (choosing where to fly: only the places that can be flown to are picked)
    bool pickable(int i) const
    {
        if (i < 0 || i >= int(spots.size()) || spots[i].name.empty() || !spots[i].visited) return false;
        return mode != TownMap::Fly || spots[i].canFly || !anyFly();
    }
    bool anyFly() const
    {
        for (const Spot& s : spots) if (!s.name.empty() && s.canFly) return true;
        return false;
    }
    int firstPickable() const
    {
        for (size_t i = 0; i < spots.size(); i++) if (pickable(int(i))) return int(i);
        return 0;
    }
    // `forStep`: what the cursor may land on (in Fly mode the others are left out)
    std::vector<UnovaMap::Mark> marks(bool forStep = false) const
    {
        std::vector<UnovaMap::Mark> m(spots.size());
        for (size_t i = 0; i < spots.size(); i++)
        {
            // (a place not reached yet isn't drawn at all: no spot, no name, no road)
            m[i].hidden = spots[i].name.empty() || !spots[i].visited || (forStep && !pickable(int(i)));
            m[i].seen = spots[i].visited;
            m[i].here = spots[i].here;
            if (spots[i].ours) m[i].dungeon = PlaceBanner::DungeonAccent(spots[i].zone);
        }
        return m;
    }
    int placeNear(QPointF at, qreal reach) const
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
    const Spot* spot() const { return cursor >= 0 && cursor < int(spots.size()) ? &spots[cursor] : nullptr; }

    // "Wild Pokemon here": the route Pokedex's panel for this place, over this page
    bool wild(MenuHost& h)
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
    bool fly(MenuHost& h)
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

    QJsonObject spotJson(int i, const Spot& s) const
    {
        const QPointF at = map.placePoint(i);
        QJsonArray there, kinds;
        for (const QString& l : s.there) there.append(l);
        for (int sp : s.kinds) kinds.append(sp);
        return QJsonObject{{"i", i}, {"name", QString::fromStdString(s.name)}, {"zone", s.zone}, {"row", s.row}, {"kind", s.kind},
                           {"ours", s.ours}, {"desc", s.desc}, {"there", there}, {"visited", s.visited}, {"here", s.here},
                           {"fly_point", s.flyPoint}, {"fly", s.canFly}, {"wild", s.hasWild}, {"locked", s.locked}, {"kinds", kinds},
                           {"caught", s.caught}, {"trainers_left", s.trainersLeft}, {"pickable", pickable(i)},
                           {"at", QJsonArray{int(at.x()), int(at.y())}}, {"shown", s.visited},
                           {"dungeon_mark", s.visited && s.ours && PlaceBanner::DungeonAccent(s.zone).isValid()},
                           {"map_xy", QJsonArray{map.places()[i].x, map.places()[i].y}}};
    }
    static QString kindName(const Spot& s)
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

    // ---- drawing ---------------------------------------------------------------------------------------
    static QRectF At(const Hits& H, const Canvas& c, qreal x, qreal y, qreal w, qreal h)
    {
        return QRectF(H.panel.left() + c.u(x), H.panel.top() + c.u(y), c.u(w), c.u(h));
    }
    static QRectF AtR(const Hits& H, const Canvas& c, qreal right, qreal y, qreal w, qreal h)
    {
        return QRectF(H.panel.right() - c.u(right + w), H.panel.top() + c.u(y), c.u(w), c.u(h));
    }
    static void card(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal radius = 14, bool sunken = false)
    {
        QPainterPath path;
        path.addRoundedRect(r, c.u(radius), c.u(radius));
        p.fillPath(path, sunken ? t.surfaceBand : t.surfaceRaised);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    static qreal chip(QPainter& p, const Canvas& c, const Theme& t, QPointF at, const QString& label, const QColor& colour)
    {
        Font(p, c, 12);
        QFont f = p.font();
        f.setLetterSpacing(QFont::AbsoluteSpacing, c.u(1));
        p.setFont(f);
        const qreal w = p.fontMetrics().horizontalAdvance(label.toUpper()) + c.u(16);
        const QRectF r(at.x(), at.y(), w, c.u(20));
        QPainterPath path;
        path.addRoundedRect(r, c.u(8), c.u(8));
        p.fillPath(path, Mix(t.surfaceRaised, colour, 0.22));
        Text(p, r, Qt::AlignCenter, label.toUpper(), colour);
        f.setLetterSpacing(QFont::AbsoluteSpacing, 0);
        p.setFont(f);
        return w;
    }
    static void keyButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& key, const QString& label, bool primary)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath edge, path;
        edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), c.u(17), c.u(17));
        path.addRoundedRect(r, c.u(14), c.u(14));
        p.fillPath(edge, t.edge);
        if (primary)
        {
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, t.primary);
            g.setColorAt(1, Mix(t.primary, Qt::black, 0.35));
            p.fillPath(path, g);
            p.setPen(QPen(Mix(t.primary, Qt::white, 0.3), std::max<qreal>(1, c.u(3))));
        }
        else
        {
            p.fillPath(path, t.surfaceHigh);
            p.setPen(QPen(Mix(t.frame, t.textDim, 0.25), std::max<qreal>(1, c.u(3))));
        }
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        Font(p, c, 20);
        const qreal lw = p.fontMetrics().horizontalAdvance(label), kw = key.isEmpty() ? 0 : c.u(30);
        qreal x = r.center().x() - (lw + kw) / 2;
        if (!key.isEmpty())
        {
            const QRectF k(x, r.center().y() - c.u(10), c.u(22), c.u(20));
            QPainterPath kp;
            kp.addRoundedRect(k, c.u(6), c.u(6));
            p.fillPath(kp, QColor(0, 0, 0, 90));
            Font(p, c, 12);
            Text(p, k, Qt::AlignCenter, key, primary ? t.onAccent : t.textDim);
            Font(p, c, 20);
            x += kw;
        }
        Text(p, QRectF(x, r.top(), lw + c.u(4), r.height()), Qt::AlignLeft | Qt::AlignVCenter, label, primary ? t.onAccent : t.text);
        p.restore();
    }
    void closeButton(QPainter& p, const Canvas& c, const Theme& t, Hits& H)
    {
        if (c.phone)
        {
            H.close = AtR(H, c, 20, 16, 56, 56);
            MenuStyle::Flat(p, c, H.close, c.u(14), t);
            p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
            const QRectF x = H.close.adjusted(H.close.width() * 0.34, H.close.height() * 0.34, -H.close.width() * 0.34, -H.close.height() * 0.34);
            p.drawLine(x.topLeft(), x.bottomRight());
            p.drawLine(x.topRight(), x.bottomLeft());
            return;
        }
        H.close = AtR(H, c, 24, 468 + ex, 120, 48);
        keyButton(p, c, t, H.close, "B", "Close", false);
    }
    // a small round "can fly there" badge: two wings
    static void flyBadge(QPainter& p, QPointF at, qreal r, const QColor& fill, const QColor& edge)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(edge, std::max<qreal>(1, r * 0.28)));
        p.setBrush(fill);
        p.drawEllipse(at, r, r);
        QPainterPath w;
        w.moveTo(at.x() - r * 0.62, at.y() - r * 0.18);
        w.quadTo(at.x() - r * 0.3, at.y() - r * 0.55, at.x(), at.y() + r * 0.12);
        w.quadTo(at.x() + r * 0.3, at.y() - r * 0.55, at.x() + r * 0.62, at.y() - r * 0.18);
        p.setPen(QPen(edge, std::max<qreal>(1, r * 0.32), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(w);
        p.restore();
    }
    // a Pokemon's small picture in a round badge ("?" when it hasn't been seen)
    void monBadge(QPainter& p, const Canvas& c, const Theme& t, MenuHost& h, const QRectF& r, int sp, int status)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor(0, 0, 0, 50));
        p.setPen(QPen(status ? Mix(t.frame, t.textDim, 0.25) : t.frame, std::max<qreal>(1, c.u(2)), status ? Qt::SolidLine : Qt::DotLine));
        p.drawEllipse(r);
        if (status) MenuIcons::Draw(p, r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), Db().monIcon(h.dataDir(), sp));
        else { Font(p, c, 12); Text(p, r, Qt::AlignCenter, "?", t.textDim); }
        if (status == 2)   // caught: a small ball
        {
            const QPointF at(r.right() - c.u(4), r.bottom() - c.u(4));
            const qreal br = c.u(5);
            QPainterPath ball, top;
            ball.addEllipse(at, br, br);
            top.addRect(QRectF(at.x() - br, at.y() - br, 2 * br, br));
            p.fillPath(ball, MenuStyle::White);
            p.fillPath(ball.intersected(top), t.accent(AccentPokedex));
            p.setPen(QPen(MenuStyle::White, std::max<qreal>(1, c.u(1.4))));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(at, br, br);
        }
        p.restore();
    }

    void paintPage(QPainter& p, const Canvas& c, const Theme& t, MenuHost& h, Hits& H)
    {
        const bool flying = mode == TownMap::Fly;
        // the header: the title in the screen's colour, where the player is
        {
            const qreal top = c.phone ? 28 : 24, left = c.phone ? 28 : 24;
            Font(p, c, 26);
            const QString title = flying ? "Fly" : "Town Map";
            const QRectF tr = At(H, c, left, top, 400, 30);
            Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, title, Green);
            const qreal tw = p.fontMetrics().horizontalAdvance(title);
            const QString hereName = here >= 0 ? QString::fromStdString(spots[here].name) : QString();
            QString sub = flying ? "Fly to where?" : "Unova";
            if (!hereName.isEmpty()) sub += QString(" · you're %1 %2").arg(hereName.startsWith("Route") ? "on" : "in", hereName);
            Font(p, c, 16);
            Text(p, QRectF(tr.left() + tw + c.u(14), tr.top() + c.u(3), c.u(520), tr.height()), Qt::AlignLeft | Qt::AlignVCenter, sub, t.textDim);
            int been = 0;   // (no total: the places not reached stay unknown)
            for (const Spot& s : spots) if (!s.name.empty() && s.visited) been++;
            Text(p, AtR(H, c, c.phone ? 100 : 24, top, 300, 30), Qt::AlignRight | Qt::AlignVCenter, QString("Been to %1 place%2").arg(been).arg(been == 1 ? "" : "s"), t.textDim);
        }

        const qreal sideW = c.phone ? 430 : 372;
        const QRectF box = c.phone ? QRectF(H.panel.left() + c.u(24), H.panel.top() + c.u(88), H.panel.width() - c.u(24 + 16 + sideW + 22), c.u(428 + ex))
                                   : At(H, c, 24, 68, 548, 388 + ex);
        const QRectF side = c.phone ? AtR(H, c, 22, 88, sideW, 428 + ex) : AtR(H, c, 24, 68, sideW, 388 + ex);
        card(p, c, t, box, 14, true);
        H.map = box.adjusted(c.u(6), c.u(6), -c.u(6), -c.u(6));
        H.reach = c.u(c.phone ? 26 : 14);
        {
            UnovaMap::Colours col;
            col.sea = t.edge;
            col.land = t.surfaceRaised;
            col.coast = t.frame;
            col.dim = Mix(t.frame, t.surfaceHigh, 0.35);
            col.dimEdge = Mix(t.frame, t.textDim, 0.35);
            col.lit = MenuStyle::White;
            col.litEdge = t.edge;
            col.dungeon = Green;
            col.you = t.you; col.youLight = t.youLight; col.youDark = t.youDark;
            // the fog over what hasn't been reached: the land kept as dim terrain, the coast faint
            col.fog = Mix(col.land, col.sea, 0.62);
            col.fogCoast = Mix(col.coast, col.sea, 0.6);
            col.fogSea = Mix(col.sea, QColor(0, 0, 0), 0.3);
            UnovaMap::View view;
            view.closeUp = zoom;
            view.focus = viewFocus;
            view.area = map.reachedArea(marks());   // (starts zoomed on the places reached)
            view.fog = true;
            view.texture = mapTexture;
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(H.map, c.u(9), c.u(9));
            p.setClipPath(clip);
            map.paint(p, H.map, view, marks(), col);
            // the places the player can fly to: a small winged badge at the node's corner
            const qreal sc = map.scale();
            for (size_t i = 0; i < spots.size(); i++)
            {
                if (spots[i].name.empty() || !spots[i].canFly) continue;
                const qreal off = sc * (spots[i].kind == UnovaMap::Route ? 2.4 : 4.6);
                flyBadge(p, map.placePoint(int(i)) + QPointF(off, off), std::max<qreal>(c.u(4.5), sc * 2.3), Green, t.edge);
            }
            // the cursor: the travelling ring round the place, its name under it
            const QPointF at = map.placePoint(cursor);
            const qreal r = std::max<qreal>(c.u(c.phone ? 20 : 15), sc * 7.5);
            QPainterPath ring;
            ring.addRoundedRect(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r), r * 0.45, r * 0.45);
            MenuStyle::DrawSelection(p, ring, std::max<qreal>(1.5, c.u(4)), t, true);
            if (const Spot* s = spot())
            {
                Font(p, c, 12);
                const QString n = QString::fromStdString(s->name);
                const qreal w = p.fontMetrics().horizontalAdvance(n) + c.u(14), hgt = c.u(18);
                qreal x = std::clamp(at.x() - w / 2, H.map.left() + c.u(4), std::max(H.map.left() + c.u(4), H.map.right() - w - c.u(4)));
                qreal y = at.y() + r + c.u(5);
                if (y + hgt > H.map.bottom() - c.u(30)) y = at.y() - r - c.u(5) - hgt;
                QPainterPath tag;
                tag.addRoundedRect(QRectF(x, y, w, hgt), c.u(7), c.u(7));
                p.fillPath(tag, QColor(0, 0, 0, 170));
                Text(p, QRectF(x, y, w, hgt), Qt::AlignCenter, n, MenuStyle::White);
            }
            p.restore();
        }
        // whole region / close-up
        H.zoom = QRectF(box.right() - c.u(c.phone ? 62 : 46), box.top() + c.u(10), c.u(c.phone ? 52 : 36), c.u(c.phone ? 52 : 36));
        MenuStyle::Flat(p, c, H.zoom, c.u(10), t);
        Font(p, c, c.phone ? 26 : 20);
        Text(p, H.zoom, Qt::AlignCenter, zoom ? "−" : "+", t.text);
        // the legend
        if (!c.phone)
        {
            Font(p, c, 12);
            qreal x = box.left() + c.u(14);
            const qreal y = box.bottom() - c.u(24);
            QPainterPath back;
            back.addRoundedRect(QRectF(box.left() + c.u(8), y - c.u(4), c.u(398), c.u(24)), c.u(8), c.u(8));
            p.fillPath(back, QColor(0, 0, 0, 110));
            auto item = [&](const QColor& col, int shape, const QString& label) {
                const QRectF d(x, y + c.u(3), c.u(10), c.u(10));
                if (shape == 2) flyBadge(p, d.center(), c.u(5.5), col, t.edge);
                else if (shape == 3) DungeonKey(p, d.center(), c.u(5), t.edge);
                else
                {
                    p.setPen(Qt::NoPen);
                    p.setBrush(col);
                    if (shape == 1) p.drawEllipse(d); else p.drawRect(d);
                }
                const qreal w = p.fontMetrics().horizontalAdvance(label);
                Text(p, QRectF(x + c.u(15), y, w + c.u(4), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter, label, t.textDim);
                x += c.u(15) + w + c.u(14);
            };
            item(t.you, 1, "You are here");
            item(MenuStyle::White, 0, "Been there");
            item(Green, 2, "Can fly there");
            item(Green, 3, "Dungeon");
        }

        // the place under the cursor
        card(p, c, t, side);
        const Spot* s = spot();
        const qreal pad = c.u(16);
        const QRectF in = side.adjusted(pad, pad, -pad, -pad);
        const qreal btnH = c.u(c.phone ? 52 : 44);
        const qreal bottom = in.bottom() - btnH - c.u(10);   // (the button's row stays clear)
        qreal y = in.top();
        if (s)
        {
            Font(p, c, 20);
            Text(p, QRectF(in.left(), y, in.width(), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, QString::fromStdString(s->name), MenuStyle::White);
            y += c.u(32);
            qreal x = in.left();
            x += chip(p, c, t, QPointF(x, y), kindName(*s), t.textDim) + c.u(6);
            if (s->here) x += chip(p, c, t, QPointF(x, y), "You are here", t.youText) + c.u(6);
            else if (s->visited) x += chip(p, c, t, QPointF(x, y), "Been there", MenuStyle::White) + c.u(6);
            else x += chip(p, c, t, QPointF(x, y), "Not yet", t.textDim) + c.u(6);
            if (s->canFly) chip(p, c, t, QPointF(x, y), "Can fly there", Green);
            y += c.u(32);
            // the game's own words for the place
            if (!s->desc.isEmpty())
            {
                Font(p, c, 16);
                const QRectF dr(in.left(), y, in.width(), c.u(64));
                const QRectF used = p.boundingRect(dr, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, s->desc);
                Text(p, dr, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, s->desc, t.text);
                y += std::min(dr.height(), used.height()) + c.u(10);
            }
            // what is there (the game's list), two to a row
            if (!s->there.empty())
            {
                Font(p, c, 16);
                const qreal rowH = c.u(c.phone ? 24 : 22), colW = in.width() / 2;
                for (size_t i = 0; i < s->there.size(); i++)
                {
                    const QRectF cell(in.left() + (i % 2) * colW, y + int(i / 2) * rowH, colW - c.u(6), rowH);
                    p.setPen(Qt::NoPen);
                    p.setBrush(Green);
                    p.drawEllipse(QPointF(cell.left() + c.u(4), cell.center().y()), c.u(2.5), c.u(2.5));
                    const QRectF tr = cell.adjusted(c.u(13), 0, 0, 0);
                    Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(s->there[i], Qt::ElideRight, int(tr.width())), t.textDim);
                }
                y += ((s->there.size() + 1) / 2) * rowH + c.u(10);
            }
            // its wild Pokemon
            if (y + c.u(24) <= bottom)
            {
                p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(1))));
                p.drawLine(QPointF(in.left(), y), QPointF(in.right(), y));
                y += c.u(8);
                Font(p, c, 12);
                QFont f = p.font();
                f.setLetterSpacing(QFont::AbsoluteSpacing, c.u(1));
                p.setFont(f);
                Text(p, QRectF(in.left(), y, in.width(), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, "WILD POKÉMON", t.textDim);
                f.setLetterSpacing(QFont::AbsoluteSpacing, 0);
                p.setFont(f);
                if (s->visited && s->hasWild)
                {
                    Font(p, c, 16);
                    Text(p, QRectF(in.left(), y, in.width(), c.u(18)), Qt::AlignRight | Qt::AlignVCenter,
                         QString("Caught %1 / %2").arg(s->caught).arg(s->kinds.size()), t.text);
                }
                y += c.u(24);
                Font(p, c, 16);
                if (!s->visited)
                    Text(p, QRectF(in.left(), y, in.width(), c.u(44)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                         "You haven't been there yet. Its Pokémon show once you have.", t.textDim);
                else if (!s->hasWild)
                    Text(p, QRectF(in.left(), y, in.width(), c.u(22)), Qt::AlignLeft | Qt::AlignTop, "No wild Pokémon live here.", t.textDim);
                else
                {
                    const qreal cell = c.u(c.phone ? 44 : 40), gap = c.u(8);
                    const qreal lineH = s->locked ? c.u(22) : 0;
                    const int cols = std::max(1, int((in.width() + gap) / (cell + gap)));
                    const int rows = std::max(0, int((bottom - lineH - y + gap) / (cell + gap)));
                    const int room = cols * std::min(rows, 2), n = int(s->kinds.size());
                    for (int i = 0; i < n && i < room; i++)
                    {
                        const QRectF r(in.left() + (i % cols) * (cell + gap), y + (i / cols) * (cell + gap), cell, cell);
                        if (i == room - 1 && n > room)
                        {
                            Font(p, c, 16);
                            Text(p, r, Qt::AlignCenter, QString("+%1").arg(n - room + 1), t.textDim);
                            break;
                        }
                        monBadge(p, c, t, h, r, s->kinds[i], statusOf(s->kinds[i]));
                    }
                    y += ((std::min(n, room) + cols - 1) / std::max(1, cols)) * (cell + gap);
                    if (s->locked && y + c.u(18) <= bottom + c.u(4))
                    {
                        Font(p, c, 12);
                        Text(p, QRectF(in.left(), y, in.width(), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
                             QString("Trainers left: %1 · shaking grass ? ? ?").arg(s->trainersLeft), Amber);
                    }
                }
            }
            // the way on
            const QRectF btn(in.left(), in.bottom() - btnH, in.width(), btnH);
            if (flying)
            {
                if (s->canFly) { H.fly = btn; keyButton(p, c, t, btn, c.phone ? "" : "A", "Fly here", true); }
            }
            else if (s->visited && s->hasWild)
            {
                H.wild = btn;
                keyButton(p, c, t, btn, c.phone ? "" : "A", "Wild Pokémon here", true);
            }
        }
        if (!c.phone)
        {
            QString text = message;
            if (text.isEmpty() && s)
                text = flying ? QString("Fly to where? %1").arg(s->canFly ? QString::fromStdString(s->name) + "." : QString())
                              : QString("%1: move to another place to read about it.").arg(QString::fromStdString(s->name));
            p.save();
            p.setOpacity(0.92);
            MenuStyle::Strip(p, c, At(H, c, 24, 468 + ex, 548, 48), t, text);
            p.restore();
            Font(p, c, 12);
            Text(p, AtR(H, c, 160, 468 + ex, 260, 48), Qt::AlignRight | Qt::AlignVCenter,
                 flying ? "A fly · L/R zoom · B cancel" : "A wild Pokémon · L/R zoom · Y you · B close", t.textDim);
        }
        else if (!message.isEmpty())
        {
            Font(p, c, 12);
            Text(p, QRectF(box.left() + c.u(14), box.bottom() - c.u(26), box.width() - c.u(28), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, message, t.textDim);
        }
        closeButton(p, c, t, H);
    }

    // ---- state -------------------------------------------------------------------------------------------
    MenuHost* hostNow = nullptr;
    RouteDex* dexData = nullptr;
    const u8* rom = nullptr;
    const u8* builtRom = nullptr;
    u32 romLen = 0;
    UnovaMap map;
    bool mapTexture = qEnvironmentVariableIsSet("IRON_MAP_TEXTURE");
    std::vector<Spot> spots;   // one per place of the map
    int here = -1;
    std::string lastHere;
    bool built = false;
    // what the model was made from
    std::vector<u8> flags;
    bool flagsOk = false;
    std::bitset<2048> dexCaught, dexSeen;
    int zoneNow = -2, seasonNow = 0;
    size_t visitedCount = 0;
    u32 saveBox = 0;
    int saveScan = 0;
    // the player's place in the page
    TownMap::Mode mode = TownMap::Browse;
    // asked by the game (see the top): the page answers its question instead of being a page of ours
    bool asked = false, askedPending = false;
    TownMap::Mode askedNext = TownMap::Browse;
    u32 askedSerial = 0;
    int askedSource = 0, askedModeByte = 0;
    int cursor = -1, viewFocus = -1;
    bool zoom = true;
    QString message;
    Hits hits;
};

DUO_MENU_SCREEN(TownMap::ScreenId, "townmap", MenuTownMap);
