/*
    Duotone: the Town Map in the new look (MenuTownMapLook.h, UnovaMapLook.h; Duotone docs/UI_LOOK_BUILD.md): its page
    alone, without a game behind it, and the map it shows:
      - the map, both buttons, the zoom and both signs have their place to tap, inside the window at every size, none too
        near another for a finger;
      - everything the page says is on it, and in its piece's key: whatever changes alone changes the picture;
      - a step on the map changes the map, the card and nothing else;
      - at both sizes the picked place is in view with all that stands on it, wherever it is and however low the page;
      - a finger pulls the map as far as Unova goes, and it stays there until a place is picked; an arrow stands at each
        edge with more beyond it, and at no other;
      - with a ROM: a place not reached leaves no trace on the map, and a place is felt where it is drawn;
      - what one paint keeps stays within what a screen may; every word fits its place: each place of the ROM's, with its
        list open and closed, on the lowest page and on a computer's.

        cmake --build <build> --target duotone-townmaplook-tests && [DUO_ROM=<ROM>] <build>/duotone-townmaplook-tests
        (Duotone: make emulator-look-test)

    With DUO_LOOK_PICTURES = a folder it saves the approved pictures' own states to lay beside them. Prints each
    failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <functional>
#include <set>

#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "MenuPictures.h"
#include "MenuTownMapLook.h"
#include "PokeSprite.h"

namespace
{
using Wild = TownMapView::Wild;
struct Place { const char* name; int zone, x, y, kind; bool fly; };
enum { Aspertia, Route19, Floccesy, Route20, Virbank, Ranch, Woods, Castelia };
constexpr int WoodsZone = 620;
const Place Places[] = {{"Aspertia City", 427, 14, 153, UnovaMap::Town, true}, {"Route 19", 437, 12, 135, UnovaMap::Route, false}, {"Floccesy Town", 439, 33, 127, UnovaMap::Town, true},
                        {"Route 20", 446, 51, 129, UnovaMap::Route, false}, {"Virbank City", 448, 69, 127, UnovaMap::Town, true}, {"Floccesy Ranch", 444, 41, 118, UnovaMap::PlaceKind, false},
                        {"Floccesy Woods", WoodsZone, 30, 110, UnovaMap::PlaceKind, false}, {"Castelia City", 28, 132, 130, UnovaMap::Town, true}};

const QByteArray& rom()
{
    static const QByteArray bytes = [] {
        QFile file(qEnvironmentVariable("DUO_ROM"));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }();
    return bytes;
}

// The game's map when there is a ROM
UnovaMap& unova()
{
    static UnovaMap map;
    static bool asked = false;
    if (!asked && !rom().isEmpty())
    {
        asked = true;
        check(map.load(reinterpret_cast<const melonDS::u8*>(rom().constData()), rom().size()), "the ROM has the Town Map's files");
        map.addPlace(WoodsZone, 444, -11, -8, UnovaMap::PlaceKind);
    }
    return map;
}

std::vector<UnovaMap::Mark> marksOf(const std::set<int>& zones)
{
    std::vector<UnovaMap::Mark> m(unova().places().size());
    for (size_t i = 0; i < m.size(); i++)
    {
        m[i].seen = zones.count(unova().places()[i].zone);
        m[i].hidden = !m[i].seen;
    }
    return m;
}

// The player on Route 19, having been to all of them. Which part of the map is in view, the paint says (inView)
TownMapView view(int picked, bool closeUp, bool flying = false)
{
    TownMapView v;
    v.flying = flying;
    v.closeUp = closeUp;
    v.map.picked = picked;
    v.map.youThere = true;
    v.map.you = QPoint(Places[Route19].x, Places[Route19].y);
    std::set<int> zones;
    for (const Place& p : Places)
    {
        zones.insert(p.zone);
        v.map.marks.push_back({QPoint(p.x, p.y), p.kind, p.zone == WoodsZone, p.fly, false});
    }
    static QImage plain(UnovaMap::W, UnovaMap::H, QImage::Format_RGB32), town(16, 16, QImage::Format_ARGB32);
    if (unova().ok())
    {
        v.map.map = unova().gameMap(marksOf(zones));
        static const QImage ring = unova().markOf(unova().find(427));
        v.map.town = ring;
    }
    else
    {
        plain.fill(0xFF335533);
        town.fill(0xFFFFBD31);
        v.map.map = plain;
        v.map.town = town;
    }
    v.name = Places[picked].name;
    v.canFly = Places[picked].fly;
    v.can = !flying || v.canFly;
    v.wild = Wild::Some;
    v.youAre = "You're on Route 19";
    v.been = "Been to 8 places";
    v.said = flying ? "Fly to where?" : "Look where?";
    // known: a "+" before one that is caught; the rest of `all` not seen
    auto kinds = [&](const std::vector<QString>& known, int caught, int all) {
        for (int i = 0; i < std::min(all, TownMapLook::Kinds); i++)
        {
            const bool seen = i < int(known.size()), got = seen && known[i].startsWith('+');
            v.kinds.push_back({seen, got, seen ? fromMockups("../" + known[i].mid(got), QSize(32, 32)) : QImage()});
        }
        v.caught = caught;
        v.all = all;
    };
    switch (picked)
    {
    case Aspertia:
        v.words = "A city at the foot of high mountains where you can see all of Unova.";
        v.there = {"Aspertia City Gym", "Trainers' School", "Pokémon Center"};
        kinds({}, 0, 3);
        break;
    case Route19: v.words = "A path formed at the foot of mountains. It has a gradual slope."; kinds({"+a-pi-patrat", "+a-pi-pidove"}, 2, 20); break;
    case Route20: v.words = "In autumn, fallen leaves accumulate and hide the ground beneath."; kinds({"+a-pi-pidove", "c-pi-purrloin", "+a-pi-patrat", "c-pi-minccino"}, 2, 16); v.shaking = "Shaking grass: beat 11 more Trainers"; break;
    case Virbank:
        v.words = "A city often covered by clouds and smoke, with very active residents.";
        v.there = {"Virbank City Gym", "Pokémon Center"};
        kinds({}, 0, 8);
        break;
    case Woods: v.words = "A wild place found only in Duotone. Its Pokémon change with every visit."; v.there = {"Dungeon"}; kinds({"+a-pi-lillipup", "a-pi-riolu"}, 1, 14); break;
    case Castelia:
        v.words = "A big city with skyscrapers piercing the clouds.";
        v.there = {"Castelia City Gym", "Pokémon Center", "Royal Unova", "Passerby Analytics", "Medal Office", "Name-Rating Services"};
        v.shaking = "Shaking grass: beat 5 more Trainers";
        kinds({}, 0, 5);
        break;
    default: v.words = "Before long, the area became a ranch as Pokémon and people gathered."; v.wild = Wild::None; v.can = false;
    }
    return v;
}

TownMapView with(TownMapView v, const std::function<void(TownMapView&)>& change) { change(v); return v; }
TownMapView listed(int picked, bool closeUp = true) { return with(view(picked, closeUp), [](TownMapView& v) { v.list = true; }); }

// A place with all the page has room for: the longest list with its shaking grass, today's Rift on the map
TownMapView fullest()
{
    return with(listed(Castelia), [](TownMapView& v) {
        v.map.marks[Ranch].rift = v.rift = true;
        v.shaking = "Shaking grass: beat 88 more Trainers";
    });
}

// The part of the map a page of this height shows of it, as the page itself works it out (MenuTownMap::viewNow)
TownMapView inView(TownMapView v, const TownMapLook::Places& at)
{
    QRectF area;
    for (const GameMapView::Mark& m : v.map.marks) area |= QRectF(m.at - QPoint(16, 16), QSize(33, 33));
    const QPoint picked = v.map.picked < 0 ? QPoint(128, 84) : v.map.marks[v.map.picked].at;
    v.map.shown = QRect(TownMapLook::ViewAt(at, v.closeUp, picked, picked, area), at.seen(v.closeUp));
    return v;
}

struct Drawn { QImage picture; UiTargets targets; QRectF map; TownMapView view; };
// asItIs: the map's part is the view's own
Drawn paint(const TownMapView& asked, QSize size = {1920, 1080}, bool rosa = false, bool asItIs = false)
{
    using namespace UiButton;
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}, {}, {}};
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), rosa, d.targets, true);
    const TownMapLook::Places at(page.high());
    const TownMapView& v = d.view = asItIs ? asked : inView(asked, at);
    d.map = page.toWindow(at.map);
    std::vector<UiPrompt> tips = {{{A}, v.flying ? "FLY HERE" : "WILD POKÉMON"}};
    if (v.lists()) tips.push_back({{Select}, v.list ? "CLOSE LIST" : "WHAT'S HERE"});
    tips.insert(tips.end(), {{{L, R}, "ZOOM"}, {{Y}, "BACK TO YOU"}, {{B}, v.flying ? "CANCEL" : "BACK"}});
    TownMapLook::Paint(page, art(), v, prompts(tips));
    return d;
}

const std::vector<const char*>& names(bool flying)
{
    static const std::vector<const char*> look = {"townmap.map", "townmap.list", "townmap.wild", "townmap.zoom", "townmap.close", "townmap.back"},
                                          fly = {"townmap.map", "townmap.list", "townmap.fly", "townmap.zoom", "townmap.close", "townmap.back"};
    return flying ? fly : look;
}

void taps()
{
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (const bool flying : {false, true})
        {
            const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + (flying ? ", flying: " : ": ");
            const UiTargets at = paint(view(Virbank, true, flying), size).targets;
            for (const char* name : names(flying))
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name);
            }
            check(at.rect(flying ? "townmap.wild" : "townmap.fly").isEmpty(), where + "only the button it has is felt");
            check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(at.at(QPointF(2, size.height() / 2)).isEmpty(), where + "beside it is nothing of it");
        }
}

// The card's words stay on the card and clear of each other. `paint` as onPhone has it
template <typename Paint> void onTheCard(const Phone& phone, const Paint& paint, const std::string& where)
{
    if (!art().whole()) return;
    QJsonArray texts, targets;
    QRectF card;
    qreal unit = 1;
    {
        const TextAudit listening(texts, targets);
        onPhone(phone, false, false, [&](QPainter& p, UiPage& page) {
            card = p.transform().mapRect(page.toWindow(TownMapLook::Places(page.high()).card));
            unit = page.unit();
            paint(p, page);
        });
    }
    std::vector<std::pair<QRectF, std::string>> on;
    for (const QJsonValue& t : texts)
    {
        const QJsonArray a = t["r"].toArray();
        const QRectF r(a[0].toDouble(), a[1].toDouble(), a[2].toDouble(), a[3].toDouble());
        if (card.contains(r.topLeft())) on.push_back({r, t["t"].toString().toStdString()});
    }
    // (a line's room ends three of the font's rows under its letters: that much of it may lie under the next one's)
    const qreal under = 9 * unit;
    for (size_t i = 0; i < on.size(); i++)
    {
        const QRectF& r = on[i].first;
        check(r.right() <= card.right() - 6 * unit && r.bottom() <= card.bottom() - 6 * unit, where + "on the card: " + on[i].second + ", " + std::to_string((card.right() - r.right()) / unit) + " and " + std::to_string((card.bottom() - r.bottom()) / unit));
        for (size_t k = 0; k < i; k++) check(!r.adjusted(0, 0, 0, -under).intersects(on[k].first.adjusted(0, 0, 0, -under)), where + on[i].second + " lies over " + on[k].second);
    }
}

// On every phone: the map with its legend, felt where it is drawn, and every word readable
void onPhones()
{
    TownMapView nothing;
    nothing.said = "Reading the map…";
    const std::map<std::string, TownMapView> pages = {
        {"near", view(Route19, true)}, {"city", view(Castelia, true)}, {"route", view(Route20, true)}, {"list", listed(Castelia)}, {"town", view(Aspertia, false)}, {"dungeon", view(Woods, true)},
        {"fly", view(Virbank, false, true)}, {"fly-list", with(view(Castelia, false, true), [](TownMapView& v) { v.list = true; })}, {"full", fullest()}, {"no-wild", view(Ranch, true)}, {"nothing", nothing},
        {"never", with(view(Ranch, true), [](TownMapView& v) { v.wild = Wild::NotYet; })}, {"no-fly", with(view(Route20, false, true), [](TownMapView& v) { v.said = "You can't fly to Driftveil Drawbridge."; })}};
    for (const Phone& phone : phones())
        for (const auto& one : pages)
        {
            const std::string where = std::string(phone.name) + ", " + one.first + ": ";
            QRectF map;
            bool lies = false, clear = false;
            const auto draw = [&](QPainter&, UiPage& page) {
                const TownMapLook::Places at(page.high());
                const TownMapView v = inView(one.second, at);
                map = page.toWindow(at.map);
                lies = v.map.shown.size() * (at.map.width() / v.map.shown.width()) == at.map.size() && at.window.contains(at.map) && at.window.contains(at.card);
                clear = !at.map.intersects(at.legend) && !at.map.intersects(at.card) && !at.legend.intersects(at.card) && at.legend.y() + at.legend.height() <= at.foot && at.legend.height() >= 72 && at.card.y() + at.card.height() < at.foot;
                TownMapLook::Paint(page, art(), v, prompts({}));
            };
            const OnPhone d = onPhone(phone, false, false, draw);
            onThePhone(phone, d, where);
            readable(phone, draw, where);
            onTheCard(phone, draw, where);
            check(lies, where + "what is to be seen of the map has whole pixels");
            check(clear, where + "the map, its legend, the card and the foot are clear of each other");
            for (const char* name : names(one.second.flying))
            {
                const QRectF r = d.targets.rect(name);
                check(!r.isEmpty() && phone.room.adjusted(-0.1, -0.1, 0.1, 0.1).contains(r) && d.targets.at(r.center()) == name, where + name);
            }
            if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())
                for (const auto& [i, end] : {std::pair(0, ""), {4, "-low"}, {5, "-16x9"}})
                    if (&phone == &phones()[i]) check(d.picture.save(dir + "/townmap-phone-" + QString::fromStdString(one.first) + end + ".png"), where + "saved");
        }
}

void kept()
{
    for (const auto& one : {std::pair<std::string, TownMapView>{"a place", view(Virbank, true)}, {"the fullest", fullest()}})
        piecesOf(one.first, [&] { paint(one.second); });
}

void facts()
{
    const TownMapView v = view(Aspertia, true);
    const Drawn before = paint(v);
    const TownMapView& v0 = before.view;
    const std::vector<FactOf<TownMapView>> all = {
        {"that it asks where to fly", [](TownMapView& v) { v.flying = true; }, true}, {"that the button does nothing here", [](TownMapView& v) { v.can = false; }, true}, {"the close-up's sign", [](TownMapView& v) { v.closeUp = false; }, true},
        {"the map", [](TownMapView& v) { v.map.map = QImage(UnovaMap::W, UnovaMap::H, QImage::Format_RGB32); v.map.map.fill(0xFF204080); }}, {"what of it is in view", [](TownMapView& v) { v.map.shown.translate(8, -8); }},
        {"which place is picked", [](TownMapView& v) { v.map.picked = Floccesy; }, true}, {"where a place can be flown to", [](TownMapView& v) { v.map.marks[Virbank].fly = false; }, true}, {"a dungeon", [](TownMapView& v) { v.map.marks[Woods].ours = false; }}, {"that this one can be flown to", [](TownMapView& v) { v.canFly = false; }, true},
        {"today's Rift", [](TownMapView& v) { v.map.marks[Ranch].rift = true; }}, {"... in the legend", [](TownMapView& v) { v.rift = true; }}, {"where the player is", [](TownMapView& v) { v.map.you = QPoint(51, 129); }, true},
        {"that nobody knows where", [](TownMapView& v) { v.map.youThere = false; }, true}, {"the name", [](TownMapView& v) { v.name = "Aspertia"; }, true}, {"its words", [](TownMapView& v) { v.words = "A city."; }, true},
        {"what is there", [](TownMapView& v) { v.there[1] = "Move Tutor"; }, true}, {"its shaking grass", [](TownMapView& v) { v.shaking = "Shaking grass: beat 1 more Trainer"; }, true}, {"its wild Pokemon instead", [](TownMapView& v) { v.list = false; }}, {"where the player is, in words", [](TownMapView& v) { v.youAre = "You're in Aspertia City"; }, true},
        {"how many places", [](TownMapView& v) { v.been = "Been to 9 places"; }, true}, {"what the page says", [](TownMapView& v) { v.said = "You can't fly there now."; }, true}};
    // (the part of the map that shows is one of them: here nothing works it out anew)
    const auto picture = [](const TownMapView& v) { return paint(v, {1920, 1080}, false, true).picture; };
    TownMapView open = v0;
    open.list = true;
    eachShows(open, all, "the list: ", picture);
    // the wild Pokemon's side of the card
    const std::vector<FactOf<TownMapView>> wild = {
        {"that no Pokemon live there", [](TownMapView& v) { v.wild = Wild::None; }}, {"that the player hasn't been there", [](TownMapView& v) { v.wild = Wild::NotYet; }},
        {"a kind that was seen", [](TownMapView& v) { v.kinds[1].seen = true; }}, {"its picture", [](TownMapView& v) { v.kinds[0].picture = fromMockups("../a-pi-riolu", QSize(32, 32)); }},
        {"that it was caught", [](TownMapView& v) { v.kinds[0].caught = true; }, true}, {"a kind more", [](TownMapView& v) { v.kinds.push_back({}); v.all++; }},
        {"how many are caught", [](TownMapView& v) { v.caught = 1; }, true}, {"of how many", [](TownMapView& v) { v.all = 4; }, true}, {"that there is nothing to list", [](TownMapView& v) { v.there.clear(); }}};
    TownMapView closed = v0;
    closed.kinds[0] = {true, false, fromMockups("../a-pi-patrat", QSize(32, 32))};
    eachShows(closed, wild, "the card: ", picture);
    if (art().whole()) check(changed(before.picture, paint(v, {1920, 1080}, true).picture).intersects(QRect(1126, 944, 432, 96)), "Rosa's button is her own colour");
    // "? Not seen yet" stands under the boxes only while one of them is a "?"
    if (art().whole())
    {
        TownMapView seen = closed;
        for (TownMapView::Kind& k : seen.kinds) k = closed.kinds[0];
        const auto inks = [&](const TownMapView& v) {
            const QImage p = picture(v).copy(TownMapLook::Places(PixelCanvas::High).card);   // (its ink is nothing else's there)
            int n = 0;
            for (int y = 0; y < p.height(); y++)
                for (int x = 0; x < p.width(); x++) n += p.pixel(x, y) == 0xFF797171;
            return n;
        };
        check(inks(closed) > 0 && inks(seen) == 0, "what a \"?\" is, only where there is one: " + std::to_string(inks(closed)) + ", " + std::to_string(inks(seen)));
    }
}

void moves()
{
    const QRect r = changed(paint(view(Aspertia, false)).picture, paint(view(Virbank, false)).picture);
    check(!r.isNull() && r.bottom() < 944 && r.top() >= 144, "a step changes the map and the card alone");
    // Unova's corners, its places at each edge (N's Castle, Route 18, Anville Town, the Marine Tube) and two within;
    // near and far from what was reached, on every height a page can have
    const std::vector<QPoint> ends = {{182, 6}, {204, 159}, {7, 30}, {251, 53}}, all = {{0, 0}, {255, 0}, {0, 167}, {255, 167}, {182, 6}, {204, 159}, {7, 30}, {251, 53}, {132, 91}, {14, 153}};
    for (int high = UiPage::Low; high <= PixelCanvas::High; high += PixelCanvas::LowStep)
    {
        if (high > 1028 && high < PixelCanvas::High) continue;   // (PixelCanvas::LowGain: a page is lower than that, or not at all)
        const TownMapLook::Places at(high);
        for (const bool closeUp : {false, true})
            for (const QRectF& area : {QRectF(), QRectF(0, 100, 90, 68), QRectF(0, 0, 256, 168)})
                for (const QPoint& picked : all)
                    for (const QPoint& focus : {picked, QPoint(132, 91)})
                    {
                        const QRect shown(TownMapLook::ViewAt(at, closeUp, focus, picked, area), at.seen(closeUp));
                        const int scale = at.map.width() / shown.width();
                        const QRect ring(picked - QPoint(10, 10), QSize(20, 20));
                        const QRect on(at.map.topLeft() + (picked - shown.topLeft()) * scale, QSize(1, 1));
                        check(shown.contains(ring) && at.map.contains(on.adjusted(-20, -72, 59, 7)) && shown.intersected(QRect(QPoint(), UnovaMapLook::Whole)).height() * 5 > shown.height() * 4,
                              std::to_string(high) + " rows, " + (closeUp ? "close, " : "far, ") + std::to_string(picked.x()) + ", " + std::to_string(picked.y()) + ": all that stands on it is in view");
                    }
    }
    // ... and so they are drawn: the arrow whole at each end, as in the middle
    if (!art().whole()) return;
    const QImage arrow = art().part("map.arrow");
    for (const Phone& phone : {phones()[0], phones()[4], Phone{"a computer", {1920, 1080}, 1, QRectF(0, 0, 1920, 1080), false}})
        for (const bool closeUp : {false, true})
            for (const QPoint& end : ends)
            {
                TownMapView v = view(Virbank, closeUp);
                v.map.marks[Virbank].at = v.map.you = end;
                QImage drawn;
                QPoint tip;
                onPhone(phone, false, !phone.larger, [&](QPainter&, UiPage& page) {
                    const TownMapLook::Places at(page.high());
                    const TownMapView now = inView(v, at);
                    drawn = QImage(QSize(1920, page.high()), QImage::Format_ARGB32_Premultiplied);
                    QPainter p(&drawn);
                    UiPainter ui(p, art(), false, 4);
                    UnovaMapLook::Draw(ui, art(), at.map, now.map);
                    tip = at.map.topLeft() + (end - now.map.shown.topLeft()) * (at.map.width() / now.map.shown.width()) + QPoint(-1, -14) * 4;
                });
                int wrong = 0;
                for (int y = 0; y < arrow.height(); y++)
                    for (int x = 0; x < arrow.width(); x++)
                        if (qAlpha(arrow.pixel(x, y)) == 255) wrong += !drawn.rect().contains(tip + QPoint(x, y) * 4) || drawn.pixel(tip + QPoint(x, y) * 4) != arrow.pixel(x, y);
                check(wrong == 0, std::string(phone.name) + (closeUp ? ", close, " : ", far, ") + std::to_string(end.x()) + ", " + std::to_string(end.y()) + ": the arrow is whole, " + std::to_string(wrong));
            }
}

// The map under a finger, in a window of half the page's size
void pulls()
{
    using TownMapLook::MapPull;
    const TownMapLook::Places low(UiPage::Low + 44), computer(PixelCanvas::High);
    const QRectF box(100, 50, 512, low.map.height() / 2.0);
    const QPoint south(14, 153);   // Aspertia City
    for (const bool closeUp : {false, true})
    {
        const std::string where = closeUp ? "pulled, close: " : "pulled, far: ";
        const QSize seen = low.seen(closeUp);
        const qreal scale = box.width() / seen.width();
        MapPull pull;
        const auto corner = [&](QPoint picked) { return TownMapLook::ViewAt(low, closeUp, picked, picked, QRectF(), pull); };
        const QRect first(corner(south), seen);
        const QPointF at = box.center();
        pull.press(at, box, first);
        check(!pull.drag(at + QPointF(3, -4)) && !pull.lift(at + QPointF(3, -4)) && corner(south) == first.topLeft(), where + "a finger that hardly moves taps");
        pull.press(at, box, first);
        check(pull.drag(at + QPointF(-4, 12) * scale) && corner(south) == QPoint(closeUp ? first.x() + 4 : 0, first.y() - 12), where + "the map stays under the finger");
        check(pull.lift(at + QPointF(-4, 12) * scale) && corner(south) == QPoint(closeUp ? first.x() + 4 : 0, first.y() - 12), where + "and where it is let go");
        check(!pull.drag(at), where + "a finger that was lifted pulls nothing");
        pull.press(at, box, QRect(corner(south), seen));
        pull.drag(at + QPointF(-5000, 5000));
        check(corner(south) == QPoint(256 - seen.width(), 0), where + "no further than Unova goes");
        pull.lift(at);   // (back where it went down)
        pull.press(at, box, QRect(corner(south), seen));
        pull.lift(at + QPointF(0, 5000));
        check(!QRect(corner(south), seen).contains(south), where + "the picked place may be out of view meanwhile");
        check(TownMapLook::ViewAt(low, !closeUp, south, south, QRectF(), pull) == TownMapLook::ViewAt(low, !closeUp, south, south, QRectF()), where + "the other size has its own view");
        const QPoint left = corner(south), tapped(left.x() + seen.width() / 2, 6);   // (N's Castle's row)
        pull.tapped();
        const QPoint moved = corner(tapped);
        check(moved.x() == left.x() && moved.y() < 0 && moved.y() > -20, where + "a tap at the top edge moves it by what stands on the place");
        pull.press(at, box, QRect(moved, seen));
        pull.drag(at + QPointF(0, 5000));
        check(corner(south) == moved, where + "... and it can't be pulled further out");
        pull.reset();
        check(corner(south) == first.topLeft(), where + "the controller's step brings the picked place back");
    }
    MapPull pull;
    pull.press(box.center(), box, QRect(QPoint(), UnovaMapLook::Whole));
    check(!pull.drag(box.center() + QPointF(200, 200)), "a map that is all in view stays");
    const QPointF at = box.center();
    const qreal slop = box.width() * 14 / 1024;
    check(MapPull::swiped(at, at + QPointF(slop + 1, 0), box) && MapPull::swiped(at, at - QPointF(0, slop + 1), box), "... but a swipe over it is no tap");
    check(!MapPull::swiped(at, at + QPointF(slop - 1, 1 - slop), box), "... and a finger that hardly moves is one");
    check(computer.seen(false) == UnovaMapLook::Whole, "a computer's page has all of it");
}

// The arrows at the map's edges: each where there is more, and none where Unova ends
void more()
{
    if (!art().whole()) return;
    const Phone computer{"a computer", {1920, 1080}, 1, QRectF(0, 0, 1920, 1080), false}, low{"a low page", {1920, 888}, 1, QRectF(0, 0, 1920, 888), true};
    const QImage up = art().part("more.up", UiColours::More());
    const auto turned = [&](int by) { return up.transformed(QTransform().rotate(by)); };
    struct Seen { const Phone& phone; bool closeUp; QPoint corner; bool town = false; };   // town: one stands where the arrow to the left would
    for (const Seen& one : {Seen{computer, true, {60, 40}}, {computer, true, {0, 0}}, {computer, true, {128, 84}}, {computer, false, {0, 0}},
                            {low, true, {60, 40}}, {low, false, {0, 0}}, {low, false, {0, 20}}, {low, false, {0, 36}}, {low, true, {60, 40}, true}})
    {
        const Phone& phone = one.phone;
        const QPoint corner = one.corner;
        TownMapView v = view(Aspertia, one.closeUp);
        v.map.picked = -1;
        v.map.youThere = false;
        v.map.marks.clear();
        QRect map;
        const QImage drawn = onPhone(phone, false, !phone.larger, [&](QPainter&, UiPage& page) {
            const TownMapLook::Places at(page.high());
            map = page.toWindow(at.map).toRect();
            v.map.shown = QRect(corner, at.seen(one.closeUp));
            if (one.town) v.map.marks.push_back({corner + QPoint(2, v.map.shown.height() / 2), UnovaMap::Town, false, true, false});
            TownMapLook::Paint(page, art(), v, prompts({}));
        }).picture;
        const QRect& s = v.map.shown;
        const auto stands = [&](QPoint at, const QImage& arrow) {
            for (int y = 0; y < arrow.height(); y++)
                for (int x = 0; x < arrow.width(); x++)
                    if (qAlpha(arrow.pixel(x, y)) == 255 && (drawn.pixel(at + QPoint(x, y) * 4) & 0xFFFFFF) != (arrow.pixel(x, y) & 0xFFFFFF)) return false;
            return true;
        };
        const int x = map.x() + (map.width() - 32) / 2, y = map.y() + (map.height() - 32) / 2, right = map.x() + map.width() - 40, foot = map.y() + map.height() - 40;
        const std::string where = std::string(phone.name) + ", from " + std::to_string(corner.x()) + ", " + std::to_string(corner.y()) + ": the arrow ";
        check(stands({x, map.y() + 8}, up) == (s.y() > 0), where + "up");
        check(stands({x, foot}, art().part("more.down", UiColours::More())) == (s.y() + s.height() < UnovaMap::H), where + "down");
        check(stands({map.x() + 8, y + (one.town ? map.height() / 4 : 0)}, turned(-90)) == (s.x() > 0), where + "to the left" + (one.town ? ", beside the town" : ""));
        check(stands({right, y}, turned(90)) == (s.x() + s.width() < UnovaMap::W), where + "to the right");
    }
}

// The game's own map: only what was reached is in colour, and nothing of the rest can be made out
void map()
{
    UnovaMap& m = unova();
    if (!m.ok()) return;
    auto orange = [](QRgb c) { return qRed(c) > 180 && qGreen(c) > 120 && qBlue(c) < 110; };
    auto count = [&](const QImage& img, const QRect& r) {
        int n = 0;
        for (int y = r.top(); y <= r.bottom(); y++)
            for (int x = r.left(); x <= r.right(); x++) n += orange(img.pixel(x, y));
        return n;
    };
    const QRect all(QPoint(), UnovaMapLook::Whole);
    const QImage none = m.gameMap(marksOf({})), first = m.gameMap(marksOf({427, 437}));
    check(first.cacheKey() == m.gameMap(marksOf({427, 437})).cacheKey(), "the same places: the same picture");
    int coloured = 0;
    for (int y = 0; y < all.height(); y++)
        for (int x = 0; x < all.width(); x++) coloured += qBlue(none.pixel(x, y)) < qRed(none.pixel(x, y));
    check(coloured == 0, "nothing reached: all of it is grey, " + std::to_string(coloured));
    const int here = count(first, QRect(0, 120, 28, 48));
    check(here > 40 && count(first, all) == here, "Aspertia City and Route 19: their ring and road, and no other");
    const int more = count(m.gameMap(marksOf({427, 437, 439})), all);
    check(more > here, "one place more, more of the roads");
    const QImage ring = m.markOf(m.find(28));
    check(count(ring, ring.rect()) > 40 && ring.pixelColor(0, 0).alpha() == 0, "a town's ring alone, for the legend");
    // a place is felt where it is drawn, in both sizes
    for (const bool near_ : {false, true})
        for (int i : {int(Aspertia), int(Virbank)})
        {
            const TownMapView v = view(i, near_);
            const Drawn d = paint(v, {1280, 720});
            m.placed(d.map, d.view.map.shown);
            const QPointF at = m.placePoint(m.find(Places[i].zone)) + QPointF(-1, 1) * m.scale() * 2;   // (left of the arrow's tip)
            const QColor c = d.picture.pixelColor(at.toPoint());
            check(d.map.contains(at) && c.red() > 180 && c.green() < 90, std::string(Places[i].name) + (near_ ? ", close" : ", far") + ": red where it is felt, " + c.name().toStdString());
        }
}

// A text file of the ROM's, a line each (as GameData::TextLines, which needs a game to link)
std::vector<QString> romText(int file)
{
    PokeSprite files;
    files.setRom(reinterpret_cast<const melonDS::u8*>(rom().constData()), rom().size());
    melonDS::u32 size = 0;
    const melonDS::u8* narc = files.romFile("a/0/0/2", size);
    const std::vector<melonDS::u8> t = PokeSprite::NarcMember(narc, size, file);
    auto u16at = [&](size_t o) { return o + 1 < t.size() ? melonDS::u16(t[o] | t[o + 1] << 8) : melonDS::u16(0xFFFF); };
    const size_t base = u16at(12);
    std::vector<QString> lines;
    for (int i = 0; i < u16at(2); i++)
    {
        size_t at = base + (u16at(base + 4 + 8 * i) | size_t(u16at(base + 6 + 8 * i)) << 16);
        melonDS::u16 key = melonDS::u16(0x7C89 + i * 0x2983);
        QString line;
        const int units = u16at(base + 8 + 8 * i);
        std::vector<melonDS::u16> text;
        for (int k = 0; k < units; k++, at += 2, key = melonDS::u16(key << 3 | key >> 13)) text.push_back(u16at(at) ^ key);
        for (size_t k = 0; k < text.size() && text[k] != 0xFFFF; k++)
            if (text[k] == 0xF000) k += 2 + (k + 2 < text.size() ? text[k + 2] : 0);   // (a code with its values: Join Avenue's lines are only that)
            else line += text[k] == 0xFFFE ? QChar(' ') : QChar(text[k]);
        lines.push_back(line.simplified());
    }
    return lines;
}

// Every place of the ROM's, with the longest a card can say besides: both of its sides, on the lowest page and a computer's
void everyPlace()
{
    if (!unova().ok() || !art().whole()) return;
    PokeSprite files;
    files.setRom(reinterpret_cast<const melonDS::u8*>(rom().constData()), rom().size());
    melonDS::u32 size = 0;
    const melonDS::u8* narc = files.romFile("a/0/8/5", size);
    const std::vector<melonDS::u8> table = PokeSprite::NarcMember(narc, size, 0);
    narc = files.romFile("a/0/1/2", size);
    const std::vector<melonDS::u8> zones = PokeSprite::NarcMember(narc, size, 0);
    const std::vector<QString> words = romText(377), places = romText(109);   // (the Town Map's; the places' names)
    const Phone computer{"a computer", {1920, 1080}, 1, QRectF(0, 0, 1920, 1080), false};
    int seen = 0;
    size_t most = 0;
    for (size_t row = 0; row + 54 <= table.size(); row += 54)
    {
        auto field = [&](int i) { return table[row + 2 * i] | table[row + 2 * i + 1] << 8; };
        TownMapView v = view(Route20, true, seen % 2);
        v.name = places.at(zones.at(field(0) * 48 + 26));
        v.words = words.at(field(17));
        v.canFly = field(12);
        v.there.clear();
        for (int i = 18; i < 24; i++)
            if (field(i) != 0xFFFF && !words.at(field(i)).isEmpty()) v.there << words.at(field(i));
        most = std::max<size_t>(most, v.there.size());
        v.shaking = "Shaking grass: beat 88 more Trainers";
        v.youAre = QString("You're %1 %2").arg(v.name.startsWith("Route") ? "on" : "in", v.name);
        v.caught = 28;
        v.all = 40;
        v.said = (seen % 3 == 0 ? QString("No wild Pokémon live in %1.") : seen % 3 == 1 ? QString("You haven't been to %1 yet.") : QString("You can't fly to %1.")).arg(v.name);
        for (const bool list : {false, true})
        {
            v.list = list;
            for (const Phone& phone : {phones()[4], phones()[0], computer})
            {
                const auto draw = [&](QPainter&, UiPage& page) { TownMapLook::Paint(page, art(), inView(v, TownMapLook::Places(page.high())), prompts({})); };
                onTheCard(phone, draw, v.name.toStdString() + ", " + phone.name + (list ? ", its list: " : ": "));
            }
        }
        seen++;
    }
    check(seen > 80 && most == 6, std::to_string(seen) + " places, up to " + std::to_string(most) + " things there");
}

// What the page says that isn't a place's own, and the prompts: all of them stand in the head with a computer's keys
// and with each kind of controller, beside the longest name
void words()
{
    if (!art().whole()) return;
    for (const char* said : {"Nothing to list here.", "The Route Pokédex can't open now.", "You can't fly there now.", "Fly isn't being used.", "No map data (battle_data.tsv).", "The map isn't in this ROM.", "Reading the map…", "Fly to where?"})
        paint(with(fullest(), [&](TownMapView& v) { v.said = QString::fromUtf8(said); }));
    for (const char* words : {"A wild place found only in Duotone. Its Pokémon change with every visit."})
        paint(with(fullest(), [&](TownMapView& v) { v.words = QString::fromUtf8(words); v.there = {"Dungeon", "Today's Rift"}; }));
    TownMapView empty;
    empty.said = "Reading the map…";
    paint(empty);
    for (const char* where : {"You're on Route 19", "You're in Driftveil Drawbridge"})
    {
        QJsonArray texts, targets;
        {
            const TextAudit listening(texts, targets);
            paint(with(view(Castelia, true), [&](TownMapView& v) { v.youAre = where; v.been = "Been to 73 places"; }));
        }
        int found = 0;
        for (const QJsonValue& t : texts)
            for (const char* prompt : {"WILD POKÉMON", "WHAT'S HERE", "ZOOM", "BACK TO YOU", "BACK"})
                if (t["t"].toString().contains(QString::fromUtf8(prompt)) && t["r"][1].toDouble() < 140) { found++; break; }
        check(found == 5, std::string(where) + ": every prompt stands in the head, " + std::to_string(found) + " of 5");
    }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    onPhones();
    kept();
    facts();
    moves();
    pulls();
    more();
    map();
    everyPlace();
    words();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
    {
        const auto said = [](const char* words) { return [=](TownMapView& v) { v.said = words; }; };
        const std::map<const char*, TownMapView> all = {
            {"townmap-city", view(Castelia, true)}, {"townmap-route", view(Route20, true)}, {"townmap-list", listed(Castelia)}, {"townmap-near", view(Route19, true)}, {"townmap-town", view(Aspertia, false)},
            {"townmap-nothing-to-list", with(view(Route19, true), said("Nothing to list here."))}, {"townmap-dungeon", view(Woods, true)}, {"townmap-fly", view(Virbank, false, true)}, {"townmap-fly-near", view(Virbank, true, true)},
            {"townmap-fly-no", with(view(Route20, false, true), said("You can't fly there now."))}, {"townmap-full", fullest()}, {"townmap-no-wild", with(view(Ranch, true), said("No wild Pokémon live in Floccesy Ranch."))},
            {"townmap-never", with(view(Ranch, true), [](TownMapView& v) { v.wild = Wild::NotYet; v.said = "You haven't been to Floccesy Ranch yet."; })}};
        for (const auto& [name, v] : all)
            for (const bool rosa : {false, true}) check(paint(v, {1920, 1080}, rosa).picture.save(dir + "/" + name + (rosa ? "-rosa" : "") + ".png"), std::string(name) + " is saved");
    }
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
