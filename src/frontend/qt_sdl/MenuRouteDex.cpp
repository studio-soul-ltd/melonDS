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
    engine's rule (PartyTierView.h), the odds, levels and lists are the engine's too
    (duo_wild_info, duo_wild_level: the tables the battles roll with and the game draws from);
    nothing is counted or derived here. That part of the page, and what a card shows: RouteDexTier.h.

    Data: RouteDex (zones, wild tables, seen areas, trainers per zone: battle_data.tsv Z / E / R
    lines; the page is its friend), names, types and pictures from the game data reader (GameData.h:
    S / Y lines, icons/, type_icons/), the sprite from the ROM (PokeSprite), caught / seen from the
    Pokedex in RAM (our save block's record 1 through the IRONSAVE mailbox, else the game's own
    arrays), trainers beaten from the game's trainer flags, the odds and tier lists from the engine
    (duo_wild_info).
*/
#include "MenuRouteDexPage.h"
#include "AppScreen.h"

#include <algorithm>
#include <set>

#include <QJsonArray>

#include "GameData.h"
#include "MenuTownMap.h"
#include "NDS.h"
#include "IRONSAVE_reader.h"
#include "PlaceBanner.h"
#include "RouteDex.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace MenuStyle;

namespace
{
// (our own dungeons' places on the map and the flags read: RouteDex::addOurPlaces / FlagBytes)
const int FlagBytes = RouteDex::FlagBytes;

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
}  // namespace

namespace RouteDexScreen
{

// ---- emulator thread ------------------------------------------------------------------------
bool MenuRouteDex::read(const MenuReader& r)
{
    look = UiLook::For(UiLook::Screen::RouteDex, TouchControls::PhoneLayout());
    if (!r.nds || !dexData) return true;   // (nothing to read yet: paint says so)
    RouteDex& rd = *dexData;
    auto* cart = r.nds->NDSCartSlot.GetCart();
    rom = cart ? cart->GetROM() : nullptr;
    romLen = cart ? cart->GetROMLength() : 0;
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
    tierView.update(r.nds, ps);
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

void MenuRouteDex::opened()
{
    wantPlace = TownMap::TakeRouteDexPlace();   // (the Town Map's "Wild Pokemon here": straight to that place's panel)
    level = LvMap;
    zoom = true;       // (the close-up round where you are: the early places sit close together)
    cursor = viewFocus = -1;   // -> where the player is, once the places are known
    group = 0; cardFocus = 0; railFocus = false; sc.reset(); list.reset();
    listShows = -1;
    moreList.opened();
    moreCells.opened();
    built = false;
    message.clear();
}

void MenuRouteDex::pad(MenuHost& h, const MenuPad& p)
{
    hostNow = &h;
    showFocus = true;
    if (p.start || p.x) { h.close(); return; }
    if (look) { padLook(h, p); return; }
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

void MenuRouteDex::paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    hostNow = &h;
    dexData = h.routeDex();
    if (look) paintLook(p, c, h, keep);
    else paintToday(p, c, h, keep);
}

// ---- the new look (MenuRouteDexLook.h) ---------------------------------------------------------------
namespace
{
// The game's Habitat List: a zone of each of its places, in its order (overlay 302, the table at 0x1544; the story's order)
constexpr int HabitatOrder[] = {427, 437, 446, 444, 448, 456, 28, 495, 326, 157, 160, 329, 383, 385, 253, 331, 503, 506, 333, 194, 337, 338, 461, 462, 412, 370, 240, 374, 376, 368,
                                255, 365, 348, 515, 463, 378, 263, 465, 474, 230, 475, 573, 345, 346, 113, 205, 198, 154, 321, 324, 6, 152, 319, 317, 423, 387, 238};

// Our words for a level ("16–17" or "your party's"), in the look's letters
QString Plain(QString words) { return words.replace(QChar(0x2013), '-'); }
QString Capital(const QString& words) { return words.left(1).toUpper() + words.mid(1); }
QString Kinds(int n) { return QString("%1 kind%2").arg(n).arg(n == 1 ? "" : "s"); }
}

// One of ours, or a place the game leaves out, stands after the nearest place it has
void MenuRouteDex::listInOrder(const RouteDex& rd)
{
    std::map<std::string, int> at;
    for (int k = 0; k < int(std::size(HabitatOrder)); k++)
        if (const auto z = rd.zones.find(HabitatOrder[k]); z != rd.zones.end()) at.emplace(z->second.name, k);
    const std::vector<UnovaMap::Place>& places = map.places();
    auto rank = [&](int i) {
        if (const auto own = at.find(spots[i].name); own != at.end()) return std::pair(own->second, 0);
        int best = -1, bestD = 1 << 30;
        for (int k = 0; k < int(spots.size()); k++)
        {
            const int dx = places[k].x - places[i].x, dy = places[k].y - places[i].y;
            if (at.count(spots[k].name) && dx * dx + dy * dy < bestD) { bestD = dx * dx + dy * dy; best = k; }
        }
        return std::pair(best < 0 ? int(std::size(HabitatOrder)) : at.at(spots[best].name), 1);
    };
    order.clear();
    std::vector<std::pair<int, int>> ranks(spots.size());
    for (int i = 0; i < int(spots.size()); i++)
    {
        if (spots[i].name.empty() || !spots[i].visited || !spots[i].hasWild) continue;
        ranks[i] = rank(i);
        order.push_back(i);
    }
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return ranks[a] < ranks[b]; });
}

