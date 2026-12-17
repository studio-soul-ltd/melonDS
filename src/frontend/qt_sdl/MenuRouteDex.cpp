/*
    Duotone: the route Pokedex (GPL-3.0, same as melonDS). docs/MENUS.md "The route Pokedex".
    Mock-ups: build/mockups/C/routedex-map*.png (the map), routedex*.png (an area's panel).

    One of our OWN pages (screen 40: nothing of the game's behind it, MenuScreens::openLocal),
    opened by P, Select + L or the X menu's Duotone row. Two levels:

    - The map (UnovaMap: the region drawn flat from the Town Map's own geometry). Every place is
      a spot the cursor can sit on: where the player is (their colour + a pin), places walked
      through lit, the rest dim, a dot where Pokemon wait that are in no other seen area. The
      place under the cursor is summed up at the right: kind, caught bar, kinds per method, the
      shaking grass's trainers, its Pokemon as small pictures with caught / seen marks.
    - An area's panel (A / a tap on "See its Pokemon"): the methods down the left (grass, shaking
      grass / dust clouds, surfing, fishing; dark grass and ripples are chips on their cards), a
      grid of cards (picture, name, levels, chance bar, caught / seen / not seen, NEW = in no
      other seen area and not caught yet), the card's details at the right (the animated sprite,
      types, here, levels, you, also in; the odds it rolls its rarity with). Shaking grass / dust
      clouds stay a locked panel with a dot per trainer until the area's trainers are beaten.

    The party tier (Duotone's docs/PARTY_TIER.md branch 6, docs/MENUS.md "The party tier on the
    screens"): every place shows its odds at the party's tier ("Odds · Gifted party"); a dungeon
    also its strong wild Pokemon's odds (1 in 3 of its encounters, every shaking grass / dust
    cloud) and its levels at that tier; a place's tier-only species are cards in its grass / surf
    groups, locked ("?", "Gifted party") until the party's tier reaches them (Q7). The tier is the
    engine's rule (PartyTierView.h), the odds, steps and lists are the engine's too
    (duo_wild_info: the tables the battles roll with and the game draws from); nothing is
    counted or derived here.

    Data: RouteDex (zones, wild tables, seen areas, trainers per zone: battle_data.tsv Z / E / R
    lines; the page is its friend), names, types and pictures from the game data reader (GameData.h:
    S / Y lines, icons/, type_icons/), the sprite from the ROM (PokeSprite), caught / seen from the
    Pokedex in RAM (our save block's record 1 through the IRONSAVE mailbox, else the game's own
    arrays), trainers beaten from the game's trainer flags, the odds and tier lists from the engine
    (duo_wild_info).
*/
#include "MenuScreens.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <map>
#include <set>

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainterPath>

#include "GameData.h"
#include "MenuIcons.h"
#include "MenuScroll.h"
#include "MenuTownMap.h"
#include "NDS.h"
#include "IRONSAVE_reader.h"
#include "AffixScreens.h"
#include "PanelStyle.h"
#include "PartyTierView.h"
#include "PlaceBanner.h"
#include "PokeSprite.h"
#include "RouteDex.h"
#include "UnovaMap.h"

extern "C" {
char* duo_wild_info(int zone, int file, int tier);
void duo_string_free(char* s);
}

using namespace melonDS;
using namespace MenuStyle;
using PanelStyle::Duo::Amber;
using PanelStyle::Duo::Blue;
using PanelStyle::Duo::Green;
using PanelStyle::Duo::Pink;

namespace
{
// RouteDex's methods (the reader's DuoEncounter.method): 0 grass, 1 dark grass, 2 rustling grass, 3 surf, 4 surf
// ripples, 5 fishing, 6 fishing ripples. The page's four groups, and the chip a card gets when
// its method isn't the group's plain one.
enum Group { GGrass = 0, GShaking, GSurf, GFish, GroupCount };
const int GroupOf[7] = {GGrass, GGrass, GShaking, GSurf, GSurf, GFish, GFish};
const char* MethodChip[7] = {"", "dark grass", "", "", "ripples", "", "ripples"};
const char* SeasonNames[4] = {"Spring", "Summer", "Autumn", "Winter"};
const char* TierNames[5] = {"Plain", "Trained", "Gifted", "Champion", "Legendary"};
const char* TierKeys[5] = {"plain", "trained", "gifted", "champion", "legendary"};

// (our own dungeons' places on the map and the flags read: RouteDex::addOurPlaces / FlagBytes)
const int FlagBytes = RouteDex::FlagBytes;

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t, a.blueF() + (b.blueF() - a.blueF()) * t);
}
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

}  // namespace

class MenuRouteDex : public Menu
{
    // ---- what the page shows (made on the emulator thread, drawn on the GUI thread; both under
    // the battle panel's mutex) -------------------------------------------------------------------
    struct Card
    {
        int species = 0, method = 0, lo = 0, hi = 0, chance = 0;
        int tierFrom = 0;          // a tier-only species: the party tier it comes from (1 Trained ... 4); 0 = the place's own
        bool tierLocked = false;   // ... and the party's tier doesn't reach it yet: a "?" card
        bool partyLevel = false;   // ... and it comes at the party's level (a route: no levels of its own)
    };
    // A tier-only species of a place as the engine lists it (duo_wild_info "tier_only")
    struct TierOnly { int species = 0, from = 0, percent = 0, lo = 0, hi = 0; bool reached = false, partyLevel = false; };
    // What the engine says of a place's wild Pokemon at the party's tier (duo_wild_info)
    struct Wild
    {
        bool known = false, dungeon = false, cave = false;
        double odds[5] = {}, strong[5] = {};   // percent per rarity: its ordinary wild Pokemon's; a dungeon's strong ones'
        int strongTimes = 0, strongOf = 0;     // a dungeon: strong in `times` of `of` ordinary encounters (every patch)
        int levelStep = 0, strongStep = 0;     // a dungeon at this tier: levels above the area file's; strong: your best + this
        std::vector<TierOnly> tierOnly;
    };
    struct Area
    {
        std::string place;
        std::vector<Card> groups[GroupCount];
        bool locked = false;               // its shaking grass is still hidden
        int trainers = 0, beaten = 0;
        std::vector<int> kinds;            // the species the player may know of, in card order
        int caught = 0, seen = 0, fresh = 0;
        bool wild() const { for (const auto& g : groups) if (!g.empty()) return true; return false; }
    };
    struct Spot   // a place of the map
    {
        std::string name;
        bool visited = false, here = false;
        bool hasWild = false;
        Area area;                         // (only for places with wild Pokemon)
        bool dungeon = false, cave = false;
        Wild wild;                         // its odds, steps and tier-only species at the party's tier
    };

public:
    // ---- emulator thread ------------------------------------------------------------------------
    bool read(const MenuReader& r) override
    {
        if (!r.nds || !dexData) return true;   // (nothing to read yet: paint says so)
        RouteDex& rd = *dexData;
        if (auto* cart = r.nds->NDSCartSlot.GetCart())
        {
            rom = cart->GetROM();
            romLen = cart->GetROMLength();
        }
        const u32 ps = rd.playerState(r.nds);
        // the Pokedex and the trainers beaten
        std::bitset<2048> caught, seen;
        int source = readDex(r, ps, caught, seen);
        std::bitset<1024> beaten;
        const u32 ew = MenuReader::ram(ps) ? r.rd32(ps - 0x114 + 0x1AC) : 0;
        // the game's event flags (the event work + 0x35E, a bit per flag): the trainer flags
        // 0x5F0 + id (TrainerFlagGet) and the Town Map's arrive flags (2469-2530)
        std::vector<u8> fl(FlagBytes, 0);
        if (MenuReader::ram(ew))
        {
            r.read(ew + 0x35E, fl.data(), FlagBytes);
            for (int id = 0; id < 1024; id++)
            {
                const u32 f = 0x5F0 + id;
                if (fl[f / 8] & (1 << (f & 7))) beaten[id] = true;
            }
        }
        const int season = RouteDex::Season();
        // the party tier (the engine's rule, PartyTierView.h): the odds and tier-only cards follow it
        tierView.update(r.nds, MenuReader::ram(ps) ? ps - 0x114 : 0);
        const bool changed = caught != dexCaught || seen != dexSeen || beaten != beatenNow || fl != flagsNow || rd.curZone != zoneNow
                             || rd.visited.size() != visitedCount || rd.seen.size() != seenCount || season != seasonNow || source != dexSource
                             || rom != builtRom || tierView.now() != tierNow;
        if (!changed && built) return true;
        dexCaught = caught; dexSeen = seen; beatenNow = beaten; flagsNow = fl; zoneNow = rd.curZone; seasonNow = season; dexSource = source;
        tierNow = tierView.now();
        visitedCount = rd.visited.size(); seenCount = rd.seen.size();
        build(rd);
        if (hostNow) hostNow->redraw();
        return true;
    }

    void opened() override
    {
        wantPlace = TownMap::TakeRouteDexPlace();   // (the Town Map's "Wild Pokemon here": straight to that place's panel)
        level = LvMap;
        zoom = true;       // (the close-up round where you are: the early places sit close together)
        cursor = viewFocus = -1;   // -> where the player is, once the places are known
        group = 0; cardFocus = 0; railFocus = false; sc.reset();
        built = false;
        message.clear();
    }

    void pad(MenuHost& h, const MenuPad& p) override
    {
        hostNow = &h;
        showFocus = true;
        if (p.start || p.x) { h.close(); return; }
        if (level == LvMap)
        {
            if (p.b) { h.close(); return; }
            if ((p.dx || p.dy) && cursor >= 0) { cursor = map.step(cursor, p.dx, p.dy, marks()); message.clear(); }
            if (p.l || p.r) zoom = !zoom;
            if (p.y && here >= 0) cursor = here;
            viewFocus = cursor;   // (the close-up follows the controller; a tap leaves the map where it is)
            if (p.a) openArea();
        }
        else
        {
            const Area* a = area();
            if (p.b) { level = LvMap; h.redraw(); return; }
            if (!a) return;
            const std::vector<int> lit = litGroups(*a);
            if (p.l || p.r) { stepGroup(lit, p.r ? 1 : -1); }
            else if (railFocus)
            {
                if (p.dy) stepGroup(lit, p.dy);
                if (p.dx > 0 || p.a) { if (!shownLocked(*a) && !a->groups[group].empty()) railFocus = false; }
            }
            else
            {
                const int n = int(a->groups[group].size()), cols = lastCols;
                if (shownLocked(*a) || !n) { railFocus = true; h.redraw(); return; }
                if (p.dx < 0 && cardFocus % cols == 0) railFocus = true;
                else if (p.dx) cardFocus = std::clamp(cardFocus + p.dx, 0, n - 1);
                if (p.dy) cardFocus = std::clamp(cardFocus + p.dy * cols, 0, n - 1);
                keepCardInView();
            }
        }
        h.redraw();
    }

