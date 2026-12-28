/*
    Duotone: the route Pokedex in the new look (MenuRouteDexLook.h; Duotone docs/UI_LOOK_BUILD.md): its two pages
    alone, without a game behind them:
      - every place in the list, tab, Pokemon and sign has its place to tap, inside the window at every size, none too
        near another for a finger; one half out of its list is felt only where it is in it;
      - everything a page says is on it, and in its piece's key: whatever changes alone changes the picture;
      - a step down the list or the Pokemon changes what it should and nothing else; a list on its way stays inside;
      - with a ROM: a picked route's line turns red, and only its own;
      - what one paint keeps stays within what a screen may; every word fits its place, the longest too.

        cmake --build <build> --target duotone-routedexlook-tests && [DUO_ROM=<ROM>] <build>/duotone-routedexlook-tests
        (Duotone: make emulator-look-test)

    With DUO_LOOK_PICTURES = a folder it saves the approved pictures' own states to lay beside them. Prints each
    failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <functional>

#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "MenuPictures.h"
#include "MenuRouteDexLook.h"
#include "UiScroll.h"

namespace
{
using Place = RouteDexMapView::Place;
using Cell = RouteDexPlaceView::Cell;
using Stamp = RouteDexPlaceView::Stamp;

QImage pokemon(const QString& name) { return fromMockups("../a-pi-" + name, QSize(32, 32)); }

// The game's map when there is a ROM
UnovaMap& unova()
{
    static QByteArray rom;
    static UnovaMap map;
    if (rom.isEmpty() && qEnvironmentVariableIsSet("DUO_ROM"))
    {
        QFile file(qEnvironmentVariable("DUO_ROM"));
        if (file.open(QIODevice::ReadOnly)) rom = file.readAll();
        check(map.load(reinterpret_cast<const melonDS::u8*>(rom.constData()), rom.size()), "the ROM has the Town Map's files");
    }
    return map;
}

struct Spot { const char* name; int zone, x, y, kind; bool ours, fly; };
enum { Aspertia, Route19, Floccesy, Route20, Virbank, Ranch, Woods };
const Spot Spots[] = {{"Aspertia City", 427, 14, 153, UnovaMap::Town, false, true}, {"Route 19", 437, 12, 135, UnovaMap::Route, false, false}, {"Floccesy Town", 439, 33, 127, UnovaMap::Town, false, true},
                      {"Route 20", 446, 51, 129, UnovaMap::Route, false, false}, {"Virbank City", 448, 69, 127, UnovaMap::Town, false, true}, {"Floccesy Ranch", 444, 41, 118, UnovaMap::PlaceKind, false, false},
                      {"Floccesy Woods", 220, 30, 110, UnovaMap::PlaceKind, true, false}};

const RouteDexLook::Places Approved(PixelCanvas::High);

// The map's page with Route 20 or Floccesy Woods picked, as approved
RouteDexMapView onMap(int picked = Route20, bool closeUp = true)
{
    RouteDexMapView v;
    v.season = "Winter";
    v.total = "Caught 2 / 41";
    v.closeUp = closeUp;
    v.can = true;
    v.map.red = true;
    v.map.picked = picked;
    v.map.youThere = true;
    v.map.you = QPoint(Spots[Route19].x, Spots[Route19].y);
    for (const Spot& s : Spots) v.map.marks.push_back({QPoint(s.x, s.y), s.kind, s.ours, s.fly, false});
    v.map.shown = QRect(closeUp ? QPoint(0, 84) : QPoint(), Approved.shown(closeUp));
    static QImage plain(UnovaMap::W, UnovaMap::H, QImage::Format_RGB32);
    plain.fill(0xFF335533);
    v.map.map = plain;
    if (UnovaMap& m = unova(); m.ok())
    {
        std::vector<UnovaMap::Mark> marks(m.places().size());
        for (size_t i = 0; i < marks.size(); i++)
        {
            marks[i].hidden = true;
            for (const Spot& s : Spots) if (s.zone == m.places()[i].zone) marks[i].hidden = false;
        }
        v.map.map = m.gameMap(marks);
        v.map.line = UnovaMapLook::LineOf(m, m.find(Spots[picked].zone));
    }
    v.places = {{"routedex.place.1", "Route 19", Place::Mark::New, picked == Route19}, {"routedex.place.3", "Route 20", Place::Mark::New, picked == Route20}, {"routedex.place.5", "Floccesy Ranch", Place::Mark::Seen, picked == Ranch},
                {"routedex.place.6", "Floccesy Woods", Place::Mark::New, picked == Woods}, {"routedex.place.4", "Virbank City", Place::Mark::None, picked == Virbank}};
    v.all = 5;
    v.name = Spots[picked].name;
    if (picked == Woods)
    {
        v.words = "Its paths are never the same twice.";
        v.kinds = 11;
        v.lines = {{"Grass", "11 kinds   Lv. 15-18"}, {"Shaking grass", "0 / 4 Trainers", true}, {"Strong ones", "1 in 3   Your best Lv. +2"}};
        v.some.resize(5);
        return v;
    }
    v.words = "Pokémon living here.";
    v.caught = 2;
    v.kinds = 16;
    v.lines = {{"Grass", "13 kinds   Lv. 2-19"}, {"Shaking grass", "0 / 11 Trainers", true}, {"Surfing", "2 kinds   Lv. 5-15"}, {"Fishing", "2 kinds   Lv. 40-70"}};
    v.some = {{pokemon("pidove"), true}, {pokemon("purrloin"), false}, {pokemon("patrat"), true}, {pokemon("minccino"), false}, {}};
    return v;
}

// A longer list on its way, half a row past
RouteDexMapView moving()
{
    RouteDexMapView v = onMap();
    v.places.push_back({"routedex.place.7", "Virbank Complex", Place::Mark::Caught, false});
    v.first = 3;
    v.all = 14;
    v.pushed = 0.5;
    return v;
}

// As many ways to meet Pokemon as a place can have, in the longest words of each
RouteDexMapView ways(int n)
{
    RouteDexMapView v = onMap();
    v.kinds = 38;
    v.lines = {{"Grass", "38 kinds   Lv. 40-70"}, {"Shaking grass", "0 / 11 Trainers", true}, {"Surfing", "12 kinds   Your party's level"}, {"Fishing", "12 kinds   Lv. 40-70"}, {"Strong ones", "1 in 3   Your best Lv. +10"}};
    v.lines.resize(n);
    return v;
}

RouteDexPlaceView route20(int tab)
{
    RouteDexPlaceView v;
    v.name = "Route 20";
    v.season = "Winter";
    v.seen = 4;
    v.caught = 2;
    v.kinds = 16;
    v.oddsOf = "No party tier: wild Pokémon can be";
    v.odds = {{1, "10%"}, {2, "4%"}, {3, "0.9%"}, {4, "0.1%"}};
    v.tabs = {{"routedex.tab.0", "GRASS  13"}, {"routedex.tab.1", "SHAKING  ?"}, {"routedex.tab.2", "SURFING  2"}, {"routedex.tab.3", "FISHING  2"}};
    v.tabs[tab].on = true;
    return v;
}

RouteDexPlaceView inGrass(int picked = 0)
{
    RouteDexPlaceView v = route20(0);
    v.words = "Pokémon living in the tall grass.";
    struct Kind { const char *name, *level, *chance; int status; const char* picture; bool fresh, dark; };
    const Kind kinds[] = {{"Pidove", "2-4", "25%", 2, "pidove", false, false}, {"Sewaddle", "2", "20%", 0, "", true, false}, {"Purrloin", "3-4", "14%", 1, "purrloin", false, false}, {"Timburr", "3-4", "11%", 0, "", true, false},
                          {"Patrat", "3", "10%", 2, "patrat", false, false}, {"Minccino", "3", "10%", 1, "minccino", false, false}, {"Litwick", "4", "5%", 0, "", false, false}, {"Sunkern", "4", "5%", 0, "", true, false},
                          {"Pidove", "17-18", "25%", 2, "pidove", false, true}, {"Venipede", "18-19", "21%", 0, "", true, true}, {"Woobat", "18-19", "14%", 0, "", true, true}, {"Foongus", "18", "10%", 0, "", true, true}};
    for (int i = 0; i < 12; i++)
    {
        const Kind& k = kinds[i];
        v.cells.push_back({QString("routedex.card.%1").arg(i), k.name, QString("Lv. ") + k.level, k.chance, k.dark ? "Dark grass" : "", 0, 0, k.status ? pokemon(k.picture) : QImage(), k.status == 2, k.fresh, i == picked});
    }
    v.rows = 5;
    v.title = kinds[picked].name;
    v.known = kinds[picked].status > 0;
    if (v.known)
    {
        v.types = {0, 2};
        v.sprite = fromMockups(QString("../c-fr-") + kinds[picked].picture, QSize(60, 60));
        v.spriteFrom = v.sprite.rect();
    }
    v.facts = {{"Here", QString("Grass ") + kinds[picked].chance, {}}, {"Level", kinds[picked].level, {}}, {"You", v.known ? "Caught" : "Not seen yet", {}}, {"Also in", "nowhere else yet", {}}};
    return v;
}

RouteDexPlaceView onWater()
{
    RouteDexPlaceView v = route20(2);
    v.words = "Pokémon you catch while surfing.";
    v.water = true;
    v.rows = 2;
    v.cells = {{"routedex.card.0", "Basculin", "Lv. 5-15", "70%", {}, 0, 0, {}, false, false, false}, {"routedex.card.1", "Azurill", "Lv. 5-15", "30%", {}, 0, 0, {}, false, true, false}, {"routedex.card.2", "Gifted", "Your party", "5%", {}, 2, 0, {}, false, false, true},
               {"routedex.card.3", "Champion", "Your party", "5%", {}, 3, 0, {}, false, false, false}, {"routedex.card.4", "Legendary", "Your party", "5%", {}, 4, 0, {}, false, false, false}};
    v.title = "?????";
    v.facts = {{"Comes with", "a Gifted party", {}}, {"Your party", "No tier yet", {}}, {"Level", "Your party's", {}}, {"Here", "Surfing 5%", {}}};
    return v;
}

RouteDexPlaceView hidden(int beaten = 0, int trainers = 11)
{
    RouteDexPlaceView v = route20(1);
    v.words = "Pokémon living in the shaking grass.";
    v.locked = QStringList{"Something rustles in the grass here.", "Beat every Trainer on Route 20", "to see what it is."};
    v.beaten = beaten;
    v.trainers = trainers;
    v.title = "?????";
    v.facts = {{"Here", "Shaking grass", {}}, {"Trainers", QString("%1 / %2").arg(beaten).arg(trainers), {}}};
    return v;
}

RouteDexPlaceView stamped(Stamp stamp)
{
    RouteDexPlaceView v = inGrass(4);
    v.name = "Floccesy Ranch";
    v.stamp = stamp;
    v.seen = v.kinds = 6;
    v.caught = stamp == Stamp::Caught ? 6 : 3;
    v.cells.resize(6);
    v.rows = 2;
    for (int i = 1; i < 4; i++) { v.tabs[i].there = false; v.tabs[i].words = v.tabs[i].words.section(' ', 0, 0) + "  -"; }
    return v;
}

struct Drawn { QImage picture; UiTargets targets; };
template <typename Paint> Drawn painted(QSize size, bool phone, const std::vector<UiPrompt>& tips, Paint&& paint)
{
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), false, d.targets, true);
    paint(p, page, prompts(phone ? std::vector<UiPrompt>{} : tips));
    return d;
}
Drawn paint(const RouteDexMapView& v, QSize size = {1920, 1080}, bool phone = false)
{
    using namespace UiButton;
    return painted(size, phone, {{{A}, "SEE"}, {{Up, Down}, "PLACES"}, {{L, R}, "ZOOM"}, {{Y}, "BACK TO YOU"}, {{B}, "BACK"}}, [&](QPainter& p, UiPage& page, const UiPrompts& tips) { RouteDexLook::PaintMap(p, page, art(), v, tips); });
}
Drawn paint(const RouteDexPlaceView& v, QSize size = {1920, 1080}, bool phone = false)
{
    using namespace UiButton;
    return painted(size, phone, {{{L, R}, "TABS"}, {{B}, "BACK"}}, [&](QPainter& p, UiPage& page, const UiPrompts& tips) { RouteDexLook::PaintPlace(p, page, v, tips); });
}

void tapped(const UiTargets& at, QSize size, const QString& name, const std::string& where)
{
    const QRectF r = at.rect(name);
    check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name.toStdString());
}

void taps()
{
    const auto world = onMap();
    const auto grass = inGrass();
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
    {
        const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + ": ";
        const UiTargets map = paint(onMap(), size).targets, place = paint(inGrass(), size).targets, box = paint(hidden(), size).targets, ranch = paint(stamped(Stamp::Seen), size).targets;
        for (const Place& w : world.places) tapped(map, size, w.target, where);
        for (const char* name : {"routedex.map", "routedex.open", "routedex.zoom", "routedex.close", "routedex.back"}) tapped(map, size, name, where);
        for (const Cell& c : grass.cells) tapped(place, size, c.target, where);
        for (const char* name : {"routedex.tab.0", "routedex.tab.1", "routedex.tab.2", "routedex.tab.3", "routedex.close", "routedex.back"}) tapped(place, size, name, where);
        check(box.rect("routedex.card.0").isEmpty(), where + "nothing is picked in what is hidden");
        check(ranch.rect("routedex.tab.2").isEmpty() && !ranch.rect("routedex.tab.0").isEmpty(), where + "a tab with no Pokemon isn't felt");
        for (const auto& [what, at] : {std::pair("the map", &map), {"a place", &place}, {"what is hidden", &box}, {"a small place", &ranch}})
        {
            check(at->crowded().isEmpty(), where + what + ", too near another: " + at->crowded().join(' ').toStdString());
            for (const char* name : {"routedex.close", "routedex.back"}) check(at->rect("routedex.window").contains(at->rect(name)), where + what + ": " + name + " stands on the page");
        }
        check(map.at(QPointF(2, size.height() / 2)).isEmpty(), where + "beside it is nothing of it");
    }
    // (the approved window is two rows of sea lower than the map)
    check(Approved.shown(false) == QSize(UnovaMap::W, UnovaMap::H - 2) && Approved.rows == 5 && RouteDexLook::Cells(PixelCanvas::High, false).rows == 4, "the approved pages show the whole map, five places and four rows of Pokemon");
    // half out of the list: felt inside it alone
    const UiTargets at = paint(moving()).targets;
    const QRectF first = at.rect("routedex.place.1"), last = at.rect("routedex.place.7");
    check(first.top() >= Approved.list.top() && first.height() < 60 && last.bottom() <= Approved.list.bottom() + 1 && last.height() < 60, "a row on its way out is felt inside the list");
}

// On a phone all is larger, on fewer rows: nothing lies over another, the lists show whole rows
void onPhones()
{
    const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
    for (const Phone& phone : phones())
    {
        const std::string on = std::string(phone.name) + ", ";
        const auto save = [&](const OnPhone& d, const char* name) { if (!dir.isEmpty()) check(d.picture.save(dir + "/routedex-" + name + "-" + QString(phone.name).remove(' ').remove(',') + ".png"), on + name + " is saved"); };
        const auto whole = [&](const OnPhone& d, const QString& name, const std::string& where) {
            const QRectF r = d.targets.rect(name);
            check(!r.isEmpty() && phone.room.contains(r) && d.targets.at(r.center()) == name, where + name.toStdString());
        };
        for (const auto& [name, picked, closeUp] : {std::tuple("map", Route20, true), {"map-far", Route20, false}, {"dungeon", Woods, true}})
        {
            const std::string where = on + name + ": ";
            RouteDexMapView v;
            UiScroll more;
            const auto draw = [&, picked = picked, closeUp = closeUp](QPainter& p, UiPage& page) {
                const RouteDexLook::Places at(page.high());
                v = onMap(picked, closeUp);
                v.places.resize(at.rows);
                v.all = 14;
                const QSize seen = at.shown(closeUp);
                v.map.shown = QRect(UnovaMap::closeUpAt(seen, QPoint(Spots[picked].x, Spots[picked].y), QRectF()), seen);
                RouteDexLook::PaintMap(p, page, art(), v, prompts({}));
                more.paint(page, at.list | at.bar, {14, qreal(at.rows), 0}, 0, true);
            };
            const OnPhone d = onPhone(phone, false, false, draw);
            onThePhone(phone, d, where);
            readable(phone, draw, where);
            const RouteDexLook::Places at(d.high);
            check(at.rows == (!phone.larger ? 5 : d.high < WideRows ? 3 : 4), where + std::to_string(at.rows) + " places in view");
            check(v.map.shown.contains(QPoint(Spots[picked].x, Spots[picked].y)), where + "the picked place is on the part of the map that shows");
            check(more.state()["shown"].toBool() && more.state()["under"].toBool(), where + "the sign that the list goes on");
            for (const Place& w : v.places) whole(d, w.target, where);
            for (const char* target : {"routedex.map", "routedex.open", "routedex.zoom", "routedex.close", "routedex.back"}) whole(d, target, where);
            save(d, name);
        }
        const std::pair<const char*, RouteDexPlaceView> places[] = {{"grass", inGrass()}, {"unseen", inGrass(1)}, {"surf", onWater()}, {"locked", hidden(3)}, {"stamp-all", stamped(Stamp::Caught)}};
        for (const auto& [name, full] : places)
        {
            const std::string where = on + name + ": ";
            RouteDexPlaceView v = full;
            UiScroll more;
            const auto draw = [&](QPainter& p, UiPage& page) {
                const RouteDexLook::Cells at(page.high(), page.onPhone());
                if (int(v.cells.size()) > at.rows * RouteDexLook::Across) v.cells.resize(at.rows * RouteDexLook::Across);
                RouteDexLook::PaintPlace(p, page, v, prompts({}));
                if (v.locked.isEmpty()) more.paint(page, at.list | at.bar, {qreal(v.rows), qreal(at.rows), 0}, 0, true);
            };
            const OnPhone d = onPhone(phone, false, false, draw);
            onThePhone(phone, d, where);
            readable(phone, draw, where);
            const RouteDexLook::Cells at(d.high, true);
            check(at.rows == (d.high < 1000 ? 3 : 4), where + std::to_string(at.rows) + " rows of Pokemon");
            check(at.at(RouteDexLook::Across - 1).right() < at.bar.left(), where + "the sign stands beside them");
            check(more.state()["shown"].toBool() == (v.locked.isEmpty() && v.rows > at.rows), where + "the sign that they go on");
            for (const Cell& c : v.cells)
            {
                if (!v.locked.isEmpty()) break;
                whole(d, c.target, where);
                check(d.targets.rect(c.target).bottom() < d.targets.rect("routedex.tab.0").top(), where + c.target.toStdString() + " stands over the tabs");
            }
            for (const char* target : {"routedex.tab.0", "routedex.close", "routedex.back"}) whole(d, target, where);
            save(d, name);
        }
    }
}

// The field under the list, by the words a paint wrote. boxes: they have to be there
template <typename Paint> void field(const RouteDexMapView& v, const std::string& where, qreal letters, bool boxes, const Paint& paint)
{
    QJsonArray texts, targets;
    {
        const TextAudit listening(texts, targets);
        paint();
    }
    std::vector<QRectF> rows;
    bool larger = true, apart = true, more = false;
    for (const QJsonValue& text : texts)
    {
        const QString t = text["t"].toString();
        more |= t == QString("and %1 more").arg(v.kinds - (RouteDexLook::Kinds - 1));
        check(!t.startsWith('+'), where + "no bare number: " + t.toStdString());
        for (const RouteDexMapView::Line& line : v.lines)
        {
            if (t != line.what && t != line.value) continue;
            const QJsonArray r = text["r"].toArray();
            rows.push_back(QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble()));
            larger &= std::abs(text["px"].toDouble() - letters) < letters * 0.02;
        }
    }
    // (of a line's fifteen rows its capitals, and what hangs under them, have thirteen)
    const auto inkOf = [&](const QRectF& r) { return r.adjusted(0, letters / 5, 0, -letters / 20); };
    for (size_t a = 0; a < rows.size(); a++)
        for (size_t b = 0; b < a; b++) apart &= !inkOf(rows[a]).intersects(inkOf(rows[b]));
    check(rows.size() == 2 * v.lines.size(), where + "every line is written, whole");
    check(larger, where + "its letters have their size");
    check(apart, where + "no line runs into another");
    check(more || !boxes, where + "how many more there are");
}

void fields()
{
    if (!art().whole()) return;   // (the letters are the ROM's)
    for (int n = 1; n <= RouteDexLook::Lines; n++)
    {
        const RouteDexMapView v = ways(n);
        const std::string lines = std::to_string(n) + " lines, ";
        field(v, lines + "on a computer: ", 20, true, [&] { paint(v); });
        for (const Phone& phone : phones())
        {
            qreal unit = 1;
            const auto draw = [&](QPainter& p, UiPage& page) {
                unit = page.unit();
                RouteDexMapView shown = v;
                shown.places.resize(std::min<size_t>(shown.places.size(), RouteDexLook::Places(page.high()).rows));
                RouteDexLook::PaintMap(p, page, art(), shown, prompts({}));
            };
            const OnPhone d = onPhone(phone, false, false, draw);
            field(v, lines + phone.name + ": ", 30 * unit, n < RouteDexLook::Lines, [&] { onPhone(phone, false, false, draw); });
            if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty() && n >= 4)
                check(d.picture.save(dir + QString("/routedex-lines-%1-").arg(n) + QString(phone.name).remove(' ').remove(',') + ".png"), lines + phone.name + " is saved");
        }
    }
    RouteDexMapView five = onMap();
    five.kinds = 5;
    QJsonArray texts, targets;
    {
        const TextAudit listening(texts, targets);
        paint(five);
    }
    for (const QJsonValue& text : texts) check(!text["t"].toString().endsWith(" more"), "five kinds are all in their boxes");
}

void kept()
{
    piecesOf("the map", [] { paint(onMap()); });
    piecesOf("the map, its list on its way", [] { paint(moving()); });
    piecesOf("a place", [] { paint(inGrass()); });
    RouteDexPlaceView full = inGrass();
    for (int i = 12; i < 15; i++) { full.cells.push_back(full.cells[i - 3]); full.cells.back().target = QString("routedex.card.%1").arg(i); }
    full.rows = 6;
    full.pushed = 0.5;
    piecesOf("a place, its Pokemon on their way", [&] { paint(full); });
    piecesOf("what is hidden", [] { paint(hidden()); });
}

template <typename View> using Fact = FactOf<View>;
template <typename View> void differ(const View& v, const std::vector<Fact<View>>& facts) { eachShows(v, facts, {}, [](const View& v) { return paint(v).picture; }); }

void facts()
{
    using M = RouteDexMapView;
    using P = RouteDexPlaceView;
    differ<M>(onMap(), {{"the season", [](M& v) { v.season = "Spring"; }, true}, {"how many are caught of all", [](M& v) { v.total = "Caught 3 / 41"; }, true}, {"the map", [](M& v) { v.map.map = QImage(UnovaMap::W, UnovaMap::H, QImage::Format_RGB32); v.map.map.fill(0xFF204080); }},
        {"what of it is in view", [](M& v) { v.map.shown.translate(8, -8); }}, {"which place is red", [](M& v) { v.map.picked = Woods; }}, {"where the player is", [](M& v) { v.map.you = QPoint(51, 129); }, true}, {"the sign for the other size", [](M& v) { v.closeUp = false; }, true},
        {"a place in the list", [](M& v) { v.places[0].name = "Route 4"; }, true}, {"that something is new there", [](M& v) { v.places[4].mark = Place::Mark::New; }, true}, {"that all of it was seen", [](M& v) { v.places[4].mark = Place::Mark::Seen; }, true},
        {"that all of it is caught", [](M& v) { v.places[2].mark = Place::Mark::Caught; }, true}, {"the row picked", [](M& v) { v.places[0].picked = true; }, true}, {"how long the list is", [](M& v) { v.all = 12; }}, {"where it is", [](M& v) { v.all = 12; v.first = 5; }},
        {"the list on its way", [](M& v) { v.pushed = 0.25; }, true}, {"the place's name", [](M& v) { v.name = "Route 4"; }, true}, {"its words", [](M& v) { v.words = "No wild Pokémon live here."; }, true}, {"that nothing can be seen there", [](M& v) { v.can = false; }, true},
        {"how many are caught there", [](M& v) { v.caught = 9; }}, {"of how many", [](M& v) { v.kinds = 40; }}, {"how they are met", [](M& v) { v.lines[0].what = "Cave floor"; }, true}, {"how many of them, at which level", [](M& v) { v.lines[0].value = "1 kind   Lv. 3"; }, true},
        {"that Trainers are to be beaten first", [](M& v) { v.lines[1].waits = false; }, true}, {"a way more", [](M& v) { v.lines.push_back({"Strong ones", "1 in 3"}); }, true}, {"a kind", [](M& v) { v.some[1].picture = pokemon("riolu"); }},
        {"a kind that was seen", [](M& v) { v.some[3].picture = pokemon("riolu"); }}, {"that it is caught", [](M& v) { v.some[1].caught = true; }, true}});
    differ<P>(inGrass(), {{"the name", [](P& v) { v.name = "Route 4"; }, true}, {"the season", [](P& v) { v.season = "Spring"; }, true}, {"how many were seen", [](P& v) { v.seen = 5; }, true}, {"how many are caught", [](P& v) { v.caught = 3; }, true}, {"of how many", [](P& v) { v.kinds = 17; }, true},
        {"where they live", [](P& v) { v.words = "Pokémon living on the cave floor."; }, true}, {"whose odds", [](P& v) { v.oddsOf = "Gifted party: wild Pokémon can be"; }, true}, {"a rarity's chance", [](P& v) { v.odds[0].chance = "12%"; }, true}, {"a rarity that can't be", [](P& v) { v.odds.pop_back(); }},
        {"the stamp", [](P& v) { v.stamp = Stamp::Seen; }, true}, {"the full stamp", [](P& v) { v.stamp = Stamp::Caught; }, true}, {"a tab", [](P& v) { v.tabs[1].words = "SHAKING  4"; }, true}, {"a tab without Pokemon", [](P& v) { v.tabs[2].there = false; }, true}, {"the tab that is on", [](P& v) { v.tabs[1].on = true; }, true},
        {"water", [](P& v) { v.water = true; }}, {"a name", [](P& v) { v.cells[0].name = "Tranquill"; }, true}, {"a level", [](P& v) { v.cells[0].level = "Lv. 9"; }, true}, {"a chance", [](P& v) { v.cells[0].chance = "1%"; }, true}, {"the dark grass", [](P& v) { v.cells[0].more = "Dark grass"; }, true},
        {"a tier's name", [](P& v) { v.cells[1].tier = 2; }, true}, {"a tier under a name", [](P& v) { v.cells[8].moreTier = 2; }, true}, {"a picture", [](P& v) { v.cells[0].picture = pokemon("riolu"); }}, {"that one is caught", [](P& v) { v.cells[2].caught = true; }, true},
        {"that one is new", [](P& v) { v.cells[0].fresh = true; }, true}, {"which is picked", [](P& v) { v.cells[0].picked = false; }}, {"how long the list is", [](P& v) { v.rows = 9; }}, {"where it is", [](P& v) { v.first = 1; }}, {"the list on its way", [](P& v) { v.pushed = 0.5; }},
        {"the picked one's name", [](P& v) { v.title = "Unfezant"; }, true}, {"its types", [](P& v) { v.types.pop_back(); }}, {"what the card says", [](P& v) { v.facts[3].value = "Route 19"; }, true}, {"its sprite", [](P& v) { v.sprite = pokemon("riolu"); v.spriteFrom = v.sprite.rect(); }},
        {"that it wasn't seen", [](P& v) { v.known = false; }}});
    differ<P>(hidden(4), {{"what is hidden", [](P& v) { v.locked[0] = "Something stirs in the dust here."; }, true}, {"how many are beaten", [](P& v) { v.beaten = 5; }, true}, {"of how many", [](P& v) { v.trainers = 12; }, true}});
    // the card says a long value in short when it has no room for it
    RouteDexPlaceView wide = inGrass();
    wide.facts[3] = {"Also in", "Dragonspiral Tower, Driftveil Drawbridge, Reversal Mountain", "Dragonspiral Tower +2"};
    RouteDexPlaceView brief = inGrass();
    brief.facts[3] = {"Also in", "Dragonspiral Tower +2", {}};
    if (art().whole()) check(changed(paint(wide).picture, paint(brief).picture).isNull(), "a value too long for the card is said in short");
}

void moves()
{
    const QRect map = changed(paint(onMap(Route19)).picture, paint(onMap(Route20)).picture);
    check(!map.isNull() && map.top() >= 136 && map.bottom() < 944, "a step down the list leaves the title and the bar as they are");
    const QRect cells = changed(paint(inGrass(1)).picture, paint(inGrass(3)).picture);
    check(!cells.isNull() && cells.top() >= 316 && cells.bottom() < 944, "a step among the Pokemon leaves the words, the odds and the tabs as they are");
    const QRect list = changed(paint(onMap()).picture, paint(moving()).picture);
    check(!list.isNull() && list.top() >= Approved.list.top() && list.bottom() <= Approved.list.bottom() + 1, "a list on its way stays inside its place");
    // the game's red: a route's line, and no other's
    UnovaMap& m = unova();
    if (!m.ok()) return;
    RouteDexMapView plain = onMap(Route20, false), red = plain;
    plain.map.line = QImage();
    plain.map.picked = -1;
    const QRect line = changed(paint(plain).picture, paint(red).picture), from = Approved.map.adjusted(33 * 4, 120 * 4, 0, 0) & QRect(172, 616, 160, 80);
    check(!line.isNull() && from.contains(line), "Route 20's line is red between its two towns, and nothing else");
    check(UnovaMapLook::LineOf(m, m.find(427)).isNull() && UnovaMapLook::LineOf(m, -1).isNull(), "a town has no line");
}

// The longest words both pages have to hold
void words()
{
    if (!art().whole()) return;
    for (const char* name : {"Driftveil Drawbridge", "Dragonspiral Tower", "Rock Peak Chamber", "Underground Ruins", "Reversal Mountain"})
    {
        RouteDexMapView v = onMap();
        v.name = v.places[0].name = v.places[1].name = name;
        v.words = QString("No wild Pokémon live in %1.").arg(name);
        v.kinds = 0;
        paint(v);
        v.kinds = v.caught = 38;
        v.words = "Its paths are never the same twice.";
        v.total = "Caught 188 / 288";
        v.lines = {{"Cave floor", "13 kinds   Lv. 40-70"}, {"Dust clouds", "10 / 12 Trainers", true}, {"Surfing", "2 kinds   Your party's level"}, {"Fishing", "12 kinds   Lv. 40-70"}, {"Strong ones", "1 in 3   Your best Lv. +10"}};
        paint(v);
        for (const Stamp stamp : {Stamp::None, Stamp::Caught})
        {
            RouteDexPlaceView p = inGrass();
            p.name = name;
            p.season = "Summer";
            p.words = "Pokémon living in the shaking grass.";
            p.stamp = stamp;
            p.seen = p.caught = p.kinds = 38;
            p.oddsOf = "Whatever it is, it is never ordinary here:";
            p.odds = {{1, "62.5%"}, {2, "12.5%"}, {3, "12.5%"}, {4, "12.5%"}};
            p.tabs = {{"routedex.tab.0", "CAVE FLOOR  12", true, true}, {"routedex.tab.1", "DUST CLOUDS  10"}, {"routedex.tab.2", "SURFING  12"}, {"routedex.tab.3", "FISHING  12"}};
            for (Cell& c : p.cells) { c.name = "Fletchinder"; c.level = "Lv. 40-100"; c.chance = "100%"; c.more = "Dark grass"; c.fresh = true; }
            p.title = "Fletchinder";
            p.facts[3] = {"Only with", "a Legendary party", {}};
            paint(p);
            p.locked = QStringList{"Something rustles in the grass here.", QString("Beat every Trainer in %1").arg(name), "to see what it is."};
            p.beaten = 10;
            p.trainers = 24;
            paint(p);
        }
    }
    RouteDexMapView none;
    none.season = "Autumn";
    none.words = "No route data (battle_data.tsv).";
    paint(none);
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    onPhones();
    fields();
    kept();
    facts();
    moves();
    words();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
    {
        auto save = [&](const char* name, const Drawn& d) { check(d.picture.save(dir + "/" + name + ".png"), std::string(name) + " is saved"); };
        save("routedex-map", paint(onMap()));
        save("routedex-map-far", paint(onMap(Route20, false)));
        save("routedex-dungeon", paint(onMap(Woods)));
        save("routedex-moving", paint(moving()));
        save("routedex-grass", paint(inGrass()));
        save("routedex-unseen", paint(inGrass(1)));
        save("routedex-surf", paint(onWater()));
        save("routedex-locked", paint(hidden()));
        save("routedex-stamp", paint(stamped(Stamp::Seen)));
        save("routedex-stamp-all", paint(stamped(Stamp::Caught)));
        save("routedex-phone", paint(inGrass(), {1920, 1080}, true));
    }
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