int MenuRouteDex::listRow() const
{
    const auto it = std::find(order.begin(), order.end(), cursor);
    return it == order.end() ? -1 : int(it - order.begin());
}

// Up and down the list; from a place that isn't in it (nothing lives there), to the nearest that is
void MenuRouteDex::stepList(int by)
{
    if (order.empty()) return;
    if (const int row = listRow(); row >= 0) { cursor = order[std::clamp(row + by, 0, int(order.size()) - 1)]; return; }
    if (cursor < 0 || cursor >= int(map.places().size())) { cursor = order[0]; return; }
    auto away = [&](int i) {
        const UnovaMap::Place &a = map.places()[i], &b = map.places()[cursor];
        return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
    };
    cursor = *std::min_element(order.begin(), order.end(), [&](int a, int b) { return away(a) < away(b); });
}

// The list goes up and down here, so the D-pad does: on the map's page it is the places', beside it left and right
// step on the map; on a place's page past the last Pokemon come the tabs
void MenuRouteDex::padLook(MenuHost& h, const MenuPad& p)
{
    if (level == LvMap)
    {
        if (p.b) { h.close(); return; }
        if (p.dy) stepList(p.dy);
        else if (p.dx && cursor >= 0) cursor = map.step(cursor, p.dx, 0, marks());
        if (p.dx || p.dy) message.clear();
        if (p.l || p.r) zoom = !zoom;
        if (p.y && here >= 0) cursor = here;
        viewFocus = cursor;
        if (p.a) openArea();
        h.redraw();
        return;
    }
    if (p.b) { level = LvMap; h.redraw(); return; }
    const Area* a = area();
    if (!a) return;
    const std::vector<int> lit = litGroups(*a);
    const int n = shownLocked(*a) ? 0 : int(a->groups[group].size());
    if (p.l || p.r) stepGroup(lit, p.r ? 1 : -1);
    else if (railFocus || !n)
    {
        if (p.dx) { stepGroup(lit, p.dx); railFocus = true; }
        else if (n && (p.dy < 0 || p.a)) railFocus = false;
    }
    else
    {
        if (p.dy > 0 && cardFocus / RouteDexLook::Across == (n - 1) / RouteDexLook::Across) railFocus = true;
        else cardFocus = std::clamp(cardFocus + p.dx + p.dy * RouteDexLook::Across, 0, n - 1);
        keepCardInView();
    }
    h.redraw();
}

std::vector<UiPrompt> MenuRouteDex::prompts() const
{
    using namespace UiButton;
    if (level == LvArea) return {{{L, R}, "TABS"}, {{B}, "BACK"}};
    std::vector<UiPrompt> tips;
    if (const Spot* s = spot(); s && s->visited && s->hasWild) tips.push_back({{A}, "SEE"});
    if (!order.empty()) tips.push_back({{Up, Down}, "PLACES"});
    tips.push_back({{L, R}, "ZOOM"});
    if (here >= 0) tips.push_back({{Y}, "BACK TO YOU"});
    tips.push_back({{B}, "BACK"});
    return tips;
}