    // ---- GUI thread -----------------------------------------------------------------------------
    qreal ex = 0;   // units of height past the 576 design (Canvas::extraH), from the last paint
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        hostNow = &h;
        dexData = h.routeDex();
        const Theme& t = h.theme();
        p.setRenderHint(QPainter::Antialiasing);
        MenuStyle::Dim(p, c);
        Hits H;
        // the page: one panel inset 20 (desk: 984 x 536 units, centred; a phone: the area's width)
        const qreal pw = c.phone ? c.safe.width() : c.u(984), ph = c.u(536 + c.extraH());   // (a phone: the safe rect, clear of the cutout and corners)
        ex = c.extraH();   // (a taller area: the panel and its map / lists grow, the strip stays on the bottom)
        H.panel = QRectF(c.area.center().x() - pw / 2, c.area.center().y() - ph / 2, pw, ph);
        MenuStyle::Panel(p, c, H.panel, t);
        if (!built || spots.empty())
        {
            Font(p, c, 16);
            Text(p, H.panel, Qt::AlignCenter, dexData ? "Reading the map…" : "No route data (battle_data.tsv).", t.textDim);
            closeButton(p, c, t, H);
            if (keep) hits = H;
            return;
        }
        if (!wantPlace.empty())
        {
            for (size_t i = 0; i < spots.size(); i++)
                if (spots[i].name == wantPlace) { cursor = viewFocus = int(i); openArea(); }
            wantPlace.clear();
        }
        if (cursor < 0 || cursor >= int(spots.size())) { cursor = here >= 0 ? here : firstVisible(); viewFocus = cursor; }
        if (viewFocus < 0 || viewFocus >= int(spots.size())) viewFocus = cursor;
        if (level == LvMap) paintMap(p, c, t, H);
        else paintArea(p, c, t, H);
        if (keep) hits = H;
    }

    // the area's cards follow the finger, roll on when flicked, settle on a row (MenuScroll:
    // docs/MENUS.md "Scrolling")
    void press(MenuHost& h, QPointF at) override
    {
        if (level == LvArea && sc.press(at, hits.list, hits.bar)) h.redraw();
    }

    void drag(MenuHost& h, QPointF, QPointF to) override
    {
        if (sc.drag(to)) h.redraw();
    }

    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        hostNow = &h;
        const Hits& H = hits;
        if (sc.lift(to))   // (a scroll, or a touch that stopped one: no tap)
        {
            h.redraw();
            return;
        }
        auto same = [&](const QRectF& r) { return !r.isEmpty() && r.contains(from) && r.contains(to); };
        showFocus = false;
        if (same(H.close)) { h.close(); return; }
        if (level == LvMap)
        {
            if (same(H.open)) { openArea(); h.redraw(); return; }
            if (same(H.zoom)) { zoom = !zoom; viewFocus = cursor; h.redraw(); return; }
            if (H.map.contains(from) && H.map.contains(to))
            {
                const int at = map.placeAt(to, std::max<qreal>(H.reach, map.scale() * 6));
                if (at >= 0)
                {
                    if (at == cursor) openArea();   // (a second tap opens it)
                    else { cursor = at; message.clear(); }
                    h.redraw();
                }
                return;
            }
        }
        else
        {
            if (same(H.back)) { level = LvMap; h.redraw(); return; }
            for (const auto& [g, r] : H.rail)
                if (same(r)) { setGroup(g); railFocus = true; h.redraw(); return; }
            for (const auto& [i, r] : H.cards)
                if (same(r) && H.list.contains(to)) { cardFocus = i; railFocus = false; h.redraw(); return; }
        }
        if (!H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to)) h.close();
    }

    void wheel(MenuHost& h, int steps) override
    {
        if (level == LvMap) { if (steps) { zoom = steps < 0; viewFocus = cursor; } }
        else sc.wheel(steps);
        h.redraw();
    }

    bool animating() override { return (level == LvArea && sc.moving()) || spriteShown; }

    bool key(MenuHost& h, int qtKey, const QString&) override
    {
        if (qtKey == Qt::Key_Escape) { if (level == LvArea) level = LvMap; else h.close(); h.redraw(); return true; }
        return false;
    }

    // ---- control port ---------------------------------------------------------------------------
    QJsonObject state() const override
    {
        QJsonObject o;
        o["level"] = level == LvMap ? "map" : "area";
        o["built"] = built;
        o["zoom"] = zoom;
        o["season"] = seasonNow;
        o["zone"] = zoneNow;
        o["dex_source"] = dexSource == 1 ? "record" : dexSource == 2 ? "game" : "none";
        o["dex_caught"] = int(dexCaught.count());
        o["dex_seen"] = int(dexSeen.count());
        o["dex_differ"] = dexDiffer;
        o["party_tier"] = tierNow.json();
        o["map_ok"] = map.ok();
        o["cursor"] = cursor;
        o["here"] = here;
        o["panel"] = RectJson(hits.panel);
        o["close"] = RectJson(hits.close);
        o["map_rect"] = RectJson(hits.map);
        o["open"] = RectJson(hits.open);
        o["zoom_rect"] = RectJson(hits.zoom);
        // the fog / the start zoom (map pixels): how close the view is (1 = the whole region), what
        // it shows, the reached places' area it fits; per place `shown` = drawn (reached)
        o["map_zoom"] = map.zoom();
        const QRectF sh = map.shown(), ar = map.reachedArea(marks());
        o["map_shown"] = QJsonArray{sh.x(), sh.y(), sh.width(), sh.height()};
        o["reached_area"] = QJsonArray{ar.x(), ar.y(), ar.width(), ar.height()};
        o["fog"] = true;
        o["back"] = RectJson(hits.back);
        QJsonArray places;
        for (size_t i = 0; i < spots.size(); i++)
        {
            const Spot& s = spots[i];
            if (s.name.empty()) continue;
            const QPointF at = map.placePoint(int(i));
            QJsonObject pj{{"i", int(i)}, {"name", QString::fromStdString(s.name)}, {"visited", s.visited}, {"here", s.here},
                           {"wild", s.hasWild}, {"at", QJsonArray{int(at.x()), int(at.y())}}, {"kind", map.places()[i].kind},
                           {"dungeon", s.dungeon}, {"shown", s.visited},
                           {"dungeon_mark", s.visited && map.places()[i].ours && PlaceBanner::DungeonAccent(map.places()[i].zone).isValid()},
                           {"map_xy", QJsonArray{map.places()[i].x, map.places()[i].y}}};
            if (s.hasWild) pj["area"] = areaJson(s, false);
            places.append(pj);
        }
        o["places"] = places;
        if (cursor >= 0 && cursor < int(spots.size()))
        {
            const Spot& s = spots[cursor];
            o["place"] = QString::fromStdString(s.name);
            if (s.hasWild) o["area"] = areaJson(s, true);
        }
        o["group"] = group;
        o["rail_focus"] = railFocus;
        o["card"] = cardFocus;
        QJsonArray rail, cards;
        for (const auto& [g, r] : hits.rail) rail.append(QJsonObject{{"group", g}, {"rect", RectJson(r)}});
        for (const auto& [i, r] : hits.cards) cards.append(QJsonObject{{"i", i}, {"rect", RectJson(r)}});
        o["rail"] = rail;
        o["cards"] = cards;
        o["list"] = RectJson(hits.list);
        o["scroller"] = sc.json();
        o["scroll_list"] = RectJson(hits.list);
        o["scroll_bar"] = RectJson(hits.bar);
        o["message"] = message;
        return o;
    }

    QString act(MenuHost& h, const QJsonObject& a) override
    {
        const QString what = a["act"].toString();
        if (what == "place")   // the cursor onto a place (by name or index)
        {
            int at = a["i"].toInt(-1);
            const std::string name = a["name"].toString().toStdString();
            if (!name.empty()) for (size_t i = 0; i < spots.size(); i++) if (spots[i].name == name) at = int(i);
            if (at < 0 || at >= int(spots.size())) return "no such place";
            cursor = at;
            viewFocus = at;
            level = LvMap;
        }
        else if (what == "open") { level = LvMap; if (!openArea()) return message; }
        else if (what == "back") level = LvMap;
        else if (what == "zoom") { zoom = a["on"].toBool(!zoom); viewFocus = cursor; }
        else if (what == "group")
        {
            if (level != LvArea) return "no area is open";
            setGroup(std::clamp(a["group"].toInt(), 0, GroupCount - 1));
            railFocus = a["rail"].toBool(true);
        }
        else if (what == "card")
        {
            const Area* ar = area();
            if (level != LvArea || !ar) return "no area is open";
            cardFocus = std::clamp(a["i"].toInt(), 0, std::max(0, int(ar->groups[group].size()) - 1));
            railFocus = false;
            keepCardInView();
        }
        else return "unknown act (place, open, back, zoom, group, card, close)";
        h.redraw();
        return {};
    }

