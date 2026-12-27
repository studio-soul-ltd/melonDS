/*
    Duotone: the Shop in the new look (MenuShopLook.h, MenuBagShapes.h; Duotone docs/UI_LOOK_BUILD.md): its two
    pages alone, without a game behind them:
      - every answer, filter, pocket, row, arrow and button has its place to tap, inside the window at every size,
        none too near another for a finger; while something is asked only the answers have (and the filters over a TM's types);
      - buying, nothing is painted where the map shows; it is dimmed with the rest while a number is asked for;
      - everything the page says is on it, and in a piece's key: whatever changes alone changes the picture;
      - a move draws two rows, a list on its way stays between its ends;
      - what one paint keeps stays within what a screen may; words too long for their place are cut, not lost.

        cmake --build <build> --target duotone-shoplook-tests && [DUO_ROM=<ROM>] <build>/duotone-shoplook-tests
        (Duotone: make emulator-look-test)

    With DUO_MOCKUPS = the mock-ups' art folder the items have the game's pictures, and DUO_LOOK_PICTURES =
    a folder gets the approved pictures' own states to lay beside them. Prints each failure and
    "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <functional>

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "FiltersTests.h"
#include "MenuPictures.h"
#include "MenuShopLook.h"

namespace
{
using Side = ShopView::Side;
constexpr QRgb Map = 0xFF4A8A4A;
constexpr int Rows = 4;   // (as approved)
const FilterNames Names = {"shop.kind.", "shop.ask."};

struct Thing { const char* name; int price, have, icon; };

QString yen(int n) { return "₽" + QLocale(QLocale::English).toString(n); }

void list(ShopView& v, const std::vector<Thing>& things, int picked, int money = 10444)
{
    v.money = yen(money);
    v.all = (int(things.size()) + 1) / 2;
    v.top = std::max(0, picked / 2 - Rows + 1);
    for (int i = v.top * 2; i < int(things.size()) && i < (v.top + Rows) * 2; i++)
    {
        const Thing& t = things[i];
        BagRow row;
        row.target = QString("shop.item.%1").arg(t.icon);
        row.name = QString::fromUtf8(t.name);
        row.icon = item(t.icon);
        row.price = t.price ? yen(t.price) : "--";
        if (v.side == Side::Counter && t.have == 0) row.tag = BagRow::Tag::New;
        else row.value = QString("×%1").arg(t.have);
        row.pay = t.price == 0 ? BagRow::Pay::NotSold : v.side == Side::Counter && money < t.price ? BagRow::Pay::TooDear : BagRow::Pay::Can;
        v.rows.push_back(row);
    }
    v.picked = picked - v.top * 2;
    v.name = QString::fromUtf8(things[picked].name);
    v.icon = item(things[picked].icon);
    v.corner = v.side == Side::Counter ? QString("In Bag: %1").arg(things[picked].have) : things[picked].price ? yen(things[picked].price) + " each" : QString("Can't be sold");
}

ShopView mart(int picked = 0, int money = 10444, bool five = false)
{
    ShopView v;
    v.title = "Poké Mart";
    v.right = "Nate";
    v.place = "Aspertia City";
    std::vector<ItemFilter> kinds = {{"balls", "POKÉ BALLS", 4}, {"medicine", "MEDICINE", 17}, {"training", "TRAINING", 45}, {"other", "OTHER", 78}};
    if (five) kinds.insert(kinds.begin() + 2, {"battle", "BATTLE", 57});
    v.filters = pressed(kinds, {}).view(Names, false);
    list(v, {{"Poké Ball", 200, 10, 4}, {"Great Ball", 600, 0, 3}, {"Potion", 300, 4, 17}, {"Super Potion", 700, 0, 26}, {"Hyper Potion", 1200, 0, 25}, {"Revive", 1500, 3, 28}, {"Antidote", 100, 0, 18},
             {"Parlyz Heal", 200, 0, 22}, {"Awakening", 250, 0, 21}, {"Burn Heal", 250, 0, 19}, {"Ice Heal", 250, 0, 20}, {"Escape Rope", 550, 2, 78}, {"Repel", 350, 5, 79}, {"Super Repel", 500, 0, 76}}, picked, money);
    v.words = "A device for catching wild Pokémon. It is thrown like a ball at the target. It is designed as a capsule system.";
    v.said = picked < 2 ? "What would you like? Buy 10 Poké Balls and you get a Premier Ball, too." : "What would you like?";
    return v;
}

// evolution: his other kind, which no approved picture shows
ShopView dealer(bool evolution = false)
{
    ShopView v;
    v.title = "Daily dealer";
    v.right = "New stock at midnight";
    v.place = "Saturday's stock";
    v.filters = pressed({{"battle", "BATTLE ITEMS", 287}, {"evolution", "EVOLUTION", 82}}, evolution ? std::vector<const char*>{"x", "right", "a", "x"} : std::vector<const char*>{"x", "a", "x"}).view(Names, false);
    if (evolution) list(v, {{"Fire Stone", 2100, 1, 82}, {"Thunderstone", 2100, 0, 83}}, 0);
    else list(v, {{"Big Root", 200, 0, 296}, {"Eviolite", 200, 0, 538}, {"Eject Button", 200, 0, 547}, {"Choice Scarf", 200, 0, 287}, {"Flame Orb", 100, 0, 273}, {"Black Sludge", 200, 0, 281}, {"Smooth Rock", 200, 0, 283}, {"BrightPowder", 10, 0, 213}}, 0);
    for (size_t i = 0; i < v.rows.size(); i++)
    {
        v.rows[i].value.clear();
        v.rows[i].tag = i == 1 ? BagRow::Tag::Today : BagRow::Tag::None;
    }
    v.left = "Back on Tuesday";
    v.words = evolution ? "A peculiar stone that makes certain species of Pokémon evolve. It is colored orange." : "An item to be held by a Pokémon. It boosts the power of HP-stealing moves to let the holder recover more HP.";
    v.said = "Psst. Today's goods. Gone tomorrow.";
    return v;
}

ShopView sell(int picked = 0)
{
    ShopView v;
    v.side = Side::Pockets;
    v.title = "Sell";
    v.right = "Nate";
    v.pocketName = "ITEMS";
    v.filters = pressed(MenuFilters::Of(BagPocket::Items), {}).view(Names, false);
    v.pockets = {{"shop.pocket.items", BagPocket::Items}, {"shop.pocket.medicine", BagPocket::Medicine}, {"shop.pocket.tms", BagPocket::Tms}, {"shop.pocket.berries", BagPocket::Berries}};
    list(v, {{"Poké Ball", 100, 10, 4}, {"Repel", 175, 5, 79}, {"Great Ball", 300, 7, 3}, {"Escape Rope", 275, 2, 78}, {"Leftovers", 100, 1, 234}, {"Super Repel", 250, 3, 76}, {"Fire Stone", 1050, 1, 82}, {"Thunderstone", 1050, 1, 83},
             {"X Attack", 250, 4, 57}, {"Lucarionite", 0, 1, 682}, {"Nugget", 5000, 2, 92}, {"Pearl", 700, 5, 88}}, picked);
    v.words = "A device for catching wild Pokémon. It is thrown like a ball at the target. It is designed as a capsule system.";
    v.said = picked == 9 ? "Oh, I'm sorry, but I can't buy that from you." : "What would you like to sell?";
    return v;
}

ShopView howMany(ShopView v, int each, int n, bool bonus = false)
{
    const bool sells = v.side == Side::Pockets;
    v.ask.kind = BagAsk::Kind::Count;
    v.ask.name = "shop.ask";
    v.ask.words = v.name + (sells ? "?\nHow many will you sell?" : "? Certainly.\nHow many would you like?");
    v.ask.count = QString("×%1").arg(n);
    v.ask.under = (sells ? "+" : "") + yen(n * each);
    v.corner = yen(each) + " each";
    v.sums = {"10", QString::number(sells ? 10 - n : 10 + n), "₽10,444", yen(10444 + (sells ? n : -n) * each), bonus ? "Bonus: 1 Premier Ball" : "", QString("MAX %1").arg(sells ? 10 : std::min(99, 10444 / each))};
    return v;
}

// The number is right: is that OK?
ShopView sure(ShopView v, int picked = 0)
{
    const bool sells = v.side == Side::Pockets;
    v.ask = {};
    v.ask.kind = BagAsk::Kind::YesNo;
    v.ask.name = "shop.ask";
    v.ask.words = sells ? "I can pay ₽300.\nWould that be OK?" : v.name + ", and you want 11.\nThat will be ₽2,200. OK?";
    v.ask.answers = {{"shop.ask.yes", "YES"}, {"shop.ask.no", "NO"}};
    v.ask.picked = picked;
    v.sums.most.clear();
    return v;
}

// After a deal, what the clerk says
ShopView told(ShopView v, const QString& words)
{
    v.ask = {};
    v.ask.kind = BagAsk::Kind::Said;
    v.ask.name = "shop.ask";
    v.ask.words = words;
    return v;
}
const QString Thanks = "Here you are!\nThank you!", Bonus = "You also get a Premier Ball\nas an added bonus.", Sold = "Turned over 3 Poké Balls\nand received ₽300.";

// Medicine alone, the cursor still on it
ShopView medicine()
{
    ShopView v = mart();
    v.rows.clear();
    list(v, {{"Potion", 300, 4, 17}, {"Super Potion", 700, 0, 26}, {"Hyper Potion", 1200, 0, 25}, {"Revive", 1500, 3, 28}, {"Antidote", 100, 0, 18}, {"Parlyz Heal", 200, 0, 22}, {"Awakening", 250, 0, 21}, {"Burn Heal", 250, 0, 19}, {"Ice Heal", 250, 0, 20}}, 2);
    v.words = "A spray-type medicine for wounds. It restores the HP of one Pokémon by 200 points.";
    v.said = "What would you like?";
    v.filters = pressed({{"balls", "POKÉ BALLS", 4}, {"medicine", "MEDICINE", 17}, {"training", "TRAINING", 45}, {"other", "OTHER", 78}}, {"x", "right", "a"}).view(Names, false);
    v.picked = -1;
    return v;
}

// Selling TMs, and which types are to be shown
ShopView types(bool phone = false)
{
    ShopView v = sell();
    const MenuFilters f = pressed(MenuFilters::Of(BagPocket::Tms), {"x", "right", "right", "right", "a", "down", "a"});
    v.pocket = BagPocket::Tms;
    v.pocketName = "TMs & HMs";
    v.filters = f.view(Names, phone);
    v.ask = f.ask(Names);
    return v;
}

ClerkView clerk(int picked = 0) { return {picked ? "Is there anything else I may do\nfor you?" : "Welcome!\nMay I help you?", "₽10,444", picked}; }

struct Drawn { QImage picture; UiTargets targets; };

template <typename Paint> Drawn paintInto(QSize size, bool rosa, const Paint& draw)
{
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.fill(Map);
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), rosa, d.targets, true);
    draw(p, page);
    return d;
}

UiPrompts tips(const ShopView& v)
{
    using namespace UiButton;
    using Tips = std::vector<UiPrompt>;
    const bool sells = v.side == Side::Pockets, number = v.ask.kind == BagAsk::Kind::Count;
    return prompts(v.ask.kind == BagAsk::Kind::Said ? Tips{{{A}, "NEXT"}}
                   : number ? Tips{{{Up, Down}, "BY 1"}, {{Left, Right}, "BY 10"}, {{Select}, sells ? "ALL" : "MOST"}, {{A}, "OK"}, {{B}, "BACK"}}
                   : v.ask ? Tips{{{A}, "CHOOSE"}, {{B}, "BACK"}}
                   : v.filters.at >= 0 ? Tips{{{A}, "ON / OFF"}, {{X}, "BACK TO THE LIST"}, {{B}, "LEAVE"}}
                   : sells ? Tips{{{A}, "SELL"}, {{L, R}, "POCKET"}, {{X}, "FILTER"}, {{B}, "BACK"}} : Tips{{{A}, "BUY"}, {{X}, "FILTER"}, {{B}, "LEAVE"}});
}

Drawn paint(const ShopView& v, QSize size = {1920, 1080}, bool rosa = false)
{
    return paintInto(size, rosa, [&](QPainter& p, UiPage& page) { ShopLook::Paint(p, page, art(), rosa, v, tips(v)); });
}

QStringList names(const ShopView& v)
{
    QStringList all;
    if (!v.ask || !v.filters.types.empty()) all << targetsOf(v.filters);
    if (v.ask.kind == BagAsk::Kind::Count) all << "shop.ask.plus" << "shop.ask.minus" << "shop.ask.ok";
    else if (v.ask)
    {
        if (v.ask.kind == BagAsk::Kind::Said) all << "shop.ask.say";
        for (const BagAsk::Answer& a : v.ask.answers) all << a.target;
    }
    else
    {
        all << "shop.close" << "shop.back";
        for (const auto& [target, pocket] : v.pockets) all << target;
        if (v.side == Side::Pockets) all << "shop.prev" << "shop.next";
        for (const BagRow& row : v.rows) all << row.target;
    }
    return all;
}

void onPhones()
{
    const auto draw = [](QPainter& p, UiPage& page, const ShopView& v) { ShopLook::Paint(p, page, art(), false, v, tips(v)); };
    const auto places = [](const UiPage& page, const ShopView& v) { return ShopLook::PlacesOf(page, v.all); };
    listsOnPhones<ShopView>({{"mart", mart()}, {"five kinds", mart(13, 10444, true)}, {"dealer", dealer()}, {"how many", howMany(mart(5), 700, 11, true)}}, 3, draw, places, names, "shop");
    listsOnPhones<ShopView>({{"sell", sell()}, {"how many to sell", howMany(sell(9), 100, 3)}}, 3, draw, places, names, "shop");
    for (const Phone& phone : phones())
    {
        const auto clerks = [](QPainter& p, UiPage& page) {
            using namespace UiButton;
            ShopLook::PaintClerk(p, page, art(), clerk(), prompts({{{Up, Down}, "CHOOSE"}, {{A}, "OK"}, {{B}, "LEAVE"}}));
        };
        onThePhone(phone, onPhone(phone, false, false, clerks), std::string(phone.name) + ", the clerk: ");
        readable(phone, clerks, std::string(phone.name) + ", the clerk: ");
    }
}

Drawn paint(const ClerkView& v, QSize size = {1920, 1080}, bool rosa = false)
{
    using namespace UiButton;
    return paintInto(size, rosa, [&](QPainter& p, UiPage& page) { ShopLook::PaintClerk(p, page, art(), v, prompts({{{Up, Down}, "CHOOSE"}, {{A}, "OK"}, {{B}, "LEAVE"}})); });
}

void taps()
{
    const QSize sizes[] = {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)};
    auto there = [](const UiTargets& at, const QStringList& names, QSize size, const std::string& where, bool apart = true) {
        for (const QString& name : names)
        {
            const QRectF r = at.rect(name);
            check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name.toStdString());
        }
        check(!apart || at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
        check(at.at(QPointF(2, size.height() / 2)).isEmpty(), where + "beside it is nothing of it");
    };
    const std::map<std::string, ShopView> pages = {{"mart", mart()}, {"five kinds", mart(0, 10444, true)}, {"dealer", dealer()}, {"sell", sell()}, {"how many", howMany(mart(), 200, 11, true)}, {"how many to sell", howMany(sell(), 100, 3)},
                                                   {"is that OK", sure(howMany(mart(), 200, 11, true))}, {"is that OK, selling", sure(howMany(sell(), 100, 3))}, {"types", types()}, {"types, on a phone", types(true)},
                                                   {"thanks", told(mart(), Thanks)}, {"sold", told(sell(), Sold)}};
    for (const QSize size : sizes)
    {
        const std::string in = std::to_string(size.width()) + " x " + std::to_string(size.height()) + ", ";
        there(paint(clerk(), size).targets, {"shop.menu.buy", "shop.menu.sell", "shop.menu.bye"}, size, in + "clerk: ");
        for (const auto& [what, v] : pages)
        {
            const UiTargets at = paint(v, size).targets;
            const bool asksTypes = !v.filters.types.empty(), phone = size.height() == 400;
            if (asksTypes && v.filters.phone != phone) continue;
            there(at, names(v), size, in + what + ": ", !asksTypes || phone);   // (a mouse has the types as close as they are drawn)
            check(bool(v.ask) == at.rect("shop.window").isEmpty() && bool(v.ask) == at.rect(v.rows[0].target).isEmpty(), in + what + ": the page's own only while nothing is asked");
        }
    }
}

// The prompts beside the title: where the Bag has them, or further on after a long one
void prompted()
{
    for (const ShopView& v : {mart(), dealer(), sell()})
    {
        const QRect at = BagShapes::TipsAt(art(), v.title);
        check(at.x() >= 76 + UiText::Width(art(), v.title, UiType::Note) + 18, v.title.toStdString() + ": its prompts stand clear of it");
        check(at.x() + at.width() == BagShapes::Tips.x() + BagShapes::Tips.width() && at.x() >= BagShapes::Tips.x(), v.title.toStdString() + ": and end where they did");
    }
    if (art().whole()) check(BagShapes::TipsAt(art(), "Poké Mart") == BagShapes::Tips, "a short title leaves them in the approved place");
}

// The counter is the map itself
void window()
{
    const QRect hole(86, 162, 592, 652);
    auto all = [&](const QImage& img, const std::function<bool(QRgb)>& is) {
        for (int y = hole.y(); y < hole.y() + hole.height(); y++)
            for (int x = hole.x(); x < hole.x() + hole.width(); x++)
                if (!is(img.pixel(x, y))) return false;
        return true;
    };
    const QImage buys = paint(mart()).picture, asks = paint(howMany(mart(), 200, 1)).picture, sells = paint(sell()).picture;
    check(all(buys, [](QRgb q) { return q == Map; }), "buying, nothing is painted over the counter");
    check(buys.pixel(hole.x() - 1, 400) != Map && buys.pixel(hole.x() + hole.width(), 400) != Map && buys.pixel(300, hole.y() - 1) != Map && buys.pixel(300, hole.y() + hole.height()) != Map, "its frame is round it");
    check(all(asks, [&](QRgb q) { return q == asks.pixel(hole.topLeft()) && qGreen(q) < qGreen(Map); }), "it is dimmed, evenly, while a number is asked for");
    check(sells.pixel(hole.topLeft()) != Map, "selling, the Bag's pockets are there");
}

void kept()
{
    piecesOf("the clerk", [] { paint(clerk()); });
    piecesOf("the shop", [] { paint(mart()); });
    piecesOf("how many", [] { paint(howMany(mart(), 200, 11, true)); });
    piecesOf("is that OK", [] { paint(sure(howMany(mart(), 200, 11, true))); });
    piecesOf("selling", [] { paint(sell()); });
    piecesOf("after a deal", [] { paint(told(mart(), Thanks)); });
    piecesOf("the types", [] { paint(types()); });
}

template <typename View> using Fact = FactOf<View>;
template <typename View> void differ(const View& v, const std::vector<Fact<View>>& facts, const std::string& where) { eachShows(v, facts, where, [](const View& v) { return paint(v).picture; }); }

void facts()
{
    using Shop = std::vector<Fact<ShopView>>;
    differ<ClerkView>(clerk(), {{"what the clerk says", [](ClerkView& v) { v.words = "Anything else?"; }, true}, {"the money", [](ClerkView& v) { v.money = "₽9"; }, true}, {"the answer picked", [](ClerkView& v) { v.picked = 2; }, true}}, "the clerk: ");
    const Shop both = {
        {"the title", [](ShopView& v) { v.title = "Shop"; }, true}, {"the player's name", [](ShopView& v) { v.right = "Rai"; }, true}, {"the money", [](ShopView& v) { v.money = "₽9"; }, true},
        {"an item's name", [](ShopView& v) { v.rows[1].name = "Ultra Ball"; }, true}, {"its price", [](ShopView& v) { v.rows[1].price = "₽5"; }, true}, {"that it can't be paid", [](ShopView& v) { v.rows[1].pay = BagRow::Pay::TooDear; }, true},
        {"that it isn't bought", [](ShopView& v) { v.rows[1].pay = BagRow::Pay::NotSold; }, true}, {"how many are in the Bag", [](ShopView& v) { v.rows[0].value = "×9"; }, true}, {"a new one", [](ShopView& v) { v.rows[0].tag = BagRow::Tag::New; }, true},
        {"today only", [](ShopView& v) { v.rows[0].tag = BagRow::Tag::Today; }, true}, {"an item's picture", [](ShopView& v) { v.rows[1].icon = item(17); }}, {"that the list is short", [](ShopView& v) { v.all = 1; }},
    };
    const Shop counter = {{"the place", [](ShopView& v) { v.place = "Virbank City"; }, true}, {"a kind that is lit", [](ShopView& v) { v.filters.row[1].on = true; }, true}, {"a kind's name", [](ShopView& v) { v.filters.row[1].words = "OTHER"; }, true},
                          {"a kind's picture", [](ShopView& v) { v.filters.row[1].icon = item(3); }}, {"a kind fewer", [](ShopView& v) { v.filters.row.pop_back(); }, true}, {"the cursor on a kind", [](ShopView& v) { v.filters.at = 1; }, true}};
    differ(mart(), both, "buying: ");
    differ(mart(), counter, "buying: ");
    differ(sell(), both, "selling: ");
    differ(howMany(mart(), 200, 3), both, "behind the question: ");
    differ(howMany(mart(), 200, 3), counter, "behind the question: ");
    const Shop still = {{"what the item does", [](ShopView& v) { v.words = "Other words."; }, true}, {"the white box", [](ShopView& v) { v.said = "You don't have enough money."; }, true}, {"the picked one", [](ShopView& v) { v.picked = 1; }}};
    differ(mart(), still, "buying: ");
    differ(sell(), still, "selling: ");
    differ(sell(), Shop{{"the pocket's name", [](ShopView& v) { v.pocketName = "BERRIES"; }, true}, {"which pocket is open", [](ShopView& v) { v.pocket = BagPocket::Berries; }, true}}, "selling: ");
    const Shop box = {{"the item's name in its box", [](ShopView& v) { v.name = "Potion"; }, true}, {"its picture there", [](ShopView& v) { v.icon = item(17); }}, {"when it is back", [](ShopView& v) { v.left = "Back on Friday"; }, true}, {"the corner", [](ShopView& v) { v.corner = "In Bag: 99"; }, true}};
    differ(dealer(), box, "the dealer: ");
    differ(howMany(mart(), 200, 3), box, "how many: ");
    differ(howMany(mart(), 200, 3),
           Shop{{"the number", [](ShopView& v) { v.ask.count = "×4"; }, true}, {"what it comes to", [](ShopView& v) { v.ask.under = "₽800"; }, true}, {"what is asked", [](ShopView& v) { v.ask.words = "How many?"; }, true}, {"the Bag now", [](ShopView& v) { v.sums.bagNow = "7"; }, true},
                {"the Bag then", [](ShopView& v) { v.sums.bagThen = "7"; }, true}, {"the money now", [](ShopView& v) { v.sums.moneyNow = "₽7"; }, true}, {"the money then", [](ShopView& v) { v.sums.moneyThen = "₽7"; }, true}, {"the bonus", [](ShopView& v) { v.sums.bonus = "Bonus: 1 Premier Ball"; }, true}, {"the most", [](ShopView& v) { v.sums.most = "MAX 7"; }, true}},
           "how many: ");
    const Shop answers = {{"what is asked", [](ShopView& v) { v.ask.words = "OK?"; }, true}, {"the answer picked", [](ShopView& v) { v.ask.picked = 1; }, true}, {"the Bag then", [](ShopView& v) { v.sums.bagThen = "99"; }, true}, {"the money then", [](ShopView& v) { v.sums.moneyThen = "₽7"; }, true}};
    differ(sure(howMany(mart(), 200, 11)), answers, "is that OK: ");
    differ(sure(howMany(sell(), 100, 3)), answers, "is that OK, selling: ");
    const Shop after = {{"what the clerk says", [](ShopView& v) { v.ask.words = Bonus; }, true}, {"what the item does", [](ShopView& v) { v.words = "Other words."; }, true}, {"how many are in the Bag now", [](ShopView& v) { v.corner = "In Bag: 99"; }, true},
                        {"the item's picture", [](ShopView& v) { v.icon = item(17); }}, {"that it is all sold", [](ShopView& v) { v.picked = -1; }}};
    for (const auto& [what, v] : std::map<std::string, ShopView>{{"after buying: ", told(mart(), Thanks)}, {"after selling: ", told(sell(), Sold)}})
    {
        differ(v, after, what);
        differ(v, both, what);
    }
    differ(types(), Shop{{"a type that is on", [](ShopView& v) { v.filters.types[7].on = true; }, true}, {"the cursor on another", [](ShopView& v) { v.filters.typeAt = 9; }, true}, {"what is chosen", [](ShopView& v) { v.filters.row[3].types = {5, 6}; }, true}, {"the item behind it", [](ShopView& v) { v.icon = item(17); }}}, "the types: ");
    check(!changed(paint(mart()).picture, paint(mart(), {1920, 1080}, true).picture).isNull(), "Rosa's is red");
}

void moves()
{
    ShopView v = mart(1), next = v;
    next.picked = 2;
    const Drawn a = paint(v), b = paint(next);
    const QRect r = changed(a.picture, b.picture);
    check(!r.isNull() && (a.targets.rect(v.rows[1].target) | a.targets.rect(v.rows[2].target)).toAlignedRect().contains(r), "a move changes the two rows alone");

    // on its way: half a row up, one row more in view
    ShopView still = mart(1), half = still;
    BagRow more = half.rows[0];
    more.target = "shop.item.900";
    half.rows.push_back(more);
    half.pushed = 0.5;
    const Drawn at = paint(half), rest = paint(still);
    const QRect way = changed(at.picture, rest.picture), list = QRect(702, 238, 1127, 357) | QRect(1832, 238, 20, 356);   // (the approved picture's)
    check(!way.isNull() && list.contains(way), "a list on its way stays between its ends");
    check(at.targets.rect("shop.item.3").y() < rest.targets.rect("shop.item.3").y() && !at.targets.rect("shop.item.900").isEmpty(), "and its rows are felt where they are");
    // asked how many while the list is still on its way: the rows behind the question and their bar stand whole
    ShopView asked = howMany(mart(1), 600, 2), going = asked;
    going.pushed = 0.3;
    const QImage stands = paint(asked).picture;
    MenuPictures::ClearThisThread();   // (drawn anew: the key is the same)
    check(changed(stands, paint(going).picture).isNull(), "behind a question the list stands still");
}

void words()
{
    if (!art().whole()) return;
    ShopView v = mart(1, 999999);
    v.right = "WWWWWWWWWWWW";
    v.rows[0].name = "Never Seen Item of a Long Name That Ends Nowhere";
    v.said = "Here you are! Thank you! You also get a Premier Ball as an added bonus.";
    paint(v);
    ShopView most = howMany(sell(), 4900, 999);
    most.sums = {"999", "0", "₽999,999", "₽999,999", "", "MAX 999"};
    most.ask.under = "+₽999,999";
    paint(most);
    ShopView many = sure(most);
    many.ask.words = "Thunderstone, and you want 99.\nThat will be ₽999,999. OK?";
    check(BagShapes::SayAt(art(), many.ask).height() == BagShapes::SayAt(art(), sure(most).ask).height(), "the longest question stands on two lines");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    prompted();
    onPhones();
    window();
    kept();
    facts();
    moves();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
    {
        ShopView dear = mart(5, 400);
        const ShopView bought = told(mart(0, 8244), Thanks), premier = told(mart(0, 8244), Bonus), sold = told(sell(), Sold);
        dear.said = "You don't have enough money.";
        const std::map<const char*, ShopView> all = {{"shop-mart", mart()}, {"shop-mart-five", mart(0, 10444, true)}, {"shop-down", mart(13)}, {"shop-filter", medicine()}, {"shop-qty", howMany(mart(), 200, 11, true)}, {"shop-total", sure(howMany(mart(), 200, 11, true))}, {"shop-total-no", sure(howMany(mart(), 200, 11, true), 1)}, {"shop-bought", bought}, {"shop-premier", premier}, {"shop-afford", dear}, {"shop-dealer", dealer()},
                                                     {"shop-dealer-evolution", dealer(true)}, {"shop-sell", sell()}, {"shop-sell-qty", howMany(sell(), 100, 3)}, {"shop-sell-ok", sure(howMany(sell(), 100, 3))}, {"shop-sell-types", types()}, {"shop-sold", sold}, {"shop-sell-no", sell(9)}};
        for (bool rosa : {false, true})
        {
            const QString end = rosa ? "-rosa.png" : ".png";
            for (const auto& [name, v] : all) check(paint(v, {1920, 1080}, rosa).picture.save(dir + "/" + name + end), std::string(name) + " is saved");
            check(paint(clerk(rosa ? 1 : 0), {1920, 1080}, rosa).picture.save(dir + "/shop-clerk" + end), "the clerk is saved");
        }
    }
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    words();   // (last: too long a name is a mistake of ours, said so)
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