// How the picked place's Pokemon can be met, a line each
std::vector<RouteDexMapView::Line> MenuRouteDex::linesOf(const Spot& s) const
{
    std::vector<RouteDexMapView::Line> lines;
    for (int g = 0; g < GroupCount; g++)
    {
        if (s.area.groups[g].empty()) continue;
        if (shownLockedGroup(s.area, g)) { lines.push_back({groupName(s, g), QString("%1 / %2 Trainer%3").arg(s.area.beaten).arg(s.area.trainers).arg(s.area.trainers == 1 ? "" : "s"), true}); continue; }
        const RouteDexTier::GroupSum sum = RouteDexTier::Sum(s.area.groups[g]);
        lines.push_back({groupName(s, g), QString("%1   %2").arg(Kinds(int(sum.kinds.size())), sum.lo > sum.hi ? "Your party's level" : "Lv. " + Plain(sum.levels()))});
    }
    // (its strong ones come at the party's best level and more: no Lv. of the lines above says so)
    if (s.dungeon && s.wild.strongOf > 0)
        lines.push_back({"Strong ones", QString("%1 in %2   Your best Lv. +%3").arg(s.wild.strongTimes).arg(s.wild.strongOf).arg(s.wild.strongStep)});
    return lines;
}

RouteDexMapView MenuRouteDex::mapNow(const RouteDexLook::Places& places)
{
    using Place = RouteDexMapView::Place;
    RouteDexMapView v;
    v.season = SeasonNames[seasonNow & 3];
    v.closeUp = zoom;
    if (!built || spots.empty() || !map.ok())
    {
        v.words = !dexData ? "No route data (battle_data.tsv)." : built ? "The map isn't in this ROM." : "Reading the map…";
        return v;
    }
    const std::vector<UnovaMap::Mark> drawn = marks();
    v.map.map = map.gameMap(drawn);
    v.map.red = true;
    const QSize seen = places.shown(zoom);   // (on a phone less than the whole map is as high as the page: the picked place's part)
    const UnovaMap::Place& focus = map.places()[viewFocus];
    v.map.shown = QRect(UnovaMap::closeUpAt(seen, QPoint(focus.x, focus.y), map.reachedArea(drawn)), seen);
    std::set<int> all;
    for (int i = 0; i < int(spots.size()); i++)
    {
        const Spot& s = spots[i];
        if (s.name.empty() || !s.visited) continue;
        const UnovaMap::Place& at = map.places()[i];
        if (i == cursor) { v.map.picked = int(v.map.marks.size()); v.map.line = UnovaMapLook::LineOf(map, i); }
        const bool arrived = at.arriveFlag > 0 && at.arriveFlag / 8 < int(flagsNow.size()) && (flagsNow[at.arriveFlag / 8] >> (at.arriveFlag & 7) & 1);
        v.map.marks.push_back({QPoint(at.x, at.y), at.kind, at.ours, at.fly && arrived, false});
        if (s.here) { v.map.youThere = true; v.map.you = QPoint(at.x, at.y); }
        if (s.hasWild) all.insert(s.area.kinds.begin(), s.area.kinds.end());
    }
    v.total = QString("Caught %1 / %2").arg(std::count_if(all.begin(), all.end(), [&](int sp) { return statusOf(sp) == 2; })).arg(all.size());

    v.all = int(order.size());
    v.first = list.top();
    v.pushed = list.offsetPx() / std::max<qreal>(1, list.rowPx());
    for (int k = v.first; k < v.all && k < v.first + list.drawCount(); k++)
    {
        const Spot& s = spots[order[k]];
        const int kinds = int(s.area.kinds.size());
        const Place::Mark mark = s.area.fresh > 0 ? Place::Mark::New : !kinds || s.area.seen < kinds ? Place::Mark::None : s.area.caught < kinds ? Place::Mark::Seen : Place::Mark::Caught;
        v.places.push_back({QString("routedex.place.%1").arg(order[k]), QString::fromStdString(s.name), mark, order[k] == cursor});
    }

    const Spot* s = spot();
    if (!s) return v;
    v.name = QString::fromStdString(s->name);
    v.can = s->visited && s->hasWild;
    v.words = !message.isEmpty() ? message : !s->visited ? "You haven't been there yet." : !s->hasWild ? "No wild Pokémon live here." : s->dungeon ? "Its paths are never the same twice." : "Pokémon living here.";
    if (!v.can) return v;
    v.caught = s->area.caught;
    v.kinds = int(s->area.kinds.size());
    v.lines = linesOf(*s);
    for (int i = 0; i < v.kinds && i < RouteDexLook::Kinds; i++)
    {
        const int sp = s->area.kinds[i], status = statusOf(sp);
        v.some.push_back({status ? GameData::MonIcon(sp) : QImage(), status == 2});
    }
    return v;
}

