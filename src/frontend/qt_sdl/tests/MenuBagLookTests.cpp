/*
    Duotone: the Bag in the new look (MenuBagLook.h, MenuBagShapes.h; Duotone docs/UI_LOOK_BUILD.md): its
    page alone, without a game behind it:
      - every pocket, row, arrow and button has its place to tap, inside the window at every size, none too
        near another for a finger; while something is asked only the answers have;
      - everything the page says is on it, and in a piece's key: whatever changes alone changes the picture;
      - a move draws two rows, a list on its way stays between its ends and its rows are felt where they are;
      - the filters: what is on shows what it should, by the buttons and by taps, and a TM must be of a chosen
        type and of a chosen category; each toggle and type has its place;
      - what one paint keeps stays within what a screen may; words too long for their place are cut, not lost;
      - every Material has a picture of its own.

        cmake --build <build> --target duotone-baglook-tests && [DUO_ROM=<ROM>] <build>/duotone-baglook-tests
        (Duotone: make emulator-look-test)

    With DUO_MOCKUPS = the mock-ups' art folder the items have the game's pictures, and DUO_LOOK_PICTURES =
    a folder gets the approved pictures' own states to lay beside them. Prints each failure and
    "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <functional>
#include <map>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "FiltersTests.h"
#include "MenuBagArt.h"
#include "MenuBagLook.h"
#include "MenuPictures.h"

namespace
{
using Pocket = BagView::Pocket;

const FilterNames Names = {"bag.filter.", "bag.ask."};

struct Thing { const char* name; int count, icon; };

FilterView nothingOn(Pocket pocket) { return pressed(MenuFilters::Of(pocket), {}).view(Names); }

BagView page(Pocket pocket, const std::vector<Thing>& things, int picked)
{
    BagView v;
    v.pockets = {{"items", Pocket::Items}, {"medicine", Pocket::Medicine}, {"tms", Pocket::Tms}, {"berries", Pocket::Berries}, {"key", Pocket::Key}, {"free", Pocket::Free}};
    v.pocket = pocket;
    v.pocketName = pocket == Pocket::Items ? "ITEMS" : pocket == Pocket::Key ? "KEY ITEMS" : pocket == Pocket::Tms ? "TMs & HMs" : "MATERIALS";
    v.name = "Nate";
    v.money = "₽10,444";
    v.all = (int(things.size()) + 1) / 2;
    v.filters = nothingOn(pocket);
    const int rows = v.filters.row.empty() ? 5 : 4;
    v.top = std::max(0, picked / 2 - rows + 1);
    for (int i = v.top * 2; i < int(things.size()) && i < (v.top + rows) * 2; i++)
    {
        const bool material = pocket == Pocket::Materials;
        BagRow row;
        row.target = QString(material ? "bag.material.%1" : "bag.item.%1").arg(things[i].icon);
        row.name = QString::fromUtf8(things[i].name);
        row.icon = material ? BagArt::Material(things[i].icon) : item(things[i].icon);
        if (pocket != Pocket::Key) row.value = QString("×%1").arg(things[i].count);
        v.rows.push_back(row);
    }
    v.picked = picked < 0 ? -1 : picked - v.top * 2;
    if (v.picked >= 0)
    {
        v.title = v.rows[v.picked].name;
        v.icon = v.rows[v.picked].icon;
    }
    v.said = "Choose an item.";
    return v;
}

BagView items()
{
    BagView v = page(Pocket::Items, {{"Poké Ball", 10, 4}, {"Repel", 5, 79}, {"Great Ball", 7, 3}, {"Escape Rope", 2, 78}, {"Leftovers", 1, 234}, {"Super Repel", 3, 76}, {"Fire Stone", 1, 82},
                                     {"Thunderstone", 1, 83}, {"X Attack", 4, 57}, {"Lucarionite", 1, 682}, {"Ragged Tooth", 6, 690}, {"Nugget", 2, 92}, {"Pearl", 5, 88}}, 5);
    v.words = "An item that prevents weak wild Pokémon from appearing for 200 steps after its use.";
    return v;
}

BagView keyItems()
{
    BagView v = page(Pocket::Key, {{"Bicycle", 1, 450}, {"Town Map", 1, 442}, {"Xtransceiver", 1, 621}, {"Medal Box", 1, 627}, {"Dowsing MCHN", 1, 471}}, 0);
    v.rows[0].mark = BagRow::Mark::On;
    v.rows[4].mark = BagRow::Mark::Can;
    v.words = "A folding Bicycle that enables much faster movement than the Running Shoes.";
    return v;
}

BagView tms()
{
    BagView v = page(Pocket::Tms, {}, -1);
    struct Tm { const char *number, *move; int pp, disc; };
    const Tm all[] = {{"TM01", "Hone Claws", 15, 328}, {"TM08", "Bulk Up", 20, 335}, {"TM12", "Taunt", 20, 339}, {"TM17", "Protect", 10, 344}, {"TM27", "Return", 20, 354}, {"TM28", "Dig", 10, 355}};
    for (const Tm& t : all)
    {
        BagRow row;
        row.target = QString("bag.item.%1").arg(t.disc);
        row.number = t.number;
        row.name = t.move;
        row.value = QString("PP %1").arg(t.pp);
        row.icon = item(t.disc);
        v.rows.push_back(row);
    }
    v.all = 3;
    v.picked = 3;
    v.title = "No. 17 Protect";
    v.icon = item(344);
    v.words = "It enables the user to evade all attacks. Its chance of failing rises if it is used in succession.";
    v.isMove = true;
    v.move = {0, "status", "--", "--", "10"};
    v.said = "Can learn: ";
    v.names = "Tepig, Cottonee, Riolu, Pidove, Lillipup";
    return v;
}

BagView materials(bool any = true)
{
    std::vector<Thing> all = {{"Stone", 46, 0}, {"Iron Ore", 12, 1}, {"Rift Crystal", 3, 2}, {"Wood", 128, 3}, {"Planks", 20, 4}, {"Bricks", 16, 5}, {"Clay", 31, 6}, {"Red Apricorn", 4, 7}, {"Blue Apricorn", 2, 8},
                              {"Black Apricorn", 1, 9}, {"White Apricorn", 5, 10}, {"Yellow Apricorn", 2, 11}, {"Green Apricorn", 7, 12}, {"Pink Apricorn", 1, 13}, {"Clay Bottle", 6, 14}};
    BagView v = page(Pocket::Materials, any ? all : std::vector<Thing>{}, any ? 3 : -1);
    v.pockets.push_back({"materials", Pocket::Materials});
    v.words = any ? "Used on your island in the Pocket Dimension. You can hold up to 999 of each."
                  : "What you find goes in here.\nBuilding on your island takes Materials from its Crates first, then from here.";
    v.said = any ? "These are for your island." : "No Materials yet.";
    return v;
}

BagAsk actions()
{
    BagAsk ask;
    ask.kind = BagAsk::Kind::Choices;
    ask.name = "bag.ask";
    ask.words = "Super Repel is\nselected.";
    ask.answers = {{"bag.action.use", "USE"}, {"bag.action.give", "GIVE"}, {"bag.action.toss", "TRASH"}, {"bag.action.free", "TO FREE SPACE"}, {"bag.action.cancel", "CANCEL", true}};
    return ask;
}

BagAsk howMany()
{
    BagAsk ask;
    ask.kind = BagAsk::Kind::Count;
    ask.name = "bag.ask";
    ask.words = "Throw away how\nmany Super Repels?";
    ask.count = "×2";
    return ask;
}

BagAsk sure()
{
    BagAsk ask;
    ask.kind = BagAsk::Kind::YesNo;
    ask.name = "bag.ask";
    ask.words = "Is it OK to throw away\n2 Super Repels?";
    ask.answers = {{"bag.ask.ok", "YES"}, {"bag.ask.cancel", "NO"}};
    return ask;
}

BagAsk sorting()
{
    BagAsk ask;
    ask.kind = BagAsk::Kind::Choices;
    ask.name = "bag.ask";
    ask.words = "How do you want\nto sort items?";
    for (const char* by : {"By Type", "By Name", "From Most", "From Fewest", "By Number"}) ask.answers.push_back({QString("bag.ask.sort%1").arg(ask.answers.size()), by});
    ask.answers.push_back({"bag.ask.cancel", "CANCEL", true});
    ask.picked = 1;
    return ask;
}

template <typename Ask> BagView with(BagView v, const Ask& ask) { v.ask = ask; return v; }

// The page with its filters as these buttons leave them
BagView filtered(BagView v, const std::vector<const char*>& buttons)
{
    const MenuFilters f = pressed(MenuFilters::Of(v.pocket), buttons);
    v.filters = f.view(Names);
    v.ask = f.ask(Names);
    if (f.inRow()) { v.picked = -1; v.said = "Choose what to show."; }
    if (const ItemFilter* t = f.told())
    {
        v.title = t->title;
        v.words = t->says;
        v.icon = MenuFilters::IconOf(*t);
        v.isMove = false;
    }
    return v;
}
const std::vector<const char*> ToTypes = {"x", "a", "right", "right", "right", "a"};   // PHYSICAL on, and the types asked for

UiPrompts tips()
{
    using namespace UiButton;
    return prompts({{{A}, "CHOOSE"}, {{L, R}, "POCKET"}, {{Select}, "MOVE"}, {{Y}, "SORT"}, {{B}, "BACK"}});
}

struct Drawn { QImage picture; UiTargets targets; };

Drawn paint(const BagView& v, QSize size = {1920, 1080}, bool rosa = false)
{
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), rosa, d.targets, true);
    BagLook::Paint(p, page, art(), rosa, v, tips());
    return d;
}

// The white box and its answers, each kind where and as it was approved: written out here once more, so a change of
// BagShapes::Ask for one page can't move or repaint another's
void asks()
{
    struct Kind { const char* what; BagAsk ask; QRect say; std::vector<QRect> answers; };
    BagAsk said;
    said.kind = BagAsk::Kind::Said;
    said.name = "bag.ask";
    said.words = "Here you are!\nThank you!";
    std::vector<QRect> five;
    for (int i = 0; i < 5; i++) five.emplace_back(1418, 530 + 96 * i, 432, 96);
    const Kind all[] = {{"the choices", actions(), {702, 850, 700, 156}, five}, {"YES / NO", sure(), {702, 850, 892, 156}, {{1610, 818, 240, 96}, {1610, 914, 240, 96}}},
                        {"the number", howMany(), {702, 850, 652, 156}, {}}, {"what is only said", said, {702, 850, 1148, 156}, {}}};
    auto draw = [](const std::function<void(UiPage&)>& what) {
        Drawn d{QImage(1920, 1080, QImage::Format_ARGB32_Premultiplied), {}};
        d.picture.fill(0xFF4A8A4A);
        QPainter p(&d.picture);
        UiPage page(p, QRectF(0, 0, 1920, 1080), art(), false, d.targets, true);
        what(page);
        return d;
    };
    for (const Kind& k : all)
    {
        const std::string where = std::string(k.what) + ": ";
        const Drawn is = draw([&](UiPage& page) { BagShapes::Ask(page, art(), k.ask); });
        const Drawn was = draw([&](UiPage& page) {
            page.piece(k.say.adjusted(0, 0, 0, 4), PictureKey("test.say") << k.what, [&](UiPainter& ui) {
                ui.message(k.say);
                const QStringList lines = k.ask.words.split('\n');
                for (int i = 0; i < lines.size(); i++)
                    ui.text(QRect(k.say.x() + 22, k.say.y() + 18 + i * 64, k.say.width() - 40, UiText::High(UiType::Large)), UiLine{{lines[i], UiInks::Soft, true}}, UiType::Large);
            });
            for (size_t i = 0; i < k.answers.size(); i++)
            {
                const QRect r = k.answers[i];
                const BagAsk::Answer& a = k.ask.answers[i];
                const bool picked = int(i) == k.ask.picked;
                page.piece(r, PictureKey("test.answer") << k.what << int(i), [&](UiPainter& ui) {
                    UiPainter four = ui.at(4);
                    four.pill(r, a.words, picked ? UiState::Picked : UiState::Plain, UiPainter::Left);
                    if (a.back) four.part(QPoint(r.x() + r.width() - 96, r.y() + 16), 4, "sign.back");
                });
            }
        });
        check(BagShapes::SayAt(art(), k.ask) == k.say && BagShapes::AnswersAt(k.ask) == k.answers, where + "where they stand");
        QImage now = is.picture, before = was.picture;
        if (k.ask.kind == BagAsk::Kind::Count)   // (its panel is a shape of its own: only where it stands)
        {
            const QRect panel(1372, 818, 508, 192);
            check(is.targets.rect("bag.ask.panel") == panel && is.targets.rect("bag.ask.plus") == QRect(1780, 822, 96, 92) && is.targets.rect("bag.ask.minus") == QRect(1780, 914, 96, 92) && is.targets.rect("bag.ask.ok") == QRect(1540, 866, 208, 96), where + "its panel, arrows and OK");
            for (QImage* img : {&now, &before}) QPainter(img).fillRect(panel, Qt::black);
        }
        const QRect other = changed(before, now);
        check(other.isNull(), where + "the same pixels as approved");
        check(is.targets.rect("bag.ask.say") == k.say, where + "the white box is felt");
    }
}

QStringList names(const BagView& v)
{
    QStringList all;
    if (!v.ask || !v.filters.types.empty()) all << targetsOf(v.filters);   // (the types and the toggles over them are felt together)
    if (v.ask.kind == BagAsk::Kind::Count) all << "bag.ask.plus" << "bag.ask.minus" << "bag.ask.ok";
    else if (v.ask)
        for (const BagAsk::Answer& a : v.ask.answers) all << a.target;
    else
    {
        all << "bag.prev" << "bag.next" << "bag.close" << "bag.back";
        for (const BagView::Side& s : v.pockets) all << "bag.pocket." + s.key;
        for (const BagRow& row : v.rows) all << row.target;
    }
    return all;
}

void onPhones()
{
    const auto draw = [](QPainter& p, UiPage& page, const BagView& v) { BagLook::Paint(p, page, art(), false, v, tips()); };
    const auto places = [](const UiPage& page, const BagView& v) { return BagLook::PlacesOf(page, v); };
    listsOnPhones<BagView>({{"key items", keyItems()}, {"materials", materials()}, {"no materials", materials(false)}}, 4, draw, places, names, "bag");
    // with the filters over the list
    listsOnPhones<BagView>({{"items", items()}, {"tms", tms()}, {"actions", with(items(), actions())}, {"how many", with(items(), howMany())}, {"sure", with(items(), sure())}, {"sort", with(tms(), sorting())},
                            {"on a filter", filtered(items(), {"x", "right"})}, {"a filter is on", filtered(items(), {"x", "right", "a", "x"})}, {"types", filtered(tms(), ToTypes)}}, 3, draw, places, names, "bag");
}

void taps()
{
    const std::map<std::string, BagView> pages = {{"items", items()}, {"tms", tms()}, {"materials", materials()}, {"no materials", materials(false)}, {"actions", with(items(), actions())},
                                                  {"how many", with(items(), howMany())}, {"sure", with(items(), sure())}, {"sort", with(tms(), sorting())}, {"medicine", page(Pocket::Medicine, {{"Potion", 4, 17}}, 0)},
                                                  {"free", page(Pocket::Free, {{"Potion", 4, 17}}, 0)}, {"types", filtered(tms(), ToTypes)}};
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (const auto& [what, v] : pages)
        {
            const UiTargets at = paint(v, size).targets;
            const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + ", " + what + ": ";
            for (const QString& name : names(v))
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name.toStdString());
            }
            if (what != "types") check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());   // (a mouse has the types as close as they are drawn)
            check(bool(v.ask) == at.rect("bag.window").isEmpty() && bool(v.ask) == at.rect("bag.pocket.items").isEmpty(), where + "the page's own only while nothing is asked");
            check(at.at(QPointF(2, 2)).isEmpty(), where + "beside the page is nothing of it");
        }
    check(paint(items()).targets.rect("bag.pocket.materials").isEmpty(), "no Materials without the Pocket Dimension");
}

void kept()
{
    for (const auto& one : std::map<std::string, BagView>{{"a page", materials()}, {"what is asked", with(tms(), sorting())}, {"the types", filtered(tms(), ToTypes)}})
        piecesOf(one.first, [&] { paint(one.second); });
}

void facts()
{
    using Fact = FactOf<BagView>;
    const auto differ = [](const BagView& v, const std::vector<Fact>& facts, const std::string& where) { eachShows(v, facts, where, [](const BagView& v) { return paint(v).picture; }); };
    const std::vector<Fact> both = {
        {"the player's name", [](BagView& v) { v.name = "Rai"; }, true}, {"the money", [](BagView& v) { v.money = "₽9"; }, true},
        {"the pocket's name", [](BagView& v) { v.pocketName = "MEDICINE"; }, true}, {"which pocket is open", [](BagView& v) { v.pocket = Pocket::Medicine; }, true},
        {"the Materials' crate", [](BagView& v) { v.pockets.push_back({"materials", Pocket::Materials}); }},
        {"an item's name", [](BagView& v) { v.rows[0].name = "Ultra Ball"; }, true}, {"how many", [](BagView& v) { v.rows[0].value = "×9"; }, true},
        {"an item's picture", [](BagView& v) { v.rows[0].icon = item(17); }}, {"what the item does", [](BagView& v) { v.words = "Other words."; }, true},
        {"the item's name in its box", [](BagView& v) { v.title = "Potion"; }, true}, {"that the list is short", [](BagView& v) { v.all = 1; }},
    };
    const BagView v = items();
    differ(v, both, "on the page: ");
    differ(with(v, actions()), both, "behind a question: ");
    differ(v, {{"the white box", [](BagView& now) { now.said = "Threw away three Repels."; }, true}, {"the picked one", [](BagView& now) { now.picked = 1; }}, {"it is carried", [](BagView& now) { now.moving = true; }}}, "");
    differ(tms(), {{"a move's type", [](BagView& now) { now.move.type = 9; }, true}, {"its category", [](BagView& now) { now.move.category = "special"; }}, {"its power", [](BagView& now) { now.move.power = "80"; }, true},
                   {"its accuracy", [](BagView& now) { now.move.accuracy = "95"; }, true}, {"its PP", [](BagView& now) { now.move.pp = "5"; }, true}, {"who can learn it", [](BagView& now) { now.names = "Tepig"; }, true}}, "");
    differ(keyItems(), {{"it is on Y", [](BagView& now) { now.rows[4].mark = BagRow::Mark::On; }}, {"it isn't any more", [](BagView& now) { now.rows[0].mark = BagRow::Mark::Can; }}}, "");
    differ(with(v, howMany()), {{"how many are asked for", [](BagView& now) { now.ask.count = "×3"; }, true}, {"what is under it", [](BagView& now) { now.ask.under = "₽500"; }, true}}, "");
    differ(with(v, actions()), {{"the answer picked", [](BagView& now) { now.ask.picked = 2; }, true}, {"what is asked", [](BagView& now) { now.ask.words = "Which?"; }, true}}, "");
    const std::vector<Fact> toggles = {{"a filter that is on", [](BagView& now) { now.filters.row[1].on = true; }}, {"its words", [](BagView& now) { now.filters.row[1].words = "OTHER"; }, true},
                                       {"its picture", [](BagView& now) { now.filters.row[1].icon = item(3); }}, {"the cursor on it", [](BagView& now) { now.filters.at = 1; }, true}, {"no filters", [](BagView& now) { now.filters = {}; }}};
    differ(v, toggles, "on the page: ");
    differ(with(v, actions()), toggles, "behind a question: ");
    const std::vector<Fact> chosen = {{"one type", [](BagView& now) { now.filters.row[3].types = {5}; now.filters.row[3].words.clear(); now.filters.row[3].on = true; }}, {"four types", [](BagView& now) { now.filters.row[3].words = "4 TYPES"; now.filters.row[3].on = true; }}};
    differ(tms(), chosen, "");
    differ(filtered(tms(), ToTypes), chosen, "over the types: ");
    differ(filtered(tms(), ToTypes), {{"a type that is on", [](BagView& now) { now.filters.types[7].on = true; }, true}, {"the cursor on another", [](BagView& now) { now.filters.typeAt = 9; }, true}, {"on none", [](BagView& now) { now.filters.typeAt = -1; }, true},
                                      {"on ALL TYPES", [](BagView& now) { now.ask.picked = 0; }, true}}, "the types: ");
    check(!changed(paint(v).picture, paint(v, {1920, 1080}, true).picture).isNull(), "Rosa's is red");
}

void moves()
{
    BagView v = items(), next = v;
    next.picked = 3;
    const Drawn a = paint(v), b = paint(next);
    const QRect r = changed(a.picture, b.picture);
    const QRectF rows = a.targets.rect(v.rows[5].target) | a.targets.rect(v.rows[3].target);
    check(!r.isNull() && rows.toAlignedRect().contains(r), "a move changes the two rows alone");

    // on its way: half a row up, one row more in view
    BagView half = page(Pocket::Items, {{"a", 1, 4}, {"b", 1, 79}, {"c", 1, 3}, {"d", 1, 78}, {"e", 1, 234}, {"f", 1, 76}, {"g", 1, 82}, {"h", 1, 83}, {"i", 1, 57}, {"j", 1, 682}}, 0);
    half.all = 7;
    BagRow more = half.rows[0];
    more.target = "bag.item.900";
    half.rows.push_back(more);
    BagView still = half;
    still.rows.pop_back();
    half.pushed = 0.5;
    const Drawn at = paint(half), rest = paint(still);
    const QRect way = changed(at.picture, rest.picture), list = QRect(702, 238, 1127, 356) | QRect(1832, 238, 20, 356);   // (under the filters, as approved)
    check(!way.isNull() && list.contains(way), "a list on its way stays between its ends");
    check(at.targets.rect("bag.item.3").y() < rest.targets.rect("bag.item.3").y() && !at.targets.rect("bag.item.900").isEmpty(), "and its rows are felt where they are");

    // asked something while the list is still on its way: the rows behind the question and their bar stand whole, or what is
    // kept of them would be another picture than a new one
    BagView asked = with(items(), actions()), going = asked;
    going.pushed = 0.3;
    const QImage stands = paint(asked).picture;
    MenuPictures::ClearThisThread();   // (drawn anew: the key is the same)
    check(changed(stands, paint(going).picture).isNull(), "behind a question the list stands still");
}

// What the filters show, and how they are turned on
void filters()
{
    using F = MenuFilters;
    // what an item is
    check(F::KindOf(Pocket::Items, 4, Pocket::Items, "") == "balls" && F::KindOf(Pocket::Items, 690, Pocket::Items, "") == "currency", "an item's kind is the library's");
    check(F::KindOf(Pocket::Berries, 164, Pocket::Berries, "").isEmpty() && F::KindOf(Pocket::Items, 0, Pocket::Items, "").isEmpty(), "one without a kind has none");
    check(F::KindOf(Pocket::Tms, 328, Pocket::Tms, "status") == "status" && F::KindOf(Pocket::Free, 17, Pocket::Medicine, "") == "medicine" && F::KindOf(Pocket::Free, 450, Pocket::Key, "") == "key", "a TM's is its move's, the Free Space's its pocket");
    for (Pocket p : {Pocket::Key, Pocket::Materials}) check(F::Of(p).empty() && !pressed(F::Of(p), {"x"}).inRow(), "no filters: X does nothing");

    // the buttons
    const std::vector<ItemFilter>&things = F::Of(Pocket::Items), &moves = F::Of(Pocket::Tms);
    F f = pressed(things, {});
    check(!f.any() && f.shows("balls") && f.shows(""), "nothing on: everything is shown");
    check(!f.pad(button("a")) && !f.pad(button("down")) && !f.pad(button("y")), "in the list every button but X is the page's");
    check(f.pad(button("x")) && f.inRow(), "X goes to the filters");
    f.pad(button("a"));
    check(f.any() && f.shows("balls") && !f.shows("field") && !f.shows(""), "A turns one on: only its items");
    for (const char* b : {"left", "right", "right", "right", "right", "a"}) f.pad(button(b));
    check(f.shows("balls") && f.shows("field") && !f.shows("battle"), "two that are on add up");
    check(!f.pad(button("l")) && !f.pad(button("r")) && !f.pad(button("b")) && !f.pad(button("start")), "L, R, B and START stay the page's");
    check(f.pad(button("x")) && !f.inRow() && f.any(), "X goes back to the list, what is on stays on");
    f.pad(button("x"));
    f.pad(button("a"));
    check(!f.shows("balls") && f.shows("field"), "A turns it off again");
    check(f.pad(button("down")) && !f.inRow(), "down goes back to the list too");
    f.clear();
    check(!f.any(), "all off");

    const auto shown = pressed(moves, ToTypes).view(Names);
    for (const FilterToggle& t : shown.types)
        if (t.types == std::vector<int>{17}) check(t.words == "FAIRY", "Fairy has its name, though the game has none for it");
    const BagView asks = filtered(tms(), ToTypes);
    BagView other = asks;
    other.picked = asks.picked == 0 ? 1 : 0;
    check(changed(paint(asks).picture, paint(other).picture).isNull(), "while the types are asked for no row of the list shows");

    // the types, by the buttons
    f = pressed(moves, ToTypes);
    check(f.asksTypes(), "A on TYPE asks for the types");
    f.pad(button("a"));
    for (const char* b : {"right", "a"}) f.pad(button(b));
    check(f.shows("physical", 0) && f.shows("physical", 9) && !f.shows("physical", 10) && !f.shows("special", 0), "a TM must be of a chosen category and of a chosen type");
    for (int i = 0; i < 5; i++) f.pad(button("down"));
    check(f.ask(Names).picked == 0, "down from the last types: ALL TYPES");
    f.pad(button("down"));
    check(f.ask(Names).picked == 1, "... and DONE");
    f.pad(button("up"));
    f.pad(button("a"));
    check(f.asksTypes() && f.shows("physical", 10), "ALL TYPES: none is chosen any more");
    f.pad(button("up"));
    check(f.view(Names).typeAt == 15, "up from it: the type over it");
    f.pad(button("a"));
    check(f.pad(button("b")) && !f.asksTypes() && f.inRow() && !f.shows("physical", 10), "B: done, and what was chosen counts");
    check(f.view(Names).row[3].types == std::vector<int>{16}, "the toggle shows its sign");
    f.pad(button("a"));
    for (int i = 0; i < 4; i++) { f.pad(button("a")); f.pad(button("right")); if (i == 2) for (const char* b : {"down", "a"}) f.pad(button(b)); }
    const FilterToggle many = f.view(Names).row[3];
    check(many.types.empty() && many.words.endsWith(" TYPES"), "more than three are counted");

    // taps
    f = pressed(things, {});
    check(f.tap(Names, "bag.filter.mega", false) && f.shows("mega") && !f.shows("balls") && !f.inRow(), "a tap turns one on, the cursor stays in the list");
    check(!f.tap(Names, "bag.item.4", false) && !f.tap(Names, "beside", true), "other taps are the page's");
    f.tap(Names, "bag.filter.mega", false);
    check(!f.any(), "a tap turns it off again");
    f = pressed(moves, {});
    check(f.tap(Names, "bag.filter.type", false) && f.asksTypes() && f.view(Names).typeAt == -1, "a tap on TYPE asks for the types, without a cursor");
    check(f.tap(Names, "bag.ask.type.5", false) && !f.shows("status", 0) && f.shows("status", 5), "a tap on a type");
    check(f.tap(Names, "bag.filter.special", false) && f.asksTypes() && !f.shows("status", 5) && f.shows("special", 5), "the categories over them can be tapped meanwhile");
    check(f.tap(Names, "bag.ask.all", false) && f.shows("special", 0), "a tap on ALL TYPES");
    check(f.tap(Names, "bag.ask.done", false) && !f.asksTypes(), "a tap on DONE");
    f.tap(Names, "bag.filter.type", false);
    check(f.tap(Names, "beside", true) && !f.asksTypes(), "a tap beside it is DONE");

    // another list's
    f = pressed(things, {"x", "a"});
    f.offer(F::Of(Pocket::Berries));
    check(!f.any(), "what isn't offered any more goes off");
}

void words()
{
    if (!art().whole()) return;
    BagView v = items();
    v.name = "WWWWWWWWWWWW";
    v.money = "₽9,999,999";
    v.rows[0].name = "Never Seen Item of a Long Name That Ends Nowhere";
    v.said = QString("a word ").repeated(60);
    paint(v);
    v.rows[0].name = "Poké Ball";
    BagAsk ask = actions();
    ask.words = "A Truly Very Long Name of an Item is\nselected.";
    const QRect say = BagShapes::SayAt(art(), ask);
    check(say.height() > BagShapes::SayAt(art(), actions()).height() && say.bottom() == BagShapes::SayAt(art(), actions()).bottom(), "a question of three lines grows upwards");
}

void pictures()
{
    for (int i = 0; i < BagArt::Materials; i++)
    {
        const QImage img = BagArt::Material(i);
        check(!img.isNull() && img.width() <= 28 && img.height() <= 28 && img.cacheKey() == BagArt::Material(i).cacheKey(), "Material " + std::to_string(i) + " has a picture, always the same one");
        for (int j = 0; j < i; j++) check(img != BagArt::Material(j), "Materials " + std::to_string(i) + " and " + std::to_string(j) + " look different");
    }
    check(BagArt::Material(-1).isNull() && BagArt::Material(BagArt::Materials).isNull(), "one we have no picture of has none");
    using Crate = BagArt::Crate;
    check(BagArt::MaterialCrate(Crate::Shut, false) != BagArt::MaterialCrate(Crate::Shut, true) && BagArt::MaterialCrate(Crate::Open, false) != BagArt::MaterialCrate(Crate::Empty, false), "the crate: hers, his, empty");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    asks();
    taps();
    onPhones();
    kept();
    facts();
    moves();
    filters();
    pictures();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
    {
        BagView moving = items();
        moving.moving = true;
        moving.said = "Where should it go?";
        const BagView few = filtered(page(Pocket::Items, {{"Lucarionite", 1, 682}, {"Ragged Tooth", 6, 690}}, 0), {"x", "right", "right", "a", "right", "a"}), choose = filtered(tms(), {"x", "a"});
        const std::vector<const char*> two = {"x", "a", "right", "right", "right", "a", "down", "down", "down", "a", "right", "right", "right", "a"};   // ROCK, DARK
        std::vector<const char*> done = two;
        done.insert(done.end(), {"b", "x"});
        const std::map<const char*, BagView> all = {{"bag-filter", few}, {"bag-choose-2", choose}, {"bag-choose-4", filtered(tms(), ToTypes)}, {"bag-choose-5", filtered(tms(), two)}, {"bag-choose-6", filtered(tms(), done)},
                                                    {"bag-list", items()}, {"bag-key", with(keyItems(), actions())}, {"bag-key-list", keyItems()}, {"bag-tms", tms()}, {"bag-materials", materials()}, {"bag-materials-empty", materials(false)},
                                                    {"bag-actions", with(items(), actions())}, {"bag-trash", with(items(), howMany())}, {"bag-confirm", with(items(), sure())}, {"bag-sort", with(items(), sorting())}, {"bag-move", moving}};
        for (const auto& [name, v] : all)
            for (bool rosa : {false, true}) check(paint(v, {1920, 1080}, rosa).picture.save(dir + "/" + name + (rosa ? "-rosa.png" : ".png")), std::string(name) + " is saved");
    }
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    words();   // (last: too long a name is a mistake of ours, said so)
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
