/*
    Duotone: what the route Pokedex says in the new look (GPL-3.0, same as melonDS; the page: MenuRouteDexPage.h). Its
    data, input and state are both looks' (MenuRouteDex.cpp), the paint is MenuRouteDexLook.h's.
*/
#include "MenuRouteDexPage.h"
#include "AppScreen.h"

#include <algorithm>
#include <set>

#include "GameData.h"

namespace RouteDexScreen
{
namespace
{
// Our words for a level ("16–17" or "your party's"), in the look's letters
QString Plain(QString words) { return words.replace(QChar(0x2013), '-'); }
QString Capital(const QString& words) { return words.left(1).toUpper() + words.mid(1); }
QString Kinds(int n) { return QString("%1 kind%2").arg(n).arg(n == 1 ? "" : "s"); }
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
}  // namespace RouteDexScreen