RouteDexPlaceView::Cell MenuRouteDex::cellOf(const Spot& s, int i) const
{
    const Card& cd = s.area.groups[group][i];
    const RouteDexTier::CardFace f = faceOf(cd, s, MenuStyle::ForPlayer(false));   // (its words; the look has colours of its own)
    RouteDexPlaceView::Cell c;
    c.target = QString("routedex.card.%1").arg(i);
    c.name = f.title;
    c.tier = f.known ? 0 : cd.tierFrom;
    c.level = cd.partyLevel ? QString("Your party") : "Lv. " + Plain(f.levelsWords);
    c.chance = QString("%1%").arg(cd.chance);
    c.more = Capital(f.chip);
    c.moreTier = f.known ? cd.tierFrom : 0;
    if (f.status) c.picture = GameData::MonIcon(cd.species);
    c.caught = f.status == 2;
    c.fresh = f.isNew;
    c.picked = i == cardFocus && !railFocus;
    return c;
}

// The picked Pokemon's card and its sprite
void MenuRouteDex::pickedNow(const Spot& s, const Card& cd, RouteDexPlaceView& v)
{
    const RouteDexTier::CardFace f = faceOf(cd, s, MenuStyle::ForPlayer(false));
    const QString method = *MethodChip[cd.method] ? Capital(MethodChip[cd.method]) : groupName(s, GroupOf[cd.method]);
    const RouteDexPlaceView::Fact at{"Here", QString("%1 %2%").arg(method).arg(cd.chance), {}}, level{"Level", Capital(Plain(f.levelsWords)), {}};
    if (!f.known)
    {
        v.title = "?????";
        v.facts = {{"Comes with", f.onlyWith, {}}, {"Your party", tierNow.tier > 0 ? tierNow.word : QString("No tier yet"), {}}, level, at};
        return;
    }
    v.title = f.name;
    v.facts = {at, level, {"You", f.status == 2 ? "Caught" : f.status == 1 ? "Seen" : "Not seen yet", {}}};
    if (!f.onlyWith.isEmpty()) v.facts.push_back({"Only with", f.onlyWith, {}});
    else
    {
        QStringList also;
        if (const auto in = inPlaces.find(cd.species); in != inPlaces.end())
            for (const std::string& n : in->second) if (n != s.name) also << QString::fromStdString(n);
        const QString brief = also.size() > 1 ? QString("%1 +%2").arg(also[0]).arg(also.size() - 1) : QString();
        v.facts.push_back({"Also in", also.isEmpty() ? QString("nowhere else yet") : also.size() <= 2 ? also.join(", ") : brief, brief});
    }
    if (!f.status) return;
    v.known = true;
    DuoSpeciesFacts facts;
    if (duo_data_species(u16(cd.species), &facts))
    {
        v.types.push_back(facts.types[0]);
        if (facts.types[1] != facts.types[0]) v.types.push_back(facts.types[1]);
    }
    if (const QImage* frame = spriteNow(cd.species, v.spriteFrom)) v.sprite = *frame;
    else { v.sprite = GameData::MonIcon(cd.species); v.spriteFrom = v.sprite.rect(); }
}

