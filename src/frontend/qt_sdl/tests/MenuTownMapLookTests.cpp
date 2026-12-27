/*
    Duotone: the Town Map in the new look (MenuTownMapLook.h, UnovaMapLook.h; Duotone docs/UI_LOOK_BUILD.md): its page
    alone, without a game behind it, and the map it shows:
      - the map, the button, the zoom and both signs have their place to tap, inside the window at every size, none too
        near another for a finger;
      - everything the page says is on it, and in its piece's key: whatever changes alone changes the picture;
      - a step on the map changes the map, the lens and nothing else;
      - a close-up keeps the picked place in view and stays on the map, wherever that place is;
      - with a ROM: a place not reached leaves no trace on the map, and a place is felt where it is drawn;
      - what one paint keeps stays within what a screen may; every word fits its place, the ROM's longest too.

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

namespace
{
using Wild = TownMapView::Wild;
struct Place { const char* name; int zone, x, y, kind; bool fly; };
enum { Aspertia, Route19, Floccesy, Route20, Virbank, Ranch, Woods };
constexpr int WoodsZone = 620;
const Place Places[] = {{"Aspertia City", 427, 14, 153, UnovaMap::Town, true}, {"Route 19", 437, 12, 135, UnovaMap::Route, false}, {"Floccesy Town", 439, 33, 127, UnovaMap::Town, true},
                        {"Route 20", 446, 51, 129, UnovaMap::Route, false}, {"Virbank City", 448, 69, 127, UnovaMap::Town, true}, {"Floccesy Ranch", 444, 41, 118, UnovaMap::PlaceKind, false},
                        {"Floccesy Woods", WoodsZone, 30, 110, UnovaMap::PlaceKind, false}};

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

// The player on Route 19, having been to all seven
TownMapView view(int picked, bool closeUp, bool flying = false)
{
    TownMapView v;
    v.flying = flying;
    v.closeUp = closeUp;
    v.dungeons = true;
    v.map.picked = picked;
    v.map.youThere = true;
    v.map.you = QPoint(Places[Route19].x, Places[Route19].y);
    std::set<int> zones;
    QRectF area;
    for (const Place& p : Places)
    {
        zones.insert(p.zone);
        area |= QRectF(p.x - 16, p.y - 16, 33, 33);
        v.map.marks.push_back({QPoint(p.x, p.y), p.kind, p.zone == WoodsZone, p.fly, false});
    }
    v.map.shown = QRect(QPoint(), UnovaMapLook::Whole);
    if (closeUp) v.map.shown = QRect(UnovaMap::closeUpAt(UnovaMapLook::CloseUp, v.map.marks[picked].at, area), UnovaMapLook::CloseUp);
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
    v.can = flying ? Places[picked].fly : true;
    v.wild = Wild::Some;
    v.youAre = "You're on Route 19";
    v.been = "Been to 7 places";
    v.said = flying ? "Fly to where?" : "Where would you like to look?";
    auto kinds = [&](const std::vector<const char*>& known, int n, int caught, int all) {
        for (int i = 0; i < n; i++) v.kinds.push_back({i < int(known.size()) ? fromMockups(QString("../a-pi-%1").arg(known[i]), QSize(32, 32)) : QImage()});
        v.caught = caught;
        v.all = all;
    };
    switch (picked)
    {
    case Aspertia:
        v.words = "A city at the foot of high mountains where you can see all of Unova.";
        v.there = {"Aspertia City Gym", "Trainers' School", "Pokémon Center"};
        kinds({}, 3, 0, 3);
        break;
    case Route19: v.words = "A path formed at the foot of mountains. It has a gradual slope."; kinds({"patrat", "pidove"}, 6, 2, 20); break;
    case Route20: v.words = "In autumn, fallen leaves accumulate and hide the ground beneath."; kinds({"patrat", "pidove", "cottonee"}, 6, 2, 12); break;
    case Virbank:
        v.words = "A city often covered by clouds and smoke, with very active residents.";
        v.there = {"Virbank City Gym", "Pokémon Center"};
        kinds({}, 6, 0, 8);
        break;
    case Woods: v.words = "A wild place found only in Duotone. Its Pokémon change with every visit."; v.there = {"Dungeon"}; kinds({"lillipup", "riolu"}, 6, 1, 14); break;
    default: v.words = "Before long, the area became a ranch as Pokémon and people gathered."; v.wild = Wild::None; v.can = false;
    }
    return v;
}

// A place with all the page has room for: six things there, its shaking grass, today's Rift on the map
TownMapView fullest()
{
    TownMapView v = view(Route19, true);
    v.map.marks[Ranch].rift = v.rift = true;
    v.there = {"Name-Rating Services", "Season Research Lab", "Recommended or invited", "Current avenue rank"};
    v.shaking = "Shaking grass: 11 Trainers left";
    return v;
}

struct Drawn { QImage picture; UiTargets targets; QRectF map; };
Drawn paint(const TownMapView& v, QSize size = {1920, 1080}, bool rosa = false, bool phone = false)
{
    using namespace UiButton;
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}, {}};
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), rosa, d.targets, true);
    d.map = page.toWindow(TownMapLook::Places(page.high()).map);
    TownMapLook::Paint(page, art(), v, prompts(phone ? std::vector<UiPrompt>{} : std::vector<UiPrompt>{{{A}, v.flying ? "FLY HERE" : "WILD POKÉMON"}, {{L, R}, "ZOOM"}, {{Y}, "BACK TO YOU"}, {{B}, v.flying ? "CANCEL" : "BACK"}}));
    return d;
}

void taps()
{
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (const bool flying : {false, true})
        {
            const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + (flying ? ", flying: " : ": ");
            const UiTargets at = paint(view(Virbank, true, flying), size).targets;
            for (const char* name : {"townmap.map", flying ? "townmap.fly" : "townmap.wild", "townmap.zoom", "townmap.close", "townmap.back"})
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name);
            }
            check(at.rect(flying ? "townmap.wild" : "townmap.fly").isEmpty(), where + "only the button it has is felt");
            check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(at.at(QPointF(2, size.height() / 2)).isEmpty(), where + "beside it is nothing of it");
        }
}

// On every phone: all of the map, felt where it is drawn, and every word readable
void onPhones()
{
    TownMapView nothing;
    nothing.said = "Reading the map…";
    const std::map<std::string, TownMapView> pages = {{"near", view(Route19, true)}, {"town", view(Aspertia, false)}, {"dungeon", view(Woods, true)}, {"fly", view(Virbank, false, true)}, {"full", fullest()}, {"no-wild", view(Ranch, true)}, {"nothing", nothing}};
    for (const Phone& phone : phones())
        for (const auto& one : pages)
        {
            const std::string where = std::string(phone.name) + ", " + one.first + ": ";
            const TownMapView& v = one.second;
            QRectF map;
            bool lies = false;
            const auto draw = [&](QPainter&, UiPage& page) {
                const TownMapLook::Places at(page.high());
                map = page.toWindow(at.map);
                const int pixel = at.map.width() / v.map.shown.width();
                lies = v.map.shown.size() * pixel == at.map.size() && at.window.contains(at.map) && at.window.contains(at.lens) && !at.map.intersects(at.lens);
                TownMapLook::Paint(page, art(), v, prompts({}));
            };
            const OnPhone d = onPhone(phone, false, false, draw);
            onThePhone(phone, d, where);
            readable(phone, draw, where);
            check(lies, where + "all that is to be seen of the map has whole pixels, beside the lens");
            for (const char* name : {"townmap.map", v.flying ? "townmap.fly" : "townmap.wild", "townmap.zoom", "townmap.close", "townmap.back"})
            {
                const QRectF r = d.targets.rect(name);
                check(!r.isEmpty() && phone.room.adjusted(-0.1, -0.1, 0.1, 0.1).contains(r) && d.targets.at(r.center()) == name, where + name);
            }
            check(map.bottom() < d.targets.rect("townmap.back").top(), where + "the map is clear of the foot");
            if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty() && (&phone == &phones()[0] || &phone == &phones()[4]))
                check(d.picture.save(dir + "/townmap-phone-" + QString::fromStdString(one.first) + (&phone == &phones()[0] ? ".png" : "-low.png")), where + "saved");
        }
}

void kept()
{
    for (const auto& [what, v] : {std::pair<std::string, TownMapView>{"a place", view(Virbank, true)}, {"the fullest", fullest()}})
    {
        MenuPictures::ClearThisThread();
        paint(v);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, what + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
        printf("%s: %d pieces cover %.2f screens\n", what.c_str(), c.kept, screens);
    }
}

// Whatever the page says shows, each by itself (a key that forgot one would show the old picture)
struct Fact { const char* what; std::function<void(TownMapView&)> change; bool game = false; };   // game: only with the ROM's letters and parts
void facts()
{
    const TownMapView v = view(Aspertia, true);
    const Drawn before = paint(v);
    const std::vector<Fact> all = {
        {"that it asks where to fly", [](TownMapView& v) { v.flying = true; }, true}, {"that the button does nothing here", [](TownMapView& v) { v.can = false; }, true}, {"the close-up's sign", [](TownMapView& v) { v.closeUp = false; }, true},
        {"the map", [](TownMapView& v) { v.map.map = QImage(UnovaMap::W, UnovaMap::H, QImage::Format_RGB32); v.map.map.fill(0xFF204080); }}, {"what of it is in view", [](TownMapView& v) { v.map.shown.translate(8, -8); }},
        {"which place is picked", [](TownMapView& v) { v.map.picked = Floccesy; }, true}, {"where a place can be flown to", [](TownMapView& v) { v.map.marks[Virbank].fly = false; }, true}, {"a dungeon", [](TownMapView& v) { v.map.marks[Woods].ours = false; }},
        {"today's Rift", [](TownMapView& v) { v.map.marks[Ranch].rift = true; }}, {"... in the legend", [](TownMapView& v) { v.rift = true; }}, {"where the player is", [](TownMapView& v) { v.map.you = QPoint(51, 129); }, true},
        {"that nobody knows where", [](TownMapView& v) { v.map.youThere = false; }, true}, {"the name", [](TownMapView& v) { v.name = "Aspertia"; }, true}, {"its words", [](TownMapView& v) { v.words = "A city."; }, true},
        {"what is there", [](TownMapView& v) { v.there[1] = "Move Tutor"; }, true}, {"its shaking grass", [](TownMapView& v) { v.shaking = "Shaking grass: 1 Trainer left"; }, true}, {"that no Pokemon live there", [](TownMapView& v) { v.wild = Wild::None; }},
        {"that the player hasn't been there", [](TownMapView& v) { v.wild = Wild::NotYet; }}, {"a kind that was seen", [](TownMapView& v) { v.kinds[1].picture = fromMockups("none", QSize(32, 32)); }}, {"a kind more", [](TownMapView& v) { v.kinds.push_back({}); }},
        {"how many are caught", [](TownMapView& v) { v.caught = 1; }, true}, {"of how many", [](TownMapView& v) { v.all = 4; }, true}, {"where the player is, in words", [](TownMapView& v) { v.youAre = "You're in Aspertia City"; }, true},
        {"how many places", [](TownMapView& v) { v.been = "Been to 8 places"; }, true}, {"what the page says", [](TownMapView& v) { v.said = "You can't fly there now."; }, true}};
    for (const Fact& f : all)
    {
        if (f.game && !art().whole()) continue;
        TownMapView now = v;
        f.change(now);
        check(!changed(before.picture, paint(now).picture).isNull(), f.what);
    }
    if (art().whole()) check(changed(before.picture, paint(v, {1920, 1080}, true).picture).intersects(QRect(1126, 944, 432, 96)), "Rosa's button is her own colour");
    // a third line pushes the rest down, and both stay on the page
    const Drawn full = paint(fullest());
    // what has no room is counted: one hidden and two hidden don't look the same, after a short word or a long one
    if (art().whole())
        for (const char* last : {"Gate", "Recommended or invited"})
        {
            TownMapView one = fullest();
            one.there = {"Name-Rating Services", "Season Research Lab", "Pokémon Center", last, "Move Tutor"};
            TownMapView two = one;
            two.there << "Gate";
            check(!changed(paint(one).picture, paint(two).picture).isNull(), std::string("how many more there are, after ") + last);
        }
    check(full.picture.pixel(1180, 156 + 153 * 4 + 1) != before.picture.pixel(1180, 156 + 153 * 4 + 1), "a third line of what is there has its own rule");
}

void moves()
{
    const QRect r = changed(paint(view(Aspertia, false)).picture, paint(view(Virbank, false)).picture);
    check(!r.isNull() && r.bottom() < 944 && r.top() >= 152, "a step changes the map and the lens alone");
    // every corner of the region, near and far from what was reached
    for (const QRectF& area : {QRectF(), QRectF(0, 100, 90, 68), QRectF(0, 0, 256, 168)})
        for (const QPoint& at : {QPoint(0, 0), QPoint(255, 0), QPoint(0, 167), QPoint(255, 167), QPoint(182, 6), QPoint(132, 91), QPoint(14, 153)})
        {
            const QRect shown(UnovaMap::closeUpAt(UnovaMapLook::CloseUp, at, area), UnovaMapLook::CloseUp);
            check(QRect(QPoint(), UnovaMapLook::Whole).contains(shown) && shown.contains(at), "a close-up of " + std::to_string(at.x()) + ", " + std::to_string(at.y()));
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
            m.placed(d.map, v.map.shown);
            const QPointF at = m.placePoint(m.find(Places[i].zone)) + QPointF(-1, 1) * m.scale() * 2;   // (left of the arrow's tip)
            const QColor c = d.picture.pixelColor(at.toPoint());
            check(d.map.contains(at) && c.red() > 180 && c.green() < 90, std::string(Places[i].name) + (near_ ? ", close" : ", far") + ": red where it is felt, " + c.name().toStdString());
        }
}

// The longest words the page has to hold: the ROM's (text 377), Duotone's, what the page answers
void words()
{
    if (!art().whole()) return;
    for (const char* line : {"A big avenue that keeps developing as you communicate with more people.", "People once lived in this village, and it still feels the same as it did then.",
                             "Ancient ruins with a glorious history, buried in the sand as time went by.", "The town is famous for a clock tower that tells of the town's beginnings.",
                             "A tall tower with a large bell whose tones are said to purify the spirit.", "A wild place found only in Duotone. Its Pokémon change with every visit."})
        for (const char* said : {"No wild Pokémon live in Driftveil Drawbridge.", "You haven't been to Driftveil Drawbridge yet.", "The Route Pokédex can't open now.", "You can't fly to Driftveil Drawbridge."})
        {
            TownMapView v = fullest();
            v.name = "Driftveil Drawbridge";
            v.words = QString::fromUtf8(line);
            v.said = QString::fromUtf8(said);
            v.youAre = "You're on Driftveil Drawbridge";
            v.been = "Been to 73 places";
            paint(v);
        }
    TownMapView empty;
    empty.said = "Reading the map…";
    paint(empty);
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
    map();
    words();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
    {
        TownMapView no = view(Route20, false, true);
        no.said = "You can't fly there.";
        const std::map<const char*, TownMapView> all = {{"townmap-near", view(Route19, true)}, {"townmap-town", view(Aspertia, false)}, {"townmap-dungeon", view(Woods, true)}, {"townmap-fly", view(Virbank, false, true)},
                                                        {"townmap-fly-near", view(Virbank, true, true)}, {"townmap-fly-no", no}, {"townmap-full", fullest()}, {"townmap-no-wild", view(Ranch, true)}};
        for (const auto& [name, v] : all) check(paint(v).picture.save(dir + "/" + name + ".png"), std::string(name) + " is saved");
        check(paint(view(Aspertia, true), {1920, 1080}, true).picture.save(dir + "/townmap-rosa.png"), "Rosa's is saved");
        check(paint(view(Aspertia, true), {1920, 1080}, false, true).picture.save(dir + "/townmap-phone.png"), "a phone's is saved");
    }
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
