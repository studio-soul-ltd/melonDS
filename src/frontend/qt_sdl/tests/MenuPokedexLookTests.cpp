/*
    Duotone: the Pokedex in the new look (MenuPokedexLook.h; Duotone docs/UI_LOOK_BUILD.md): its pages alone, without
    a game behind them:
      - every row, look, season, tab, choice and sign has its place to tap, inside the window at every size, none too
        near another for a finger; one half out of its list is felt only where it is in it;
      - everything a page says is on it, and in its piece's key: whatever changes alone changes the picture;
      - a step down a list, a cry being played, a letter typed change what they should and nothing else;
      - what one paint keeps stays within what a screen may; every word fits its place, the longest too;
      - on a phone all of it is in reach and large enough to read.

        cmake --build <build> --target duotone-pokedexlook-tests && [DUO_ROM=<ROM>] <build>/duotone-pokedexlook-tests
        (Duotone: make emulator-look-test)

    With DUO_LOOK_PICTURES = a folder it saves the approved pictures' own states to lay beside them. Prints each
    failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cmath>
#include <functional>

#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "MenuPictures.h"
#include "MenuPokedexLook.h"
#include "UiScroll.h"

namespace
{
using List = PokedexListView;
using Entry = PokedexEntryView;
using Info = PokedexInfoView;
using Area = PokedexAreaView;
using Cry = PokedexCryView;
using Forms = PokedexFormsView;
using Search = PokedexSearchView;

// The game's own numbers of the types
enum { Normal = 0, Fighting = 1, Dragon = 15, Fire = 9, Water = 10, Grass = 11 };

QImage icon(const QString& name) { return fromMockups("../a-pi-" + name, QSize(32, 32)); }
PokedexSprite sprite(const QString& file, QSize size) { const QImage img = fromMockups("../" + file, size); return {img, img.rect()}; }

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

// ---- the approved pictures' states -----------------------------------------------------------------------
List list(int picked = 3)
{
    List v;
    v.title = "UNOVA POKÉDEX";
    v.other = "NATIONAL";
    v.seen = 33;
    v.caught = 15;
    v.all = 300;
    v.rows = {{"mon:0", "001", "Snivy", icon("snivy"), {Grass}, true}, {"mon:1", "002"}, {"mon:2", "003"}, {"mon:3", "004", "Tepig", icon("tepig"), {Fire}, true}, {"mon:4", "005", "Pignite", icon("pignite2"), {Fire, Fighting}},
              {"mon:5", "006"}, {"mon:6", "007", "Oshawott", icon("oshawott"), {Water}}};
    v.rows[picked].picked = true;
    v.known = !v.rows[picked].name.isEmpty();
    if (!v.known) return v;
    v.sprite = sprite("a-sp-tepig", {33, 39});
    v.category = "Fire Pig Pokémon";
    v.height = "1’08”";
    v.weight = "21.8 lbs.";
    return v;
}
List moving()
{
    List v = list();
    v.rows.push_back({"mon:7", "008", "Dewott", icon("oshawott"), {Water}, true});
    v.first = 40;
    v.pushed = .5;
    return v;
}

Entry tepig(PokedexPage page) { return {page, false, {}, "Tepig", icon("tepig"), sprite("a-sp-tepig", {33, 39})}; }
Entry patrat(PokedexPage page) { return {page, false, {}, "Patrat", icon("patrat"), sprite("a2/dexsp-patrat", {44, 40})}; }
Entry deerling(bool shiny) { return {PokedexPage::Forms, false, {}, "Deerling", fromMockups("../a2/dexpi-deerling", {32, 64}), sprite(shiny ? "a2/dexsp-deerling-autumn-s" : "a2/dexsp-deerling-autumn", {31, 49})}; }
Entry charizard(PokedexPage page) { return {page, true, {}, "Charizard", fromMockups("../a2/dexpi-charizard", {32, 64}), page == PokedexPage::Mega ? sprite("a2/dexsp-megax", {89, 82}) : sprite("a2/dexsp-charizard", {74, 80})}; }

Info info()
{
    Info v{"004", "Fire Pig Pokémon", "1’08”", "21.8 lbs.", "♂  ♀", "It loves to eat roasted berries, but sometimes it gets too excited and burns them to a crisp.", "Sprite: Black 2’s own.", {Fire}, true, fromMockups("../a2/dexfoot-tepig", {6, 6}), {}};
    v.looks = {{"male", "♂", true, true}, {"female", "♀"}, {"shiny", "★"}, {"flip", "BACK"}};
    return v;
}

Area area(bool lit)
{
    Area v;
    v.season = 3;
    static QImage plain(UnovaMap::W, UnovaMap::H, QImage::Format_RGB32);
    plain.fill(0xFF335533);
    v.map.map = plain;
    v.map.red = lit;
    v.map.youThere = true;
    v.map.you = QPoint(12, 135);
    static const int Zones[] = {427, 437, 439, 446, 448, 444}, Lit[] = {437, 446, 444};
    if (UnovaMap& m = unova(); m.ok())
    {
        std::vector<UnovaMap::Mark> marks(m.places().size());
        for (UnovaMap::Mark& mark : marks) mark.hidden = true;
        for (int zone : Zones) marks[m.find(zone)].hidden = false;
        v.map.map = m.gameMap(marks);
        std::vector<int> places;
        for (int zone : Lit) places.push_back(m.find(zone));
        static const QImage red = PokedexLook::LitPlaces(m, places);
        if (lit) v.map.line = red;
        for (int zone : Zones) { const UnovaMap::Place& w = m.places()[m.find(zone)]; v.map.marks.push_back({QPoint(w.x, w.y), w.kind, false, w.fly, false}); }
    }
    if (!lit) return v;
    v.places = {{"Floccesy Ranch", "Tall grass", "Lv. 5", "10%"}, {"Route 19", "Tall grass", "Lv. 2-4", "30%"}, {"Route 20", "Tall grass", "Lv. 3", "10%"}, {"Route 20", "Dark grass", "Lv. 18", "10%"}};
    v.all = 4;
    v.more = true;
    return v;
}

Cry cry(int heard)
{
    Cry v;
    for (int i = 0; i < heard; i++) v.loud.push_back(float(std::exp(-i / 60.0) * (.6 + .4 * std::sin(i * .7))));
    return v;
}

Forms forms(int picked)
{
    Forms v;
    v.rows = {{"look:0", "Spring Form"}, {"look:1", "Autumn Form"}, {"look:2", "Autumn Form", true}, {"look:3", "Winter Form"}};
    v.rows[picked].picked = true;
    v.look = v.rows[picked].name;
    v.shiny = v.rows[picked].shiny;
    v.seen = 3;
    v.shinySeen = 1;
    v.all = 4;
    v.artists = "Sprite: Black 2’s own.";
    return v;
}
Forms sexes()
{
    Forms v;
    v.rows = {{"look:0", "Male", false, true}, {"look:1", "Female"}};
    v.look = "Male";
    v.seen = 1;
    v.all = 2;
    v.artists = "Sprite: Black 2’s own.";
    return v;
}
Forms megas()
{
    Forms v;
    v.rows = {{"look:0", "Mega Charizard X", false, true}, {}};
    v.look = "Mega Charizard X";
    v.seen = 1;
    v.all = 2;
    v.artists = "Sprite: front by Layell and hexagonereal, back by leParagon.";
    v.types = {Fire, Dragon};
    v.ability = "Tough Claws";
    v.stone = "Charizardite X";
    return v;
}

Search search(Search::Row row)
{
    static constexpr const char* Asks[] = {"Please enter the order.", "Please enter the name or a part of it.", "Please enter up to two types.", "Please enter the color.", "Please enter the form."};
    Search v;
    v.title = "Unova Pokédex: Search Mode";
    v.asks = Asks[row];
    v.row = row;
    v.found = row == Search::Order ? 33 : row == Search::Color ? 6 : row == Search::Shape ? 1 : 2;
    if (row == Search::Order) v.focus = "order:0";
    if (row == Search::Name)
    {
        v.name = "Pig";
        v.typing = true;
        v.focus = "key:G";
        v.first = {{"result:0", "Pignite", icon("pignite2")}, {"result:1", "Tepig", icon("tepig")}};
    }
    if (row == Search::Type || row == Search::Shape) v.types = {Fire};
    if (row == Search::Type) v.focus = "type:9";
    if (row == Search::Color) { v.color = 5; v.focus = "color:5"; }
    if (row == Search::Shape) { v.shape = 4; v.focus = "shape:4"; }   // on four legs
    return v;
}
constexpr Search::Row SearchRows[] = {Search::Order, Search::Name, Search::Type, Search::Color, Search::Shape};
constexpr const char* SearchNames[] = {"search", "search-name", "search-type", "search-color", "search-shape"};

// ---- a page painted --------------------------------------------------------------------------------------
using Painted = std::function<void(QPainter&, UiPage&, bool phone)>;
struct Drawn { QImage picture; UiTargets targets; };
Drawn paint(const Painted& draw, QSize size = {1920, 1080})
{
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), false, d.targets, true);
    draw(p, page, false);
    return d;
}

UiPrompts says(bool phone, const std::vector<UiPrompt>& tips) { return prompts(phone ? std::vector<UiPrompt>{} : tips); }
using namespace UiButton;
Painted of(const List& v, bool opens = true) { return [=](QPainter& p, UiPage& page, bool phone) { PokedexLook::PaintList(p, page, v, says(phone, {{{Y}, "CRY"}, {{X}, "SEARCH"}, {{L, R}, "NATIONAL"}, {{B}, "BACK"}}), says(phone || !opens, {{{A}, "INFO"}})); }; }
Painted of(const Entry& e, const Info& v) { return [=](QPainter&, UiPage& page, bool phone) { PokedexLook::PaintInfo(page, e, v, says(phone, {{{Left, Right}, "PAGES"}, {{Up, Down}, "NEXT"}, {{A}, "LOOK"}, {{Y}, "CRY"}, {{B}, "BACK"}})); }; }
Painted of(const Entry& e, const Area& v) { return [=](QPainter& p, UiPage& page, bool phone) { PokedexLook::PaintArea(p, page, art(), e, v, says(phone, {{{Left, Right}, "PAGES"}, {{Up, Down}, "NEXT"}, {{A}, "SEASON"}, {{Y}, "CRY"}, {{B}, "BACK"}})); }; }
Painted of(const Entry& e, const Cry& v) { return [=](QPainter&, UiPage& page, bool phone) { PokedexLook::PaintCry(page, e, v, says(phone, {{{Left, Right}, "PAGES"}, {{Up, Down}, "NEXT"}, {{A}, "PLAY"}, {{B}, "BACK"}})); }; }
Painted of(const Entry& e, const Forms& v) { return [=](QPainter& p, UiPage& page, bool phone) { PokedexLook::PaintForms(p, page, e, v, says(phone, {{{Left, Right}, "PAGES"}, {{Up, Down}, "LOOKS"}, {{X}, "TURN"}, {{Y}, "CRY"}, {{B}, "BACK"}})); }; }
Painted of(const Search& v)
{
    return [=](QPainter&, UiPage& page, bool phone) {
        PokedexLook::PaintSearch(page, v, v.row == Search::Name ? says(phone, {{{A}, "LETTER"}, {{X}, "DELETE"}, {{Start}, "SEARCH"}, {{B}, "DONE"}})
                                                                : says(phone, {{{Up, Down}, "ROWS"}, {{A}, "PICK"}, {{X}, "RESET"}, {{Start}, "SEARCH"}, {{B}, "BACK"}}));
    };
}

struct Page { std::string name; Painted draw; std::vector<QString> taps; };
std::vector<QString> with(std::vector<QString> a, const std::vector<QString>& b) { a.insert(a.end(), b.begin(), b.end()); return a; }
std::vector<QString> numbered(const char* name, int n) { std::vector<QString> out; for (int i = 0; i < n; i++) out.push_back(QString("%1:%2").arg(name).arg(i)); return out; }

// Every page as approved, with what can be tapped on it
const std::vector<Page>& pages()
{
    static const std::vector<Page> all = [] {
        const std::vector<QString> entry = {"up", "down", "tab:0", "tab:1", "tab:3", "tab:2", "close", "back"}, mega = with(entry, {"tab:4"});
        const std::vector<QString> bar = {"search", "page:-1", "page:1", "mode", "close", "back"};
        std::vector<Page> out = {
            {"list", of(list()), with(bar, with(numbered("mon", 7), {"picture"}))},
            {"unseen", of(list(1)), with(bar, numbered("mon", 7))},
            {"info", of(tepig(PokedexPage::Info), info()), with(entry, {"picture", "male", "female", "shiny", "flip"})},
            {"area", of(patrat(PokedexPage::Area), area(true)), with(entry, numbered("season", 4))},
            {"area-unknown", of(tepig(PokedexPage::Area), area(false)), with(entry, numbered("season", 4))},
            {"cry", of(patrat(PokedexPage::Cry), cry(86)), with(entry, {"cry", "picture"})},
            {"cry-ready", of(patrat(PokedexPage::Cry), cry(0)), with(entry, {"cry", "picture"})},
            {"forms", of(deerling(false), forms(1)), with(entry, with(numbered("look", 4), {"flip", "next", "picture"}))},
            {"forms-shiny", of(deerling(true), forms(2)), with(entry, with(numbered("look", 4), {"flip", "next", "picture"}))},
            {"forms-mega", of(charizard(PokedexPage::Forms), sexes()), with(mega, with(numbered("look", 2), {"flip", "next", "picture"}))},
            {"mega", of(charizard(PokedexPage::Mega), megas()), with(mega, {"look:0", "flip", "next", "picture"})}};
        const std::vector<QString> rows = with(numbered("row", 5), {"reset", "show", "close", "back"});
        std::vector<QString> letters = {"field", "erase", "result:0", "result:1"};
        for (char c = 'A'; c <= 'Z'; c++) letters.push_back(QString("key:%1").arg(QChar(c)));
        const std::vector<QString> choices[] = {numbered("order", 6), letters, numbered("type", 18), numbered("color", 10), numbered("shape", 14)};
        for (Search::Row row : SearchRows) out.push_back({SearchNames[row], of(search(row)), with(rows, choices[row])});
        return out;
    }();
    return all;
}

void taps()
{
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (const Page& w : pages())
        {
            const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + ", " + w.name + ": ";
            const UiTargets at = paint(w.draw, size).targets;
            for (const QString& name : w.taps)
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name.toStdString());
            }
            // (the types stand as close as on the approved picture, as the Bag's do; on a phone they have a finger's room: onPhones)
            if (w.name != "search-type") check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(at.at(QPointF(2, size.height() / 2)).isEmpty(), where + "beside it is nothing of it");
        }
    const UiTargets unseen = paint(of(list(1))).targets, mega = paint(of(charizard(PokedexPage::Mega), megas())).targets;
    check(unseen.rect("picture").isEmpty(), "what wasn't seen has no picture to hold");
    check(mega.rect("look:1").isEmpty(), "a Mega that wasn't seen isn't felt");
    Cry none;
    none.can = false;
    check(paint(of(patrat(PokedexPage::Cry), none)).targets.rect("cry").isEmpty(), "a cry this game hasn't got isn't felt");
    Info one = info();
    one.looks[1].there = false;
    check(paint(of(tepig(PokedexPage::Info), one)).targets.rect("female").isEmpty(), "a look that isn't there isn't felt");
    // half out of the list: felt inside it alone
    const UiTargets at = paint(of(moving())).targets;
    const PokedexLook::List l(PixelCanvas::High, false);
    const QRect view(40 + 4 * l.view().x(), 40 + 4 * l.view().y(), 4 * l.view().width(), 4 * l.view().height());
    const QRectF first = at.rect("mon:0"), last = at.rect("mon:7");
    check(first.top() >= view.top() && first.height() < 60 && last.bottom() <= view.bottom() + 1 && last.height() < 60, "a row on its way out is felt inside the list");
}

// ---- on a phone ------------------------------------------------------------------------------------------
void onPhones()
{
    const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
    for (const Phone& phone : phones())
    {
        // `draw`: paints what fits, and gives what can be tapped
        const auto look = [&](const std::string& name, const std::function<std::vector<QString>(QPainter&, UiPage&)>& draw) {
            const std::string where = std::string(phone.name) + ", " + name + ": ";
            std::vector<QString> taps;
            const auto paints = [&](QPainter& p, UiPage& page) { taps = draw(p, page); };
            const OnPhone d = onPhone(phone, false, false, paints);
            onThePhone(phone, d, where);
            readable(phone, paints, where);
            for (const QString& target : taps)
            {
                const QRectF r = d.targets.rect(target);
                check(!r.isEmpty() && phone.room.adjusted(-.1, -.1, .1, .1).contains(r) && d.targets.at(r.center()) == target, where + target.toStdString());
            }
            if (!dir.isEmpty() && (&phone == &phones()[0] || &phone == &phones()[4])) check(d.picture.save(dir + "/pokedex-phone-" + QString::fromStdString(name) + (&phone == &phones()[0] ? ".png" : "-low.png")), where + "saved");
        };
        const std::vector<QString> entry = {"up", "down", "tab:0", "tab:1", "tab:3", "tab:2", "close", "back"}, mega = with(entry, {"tab:4"});
        const auto dots = [](const QRect& r) { return QRect(40 + 4 * r.x(), 40 + 4 * r.y(), 4 * r.width(), 4 * r.height()); };
        for (int picked : {3, 1}) look(picked == 3 ? "list" : "unseen", [&](QPainter& p, UiPage& page) {
            const PokedexLook::List at(page.high(), true);
            List v = list(picked);
            v.rows.resize(at.rows);
            of(v)(p, page, true);
            UiScroll more;
            more.paint(page, dots(at.view()), {qreal(v.all), qreal(at.rows), 0}, 0, true);
            check(more.state()["shown"].toBool(), std::string(phone.name) + ", the list goes on");
            check(phone.larger && page.high() < WideRows ? at.rows == 5 : phone.larger ? at.rows >= 5 && at.rows <= 7 : at.rows == 7, std::string(phone.name) + ", " + std::to_string(at.rows) + " rows");
            return with(numbered("mon", at.rows), {"search", "mode", "mode.other", "page:-1", "page:1", "close", "back"});
        });
        look("info", [&](QPainter& p, UiPage& page) { of(tepig(PokedexPage::Info), info())(p, page, true); return with(entry, {"picture", "male", "female", "shiny", "flip"}); });
        for (bool lit : {true, false}) look(lit ? "area" : "area-unknown", [&](QPainter& p, UiPage& page) {
            Area v = area(lit);
            const PokedexLook::Places at(page.high(), true, v.more);
            const QSize seen(UnovaMap::W, at.map().height());
            v.map.shown = QRect(UnovaMap::closeUpAt(seen, v.map.you, QRectF()), seen);
            if (int(v.places.size()) > at.rows) v.places.resize(at.rows);
            of(lit ? patrat(PokedexPage::Area) : tepig(PokedexPage::Area), v)(p, page, true);
            UiScroll more;
            more.paint(page, dots(at.view()), {qreal(v.all), qreal(at.rows), 0}, 0, true);
            return with(entry, numbered("season", 4));
        });
        for (int heard : {86, 0}) look(heard ? "cry" : "cry-ready", [&](QPainter& p, UiPage& page) { of(patrat(PokedexPage::Cry), cry(heard))(p, page, true); return with(entry, {"cry"}); });
        look("forms", [&](QPainter& p, UiPage& page) {
            Forms v = forms(1);
            v.all = 9;
            const PokedexLook::Looks at(page.high(), true, false, v.all);
            if (int(v.rows.size()) > at.rows) v.rows.resize(at.rows);
            of(deerling(false), v)(p, page, true);
            UiScroll more;
            more.paint(page, dots(at.view()), {qreal(v.all), qreal(at.rows), 0}, 0, true);
            return with(entry, with(numbered("look", int(v.rows.size())), {"flip", "next"}));
        });
        look("mega", [&](QPainter& p, UiPage& page) { of(charizard(PokedexPage::Mega), megas())(p, page, true); return with(mega, {"look:0", "flip", "next"}); });
        for (Search::Row row : SearchRows) look(SearchNames[row], [&](QPainter& p, UiPage& page) {
            Search v = search(row);
            v.keys = false;
            v.focus.clear();
            of(v)(p, page, true);
            const std::vector<QString> choices[] = {numbered("order", 6), {"field", "result:0", "result:1"}, numbered("type", 18), numbered("color", 10), numbered("shape", 14)};
            return with(numbered("row", 5), with({"reset", "show", "close", "back"}, choices[row]));
        });
    }
}

// ---- what is kept, what shows -------------------------------------------------------------------------------
void kept()
{
    for (const Page& w : pages()) piecesOf(w.name, [&] { paint(w.draw); });
    piecesOf("the list on its way", [] { paint(of(moving())); });
}

template <typename View> void differ(const std::string& where, const View& v, const std::vector<FactOf<View>>& facts, const std::function<Painted(const View&)>& draw)
{
    eachShows(v, facts, where + ": ", [&](const View& now) { return paint(draw(now)).picture; });
}

void facts()
{
    differ<List>("the list", list(), {{"the title", [](List& v) { v.title = "NATIONAL POKÉDEX"; }, true}, {"what it says", [](List& v) { v.said = "Search: 6 found"; }, true}, {"how many were seen", [](List& v) { v.seen = 34; }, true}, {"how many are caught", [](List& v) { v.caught = 16; }, true},
        {"a number", [](List& v) { v.rows[0].number = "010"; }, true}, {"a name", [](List& v) { v.rows[0].name = "Servine"; }, true}, {"a picture", [](List& v) { v.rows[0].picture = icon("riolu"); }}, {"a type", [](List& v) { v.rows[0].types = {Water}; }}, {"that one is caught", [](List& v) { v.rows[6].caught = true; }, true},
        {"which is picked", [](List& v) { v.rows[3].picked = false; v.rows[4].picked = true; }, true}, {"where the list is", [](List& v) { v.first = 90; }}, {"how long it is", [](List& v) { v.all = 9; }}, {"the list on its way", [](List& v) { v.pushed = .25; }, true},
        {"that it was seen", [](List& v) { v.known = false; }}, {"its sprite", [](List& v) { v.sprite = sprite("a-sp-riolu", {30, 40}); }}, {"its category", [](List& v) { v.category = "Mouse Pokémon"; }, true}, {"its height", [](List& v) { v.height = "1’09”"; }, true}, {"its weight", [](List& v) { v.weight = "21.9 lbs."; }, true}},
        [](const List& v) { return of(v); });
    List none = list(1);
    none.rows.clear();
    differ<List>("no row", none, {{"why", [](List& v) { v.empty = "No Pokémon found."; }, true}}, [](const List& v) { return of(v); });

    const std::vector<FactOf<Entry>> own = {{"what went wrong", [](Entry& e) { e.said = "Not seen yet."; }, true}, {"that it has a Mega", [](Entry& e) { e.mega = !e.mega; }}, {"its sprite", [](Entry& e) { e.sprite = sprite("a-sp-riolu", {30, 40}); }}};
    differ<Entry>("INFO", tepig(PokedexPage::Info), own, [](const Entry& e) { return of(e, info()); });
    differ<Entry>("CRY", patrat(PokedexPage::Cry), own, [](const Entry& e) { return of(e, cry(0)); });
    differ<Entry>("FORMS", deerling(false), own, [](const Entry& e) { return of(e, forms(1)); });
    const std::vector<FactOf<Entry>> named = {{"its name", [](Entry& e) { e.name = "Watchog"; }, true}, {"its picture", [](Entry& e) { e.icon = icon("riolu"); }}};
    differ<Entry>("AREA", patrat(PokedexPage::Area), named, [](const Entry& e) { return of(e, area(true)); });
    differ<Entry>("FORMS", deerling(false), named, [](const Entry& e) { return of(e, forms(1)); });

    differ<Info>("INFO", info(), {{"the number", [](Info& v) { v.number = "005"; }, true}, {"the category", [](Info& v) { v.category = "Mouse Pokémon"; }, true}, {"the height", [](Info& v) { v.height = "1’09”"; }, true}, {"the weight", [](Info& v) { v.weight = "21.9 lbs."; }, true}, {"which were seen", [](Info& v) { v.seen = "♂"; }, true},
        {"its words", [](Info& v) { v.words = "Its nose is warm."; }, true}, {"who drew it", [](Info& v) { v.artists = "Sprite: front by Layell."; }, true}, {"its types", [](Info& v) { v.types.push_back(Fighting); }}, {"that it is caught", [](Info& v) { v.caught = false; }, true}, {"its footprint", [](Info& v) { v.footprint = {}; }},
        {"which look is on", [](Info& v) { v.looks[0].on = false; v.looks[1].on = true; }}, {"a look that isn't there", [](Info& v) { v.looks[1].there = false; }}}, [](const Info& v) { return of(tepig(PokedexPage::Info), v); });
    differ<Area>("AREA", area(true), {{"the season", [](Area& v) { v.season = 1; }}, {"the map", [](Area& v) { v.map.map = QImage(UnovaMap::W, UnovaMap::H, QImage::Format_RGB32); v.map.map.fill(0xFF204080); }}, {"where the player is", [](Area& v) { v.map.you = QPoint(51, 129); }, true}, {"where it lives", [](Area& v) { v.map.line = {}; }, true},
        {"a place", [](Area& v) { v.places[0].name = "Route 4"; }, true}, {"how", [](Area& v) { v.places[0].how = "Surfing"; }, true}, {"at which level", [](Area& v) { v.places[0].levels = "Lv. 9"; }, true}, {"how often", [](Area& v) { v.places[0].chance = "1%"; }, true}, {"that there are more", [](Area& v) { v.more = false; }, true},
        {"how long the list is", [](Area& v) { v.all = 12; }}, {"the list on its way", [](Area& v) { v.pushed = .5; }}}, [](const Area& v) { return of(patrat(PokedexPage::Area), v); });
    differ<Cry>("CRY", cry(86), {{"a moment more", [](Cry& v) { v = cry(90); }}, {"that it hasn't one", [](Cry& v) { v = {}; v.can = false; }, true}}, [](const Cry& v) { return of(patrat(PokedexPage::Cry), v); });
    differ<Forms>("FORMS", forms(1), {{"which look", [](Forms& v) { v.look = "Summer Form"; }, true}, {"that it is shiny", [](Forms& v) { v.shiny = true; }, true}, {"how many were seen", [](Forms& v) { v.seen = 4; }, true}, {"how many shiny ones", [](Forms& v) { v.shinySeen = 2; }, true}, {"a row", [](Forms& v) { v.rows[0].name = "Summer Form"; }, true},
        {"that a row is shiny", [](Forms& v) { v.rows[0].shiny = true; }, true}, {"which is picked", [](Forms& v) { v.rows[1].picked = false; }}, {"how long the list is", [](Forms& v) { v.all = 12; }}, {"who drew it", [](Forms& v) { v.artists = "Sprite: front by Layell."; }, true}}, [](const Forms& v) { return of(deerling(false), v); });
    differ<Forms>("MEGA", megas(), {{"its types", [](Forms& v) { v.types.pop_back(); }}, {"its ability", [](Forms& v) { v.ability = "Drought"; }, true}, {"its stone", [](Forms& v) { v.stone = "Charizardite Y"; }, true}, {"that none was seen", [](Forms& v) { v.look.clear(); }, true}}, [](const Forms& v) { return of(charizard(PokedexPage::Mega), v); });
    differ<Search>("the search", search(Search::Order), {{"the title", [](Search& v) { v.title = "National Pokédex: Search Mode"; }, true}, {"what it asks", [](Search& v) { v.asks = "Please enter the color."; }, true}, {"how many it finds", [](Search& v) { v.found = 34; }, true}, {"the order", [](Search& v) { v.order = 2; }}, {"where the D-pad is", [](Search& v) { v.focus = "order:4"; }},
        {"the name", [](Search& v) { v.name = "Pig"; }, true}, {"the types", [](Search& v) { v.types = {Fire}; }}, {"the color", [](Search& v) { v.color = 3; }, true}, {"the form", [](Search& v) { v.shape = 4; }, true}, {"which row", [](Search& v) { v.row = Search::Color; }}}, [](const Search& v) { return of(v); });
    differ<Search>("the name", search(Search::Name), {{"a letter more", [](Search& v) { v.name = "Pign"; }, true}, {"that it is typed", [](Search& v) { v.typing = false; }}, {"who it finds", [](Search& v) { v.first[1].name = "Emboar"; }, true}, {"their picture", [](Search& v) { v.first[1].picture = icon("riolu"); }}, {"fewer of them", [](Search& v) { v.first.pop_back(); }}},
        [](const Search& v) { return of(v); });
}

void moves()
{
    const QRect step = changed(paint(of(list(0))).picture, paint(of(list(4))).picture);
    check(!step.isNull() && step.top() >= 232 && step.bottom() < 944, "a step down the list leaves its title and the bar as they are");
    const QRect list = changed(paint(of(::list())).picture, paint(of(moving())).picture);
    check(!list.isNull() && list.left() >= 40 + 4 * 216 && list.top() >= 40 + 4 * (53 - 10) && list.bottom() < 40 + 4 * 220, "a list on its way stays inside its place, where the first picture stands out of it");
    const QRect opens = changed(paint(of(::list())).picture, paint(of(::list(), false)).picture);
    check(!opens.isNull() && opens.left() >= 40 + 4 * 78 && opens.right() < 40 + 4 * 138 && opens.top() >= 40 + 4 * 131 && opens.bottom() < 40 + 4 * 148, "what opens the picked one is said under its picture, between the brackets");
    const QRect heard = changed(paint(of(patrat(PokedexPage::Cry), cry(40))).picture, paint(of(patrat(PokedexPage::Cry), cry(80))).picture);
    check(!heard.isNull() && heard.top() >= 40 + 4 * 88 && heard.bottom() < 944, "a cry being heard changes its wave and its clock alone");
    Search more = search(Search::Name);
    more.name = "Pigni";
    const QRect typed = changed(paint(of(search(Search::Name))).picture, paint(of(more)).picture);
    check(typed.top() >= 232 && typed.bottom() < 40 + 4 * 100, "a letter typed changes the name alone");
}

// The longest words its pages have to hold, on every page and phone (a word cut off is one of the art's mistakes)
void words()
{
    if (!art().whole()) return;
    List l = list();
    l.title = "NATIONAL POKÉDEX";
    l.said = "Search: 649 found";
    l.seen = l.caught = 1025;
    for (List::Row& r : l.rows) { r.number = "1025"; r.name = "Fletchinder"; r.types = {Fire, Fighting}; }
    l.category = "Sand Croc Pokémon";
    l.height = "47’07”";
    l.weight = "2094.4 lbs.";
    List none = l;
    none.rows.clear();
    none.empty = "No Pokémon found. Change the search with X.";
    const auto entry = [](PokedexPage page, bool mega = false) {
        Entry e = mega ? charizard(page) : tepig(page);
        e.name = "Fletchinder";
        e.said = "Its cry isn’t in this game yet.";
        return e;
    };
    Info i = info();
    i.number = "1025";
    i.category = l.category;
    i.height = l.height;
    i.weight = l.weight;
    i.types = {Fire, Fighting};
    i.seen = "♂  ♀  ★♂  ★♀";
    i.words = "Because the Pokémon it lives with are hot-tempered, it hides in the shade of large rocks until the sun goes down behind the mountain range.";
    i.artists = "Sprite: front by Layell and hexagonereal, back by leParagon.";
    Area a = area(true);
    a.places[0] = {"Driftveil Drawbridge", "Shaking grass", "Lv. 40-70", "100%"};
    a.places[1] = {"Dragonspiral Tower", "Rippling water", "Lv. 100", "100%"};
    Area far = a;
    far.places.clear();
    far.all = 0;
    Cry none2;
    none2.can = false;
    Forms f = forms(1);
    f.look = f.rows[0].name = "Three-Segment Form";
    f.shiny = f.rows[0].shiny = true;
    f.seen = f.shinySeen = 28;
    f.all = 28;
    f.artists = i.artists;
    Forms m = megas();
    m.look = m.rows[0].name = "Mega Kangaskhan";
    m.ability = "Parental Bond";
    m.stone = "Kangaskhanite";
    Forms unseen = megas();
    unseen.rows = {{}, {}};
    unseen.look.clear();
    unseen.types.clear();
    unseen.ability.clear();
    unseen.stone.clear();
    Search s = search(Search::Name);
    s.title = "National Pokédex: Search Mode";
    s.name = "Fletchinder";
    s.found = 1025;
    s.order = 2;
    s.color = 6;
    s.types = {Fire, Fighting};
    for (Search::Found& w : s.first) w.name = "Fletchinder";
    Search typed = s;
    typed.keys = false;
    typed.name.clear();
    const std::vector<Painted> all = {of(l), of(none), of(entry(PokedexPage::Info), i), of(entry(PokedexPage::Area), a), of(entry(PokedexPage::Area), far), of(entry(PokedexPage::Cry), cry(900)), of(entry(PokedexPage::Cry), none2),
                                      of(entry(PokedexPage::Forms, true), f), of(entry(PokedexPage::Mega, true), m), of(entry(PokedexPage::Mega, true), unseen), of(s), of(typed)};
    const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
    for (size_t k = 0; k < all.size(); k++)
    {
        const Drawn d = paint(all[k]);
        if (!dir.isEmpty()) d.picture.save(dir + QString("/pokedex-long-%1.png").arg(k));
        for (const Phone* phone : {&phones()[0], &phones()[4]})
        {
            const OnPhone on = onPhone(*phone, false, false, [&](QPainter& p, UiPage& page) { all[k](p, page, true); });
            if (!dir.isEmpty()) on.picture.save(dir + QString("/pokedex-long-%1-%2.png").arg(k).arg(phone == &phones()[0] ? "phone" : "low"));
        }
    }
}

// The places a Pokemon lives in, in the game's red: a route's line, another place's spot, nothing else
void lit()
{
    UnovaMap& m = unova();
    if (!m.ok()) return;
    const QImage both = PokedexLook::LitPlaces(m, {m.find(446), m.find(444)}), none = PokedexLook::LitPlaces(m, {});
    const UnovaMap::Place& ranch = m.places()[m.find(444)];
    check(qAlpha(both.pixel(ranch.x, ranch.y)) == 255 && qAlpha(both.pixel(ranch.x + 6, ranch.y - 6)) == 0, "a place is lit where it is");
    check(both != PokedexLook::LitPlaces(m, {m.find(444)}), "a route's line is lit with it");
    QImage clear(both.size(), both.format());
    clear.fill(0);
    check(none == clear, "with no place nothing is lit");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    if (qEnvironmentVariableIsSet("DUO_ROM")) check(art().whole(), "every part is read from the ROM: " + QString::fromUtf8(QJsonDocument(art().report()).toJson(QJsonDocument::Compact)).left(600).toStdString());
    QGuiApplication app(argc, argv);
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
        for (const Page& w : pages()) check(paint(w.draw).picture.save(dir + "/pokedex-" + QString::fromStdString(w.name) + ".png"), w.name + " is saved");
    taps();
    onPhones();
    kept();
    facts();
    moves();
    lit();
    words();
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