RouteDexPlaceView MenuRouteDex::placeNow(const Spot& s)
{
    using Stamp = RouteDexPlaceView::Stamp;
    const Area& a = s.area;
    const bool locked = shownLocked(a);
    RouteDexPlaceView v;
    v.name = QString::fromStdString(s.name);
    v.season = SeasonNames[seasonNow & 3];
    v.seen = a.seen;
    v.caught = a.caught;
    v.kinds = int(a.kinds.size());
    v.words = group == GSurf ? "Pokémon you catch while surfing." : group == GFish ? "Pokémon you catch while fishing."
              : group == GShaking ? (s.cave ? "Pokémon living in the dust clouds." : "Pokémon living in the shaking grass.") : s.cave ? "Pokémon living on the cave floor." : "Pokémon living in the tall grass.";
    v.water = group == GSurf || group == GFish;
    // (what its hidden Pokemon are isn't known yet, so it isn't said that all are seen)
    if (v.kinds && !a.locked) v.stamp = a.caught == v.kinds ? Stamp::Caught : a.seen == v.kinds ? Stamp::Seen : Stamp::None;
    if (s.wild.known)
    {
        const double* odds = s.wild.oddsFor(group == GShaking);
        for (int k = 1; k < 5; k++) if (odds[k] > 0) v.odds.push_back({k, QString("%1%").arg(odds[k], 0, 'g', 3)});
        v.oddsOf = s.dungeon && locked ? QString("Whatever it is, it is never ordinary here:")
                                       : QString("%1: wild Pokémon can be").arg(tierNow.known && tierNow.tier > 0 ? tierNow.word + " party" : QString("No party tier"));
    }
    static const char* const tabs[GroupCount] = {"GRASS", "SHAKING", "SURFING", "FISHING"};
    for (int g = 0; g < GroupCount; g++)
    {
        const int n = int(a.groups[g].size());
        const QString name = s.cave && g == GGrass ? "CAVE FLOOR" : s.cave && g == GShaking ? "DUST CLOUDS" : tabs[g];
        v.tabs.push_back({QString("routedex.tab.%1").arg(g), QString("%1  %2").arg(name, !n ? QString("-") : shownLockedGroup(a, g) ? QString("?") : QString::number(n)), n > 0, g == group});
    }
    if (locked)
    {
        v.locked = QStringList{s.cave ? "Something stirs in the dust here." : "Something rustles in the grass here.", QString("Beat every Trainer %1 %2").arg(v.name.startsWith("Route") ? "on" : "in", v.name), "to see what it is."};
        v.beaten = a.beaten;
        v.trainers = a.trainers;
        v.title = "?????";
        v.facts = {{"Here", groupName(s, group), {}}, {"Trainers", QString("%1 / %2").arg(a.beaten).arg(a.trainers), {}}};
        return v;
    }
    const int n = int(a.groups[group].size());
    v.first = sc.top();
    v.pushed = sc.offsetPx() / std::max<qreal>(1, sc.rowPx());
    v.rows = (n + RouteDexLook::Across - 1) / RouteDexLook::Across;
    for (int i = v.first * RouteDexLook::Across; i < n && i < (v.first + sc.drawCount()) * RouteDexLook::Across; i++) v.cells.push_back(cellOf(s, i));
    if (n) pickedNow(s, a.groups[group][cardFocus], v);
    return v;
}

void MenuRouteDex::paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    spriteShown = false;
    UiPage page(p, c.room(UiPage::Low), *look, h.theme().rosa, targets, keep);
    const qint64 now = h.shell() ? h.shell()->clock().nowMs() : 0;
    const auto length = [](const MenuScroll& s, int all, int shown) { return UiScroll::Length{qreal(all), qreal(shown), s.at()}; };
    const UiPrompts tips([&](int a) { return h.controlHint(a); }, prompts());
    Hits H;
    H.reach = page.unit() * (c.phone ? 52 : 28);
    if (built && !spots.empty() && map.ok()) placeCursor();
    const Spot* s = spot();
    if (level == LvArea && (!s || !s->hasWild)) level = LvMap;
    if (level == LvArea)
    {
        if (s->area.groups[group].empty()) { const std::vector<int> lit = litGroups(s->area); group = lit.empty() ? 0 : lit[0]; }
        const int n = int(s->area.groups[group].size());
        cardFocus = std::clamp(cardFocus, 0, std::max(0, n - 1));
        lastCols = RouteDexLook::Across;
        const RouteDexLook::Cells cells(page.high(), page.onPhone());
        const int rows = (n + lastCols - 1) / lastCols;
        H.rowStep = cells.step * page.unit();
        sc.layout(H.rowStep, cells.rows, rows);
        sc.step();
        H.maxScroll = sc.maxTop() * H.rowStep;
        RouteDexLook::PaintPlace(p, page, placeNow(*s), tips);
        if (!shownLocked(s->area))
        {
            H.list = page.toWindow(cells.list);
            moreCells.paint(page, cells.list | cells.bar, length(sc, rows, cells.rows), now, keep);
        }
        if (H.maxScroll > 0) H.bar = page.toWindow(cells.bar);
    }
    else
    {
        const RouteDexLook::Places places(page.high());
        list.layout(RouteDexLook::Places::Step * page.unit(), places.rows, int(order.size()));
        if (cursor != listShows)   // (picked on the map, by the D-pad: its row comes into view)
        {
            listShows = cursor;
            if (const int row = listRow(); row >= 0) list.show(row);
        }
        list.step();
        const RouteDexMapView v = mapNow(places);
        H.map = page.toWindow(places.map);
        map.placed(H.map, v.map.shown);
        RouteDexLook::PaintMap(p, page, *look, v, tips);
        moreList.paint(page, places.list | places.bar, length(list, int(order.size()), places.rows), now, keep);
        H.list = page.toWindow(places.list);
        if (list.maxTop() > 0) H.bar = page.toWindow(places.bar);
    }
    if (!keep) return;
    H.panel = targets.rect("routedex.window");
    H.close = targets.rect("routedex.close");
    H.back = targets.rect("routedex.back");
    H.open = targets.rect("routedex.open");
    H.zoom = targets.rect("routedex.zoom");
    for (int g = 0; g < GroupCount; g++)
        if (const QRectF r = targets.rect(QString("routedex.tab.%1").arg(g)); !r.isEmpty()) H.rail.push_back({g, r});
    if (level == LvArea)
        for (int i = 0; i < int(s->area.groups[group].size()); i++)
            if (const QRectF r = targets.rect(QString("routedex.card.%1").arg(i)); !r.isEmpty()) H.cards.push_back({i, r});
    hits = H;
}