private:
    enum Level { LvMap, LvArea };
    struct Hits
    {
        QRectF panel, close, map, open, zoom, back, list, bar;
        std::vector<std::pair<int, QRectF>> rail, cards;
        qreal rowStep = 1, maxScroll = 0, reach = 12;
    };

    // ---- reading ---------------------------------------------------------------------------------
    // Caught / seen for every species: our record (1) when the save block is loaded, else the
    // game's own arrays (2); 0 = neither can be read yet.
    int readDex(const MenuReader& r, u32 ps, std::bitset<2048>& caught, std::bitset<2048>& seen)
    {
        // the game's arrays: the Pokedex block = the event work + 0x1500 (save 0x21400 against
        // 0x1FF00: docs/SAVE_BLOCK.md); +8 caught, seen male / female x normal / shiny, 84 bytes each
        std::bitset<2048> gameCaught, gameSeen;
        bool game = false;
        const u32 ew = MenuReader::ram(ps) ? r.rd32(ps - 0x114 + 0x1AC) : 0;
        if (MenuReader::ram(ew))
        {
            game = true;
            const u32 dex = ew + 0x1500;
            static const u32 SeenAt[4] = {0x5C, 0x104, 0xB0, 0x158};
            for (u32 b = 0; b < 84; b++)
            {
                const u8 cb = r.rd8(dex + 8 + b);
                u8 sb = 0;
                for (u32 at : SeenAt) sb |= r.rd8(dex + at + b);
                for (int k = 0; k < 8; k++)
                {
                    if (cb >> k & 1) gameCaught[b * 8 + k + 1] = true;
                    if (sb >> k & 1) gameSeen[b * 8 + k + 1] = true;
                }
            }
        }
        // our record: the mailbox "IRONSAVE" (state, block: src/mailboxes/IRONSAVE.json), the block's records from
        // +40 ({u16 id, u16 version, u32 length} + data, 4-aligned; the header's +0x14 = bytes used);
        // record 1 = caught, then seen male / male shiny / female / female shiny, 256 bytes each
        if (!saveBoxLive(r, saveBox))
        {
            saveBox = 0;
            if (--saveScan <= 0)
            {
                saveScan = 120;
                const u32 size = r.nds->MainRAMMask + 1;
                for (u32 o = 0; o + IronMailbox::Save::Size <= size; o += 4)
                    if (r.nds->MainRAM[o] == 'I' && saveBoxLive(r, 0x02000000 + o)) { saveBox = 0x02000000 + o; break; }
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
                    // (a check for the tests: the two must agree on the species the game's arrays hold)
                    dexDiffer = 0;
                    if (game) for (int sp = 1; sp <= 672; sp++) if (caught[sp] != gameCaught[sp] || seen[sp] != gameSeen[sp]) dexDiffer++;
                    return 1;
                }
                at += 8 + ((len + 3) & ~3u);
            }
        }
        dexDiffer = -1;
        if (!game) return 0;
        caught = gameCaught;
        seen = gameSeen;
        return 2;
    }
    static bool saveBoxLive(const MenuReader& r, u32 a)
    {
        return MenuReader::ram(a) && r.rd32(a) == IronMailbox::Save::MagicA && r.rd32(a + 4) == IronMailbox::Save::MagicB && r.rd32(a + IronMailbox::Save::OffState) != 0;
    }

    // One place's wild Pokemon this season (every zone of that name, one card per method + species),
    // at the party's tier (`w`: a dungeon's levels step up; its tier-only species added)
    Area areaOf(RouteDex& rd, const std::string& place, const Wild& w) const
    {
        Area a;
        a.place = place;
        auto pf = rd.placeFiles.find(place);
        if (pf == rd.placeFiles.end()) return a;
        for (int f : pf->second)
            for (const RouteDex::Entry& e : rd.entriesFor(f))
            {
                std::vector<Card>& g = a.groups[GroupOf[e.method]];
                bool dup = false;
                for (Card& o : g)
                    if (o.method == e.method && o.species == e.species)
                    {
                        dup = true;
                        o.lo = std::min(o.lo, e.minLv); o.hi = std::max(o.hi, e.maxLv); o.chance = std::max(o.chance, e.chance);
                    }
                if (!dup) g.push_back({e.species, e.method, e.minLv, e.maxLv, e.chance});
            }
        for (auto& g : a.groups)
            std::stable_sort(g.begin(), g.end(), [](const Card& x, const Card& y) { return x.method != y.method ? x.method < y.method : x.chance > y.chance; });
        // a dungeon at the party's tier: its wild Pokemon come `levelStep` above the area file's
        // (the shaking grass / dust clouds are strong: the party's strongest + strongStep, shown as written)
        for (int g : {int(GGrass), int(GSurf), int(GFish)})
            for (Card& cd : a.groups[g]) { cd.lo = std::min(100, cd.lo + w.levelStep); cd.hi = std::min(100, cd.hi + w.levelStep); }
        // its tier-only species: after the place's own cards on grass / cave floor and surfing (Q3:
        // they come there, never fishing or the patches), locked until the party's tier reaches them
        for (int g : {int(GGrass), int(GSurf)})
        {
            if (a.groups[g].empty()) continue;
            for (const TierOnly& t : w.tierOnly)
            {
                Card cd;
                cd.species = t.species;
                cd.method = g == GGrass ? 0 : 3;
                cd.lo = t.lo; cd.hi = t.hi; cd.chance = t.percent;
                cd.tierFrom = t.from;
                cd.tierLocked = !t.reached;
                cd.partyLevel = t.partyLevel;
                a.groups[g].push_back(cd);
            }
        }
        // the shaking grass shows once every overworld trainer of the place is beaten
        const std::set<int> ids = rd.trainersOf(place);
        a.trainers = int(ids.size());
        for (int id : ids) if (id >= 0 && id < 1024 && beatenNow[id]) a.beaten++;
        a.locked = !a.groups[GShaking].empty() && a.beaten < a.trainers;
        for (int g = 0; g < GroupCount; g++)
        {
            if (g == GShaking && a.locked) continue;
            for (const Card& cd : a.groups[g])
                if (!cd.tierLocked && std::find(a.kinds.begin(), a.kinds.end(), cd.species) == a.kinds.end()) a.kinds.push_back(cd.species);
        }
        for (int sp : a.kinds)
        {
            if (sp > 0 && sp < 2048 && dexCaught[sp]) a.caught++;
            if (sp > 0 && sp < 2048 && (dexSeen[sp] || dexCaught[sp])) a.seen++;
        }
        return a;
    }

    void build(RouteDex& rd)
    {
        builtRom = rom;
        if (rom) map.load(rom, romLen);
        rd.addOurPlaces(map);
        spots.assign(map.places().size(), Spot());
        here = -1;
        // which seen places hold each species (what the player may know: locked shaking grass left out)
        inPlaces.clear();
        wildJson.clear();   // (asked again: the tier may have changed)
        std::map<std::string, Area> areas;
        for (const std::string& s : rd.seen)
            if (rd.placeFiles.count(s)) areas[s] = areaOf(rd, s, wildOf(rd, s, -1));
        for (const auto& [name, a] : areas)
            for (int sp : a.kinds) inPlaces[sp].push_back(name);
        // reached: the fog of war's one rule (RouteDex::reached, shared with the Town Map and the
        // Pokedex's Area tab): the game's own record (the place's arrive flag; a trainer of it
        // beaten), the places walked through (the seen file), where the player is, a route between
        // two places reached
        std::vector<std::string> names(spots.size());
        std::vector<bool> game(spots.size(), false);
        for (size_t i = 0; i < spots.size(); i++)
        {
            const UnovaMap::Place& pl = map.places()[i];
            auto z = rd.zones.find(pl.zone);
            if (z == rd.zones.end() || pl.kind == UnovaMap::Hidden) continue;   // (name stays empty: not shown)
            names[i] = z->second.name;
            game[i] = rd.gameRecord(pl.arriveFlag, names[i], flagsNow);
        }
        const std::vector<bool> reached = rd.reached(map, names, game, lastHere, here);
        visitedCount = rd.visitedCount();
        for (size_t i = 0; i < spots.size(); i++)
        {
            Spot& s = spots[i];
            if (names[i].empty()) continue;
            s.name = names[i];
            s.visited = reached[i];
            s.here = int(i) == here;
            s.hasWild = rd.placeFiles.count(s.name) > 0;
            s.wild = wildOf(rd, s.name, map.places()[i].zone);
            s.dungeon = s.wild.dungeon;
            s.cave = s.wild.cave;
            if (s.hasWild)
            {
                auto it = areas.find(s.name);
                s.area = it != areas.end() ? it->second : areaOf(rd, s.name, s.wild);
                // NEW: kinds found in no other seen area and not caught yet
                for (int sp : s.area.kinds)
                    if (isNew(sp, s.name)) s.area.fresh++;
            }
        }
        built = true;
    }

    bool isNew(int sp, const std::string& place) const
    {
        if (sp > 0 && sp < 2048 && dexCaught[sp]) return false;
        auto it = inPlaces.find(sp);
        if (it == inPlaces.end()) return true;
        for (const std::string& n : it->second) if (n != place) return false;
        return true;
    }

    // What the engine says of a place's wild Pokemon at the party's tier (duo_wild_info: the
    // tables its battles roll with and the game draws from), over every zone of that name and the
    // map place's own zone (`mapZone`, -1 none): a dungeon by its zone, a route's tier lists by its
    // encounter file. Asked once per zone and tier (wildJson, cleared by build()).
    Wild wildOf(const RouteDex& rd, const std::string& place, int mapZone)
    {
        std::vector<std::pair<int, int>> asks;   // (zone, encounter file)
        if (mapZone >= 0) { auto z = rd.zones.find(mapZone); asks.push_back({mapZone, z == rd.zones.end() ? -1 : z->second.encFile}); }
        for (const auto& [zone, z] : rd.zones)
            if (z.name == place && zone != mapZone) asks.push_back({zone, z.encFile});
        Wild w;
        std::set<int> listed;
        for (const auto& [zone, file] : asks)
        {
            const long long key = (long long)zone << 20 | (long long)(file & 0xFFFFF);
            auto it = wildJson.find(key);
            if (it == wildJson.end())
            {
                QJsonObject o;
                if (char* text = duo_wild_info(zone, file, tierNow.tier))
                {
                    o = QJsonDocument::fromJson(QByteArray(text)).object();
                    duo_string_free(text);
                }
                it = wildJson.emplace(key, o).first;
            }
            const QJsonObject& o = it->second;
            if (o.isEmpty()) continue;
            auto row = [](const QJsonValue& v, double* out) {
                const QJsonObject t = v.toObject();
                for (int k = 0; k < 5; k++) out[k] = t[TierKeys[k]].toDouble();
            };
            const bool dungeon = o["dungeon"].toBool();
            if (!w.known || (dungeon && !w.dungeon))   // (a dungeon's zone speaks for the place)
            {
                w.known = true;
                w.dungeon = dungeon;
                w.cave = o["habitat"].toString().contains("cave");
                row(o["odds"], w.odds);
                if (dungeon)
                {
                    row(o["strong_odds"], w.strong);
                    const QJsonArray ch = o["strong_chance"].toArray();
                    w.strongTimes = ch.size() == 2 ? ch[0].toInt() : 0;
                    w.strongOf = ch.size() == 2 ? ch[1].toInt() : 0;
                    w.levelStep = o["level_step"].toInt();
                    w.strongStep = o["strong_step"].toInt();
                }
            }
            for (const QJsonValue& v : o["tier_only"].toArray())
            {
                const QJsonObject t = v.toObject();
                TierOnly to;
                to.species = t["species"].toInt();
                if (!to.species || !listed.insert(to.species).second) continue;
                to.from = std::clamp(t["from_index"].toInt(), 0, 4);
                to.percent = t["percent"].toInt();
                to.reached = t["reached"].toBool();
                const QJsonArray lv = t["levels"].toArray();
                to.partyLevel = lv.size() != 2;
                if (!to.partyLevel)
                {
                    to.lo = std::min(100, lv[0].toInt() + o["level_step"].toInt());
                    to.hi = std::min(100, lv[1].toInt() + o["level_step"].toInt());
                }
                w.tierOnly.push_back(to);
            }
        }
        return w;
    }

    // ---- the model's helpers -----------------------------------------------------------------------
    std::vector<UnovaMap::Mark> marks() const
    {
        std::vector<UnovaMap::Mark> m(spots.size());
        for (size_t i = 0; i < spots.size(); i++)
        {
            // (a place not reached yet isn't drawn at all: no spot, no name, no road)
            m[i].hidden = spots[i].name.empty() || !spots[i].visited;
            m[i].seen = spots[i].visited;
            m[i].here = spots[i].here;
            m[i].flag = spots[i].visited && spots[i].hasWild && spots[i].area.fresh > 0;
            if (i < map.places().size() && map.places()[i].ours) m[i].dungeon = PlaceBanner::DungeonAccent(map.places()[i].zone);
        }
        return m;
    }
    int firstVisible() const
    {
        for (size_t i = 0; i < spots.size(); i++) if (!spots[i].name.empty() && spots[i].visited) return int(i);
        for (size_t i = 0; i < spots.size(); i++) if (!spots[i].name.empty()) return int(i);
        return 0;
    }
    const Spot* spot() const { return cursor >= 0 && cursor < int(spots.size()) ? &spots[cursor] : nullptr; }
    const Area* area() const
    {
        const Spot* s = spot();
        return s && s->hasWild ? &s->area : nullptr;
    }
    static bool shownLockedGroup(const Area& a, int g) { return g == GShaking && a.locked; }
    bool shownLocked(const Area& a) const { return shownLockedGroup(a, group); }
    static std::vector<int> litGroups(const Area& a)
    {
        std::vector<int> out;
        for (int g = 0; g < GroupCount; g++) if (!a.groups[g].empty()) out.push_back(g);
        return out;
    }
    void setGroup(int g)
    {
        const Area* a = area();
        if (!a || a->groups[g].empty()) return;
        group = g;
        cardFocus = 0;
        sc.reset();
    }
    void stepGroup(const std::vector<int>& lit, int by)
    {
        if (lit.empty()) return;
        auto it = std::find(lit.begin(), lit.end(), group);
        int at = it == lit.end() ? 0 : int(it - lit.begin());
        at = (at + by + int(lit.size())) % int(lit.size());
        setGroup(lit[at]);
    }
    bool openArea()
    {
        const Spot* s = spot();
        if (!s) return false;
        if (!s->visited) { message = QString("You haven't been to %1 yet.").arg(QString::fromStdString(s->name)); return false; }
        if (!s->hasWild) { message = QString("No wild Pokémon live in %1.").arg(QString::fromStdString(s->name)); return false; }
        const std::vector<int> lit = litGroups(s->area);
        level = LvArea;
        group = lit.empty() ? 0 : lit[0];
        cardFocus = 0;
        railFocus = false;
        sc.reset();
        message.clear();
        return true;
    }
    void keepCardInView() { sc.show(cardFocus / std::max(1, lastCols)); }   // (the view moves only when the focus would leave it)
    QString groupName(const Spot& s, int g) const
    {
        static const char* names[GroupCount] = {"Grass", "Shaking grass", "Surfing", "Fishing"};
        if (g == GShaking && s.cave) return "Dust clouds";
        if (g == GGrass && s.cave) return "Cave floor";
        return names[g];
    }
    static QString kindName(const Spot& s, const UnovaMap::Place& pl)
    {
        if (s.dungeon) return "Dungeon";
        const QString n = QString::fromStdString(s.name);
        if (pl.kind == UnovaMap::Route) return n.contains("Bridge") ? "Bridge" : "Route";
        if (pl.kind == UnovaMap::Town) return n.contains("City") ? "City" : "Town";
        if (n.contains("Ranch")) return "Ranch";
        if (n.contains("Cave") || n.contains("Tunnel")) return "Cave";
        if (n.contains("Forest") || n.contains("Woods")) return "Forest";
        return "Place";
    }
    QJsonObject areaJson(const Spot& s, bool full) const
    {
        const Area& a = s.area;
        QJsonObject o{{"kinds", int(a.kinds.size())}, {"caught", a.caught}, {"seen", a.seen}, {"new", a.fresh}, {"locked", a.locked},
                      {"trainers", a.trainers}, {"beaten", a.beaten}};
        QJsonArray groups;
        for (int g = 0; g < GroupCount; g++)
        {
            QJsonObject gj{{"group", g}, {"name", groupName(s, g)}, {"count", int(a.groups[g].size())}, {"locked", shownLockedGroup(a, g)}};
            if (full && !shownLockedGroup(a, g))
            {
                QJsonArray cards;
                for (const Card& cd : a.groups[g])
                {
                    QJsonObject cj{{"species", cd.species}, {"name", cardName(cd)}, {"method", cd.method}, {"lo", cd.lo}, {"hi", cd.hi},
                                   {"chance", cd.chance}, {"status", cd.tierLocked ? 0 : statusOf(cd.species)}, {"new", !cd.tierLocked && isNew(cd.species, s.name)}};
                    if (cd.tierFrom) { cj["tier_from"] = cd.tierFrom; cj["tier_locked"] = cd.tierLocked; cj["party_level"] = cd.partyLevel; }
                    cards.append(cj);
                }
                gj["cards"] = cards;
            }
            groups.append(gj);
        }
        o["groups"] = groups;
        // the odds at the party's tier (duo_wild_info): `odds` its ordinary row; a dungeon's `strong`
        // (its strong ones and every patch), `strong_chance`, `level_step`, `strong_step`
        if (s.wild.known)
        {
            QJsonArray r;
            for (double v : s.wild.odds) r.append(v);
            o["odds"] = r;
            o["tier"] = tierNow.tier;
            o["odds_label"] = oddsLabel("Odds");
            if (s.dungeon)
            {
                QJsonArray st;
                for (double v : s.wild.strong) st.append(v);
                o["strong"] = st;
                o["strong_chance"] = QJsonArray{s.wild.strongTimes, s.wild.strongOf};
                o["level_step"] = s.wild.levelStep;
                o["strong_step"] = s.wild.strongStep;
            }
            QJsonArray only;
            for (const TierOnly& to : s.wild.tierOnly)
                only.append(QJsonObject{{"species", to.species}, {"from", to.from}, {"percent", to.percent}, {"reached", to.reached}, {"party_level", to.partyLevel}});
            o["tier_only"] = only;
        }
        return o;
    }
    // 2 caught, 1 seen, 0 not seen
    int statusOf(int sp) const { return sp <= 0 || sp >= 2048 ? 0 : dexCaught[sp] ? 2 : dexSeen[sp] ? 1 : 0; }

    // ---- drawing: shared bits ------------------------------------------------------------------------
    static QRectF At(const Hits& H, const Canvas& c, qreal x, qreal y, qreal w, qreal h)
    {
        return QRectF(H.panel.left() + c.u(x), H.panel.top() + c.u(y), c.u(w), c.u(h));
    }
    // from the panel's right edge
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
    static void bar(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal part, const QColor& colour)
    {
        QPainterPath trough;
        trough.addRoundedRect(r, r.height() / 2, r.height() / 2);
        p.fillPath(trough, t.edge);
        if (part <= 0) return;
        QPainterPath fill;
        fill.addRoundedRect(QRectF(r.left(), r.top(), std::max(r.height(), r.width() * std::min<qreal>(1, part)), r.height()), r.height() / 2, r.height() / 2);
        p.fillPath(fill, colour);
        (void)c;
    }
    // caught (a ball in the Pokedex's colour), seen (an eye), not seen ("?")
    static void mark(QPainter& p, const Canvas& c, const Theme& t, QPointF centre, int status, qreal size = 14)
    {
        const qreal r = c.u(size / 2);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        if (status == 2)
        {
            QPainterPath ball, top;
            ball.addEllipse(centre, r, r);
            top.addRect(QRectF(centre.x() - r, centre.y() - r, 2 * r, r));
            p.fillPath(ball, MenuStyle::White);
            p.fillPath(ball.intersected(top), t.accent(AccentPokedex));
            p.setPen(QPen(MenuStyle::White, std::max<qreal>(1, c.u(1.6))));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(centre, r, r);
        }
        else if (status == 1)
        {
            p.setPen(QPen(t.textDim, std::max<qreal>(1, c.u(2))));
            p.setBrush(t.surfaceRaised);
            p.drawEllipse(centre, r * 1.15, r * 0.72);
            p.setPen(Qt::NoPen);
            p.setBrush(t.textDim);
            p.drawEllipse(centre, r * 0.3, r * 0.3);
        }
        else
        {
            Font(p, c, 12);
            Text(p, QRectF(centre.x() - r * 2, centre.y() - r * 2, r * 4, r * 4), Qt::AlignCenter, "?", t.textDim);
        }
        p.restore();
    }
    // a Pokemon's small picture in a round badge ("?" when it hasn't been seen)
    void monBadge(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int sp, int status)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor(0, 0, 0, 50));
        p.setPen(QPen(status ? Mix(t.frame, t.textDim, 0.25) : t.frame, std::max<qreal>(1, c.u(2)), status ? Qt::SolidLine : Qt::DotLine));
        p.drawEllipse(r);
        if (status) MenuIcons::Draw(p, r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), GameData::MonIcon(sp));
        else { Font(p, c, 12); Text(p, r, Qt::AlignCenter, "?", t.textDim); }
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
        keyButton(p, c, t, H.close, "B", level == LvArea ? "Map" : "Close", false);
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
    void header(QPainter& p, const Canvas& c, const Theme& t, const Hits& H, const QString& title, const QString& right)
    {
        const qreal top = c.phone ? 28 : 24, left = c.phone ? 28 : 24;
        Font(p, c, 26);
        const QRectF tr = At(H, c, left, top, 600, 30);
        Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, title, MenuStyle::OwnPalette() != 0 ? t.title : t.accent(AccentPokedex));   // (a colour direction: its row's)
        const qreal tw = p.fontMetrics().horizontalAdvance(title);
        chip(p, c, t, QPointF(tr.left() + tw + c.u(12), tr.center().y() - c.u(9)), SeasonNames[seasonNow & 3], Blue);
        Font(p, c, 16);
        Text(p, AtR(H, c, c.phone ? 100 : 24, top, 520, 30), Qt::AlignRight | Qt::AlignVCenter, right, t.textDim);
    }
    void kv(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& k, const QString& v, const QColor& vc = QColor())
    {
        Font(p, c, 16);
        Text(p, r, Qt::AlignLeft | Qt::AlignVCenter, k, t.textDim);
        Text(p, r, Qt::AlignRight | Qt::AlignVCenter, p.fontMetrics().elidedText(v, Qt::ElideRight, int(r.width() * 0.72)), vc.isValid() ? vc : t.text);
    }
    // the trainers' dots (at most 12 drawn) + "n / m trainers", right-aligned in r
    // (`room`: more trainers than this = the count alone, where the row is short)
    void pips(QPainter& p, const Canvas& c, const QRectF& r, int beaten, int total, bool centre = false, int room = 12)
    {
        Font(p, c, 16);
        const QString label = QString("%1 / %2 trainers").arg(beaten).arg(total);
        const int dots = total > room ? 0 : std::min(total, 12);
        const qreal d = c.u(12), gap = c.u(5), lw = p.fontMetrics().horizontalAdvance(label), w = dots * (d + gap) + c.u(4) + lw;
        qreal x = centre ? r.center().x() - w / 2 : r.right() - w;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < dots; i++)
        {
            const bool done = i < (total > 12 ? beaten * 12 / std::max(1, total) : beaten);
            p.setPen(QPen(Amber, std::max<qreal>(1, c.u(2))));
            p.setBrush(done ? QBrush(Amber) : QBrush(Qt::NoBrush));
            p.drawEllipse(QRectF(x, r.center().y() - d / 2, d, d));
            x += d + gap;
        }
        p.restore();
        Text(p, QRectF(x + c.u(4), r.top(), lw + c.u(4), r.height()), Qt::AlignLeft | Qt::AlignVCenter, label, Amber);
    }
    // odds: four chips in the rarities' colours (plain = the rest, not shown); `compact` = the
    // percent alone (the colour names the rarity: the map's side panel)
    qreal rarityChips(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const double* odds, bool compact = false)
    {
        qreal x = r.left(), y = r.top();
        for (int k = 1; k < 5; k++)
        {
            if (odds[k] <= 0) continue;
            const QString label = compact ? QString("%1 %").arg(odds[k], 0, 'g', 3) : QString("%1 %2 %").arg(TierNames[k]).arg(odds[k], 0, 'g', 3);
            Font(p, c, 12);
            const qreal w = p.fontMetrics().horizontalAdvance(label.toUpper()) + c.u(16 + 12);
            if (x + w > r.right() + 1 && x > r.left()) { x = r.left(); y += c.u(24); }
            x += chip(p, c, t, QPointF(x, y), label, AffixScreens::TierColor(k)) + c.u(6);
        }
        return y + c.u(20) - r.top();   // (the height used)
    }
    // The odds a group's wild Pokemon roll with: a dungeon's shaking grass / dust clouds are all
    // strong (its strong odds); everything else the place's ordinary row
    static const double* groupOdds(const Spot& s, int g) { return s.dungeon && g == GShaking ? s.wild.strong : s.wild.odds; }
    // "Odds · Gifted party" ("Odds · no party tier"): the odds' label, the party's tier named
    QString oddsLabel(const QString& what) const
    {
        if (!tierNow.known || tierNow.tier <= 0) return QString("%1 · no party tier").arg(what);
        return QString("%1 · %2 party").arg(what, tierNow.word);
    }
    // "1 in 3 strong" (a dungeon's ordinary encounters)
    static QString strongWords(const Spot& s) { return s.wild.strongOf > 0 ? QString("%1 in %2 strong").arg(s.wild.strongTimes).arg(s.wild.strongOf) : QString("strong"); }

    // ---- drawing: the map ------------------------------------------------------------------------------
    void paintMap(QPainter& p, const Canvas& c, const Theme& t, Hits& H)
    {
        int visited = 0, kinds = 0, caught = 0;
        std::set<int> all;
        for (const Spot& s : spots)
        {
            if (s.name.empty() || !s.visited) continue;
            visited++;
            if (s.hasWild) for (int sp : s.area.kinds) all.insert(sp);
        }
        for (int sp : all) { kinds++; if (statusOf(sp) == 2) caught++; }
        header(p, c, t, H, "Route Pokédex", QString("%1 place%2 seen · Caught %3 / %4").arg(visited).arg(visited == 1 ? "" : "s").arg(caught).arg(kinds));

        const qreal sideW = c.phone ? 430 : 372;
        const QRectF box = c.phone ? QRectF(H.panel.left() + c.u(24), H.panel.top() + c.u(88), H.panel.width() - c.u(24 + 16 + sideW + 22), c.u(428 + ex))
                                   : At(H, c, 24, 68, 548, 388 + ex);
        const QRectF side = c.phone ? AtR(H, c, 22, 88, sideW, 428 + ex) : AtR(H, c, 24, 68, sideW, 388 + ex);
        card(p, c, t, box, 14, true);
        H.map = box.adjusted(c.u(6), c.u(6), -c.u(6), -c.u(6));
        H.reach = c.u(c.phone ? 26 : 14);
        if (!map.ok())
        {
            Font(p, c, 16);
            Text(p, box, Qt::AlignCenter, "The map isn't in this ROM.", t.textDim);
        }
        else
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
            // the cursor: the travelling ring round the place (and its name beside it on a phone)
            const QPointF at = map.placePoint(cursor);
            const qreal r = std::max<qreal>(c.u(c.phone ? 20 : 15), map.scale() * 7.5);
            QPainterPath ring;
            ring.addRoundedRect(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r), r * 0.45, r * 0.45);
            MenuStyle::DrawSelection(p, ring, std::max<qreal>(1.5, c.u(4)), t, true);
            p.restore();
        }
        // the map's own buttons: whole region / close-up, back to where you are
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
            auto item = [&](const QColor& col, int shape, const QString& label) {
                const QRectF d(x, y + c.u(3), c.u(10), c.u(10));
                if (shape == 2) DungeonKey(p, d.center(), c.u(5), t.edge);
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
            QPainterPath back;
            back.addRoundedRect(QRectF(box.left() + c.u(8), y - c.u(4), c.u(376), c.u(24)), c.u(8), c.u(8));
            p.fillPath(back, QColor(0, 0, 0, 110));
            item(t.you, 1, "You are here");
            item(MenuStyle::White, 0, "Seen");
            item(Green, 2, "Dungeon");
            item(t.you, 1, "New Pokémon");
        }

        // the place under the cursor
        card(p, c, t, side);
        const Spot* s = spot();
        const qreal pad = c.u(16);
        const QRectF in = side.adjusted(pad, pad, -pad, -pad);
        qreal y = in.top();
        if (s)
        {
            const UnovaMap::Place& pl = map.places()[cursor];
            Font(p, c, 20);
            Text(p, QRectF(in.left(), y, in.width(), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, QString::fromStdString(s->name), MenuStyle::White);
            y += c.u(32);
            qreal x = in.left();
            x += chip(p, c, t, QPointF(x, y), kindName(*s, pl), t.textDim) + c.u(6);
            if (s->here) x += chip(p, c, t, QPointF(x, y), "You are here", t.youText) + c.u(6);
            else if (s->visited) x += chip(p, c, t, QPointF(x, y), "Seen", Green) + c.u(6);
            else x += chip(p, c, t, QPointF(x, y), "Not yet", t.textDim) + c.u(6);
            if (s->visited && s->hasWild && s->area.fresh > 0) chip(p, c, t, QPointF(x, y), QString("%1 new").arg(s->area.fresh), t.youText);
            y += c.u(34);
            const qreal rowH = c.u(c.phone ? 30 : 26);
            if (!s->visited)
            {
                Font(p, c, 16);
                Text(p, QRectF(in.left(), y, in.width(), c.u(60)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                     "You haven't been there yet. Its Pokémon show once you have.", t.textDim);
            }
            else if (!s->hasWild)
            {
                Font(p, c, 16);
                Text(p, QRectF(in.left(), y, in.width(), c.u(40)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, "No wild Pokémon live here.", t.textDim);
            }
            else
            {
                const Area& a = s->area;
                kv(p, c, t, QRectF(in.left(), y, in.width(), rowH), "Caught", QString("%1 / %2").arg(a.caught).arg(a.kinds.size()));
                y += rowH;
                bar(p, c, t, QRectF(in.left(), y, in.width(), c.u(6)), a.kinds.empty() ? 0 : qreal(a.caught) / a.kinds.size(), t.you);
                y += c.u(16);
                for (int g = 0; g < GroupCount; g++)
                {
                    if (a.groups[g].empty()) continue;
                    const QRectF row(in.left(), y, in.width(), rowH);
                    if (shownLockedGroup(a, g))
                    {
                        Font(p, c, 16);
                        Text(p, row, Qt::AlignLeft | Qt::AlignVCenter, groupName(*s, g), t.textDim);
                        pips(p, c, row, a.beaten, a.trainers, false, 6);
                    }
                    else
                    {
                        int lo = 100, hi = 0;
                        std::set<int> kindsHere;
                        for (const Card& cd : a.groups[g])
                        {
                            if (cd.tierLocked) continue;
                            if (!cd.partyLevel) { lo = std::min(lo, cd.lo); hi = std::max(hi, cd.hi); }
                            kindsHere.insert(cd.species);
                        }
                        kv(p, c, t, row, groupName(*s, g), QString("%1 kind%2 · Lv %3").arg(kindsHere.size()).arg(kindsHere.size() == 1 ? "" : "s")
                                                              .arg(lo == hi ? QString::number(lo) : QString("%1–%2").arg(lo).arg(hi)));
                    }
                    y += rowH;
                }
                if (s->wild.known)
                {
                    // the odds at the party's tier; a dungeon also its strong ones' (1 in 3 of its
                    // encounters and every shaking grass / dust cloud)
                    y += c.u(4);
                    Font(p, c, 12);
                    Text(p, QRectF(in.left(), y, in.width(), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter, oddsLabel("Odds").toUpper(), t.textDim);
                    y += c.u(18);
                    y += rarityChips(p, c, t, QRectF(in.left(), y, in.width(), c.u(44)), s->wild.odds, true) + c.u(6);
                    if (s->dungeon)
                    {
                        Font(p, c, 12);
                        Text(p, QRectF(in.left(), y, in.width(), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter,
                             QString("Strong ones · %1 · all %2").arg(s->wild.strongOf > 0 ? QString("%1 in %2").arg(s->wild.strongTimes).arg(s->wild.strongOf) : QString("some"),
                                                                       s->cave ? "dust clouds" : "shaking grass").toUpper(), t.textDim);
                        y += c.u(18);
                        y += rarityChips(p, c, t, QRectF(in.left(), y, in.width(), c.u(44)), s->wild.strong, true) + c.u(6);
                    }
                }
                // its Pokemon as small pictures with their marks (as many rows as fit)
                y += c.u(8);
                const qreal cell = c.u(c.phone ? 44 : 40), gap = c.u(8), bottom = in.bottom() - c.u(c.phone ? 64 : 56);
                const int cols = std::max(1, int((in.width() + gap) / (cell + gap)));
                const int rows = std::max(0, int((bottom - y + gap) / (cell + gap)));
                const int room = cols * rows, n = int(a.kinds.size());
                for (int i = 0; i < n && i < room; i++)
                {
                    const QRectF r(in.left() + (i % cols) * (cell + gap), y + (i / cols) * (cell + gap), cell, cell);
                    if (i == room - 1 && n > room)
                    {
                        Font(p, c, 16);
                        Text(p, r, Qt::AlignCenter, QString("+%1").arg(n - room + 1), t.textDim);
                        break;
                    }
                    const int st = statusOf(a.kinds[i]);
                    monBadge(p, c, t, r, a.kinds[i], st);
                    if (st) mark(p, c, t, QPointF(r.right() - c.u(4), r.bottom() - c.u(4)), st, 12);
                }
            }
            // the way in
            if (s->visited && s->hasWild)
            {
                H.open = QRectF(in.left(), in.bottom() - c.u(c.phone ? 52 : 44), in.width(), c.u(c.phone ? 52 : 44));
                keyButton(p, c, t, H.open, c.phone ? "" : "A", "See its Pokémon", true);
            }
        }
        if (!c.phone)
        {
            QString text = message;
            if (text.isEmpty())
            {
                const QString hereName = here >= 0 ? QString::fromStdString(spots[here].name) : QString();
                text = hereName.isEmpty() ? "Pick a place to see what lives there."
                                          : QString("You are %1 %2. Pick a place to see what lives there.").arg(hereName.startsWith("Route") ? "on" : "in", hereName);
            }
            p.save();
            p.setOpacity(0.92);
            MenuStyle::Strip(p, c, At(H, c, 24, 468 + ex, 548, 48), t, text);
            p.restore();
            Font(p, c, 12);
            Text(p, AtR(H, c, 160, 468 + ex, 260, 48), Qt::AlignRight | Qt::AlignVCenter, "A open · L/R zoom · Y you · B close", t.textDim);
        }
        else if (!message.isEmpty())
        {
            Font(p, c, 12);
            Text(p, QRectF(box.left() + c.u(14), box.bottom() - c.u(26), box.width() - c.u(28), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, message, t.textDim);
        }
        closeButton(p, c, t, H);
    }

    // ---- drawing: an area's panel ------------------------------------------------------------------------
    void paintArea(QPainter& p, const Canvas& c, const Theme& t, Hits& H)
    {
        const Spot* s = spot();
        if (!s || !s->hasWild) { level = LvMap; paintMap(p, c, t, H); return; }
        const Area& a = s->area;
        if (a.groups[group].empty()) { const std::vector<int> lit = litGroups(a); group = lit.empty() ? 0 : lit[0]; }
        header(p, c, t, H, QString::fromStdString(s->name),
               c.phone ? QString("Caught %1 / %2").arg(a.caught).arg(a.kinds.size())
                       : QString("Caught %1 / %2 · Seen %3 / %2").arg(a.caught).arg(a.kinds.size()).arg(a.seen));

        // the way back to the map, and what kind of place this is
        const qreal rowTop = c.phone ? 88 : 68, rowH = c.phone ? 52 : 40;
        H.back = At(H, c, 24, rowTop, c.phone ? 120 : 104, rowH);
        MenuStyle::Flat(p, c, H.back, c.u(10), t);
        Font(p, c, 16);
        Text(p, H.back, Qt::AlignCenter, "◀ Map", t.text);
        if (!c.phone)
        {
            qreal x = H.back.right() + c.u(14);
            const qreal y = H.back.center().y() - c.u(10);
            x += chip(p, c, t, QPointF(x, y), kindName(*s, map.places()[cursor]), t.textDim) + c.u(6);
            if (s->here) x += chip(p, c, t, QPointF(x, y), "You are here", t.youText) + c.u(6);
            if (a.fresh > 0) x += chip(p, c, t, QPointF(x, y), QString("%1 new").arg(a.fresh), t.youText) + c.u(6);
            if (s->wild.known)
            {
                // "Odds · Gifted party" and the group's row (a dungeon's patches: the strong row)
                Font(p, c, 12);
                const QString label = oddsLabel("Odds");
                const qreal lw = p.fontMetrics().horizontalAdvance(label) + c.u(10);
                Text(p, QRectF(x + c.u(8), y, lw, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, label, t.textDim);
                rarityChips(p, c, t, QRectF(x + c.u(8) + lw, y, H.panel.right() - x - lw - c.u(36), c.u(20)), groupOdds(*s, group));
            }
        }

        // the methods: a rail down the left (a phone: pills in the back button's row)
        for (int g = 0; g < GroupCount; g++)
        {
            static const qreal pillX[GroupCount] = {160, 322, 534, 676}, pillW[GroupCount] = {150, 200, 130, 130};
            const QRectF r = c.phone ? At(H, c, pillX[g], rowTop, pillW[g], 52) : At(H, c, 24, 128 + 64 * g, 180, 52);
            const bool lit = !a.groups[g].empty(), sel = g == group;
            if (lit) H.rail.push_back({g, r});
            QPainterPath path;
            path.addRoundedRect(r, c.u(14), c.u(14));
            if (sel)
            {
                p.fillPath(path, MenuStyle::SelectionFill(r, t));
                MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
            }
            else card(p, c, t, r);
            Font(p, c, c.phone ? 16 : 16);
            Text(p, r.adjusted(c.u(14), 0, -c.u(30), 0), Qt::AlignLeft | Qt::AlignVCenter, groupName(*s, g), lit ? t.text : t.textDim);
            Font(p, c, 12);
            Text(p, r.adjusted(0, 0, -c.u(14), 0), Qt::AlignRight | Qt::AlignVCenter,
                 !lit ? QString("–") : shownLockedGroup(a, g) ? QString("?") : QString::number(a.groups[g].size()), sel ? t.text : t.textDim);
            if (sel && railFocus && showFocus && !c.phone) MenuStyle::Focus(p, c, r, c.u(14), t);
        }

        const std::vector<Card>& cards = a.groups[group];
        const bool locked = shownLocked(a);
        QString strip;
        if (locked)
        {
            // the shaking grass / dust clouds before the place's trainers are beaten
            const QRectF r = c.phone ? QRectF(H.panel.left() + c.u(24), H.panel.top() + c.u(156), H.panel.width() - c.u(48), c.u(360 + ex)) : At(H, c, 222, 128, 738, 330 + ex);
            p.save();
            QPainterPath path;
            path.addRoundedRect(r, c.u(14), c.u(14));
            p.fillPath(path, t.surfaceBand);
            p.setClipPath(path);
            p.setPen(QPen(QColor(255, 255, 255, 7), c.u(7)));
            for (qreal x = r.left() - r.height(); x < r.right(); x += c.u(20)) p.drawLine(QPointF(x, r.bottom()), QPointF(x + r.height(), r.top()));
            p.setClipping(false);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2)), Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            p.restore();
            qreal y = r.top() + c.u(78);
            Font(p, c, 32);
            Text(p, QRectF(r.left(), y, r.width(), c.u(40)), Qt::AlignCenter, "? ? ?", MenuStyle::White);
            y += c.u(58);
            Font(p, c, 16);
            Text(p, QRectF(r.left(), y, r.width(), c.u(22)), Qt::AlignCenter, s->cave ? "Something stirs in the dust here." : "Something rustles in the grass here.", t.text);
            y += c.u(30);
            const QString nm = QString::fromStdString(s->name);
            Text(p, QRectF(r.left(), y, r.width(), c.u(22)), Qt::AlignCenter,
                 QString("Beat every trainer %1 %2 to see what it is.").arg(nm.startsWith("Route") ? "on" : "in", nm), t.textDim);
            y += c.u(42);
            pips(p, c, QRectF(r.left(), y, r.width(), c.u(22)), a.beaten, a.trainers, true);
            if (s->dungeon)
            {
                y += c.u(40);
                Font(p, c, 12);
                Text(p, QRectF(r.left(), y, r.width(), c.u(18)), Qt::AlignCenter, "Whatever it is, it is never ordinary here:", t.textDim);
                // (centred: the chips' width is measured first)
                y += c.u(22);
                rarityChips(p, c, t, QRectF(r.center().x() - c.u(190), y, c.u(400), c.u(20)), s->wild.strong);
            }
            strip = s->cave ? "Dust clouds puff up as you walk through the cave." : "Shaking grass shows up as you walk through tall grass.";
            H.list = QRectF();
            spriteShown = false;
        }
        else
        {
            // the cards (desk: a grid of 3; a phone: rows) and the card in focus at the right
            const QRectF list = c.phone ? QRectF(H.panel.left() + c.u(20), H.panel.top() + c.u(156), c.u(700), c.u(364 + ex)) : At(H, c, 222, 124, 514, 338 + ex);
            const int cols = c.phone ? 1 : 3;
            const qreal cw = c.phone ? c.u(692) : c.u(156), chh = c.phone ? c.u(64) : c.u(100), gx = c.u(c.phone ? 0 : 21), gy = c.u(c.phone ? 8 : 15),
                        inset = c.u(4);
            lastCols = cols;
            H.list = list;
            H.rowStep = chh + gy;
            const int rowsN = (int(cards.size()) + cols - 1) / cols;
            sc.layout(H.rowStep, std::max(1, int((list.height() - 2 * inset + gy) / H.rowStep)), rowsN);
            sc.step();
            H.maxScroll = sc.maxTop() * H.rowStep;
            const qreal scrollPx = sc.top() * H.rowStep + sc.offsetPx();
            cardFocus = std::clamp(cardFocus, 0, std::max(0, int(cards.size()) - 1));
            int maxChance = 1;
            for (const Card& cd : cards) maxChance = std::max(maxChance, cd.chance);
            p.save();
            p.setClipRect(list.adjusted(-c.u(10), 0, c.u(10), 0));
            for (int i = 0; i < int(cards.size()); i++)
            {
                const QRectF r(list.left() + inset + (i % cols) * (cw + gx), list.top() + inset + (i / cols) * H.rowStep - scrollPx, cw, chh);
                if (r.bottom() < list.top() - c.u(12) || r.top() > list.bottom() + c.u(12)) continue;
                H.cards.push_back({i, r.intersected(list)});
                paintCard(p, c, t, r, cards[i], *s, i == cardFocus, maxChance);
            }
            p.restore();
            if (H.maxScroll > 0)   // more above / below
            {
                const QRectF track(list.right() + c.u(c.phone ? 4 : 2), list.top() + inset, c.u(4), list.height() - 2 * inset);
                H.bar = track.adjusted(-c.u(10), 0, c.u(10), 0);   // (grab it: wider than it's drawn)
                QPainterPath tp, th;
                tp.addRoundedRect(track, c.u(2), c.u(2));
                th.addRoundedRect(sc.thumb(track, c.u(14)), c.u(2), c.u(2));
                p.fillPath(tp, t.edge);
                p.fillPath(th, t.frame);
            }
            const QRectF detail = c.phone ? QRectF(H.panel.left() + c.u(740), H.panel.top() + c.u(160), H.panel.right() - c.u(22) - (H.panel.left() + c.u(740)), c.u(356 + ex))
                                          : At(H, c, 748, 128, 212, 330 + ex);
            paintDetail(p, c, t, detail, cards.empty() ? nullptr : &cards[cardFocus], *s);
            int lo = 100, hi = 0, missing = 0;
            std::set<int> kindsHere;
            for (const Card& cd : cards)
            {
                if (cd.tierLocked) continue;   // (not known yet)
                if (!cd.partyLevel) { lo = std::min(lo, cd.lo); hi = std::max(hi, cd.hi); }
                kindsHere.insert(cd.species);
            }
            for (int sp : kindsHere) if (statusOf(sp) != 2) missing++;
            static const char* where[GroupCount] = {"in the grass", "in the shaking grass", "on the water", "on the line"};
            strip = QString("%1 kind%2 %3 · Lv %4 · %5").arg(kindsHere.size()).arg(kindsHere.size() == 1 ? "" : "s")
                        .arg(s->cave && group == GGrass ? "on the cave floor" : s->cave && group == GShaking ? "in the dust clouds" : where[group])
                        .arg(lo == hi ? QString::number(lo) : QString("%1–%2").arg(lo).arg(hi))
                        .arg(missing ? QString("%1 not caught yet").arg(missing) : QString("all caught"));
            // a dungeon's strong ones (the levels the cards can't show: the party's strongest + the step)
            if (s->dungeon && group != GShaking && s->wild.strongOf > 0)
                strip += QString(" · %1: your best Lv + %2").arg(strongWords(*s)).arg(s->wild.strongStep);
        }
        if (!c.phone)
        {
            p.save();
            MenuStyle::Strip(p, c, At(H, c, 24, 468 + ex, 560, 48), t, strip);
            p.restore();
            Font(p, c, 12);
            Text(p, AtR(H, c, 160, 468 + ex, 240, 48), Qt::AlignRight | Qt::AlignVCenter, "L/R method · B map", t.textDim);
        }
        closeButton(p, c, t, H);
    }

    // a card's levels ("LV 16–17"; a route's tier-only species: "YOUR LV")
    static QString cardLevels(const Card& cd)
    {
        if (cd.partyLevel) return "YOUR LV";
        return cd.lo == cd.hi ? QString("LV %1").arg(cd.lo) : QString("LV %1–%2").arg(cd.lo).arg(cd.hi);
    }
    // a tier-only species' card name: its own once the tier reaches it, else "Gifted party" (Q7)
    static QString cardName(const Card& cd)
    {
        return cd.tierLocked ? QString("%1 party").arg(AffixScreens::TierName(cd.tierFrom)) : GameData::SpeciesNamed(cd.species);
    }

    void paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Card& cd, const Spot& s, bool focus, int maxChance)
    {
        const int st = cd.tierLocked ? 0 : statusOf(cd.species);   // (a locked card keeps its species to itself)
        QPainterPath path;
        path.addRoundedRect(r, c.u(14), c.u(14));
        if (focus && !railFocus)
        {
            p.fillPath(path, MenuStyle::SelectionFill(r, t));
            MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
        }
        else card(p, c, t, r);
        const QString name = cardName(cd);
        const QString lv = cardLevels(cd);
        // a tier-only species: its tier's chip (the colour names the tier); else the method's
        const QString chipText = cd.tierFrom ? AffixScreens::TierName(cd.tierFrom) : QString(MethodChip[cd.method]);
        const QColor chipColour = cd.tierFrom ? AffixScreens::TierColor(cd.tierFrom) : t.textDim;
        const QColor nameColour = cd.tierLocked ? AffixScreens::TierColor(cd.tierFrom) : st ? t.text : t.textDim;
        const bool isNewHere = !cd.tierLocked && isNew(cd.species, s.name);
        if (c.phone)
        {
            monBadge(p, c, t, QRectF(r.left() + c.u(10), r.top() + c.u(10), c.u(44), c.u(44)), cd.species, st);
            Font(p, c, 20);
            Text(p, QRectF(r.left() + c.u(68), r.top() + c.u(8), c.u(240), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, name, nameColour);
            Font(p, c, 12);
            Text(p, QRectF(r.left() + c.u(68), r.top() + c.u(36), c.u(120), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, lv, t.textDim);
            qreal x = r.left() + c.u(150);
            if (!chipText.isEmpty() && !cd.tierLocked) x += chip(p, c, t, QPointF(x, r.top() + c.u(36)), chipText, chipColour) + c.u(6);
            if (isNewHere) chip(p, c, t, QPointF(x, r.top() + c.u(36)), "New", t.youText);
            if (!cd.tierLocked) mark(p, c, t, QPointF(r.left() + c.u(346), r.center().y()), st, 16);
            Font(p, c, 16);
            Text(p, QRectF(r.right() - c.u(216), r.top() + c.u(8), c.u(200), c.u(24)), Qt::AlignRight | Qt::AlignVCenter, QString("%1 %").arg(cd.chance), t.text);
            bar(p, c, t, QRectF(r.right() - c.u(216), r.top() + c.u(40), c.u(200), c.u(6)), qreal(cd.chance) / maxChance, Green);
            return;
        }
        monBadge(p, c, t, QRectF(r.left() + c.u(10), r.top() + c.u(9), c.u(44), c.u(44)), cd.species, st);
        Font(p, c, 16);
        // (a locked card: the tier's word on the name's line, "PARTY" before its levels: the card is narrow)
        const QString shownName = cd.tierLocked ? AffixScreens::TierName(cd.tierFrom) : name;
        Text(p, QRectF(r.left() + c.u(62), r.top() + c.u(10), r.width() - c.u(68), c.u(22)), Qt::AlignLeft | Qt::AlignVCenter,
             p.fontMetrics().elidedText(shownName, Qt::ElideRight, int(r.width() - c.u(68))), nameColour);
        Font(p, c, 12);
        Text(p, QRectF(r.left() + c.u(62), r.top() + c.u(33), r.width() - c.u(68), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter,
             cd.tierLocked ? QString("PARTY · %1").arg(lv) : lv, t.textDim);
        if (!cd.tierLocked) mark(p, c, t, QPointF(r.left() + c.u(20), r.bottom() - c.u(30)), st);
        if (!chipText.isEmpty() && !cd.tierLocked) chip(p, c, t, QPointF(r.left() + c.u(34), r.bottom() - c.u(40)), chipText, chipColour);
        Font(p, c, 12);
        Text(p, QRectF(r.right() - c.u(72), r.bottom() - c.u(40), c.u(60), c.u(18)), Qt::AlignRight | Qt::AlignVCenter, QString("%1 %").arg(cd.chance), t.text);
        bar(p, c, t, QRectF(r.left() + c.u(12), r.bottom() - c.u(17), r.width() - c.u(24), c.u(6)), qreal(cd.chance) / maxChance, Green);
        if (isNewHere)
        {
            // the NEW tag on the card's top edge, in the player's colour
            Font(p, c, 12);
            const QRectF tag(r.right() - c.u(46), r.top() - c.u(8), c.u(38), c.u(18));
            QPainterPath tp;
            tp.addRoundedRect(tag, c.u(8), c.u(8));
            p.fillPath(tp, t.you);
            Text(p, tag, Qt::AlignCenter, "NEW", t.edge);
        }
    }

    void paintDetail(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Card* cd, const Spot& s)
    {
        card(p, c, t, r);
        spriteShown = false;
        if (!cd) return;
        const int st = cd->tierLocked ? 0 : statusOf(cd->species);
        const qreal pad = c.u(c.phone ? 18 : 14);
        const qreal art = c.u(c.phone ? 96 : 88);
        const QRectF pic = c.phone ? QRectF(r.left() + pad, r.top() + pad, art, art) : QRectF(r.center().x() - art / 2, r.top() + pad, art, art);
        p.save();
        p.setBrush(QColor(0, 0, 0, 50));
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2)), st ? Qt::SolidLine : Qt::DotLine));
        p.drawEllipse(pic);
        p.restore();
        if (st) paintSprite(p, pic.adjusted(-c.u(2), -c.u(6), c.u(2), c.u(2)), cd->species);
        else { Font(p, c, 26); Text(p, pic, Qt::AlignCenter, "?", t.textDim); }
        // name and types (a Pokemon not seen yet keeps its types to itself)
        const QRectF nameBox = c.phone ? QRectF(pic.right() + c.u(20), r.top() + c.u(26), r.right() - pic.right() - c.u(30), c.u(32))
                                       : QRectF(r.left() + pad, pic.bottom() + c.u(6), r.width() - 2 * pad, c.u(26));
        Font(p, c, c.phone ? 26 : 20);
        Text(p, nameBox, (c.phone ? Qt::AlignLeft : Qt::AlignHCenter) | Qt::AlignVCenter, cardName(*cd),
             cd->tierLocked ? AffixScreens::TierColor(cd->tierFrom) : st ? MenuStyle::White : t.textDim);
        const QRectF typeBox = c.phone ? QRectF(nameBox.left(), nameBox.bottom() + c.u(6), nameBox.width(), c.u(32))
                                       : QRectF(r.left() + pad, nameBox.bottom() + c.u(2), r.width() - 2 * pad, c.u(32));
        DuoSpeciesFacts ty;
        if (st && duo_data_species(u16(cd->species), &ty))
        {
            const bool two = ty.types[0] != ty.types[1];
            const qreal iw = c.u(66), gap = c.u(6), total = two ? 2 * iw + gap : iw;   // (the game's 32 x 16 icons, twice their size at k = 1)
            qreal x = c.phone ? typeBox.left() : typeBox.center().x() - total / 2;
            MenuIcons::Draw(p, QRectF(x, typeBox.top(), iw, typeBox.height()), GameData::TypeIcon(ty.types[0]));
            if (two) MenuIcons::Draw(p, QRectF(x + iw + gap, typeBox.top(), iw, typeBox.height()), GameData::TypeIcon(ty.types[1]));
        }
        else { Font(p, c, 12); Text(p, typeBox, (c.phone ? Qt::AlignLeft : Qt::AlignHCenter) | Qt::AlignVCenter, "? ? ?", t.textDim); }

        qreal y = c.phone ? pic.bottom() + c.u(22) : typeBox.bottom() + c.u(6);
        const qreal rowH = c.u(c.phone ? 34 : 24);
        const QRectF in(r.left() + pad, y, r.width() - 2 * pad, rowH);
        QString method = groupName(s, GroupOf[cd->method]);
        if (*MethodChip[cd->method]) method = QString(MethodChip[cd->method]).left(1).toUpper() + QString(MethodChip[cd->method]).mid(1);
        kv(p, c, t, in.translated(0, 0), "Here", QString("%1 %2 %").arg(method).arg(cd->chance));
        kv(p, c, t, in.translated(0, rowH), "Levels", cd->partyLevel ? QString("your party's") : cd->lo == cd->hi ? QString::number(cd->lo) : QString("%1–%2").arg(cd->lo).arg(cd->hi));
        if (cd->tierLocked)
        {
            // a tier-only species the party's tier doesn't reach yet (Q7): what it waits for
            const QString word = AffixScreens::TierName(cd->tierFrom);
            kv(p, c, t, in.translated(0, 2 * rowH), "Comes with", QString("a %1 party").arg(word), AffixScreens::TierColor(cd->tierFrom));
            kv(p, c, t, in.translated(0, 3 * rowH), "Your party", tierNow.tier > 0 ? tierNow.word : QString("no tier yet"), tierNow.tier > 0 ? AffixScreens::TierColor(tierNow.tier) : t.textDim);
        }
        else
        {
            kv(p, c, t, in.translated(0, 2 * rowH), "You", st == 2 ? "Caught" : st == 1 ? "Seen" : "Not seen", st == 2 ? QColor(MenuStyle::White) : t.textDim);
            if (st == 2) mark(p, c, t, QPointF(in.right() - p.fontMetrics().horizontalAdvance("Caught") - c.u(12), in.center().y() + 2 * rowH), 2, 12);
            if (cd->tierFrom)   // (only here, and only from its tier on)
                kv(p, c, t, in.translated(0, 3 * rowH), "Only with", QString("a %1 party").arg(AffixScreens::TierName(cd->tierFrom)), AffixScreens::TierColor(cd->tierFrom));
            else
            {
                QStringList also;
                auto ip = inPlaces.find(cd->species);
                if (ip != inPlaces.end()) for (const std::string& n : ip->second) if (n != s.name) also << QString::fromStdString(n);
                QString alsoText = also.isEmpty() ? QString("nowhere else yet") : also.size() <= 2 ? also.join(", ") : QString("%1 +%2").arg(also[0]).arg(also.size() - 1);
                kv(p, c, t, in.translated(0, 3 * rowH), "Also in", alsoText, also.isEmpty() ? t.textDim : QColor());
            }
        }
        // the odds what turns up rolls its rarity with, at the party's tier (a dungeon's shaking
        // grass / dust clouds: the strong row)
        if (s.wild.known)
        {
            const bool rust = s.dungeon && GroupOf[cd->method] == GShaking;
            y += 4 * rowH + c.u(4);
            if (c.phone)
            {
                Font(p, c, 12);
                Text(p, QRectF(in.left(), y, in.width(), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter,
                     rust ? (s.cave ? "ODDS IN A DUST CLOUD" : "ODDS IN THE SHAKING GRASS") : oddsLabel("Odds").toUpper(), t.textDim);
                rarityChips(p, c, t, QRectF(in.left(), y + c.u(20), in.width(), c.u(44)), groupOdds(s, GroupOf[cd->method]));
            }
            else rarityChips(p, c, t, QRectF(in.left(), y, in.width(), c.u(44)), groupOdds(s, GroupOf[cd->method]), true);   // (the percents alone: one row in the narrow column)
        }
    }

    // the Pokemon's battle sprite, its idle loop (from the ROM, as the summary card's)
    void paintSprite(QPainter& p, const QRectF& box, int species)
    {
        if (rom && (species != spriteSpecies || rom != spriteRom))
        {
            spriteSpecies = species;
            spriteRom = rom;
            sprites.setRom(rom, romLen);
            PokeSprite::Anim back;
            spriteOk = sprites.render(species, 0, false, false, false, spriteFront, back);
        }
        if (!rom || !spriteOk || spriteFront.frames.empty())
        {
            MenuIcons::Draw(p, box, GameData::MonIcon(species));
            return;
        }
        spriteShown = true;
        const int frame = spriteFront.frameAt(QDateTime::currentMSecsSinceEpoch() * 60 / 1000);
        const QImage& img = spriteFront.frames[std::clamp(frame, 0, int(spriteFront.frames.size()) - 1)];
        // the loop's own box (DS pixels from the origin), at the largest whole scale that fits
        QRect src = spriteFront.box.translated(PokeSprite::OriginX, PokeSprite::OriginY).intersected(img.rect());
        if (src.isEmpty()) src = img.rect();
        const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1;
        const qreal fit = std::min(box.width() * dpr / src.width(), box.height() * dpr / src.height());
        const qreal sc = (fit >= 1 ? std::floor(fit) : fit) / dpr;
        const QRectF dst(std::round((box.center().x() - src.width() * sc / 2) * dpr) / dpr, std::round((box.bottom() - src.height() * sc) * dpr) / dpr,
                         src.width() * sc, src.height() * sc);
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, fit < 1);
        p.drawImage(dst, img, src);
        p.restore();
    }

    // ---- state -------------------------------------------------------------------------------------------
    MenuHost* hostNow = nullptr;
    RouteDex* dexData = nullptr;
    const u8* rom = nullptr;
    const u8* builtRom = nullptr;
    u32 romLen = 0;
    UnovaMap map;
    bool mapTexture = qEnvironmentVariableIsSet("IRON_MAP_TEXTURE");   // (the game's own map picture under the lines: off unless asked)
    std::vector<Spot> spots;                       // one per place of the map
    std::map<int, std::vector<std::string>> inPlaces;   // species -> the seen places it lives in
    std::map<long long, QJsonObject> wildJson;   // duo_wild_info's answers by (zone << 20 | file), at tierNow (cleared by build())
    PartyTierView tierView;             // (emulator thread) the party tier, the engine's rule
    PartyTierView::Now tierNow;         // ... as the model was built
    int here = -1;
    std::string lastHere;
    bool built = false;
    // what the model was made from
    std::bitset<2048> dexCaught, dexSeen;
    std::bitset<1024> beatenNow;
    std::vector<u8> flagsNow;          // the game's event flags (FlagBytes from the event work + 0x35E)
    int zoneNow = -2, seasonNow = 0, dexSource = 0, dexDiffer = -1;
    size_t visitedCount = 0, seenCount = 0;
    u32 saveBox = 0;
    int saveScan = 0;
    // the player's place in the page
    Level level = LvMap;
    int cursor = -1, viewFocus = -1;   // the place picked; the place the close-up is centred on
    bool zoom = true;
    int group = 0, cardFocus = 0, lastCols = 3;
    bool railFocus = false, showFocus = true;
    MenuScroll sc;   // the area's cards (rows; MenuScroll.h)
    QString message;
    std::string wantPlace;   // the place to open at (asked by the Town Map), taken once the map is built
    Hits hits;
    // the sprite in the details
    PokeSprite sprites;
    PokeSprite::Anim spriteFront;
    int spriteSpecies = -1;
    const u8* spriteRom = nullptr;
    bool spriteOk = false, spriteShown = false;
};

DUO_MENU_SCREEN(40, "routedex", MenuRouteDex);

