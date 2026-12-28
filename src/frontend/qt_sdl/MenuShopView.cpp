/*
    Duotone: what the Shop says in the new look (GPL-3.0, same as melonDS; the page: MenuShopPage.h). Its data, input
    and state are both looks' (MenuShop.cpp), the paint is MenuShopLook.h's.
*/
#include "MenuShopPage.h"
#include "AppScreen.h"

#include <QLocale>

namespace ShopScreen
{
BagRow MenuShop::rowOf(const Card& cd) const
{
    const bool dealer = !selling && IsDealer(data.shopId);
    BagRow row;
    row.target = targetOf(cd);
    row.name = infoName(cd.item);
    row.icon = GameData::ItemIcon(cd.item);
    row.price = cd.enabled ? Yen(cd.price) : QString("--");
    row.pay = !cd.enabled ? BagRow::Pay::NotSold : !selling && data.money < cd.price ? BagRow::Pay::TooDear : BagRow::Pay::Can;
    if (dealer) row.tag = backInDays(cd.item) == 0 ? BagRow::Tag::Today : BagRow::Tag::None;
    else if (!selling && cd.have == 0) row.tag = BagRow::Tag::New;
    else row.value = QString("×%1").arg(cd.have);
    return row;
}

// How many: the clerk's question, the number and what it comes to. Then whether that is right
BagAsk MenuShop::asked(const Card& cd) const
{
    BagAsk ask;
    if (asksSure())
    {
        ask.kind = BagAsk::Kind::YesNo;
        ask.name = "shop.ask";
        ask.words = selling ? QString("I can pay %1.\nWould that be OK?").arg(Yen(cd.price * u32(qty)))
                            : QString("%1, and you want %2.\nThat will be %3. OK?").arg(infoName(cd.item)).arg(qty).arg(Yen(cd.price * u32(qty)));
        ask.answers = {{"shop.ask.yes", "YES"}, {"shop.ask.no", "NO"}};
        ask.picked = yes ? 0 : 1;
        return ask;
    }
    ask.kind = BagAsk::Kind::Count;
    ask.name = "shop.ask";
    ask.words = QString(selling ? "%1?\nHow many will you sell?" : "%1? Certainly.\nHow many would you like?").arg(infoName(cd.item));
    ask.count = QString("×%1").arg(qty);
    ask.under = (selling ? "+" : "") + Yen(cd.price * u32(qty));
    return ask;
}

ShopView::Sums MenuShop::sums(const Card& cd, int most) const
{
    const u32 total = cd.price * u32(qty), then = selling ? std::min<u32>(MostMoney, data.money + total) : data.money - std::min(data.money, total);
    ShopView::Sums s{QString::number(cd.have), QString::number(cd.have + (selling ? -qty : qty)), Yen(data.money), Yen(then), QString(), asksSure() ? QString() : QString("MAX %1").arg(most)};
    if (!selling && cd.item == ItemPokeBall) s.bonus = qty >= 10 ? "Bonus: 1 Premier Ball" : "Buy 10 for a Premier Ball";
    return s;
}

QString MenuShop::said(const std::vector<Card>& cards) const
{
    if (!flash.isEmpty()) return flash;
    if (cards.empty() && look && filtersNow().any()) return "Nothing of that kind here.";
    if (cards.empty()) return selling ? "Nothing in this pocket." : "Nothing here.";
    if (selling || IsDealer(data.shopId)) return clerk;
    return cards[focus].item == ItemPokeBall ? "What would you like? Buy 10 Poké Balls and you get a Premier Ball, too." : "What would you like?";
}

// (nothing is named that does nothing now)
std::vector<UiPrompt> MenuShop::prompts() const
{
    using namespace UiButton;
    if (data.part == PartMenu) return {{{Up, Down}, "CHOOSE"}, {{A}, "OK"}, {{B}, "LEAVE"}};
    if (tells()) return {{{A}, "NEXT"}};
    const QString deal = selling ? "SELL" : "BUY";
    if (asksSure()) return {{{A}, "CHOOSE"}, {{B}, "BACK"}};
    if (sheet) return {{{Up, Down}, "BY 1"}, {{Left, Right}, "BY 10"}, {{Select}, selling ? "ALL" : "MOST"}, {{A}, "OK"}, {{B}, "BACK"}};
    if (std::vector<UiPrompt> theirs = filtersNow().prompts(); !theirs.empty())
    {
        if (!filtersNow().asksTypes()) theirs.push_back({{B}, selling ? "BACK" : "LEAVE"});
        return theirs;
    }
    std::vector<UiPrompt> tips;
    if (!cardsNow().empty()) tips.push_back({{A}, deal});
    if (selling) tips.push_back({{L, R}, "POCKET"});
    if (!filtersNow().empty()) tips.push_back({{X}, "FILTER"});
    tips.push_back({{B}, selling ? "BACK" : "LEAVE"});
    return tips;
}

void MenuShop::paintLook(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    UiPage page(p, c.room(UiPage::Low), *look, data.rosa, targets, keep);
    const UiPrompts tips([&](int a) { return host.controlHint(a); }, prompts());
    if (data.part == PartMenu)
    {
        ShopLook::PaintClerk(p, page, *look, {visited ? "Is there anything else I may do\nfor you?" : "Welcome!\nMay I help you?", Yen(data.money), menuFocus}, tips);
        return;
    }
    const bool dealer = !selling && IsDealer(data.shopId);
    const QLocale english(QLocale::English);
    ShopView v;
    v.side = selling ? ShopView::Side::Pockets : ShopView::Side::Counter;
    v.title = selling ? "Sell" : dealer ? "Daily dealer" : "Poké Mart";
    v.right = dealer ? QString("New stock at midnight") : data.name;
    v.money = Yen(data.money);
    v.place = dealer ? english.toString(dealerDate(), "dddd") + "'s stock" : GameData::Text(DUO_TEXT_ZONE_PLACE, data.zone);
    const MenuFilters& f = filtersNow();
    v.filters = f.view(Names);
    if (selling)
    {
        const std::vector<Tab> tl = tabList();
        const int open = openPocket();
        static const char* const names[SellPocketCount] = {"ITEMS", "MEDICINE", "TMs & HMs", "BERRIES"};   // as the Bag's
        v.pocket = BagPocket(open);
        v.pocketName = names[open];
        for (int i = 0; i < SellPocketCount; i++) v.pockets.emplace_back(targetOf(tl[i]), BagPocket(i));
    }

    constexpr int Columns = BagShapes::Columns;
    const std::vector<Card> cards = cardsNow();
    v.all = (int(cards.size()) + Columns - 1) / Columns;
    const BagShapes::Places at = ShopLook::PlacesOf(page, v.all);
    sc.layout(at.step * page.unit(), at.rows, v.all);
    sc.step();
    v.top = sc.top();
    v.pushed = sc.offsetPx() / (at.step * page.unit());
    const bool gone = tells() && picked(cards) != data.lastItem;   // (all of it was sold: what stands there now isn't what is spoken of)
    for (int i = v.top * Columns; i < int(cards.size()) && i < (v.top + sc.drawCount()) * Columns; i++)
    {
        if (i == focus && !f.inRow() && !gone) v.picked = int(v.rows.size());
        v.rows.push_back(rowOf(cards[i]));
    }
    v.said = said(cards);
    if (focus < int(cards.size()) && !gone)
    {
        const Card& cd = cards[focus];
        const QString each = cd.enabled ? Yen(cd.price) + " each" : QString("Can't be sold");
        v.name = infoName(cd.item);
        v.icon = GameData::ItemIcon(cd.item);
        v.words = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, cd.item).simplified();
        v.corner = selling || sheet ? each : QString("In Bag: %1").arg(cd.have);
        if (const int back = dealer ? backInDays(cd.item) : 0; dealer) v.left = back ? "Back on " + english.toString(dealerDate().addDays(back), "dddd") : QString("Today only");
        if (sheet)
        {
            v.ask = asked(cd);
            v.sums = sums(cd, maxQty(cards));
        }
    }
    if (f.asksTypes()) v.ask = f.ask(Names);
    if (tells())
    {
        v.ask.kind = BagAsk::Kind::Said;
        v.ask.name = "shop.ask";
        v.ask.words = dealLines.first();
    }
    ShopLook::Paint(p, page, *look, data.rosa, v, tips);
    if (!v.ask) more.paint(page, at.scroll, {qreal(v.all), qreal(at.rows), sc.at()}, host.shell() ? host.shell()->clock().nowMs() : 0, keep);
    if (!keep) return;
    hits.grid = page.toWindow(at.list);
    hits.bar = at.barFelt.isEmpty() ? QRectF() : page.toWindow(at.barFelt);
}
}  // namespace ShopScreen