// ---- touch ------------------------------------------------------------------------------------------
// the list follows the finger, rolls on when flicked, settles on a row (MenuScroll: docs/MENUS.md "Scrolling")
void MenuRouteDex::press(MenuHost& h, QPointF at)
{
    targets.press(at);
    if ((look || level == LvArea) && scroller().press(at, hits.list, hits.bar)) h.redraw();
    if (look) h.redraw();
}

void MenuRouteDex::drag(MenuHost& h, QPointF, QPointF to)
{
    targets.drag(to);
    if (!scroller().drag(to)) return;
    targets.lost();   // (the list follows the finger: no tap)
    h.redraw();
}

bool MenuRouteDex::scrollStick(MenuHost& h, float y)
{
    if (!look || !h.shell() || hits.list.isEmpty() || scroller().maxTop() <= 0) return false;
    if (scroller().stick(y, h.shell()->clock().nowMs())) h.redraw();
    return true;
}

QString MenuRouteDex::tappedToday(QPointF from, QPointF to) const
{
    const Hits& H = hits;
    auto same = [&](const QRectF& r) { return !r.isEmpty() && r.contains(from) && r.contains(to); };
    if (same(H.close)) return "routedex.close";
    if (level == LvMap)
    {
        if (same(H.open)) return "routedex.open";
        if (same(H.zoom)) return "routedex.zoom";
        if (same(H.map)) return "routedex.map";
    }
    else
    {
        if (same(H.back)) return "routedex.back";
        for (const auto& [g, r] : H.rail) if (same(r)) return QString("routedex.tab.%1").arg(g);
        for (const auto& [i, r] : H.cards) if (same(r) && H.list.contains(to)) return QString("routedex.card.%1").arg(i);
    }
    return !H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to) ? "routedex.away" : QString();
}

QString MenuRouteDex::tappedInLook(QPointF from, QPointF to)
{
    const bool beside = targets.at(from).isEmpty() && targets.at(to).isEmpty();
    const QString tapped = targets.lift(to);
    return beside ? "routedex.away" : tapped;
}

void MenuRouteDex::lift(MenuHost& h, QPointF from, QPointF to)
{
    hostNow = &h;
    const bool scrolled = scroller().lift(to);
    const QString name = look ? tappedInLook(from, to) : tappedToday(from, to);
    if (scrolled) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    showFocus = false;
    if (!name.isEmpty()) tap(h, name, to);
    if (look) h.redraw();                   // (nothing is held any more)
}

// A tap, by its name, whichever look it was on
void MenuRouteDex::tap(MenuHost& h, const QString& name, QPointF at)
{
    const QString what = name.section('.', 1, 1);
    const int i = name.section('.', 2, 2).toInt();
    if (what == "close" || what == "away" || (what == "back" && level == LvMap)) { h.close(); return; }
    if (what == "back") level = LvMap;
    else if (what == "open") openArea();
    else if (what == "zoom") { zoom = !zoom; viewFocus = cursor; }
    else if (what == "map" || what == "place")
    {
        const int place = what == "place" ? i : map.placeAt(at, std::max<qreal>(hits.reach, map.scale() * 6));
        if (place < 0 || place >= int(spots.size())) return;
        if (place == cursor) openArea();   // (a second tap opens it)
        else
        {
            cursor = place;
            if (what == "place") viewFocus = cursor;
            message.clear();
        }
    }
    else if (what == "tab") { setGroup(i); railFocus = !look; }
    else if (what == "card") { cardFocus = i; railFocus = false; }
    else return;
    h.redraw();
}

void MenuRouteDex::wheel(MenuHost& h, int steps)
{
    if (level == LvMap) { if (steps) { zoom = steps < 0; viewFocus = cursor; } }
    else sc.wheel(steps);
    h.redraw();
}

bool MenuRouteDex::key(MenuHost& h, int qtKey, const QString&)
{
    if (qtKey == Qt::Key_Escape) { if (level == LvArea) level = LvMap; else h.close(); h.redraw(); return true; }
    return false;
}

// ---- control port ---------------------------------------------------------------------------
QJsonObject MenuRouteDex::state() const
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
    o["look"] = look != nullptr;
    o["held"] = targets.pressed();
    if (look)
    {
        QJsonArray inList;
        for (int i : order)
            if (const QRectF at = targets.rect(QString("routedex.place.%1").arg(i)); !at.isEmpty())
                inList.append(QJsonObject{{"i", i}, {"name", QString::fromStdString(spots[i].name)}, {"rect", RectJson(at)}});
        o["list_places"] = inList;
        o["list_length"] = int(order.size());
        o["list_row"] = listRow();
        o["close"] = RectJson(targets.rect("routedex.close"));
        o["back"] = RectJson(targets.rect("routedex.back"));
        if (level == LvMap) o["scroller"] = list.json();
        o["more"] = (level == LvMap ? moreList : moreCells).state();
    }
    return o;
}

QString MenuRouteDex::act(MenuHost& h, const QJsonObject& a)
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

// ---- reading ---------------------------------------------------------------------------------
// Caught / seen for every species: our record (1) when the save block is loaded, else the
// game's own arrays (2); 0 = neither can be read yet.
int MenuRouteDex::readDex(const MenuReader& r, u32 ps, std::bitset<2048>& caught, std::bitset<2048>& seen)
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

bool MenuRouteDex::saveBoxLive(const MenuReader& r, u32 a)
{
    return MenuReader::ram(a) && r.rd32(a) == IronMailbox::Save::MagicA && r.rd32(a + 4) == IronMailbox::Save::MagicB && r.rd32(a + IronMailbox::Save::OffState) != 0;
}

// One place's wild Pokemon this season (every zone of that name, one card per method + species),
// at the party's tier (`w`: the levels at the place's level rule; its tier-only species added)
MenuRouteDex::Area MenuRouteDex::areaOf(RouteDex& rd, const std::string& place, const Wild& w) const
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
    // at the party's tier: the place's level rule (a dungeon's step up; RouteDexTier.h), its
    // tier-only species after the place's own cards on grass / cave floor and surfing (Q3: they
    // come there, never fishing or the patches), locked until the party's tier reaches them
    for (int g : {int(GGrass), int(GSurf), int(GFish)}) RouteDexTier::LevelsAtTier(a.groups[g], w);
    for (int g : {int(GGrass), int(GSurf)})
        if (!a.groups[g].empty()) RouteDexTier::AddTierOnly(a.groups[g], g == GGrass ? 0 : 3, w);
    // the shaking grass shows once every overworld trainer of the place is beaten (RouteDex::revealed)
    const std::set<int> ids = rd.trainersOf(place);
    a.trainers = int(ids.size());
    for (int id : ids) if (id >= 0 && id < 1024 && beatenNow[id]) a.beaten++;
    a.locked = !a.groups[GShaking].empty() && !rd.revealed(place, flagsNow);
    for (int g = 0; g < GroupCount; g++)
    {
        if (g == GShaking && a.locked) continue;
        for (const Card& cd : a.groups[g])
            if (RouteDexTier::Counts(cd) && std::find(a.kinds.begin(), a.kinds.end(), cd.species) == a.kinds.end()) a.kinds.push_back(cd.species);
    }
    for (int sp : a.kinds)
    {
        if (sp > 0 && sp < 2048 && dexCaught[sp]) a.caught++;
        if (sp > 0 && sp < 2048 && (dexSeen[sp] || dexCaught[sp])) a.seen++;
    }
    return a;
}

void MenuRouteDex::build(RouteDex& rd)
{
    builtRom = rom;
    if (rom) map.load(rom, romLen);
    rd.addOurPlaces(map);
    spots.assign(map.places().size(), Spot());
    here = -1;
    // which seen places hold each species (what the player may know: locked shaking grass left out)
    inPlaces.clear();
    wilds.reset(tierNow.tier);   // (asked again: the tier may have changed)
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
    listInOrder(rd);
    built = true;
}

bool MenuRouteDex::isNew(int sp, const std::string& place) const
{
    if (sp > 0 && sp < 2048 && dexCaught[sp]) return false;
    auto it = inPlaces.find(sp);
    if (it == inPlaces.end()) return true;
    for (const std::string& n : it->second) if (n != place) return false;
    return true;
}

// What the engine says of a place's wild Pokemon at the party's tier (RouteDexTier::WildAsker),
// over the map place's own zone (`mapZone`, -1 none) and every zone of that name: a dungeon by
// its zone, a route's tier lists by its encounter file
MenuRouteDex::Wild MenuRouteDex::wildOf(const RouteDex& rd, const std::string& place, int mapZone)
{
    std::vector<std::pair<int, int>> asks;   // (zone, encounter file)
    if (mapZone >= 0) { auto z = rd.zones.find(mapZone); asks.push_back({mapZone, z == rd.zones.end() ? -1 : z->second.encFile}); }
    for (const auto& [zone, z] : rd.zones)
        if (z.name == place && zone != mapZone) asks.push_back({zone, z.encFile});
    return wilds.of(asks);
}

// ---- the model's helpers -----------------------------------------------------------------------
std::vector<UnovaMap::Mark> MenuRouteDex::marks() const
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

// before the page is drawn: the place asked for opened, the cursor and the close-up on a place
void MenuRouteDex::placeCursor()
{
    if (!wantPlace.empty())
    {
        for (size_t i = 0; i < spots.size(); i++)
            if (spots[i].name == wantPlace) { cursor = viewFocus = int(i); openArea(); }
        wantPlace.clear();
    }
    if (cursor < 0 || cursor >= int(spots.size())) { cursor = here >= 0 ? here : firstVisible(); viewFocus = cursor; }
    if (viewFocus < 0 || viewFocus >= int(spots.size())) viewFocus = cursor;
}

int MenuRouteDex::firstVisible() const
{
    for (size_t i = 0; i < spots.size(); i++) if (!spots[i].name.empty() && spots[i].visited) return int(i);
    for (size_t i = 0; i < spots.size(); i++) if (!spots[i].name.empty()) return int(i);
    return 0;
}

const MenuRouteDex::Area* MenuRouteDex::area() const
{
    const Spot* s = spot();
    return s && s->hasWild ? &s->area : nullptr;
}

std::vector<int> MenuRouteDex::litGroups(const Area& a)
{
    std::vector<int> out;
    for (int g = 0; g < GroupCount; g++) if (!a.groups[g].empty()) out.push_back(g);
    return out;
}

void MenuRouteDex::setGroup(int g)
{
    const Area* a = area();
    if (!a || a->groups[g].empty()) return;
    group = g;
    cardFocus = 0;
    sc.reset();
}

void MenuRouteDex::stepGroup(const std::vector<int>& lit, int by)
{
    if (lit.empty()) return;
    auto it = std::find(lit.begin(), lit.end(), group);
    int at = it == lit.end() ? 0 : int(it - lit.begin());
    at = (at + by + int(lit.size())) % int(lit.size());
    setGroup(lit[at]);
}

bool MenuRouteDex::openArea()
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

QString MenuRouteDex::groupName(const Spot& s, int g) const
{
    static const char* names[GroupCount] = {"Grass", "Shaking grass", "Surfing", "Fishing"};
    if (g == GShaking && s.cave) return "Dust clouds";
    if (g == GGrass && s.cave) return "Cave floor";
    return names[g];
}

QString MenuRouteDex::kindName(const Spot& s, const UnovaMap::Place& pl)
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

QJsonObject MenuRouteDex::areaJson(const Spot& s, bool full) const
{
    const Theme t = MenuStyle::ForPlayer(false);   // (a card's face; the colours aren't in the JSON)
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
            for (const Card& cd : a.groups[g]) cards.append(RouteDexTier::CardJson(cd, faceOf(cd, s, t)));
            gj["cards"] = cards;
        }
        groups.append(gj);
    }
    o["groups"] = groups;
    // the odds at the party's tier (RouteDexTier::Wild::toJson) and their label
    s.wild.toJson(o);
    if (s.wild.known) o["odds_label"] = RouteDexTier::OddsLabel("Odds", tierNow);
    return o;
}

// What a card shows (RouteDexTier::FaceOf): its status and NEW from the Pokedex and the places seen
RouteDexTier::CardFace MenuRouteDex::faceOf(const Card& cd, const Spot& s, const Theme& t) const
{
    return RouteDexTier::FaceOf(cd, statusOf(cd.species), isNew(cd.species, s.name), MethodChip[cd.method], t);
}
}  // namespace RouteDexScreen

using RouteDexScreen::MenuRouteDex;
DUO_MENU_SCREEN(40, "routedex", MenuRouteDex);
