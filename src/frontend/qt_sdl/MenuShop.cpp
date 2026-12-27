/*
    Duotone: the Poke Mart in the Duotone look (GPL-3.0, same as melonDS). A screen on the menu
    framework (MenuScreens.h, docs/MENUS.md "The shop"), from mock-up C (build/mockups/C/shop*.html):

      the clerk's menu   Buy / Sell / See you! as three big buttons over the field, the clerk's line
                         in a strip along the bottom, the money top left
      the shop page      tabs (All / Poke Balls / Medicine / Battle / Training (+ Other); the daily
                         dealer: Battle items / Evolution), item cards (icon, name, price, how many
                         in the Bag, NEW when none), the chosen item's details and Buy, the clerk's
                         line, Close; the quantity sheet (- / + 1, Left / Right 10, total, money
                         after, the Premier Ball bonus for 10+ Poke Balls, Buy N / Back)
      selling            the same page with the Bag's pockets as tabs (Items, Medicine, TMs,
                         Berries; Key Items left out), "You have xN", half the price, an amber Sell
      the daily dealer   the same page in pink (Rosa's colours), "Tuesday's stock", TODAY ONLY and
                         "back in stock" from the dealer's schedule (Poke Mart lists 32-62, read
                         from the ROM the emulator runs)

    The game's side (src/code/menu/shop.cpp, IronMenu.dll) answers for the clerk's script list
    (part 1) and the shop's item list step (part 2) and carries every deal out with the game's own
    functions: its checks (money, Bag room, the quantity limit, sellable) refuse what the game's
    shop would refuse, so this page only asks. Sell on the clerk's menu is answered as the game's
    Buy (the shop opens) and this page opens in its selling mode; the game's Bag screen never opens.

    The mailbox's data block for screen 20 (shop.cpp ShopData; +0 = mailbox +0x40):
      +0 part (1 menu, 2 page), +1 kind (0 money), +2 one at a time, +3 last deal (1 bought,
      2 sold), +4 u16 shop number (0xFF = the Poke Mart by badges), +6 u16 count, +8 ShopUI,
      +0xC the stock (8 bytes each: u16 item, u32 price at +4), +0x10 the Bag, +0x14 the money
      block (+0 money, +4 badge bits), +0x18 the player's info (+0x1D sex), +0x1C u16 deals,
      +0x1E u16 last item, +0x20 u16 last quantity, +0x22 u8 Premier Balls given, +0x24 u32 last
      total, +0x28 the menu's list handle, +0x2C u8 uids[4], +0x30 GameData (+0x114 zone).
    The Bag (BagSave, docs/MENUS.md): (u16 item, u16 count) slots, Items +0x000 x310, Key Items
    +0x4D8 x83, TMs +0x624 x109, Medicine +0x7D8 x48, Berries +0x898 x64.
*/
#include "MenuShopPage.h"

#include <algorithm>
#include <set>

#include "AppScreen.h"
#include "GameBag.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "TouchControls.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

namespace
{
// src/code/menu/shop.cpp (its commands, refusals and parts: IronMailbox::Menu)

// the items the Training tab holds (vitamins, EV berries, Power items, Rare Candy, PP Up / Max,
// Macho Brace, Exp. Share, Lucky Egg, Everstone): our Poke Marts sell them (src/data/marts 0-5)
const std::set<int> TrainingItems = {45, 46, 47, 48, 49, 50, 51, 52, 53, 169, 170, 171, 172, 173, 174,
                                     215, 216, 229, 231, 289, 290, 291, 292, 293, 294};
// field items (Repels, Escape Rope): the Other tab
const std::set<int> FieldItems = {76, 77, 78, 79};
// the daily dealer's evolution items (tools/gen_daily_stock.py EVOLUTION_ITEMS), by name
const std::set<QString> EvolutionNames = {"Fire Stone", "Water Stone", "Thunderstone", "Leaf Stone", "Moon Stone", "Sun Stone",
    "Shiny Stone", "Dusk Stone", "Dawn Stone", "Oval Stone", "King's Rock", "Metal Coat", "Dragon Scale", "Up-Grade",
    "Dubious Disc", "Protector", "Electirizer", "Magmarizer", "Reaper Cloth", "Prism Scale", "DeepSeaTooth", "DeepSeaScale",
    "Razor Claw", "Razor Fang"};

// the Bag's sell pockets: (name, in its target, slots offset, slots); in the Bag's order (BagPocket)
struct Pocket { const char *name, *key; u32 off; int size; };
const Pocket SellPockets[] = {{"Items", "items", 0x000, 310}, {"Medicine", "medicine", 0x7D8, 48}, {"TMs", "tms", 0x624, 109}, {"Berries", "berries", 0x898, 64}};
// the kinds of what is bought, in its target and for the filters; in Cat's order (MenuShopPage.h)
const char* const KindKeys[] = {"balls", "medicine", "battle", "training", "other", "evolution"};

const Pocket KeyPocket = {"Key Items", "key", 0x4D8, 83};

}

namespace ShopScreen
{

// ---- the game's data (emulator thread) ----
bool MenuShop::read(const MenuReader& r)
{
    look = UiLook::For(UiLook::Screen::Shop, TouchControls::PhoneLayout());
    if (tmMoves.empty())
        for (int i = 0; i < GameBag::TmCount; i++) tmMoves.push_back(r.rd16(GameBag::TmTable + 2 * i));
    Data d;
    d.part = r.d8(ShopData::OffPart);
    d.kind = r.d8(ShopData::OffKind);
    d.oneAtATime = r.d8(ShopData::OffOneAtATime);
    d.lastKind = r.d8(ShopData::OffLastKind);
    d.shopId = r.d16(ShopData::OffShopId);
    d.ui = r.d32(ShopData::OffUi);
    d.bag = r.d32(ShopData::OffBag);
    d.moneyBlock = r.d32(ShopData::OffMoney);
    d.deals = r.d16(ShopData::OffDeals);
    d.lastItem = r.d16(ShopData::OffLastItem);
    d.lastQty = r.d16(ShopData::OffLastQty);
    d.lastBonus = r.d8(ShopData::OffLastBonus);
    d.lastTotal = r.d32(ShopData::OffLastTotal);
    if (d.part == PartMenu)
    {
        // only the Mart clerk's Buy / Sell / See ya (uids 2, 3, 255)
        if (r.d8(ShopData::OffUids) != 2 || r.d8(ShopData::OffUids + 1) != 3 || r.d8(ShopData::OffUids + 2) != 255) return false;
    }
    else if (d.part == PartShop)
    {
        if (d.kind != 0) return false;   // Battle Points / Join Avenue: the game's own shop
        const int count = r.d16(ShopData::OffCount);
        const u32 items = r.d32(ShopData::OffItems);
        if (count < 1 || count > 45 || !MenuReader::ram(items)) return false;
        for (int i = 0; i < count; i++)
            d.stock.push_back({r.rd16(items + 8 * i), r.rd32(items + 8 * i + 4), i});
    }
    else return false;
    if (MenuReader::ram(d.moneyBlock)) { d.money = r.rd32(d.moneyBlock); d.badges = __builtin_popcount(r.rd32(d.moneyBlock + 4)); }
    if (u32 pi = r.d32(ShopData::OffPlayerInfo); MenuReader::ram(pi)) { d.rosa = r.rd8(pi + 0x1D) == 1; d.name = r.name(pi); }
    if (u32 gd = r.d32(ShopData::OffGameData); MenuReader::ram(gd)) d.zone = r.rd16(gd + 0x114);
    // the Bag: how many of each, and the sell pockets in the Bag's order
    if (MenuReader::ram(d.bag))
    {
        auto readPocket = [&](const Pocket& pk, std::vector<std::pair<u16, u16>>* out) {
            std::vector<u8> raw(size_t(pk.size) * 4);
            r.read(d.bag + pk.off, raw.data(), int(raw.size()));
            for (int i = 0; i < pk.size; i++)
            {
                const u16 item = raw[4 * i] | raw[4 * i + 1] << 8, n = raw[4 * i + 2] | raw[4 * i + 3] << 8;
                if (!item || !n) continue;
                d.inBag[item] += n;
                if (out) out->push_back({item, n});
            }
        };
        for (int p = 0; p < SellPocketCount; p++) readPocket(SellPockets[p], &d.pockets[p]);
        readPocket(KeyPocket, nullptr);
    }
    // the daily dealer's schedule (lists 32-62) from the ROM the emulator runs, once
    if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr)
        if (cart->GetROM() != scheduleRom) loadSchedule(cart->GetROM(), cart->GetROMLength());
    // a deal the game carried out since we last looked
    const bool newDeal = data.part == PartShop && d.part == PartShop && d.ui == data.ui && d.deals != data.deals && d.deals > 0;
    data = std::move(d);
    if (newDeal) dealDone();
    if (look && data.part == PartShop)   // (today's paint does this itself)
    {
        tab = std::clamp(tab, 0, std::max(0, int(tabList().size()) - 1));
        const std::vector<Card> cards = cardsNow();
        focus = std::clamp(focus, 0, std::max(0, int(cards.size()) - 1));
        if (cards.empty()) sheet = false;
        if (sheet) setQty(qty, maxQty(cards));
    }
    return true;
}

void MenuShop::opened()
{
    if (data.part == PartMenu)
    {
        menuFocus = 0;
        clerk = visited ? "Is there anything else I may do for you?" : "Welcome! How may I serve you?";
    }
    else
    {
        selling = wantSell;
        wantSell = false;
        visited = true;
        tab = 0;
        focus = 0;
        sc.reset();
        more.opened();
        sheet = false;
        dealLines.clear();
        padShown = false;
        offerFilters();
        if (selling) clerk = "What would you like to sell?";
        else if (IsDealer(data.shopId)) clerk = "Psst. Today's goods. Gone tomorrow.";
        else
        {
            bool balls = false;
            for (const Stock& s : data.stock) balls |= s.item == ItemPokeBall;
            clerk = balls ? "What would you like? Buy 10 Poké Balls and you get a Premier Ball, too." : "What would you like?";
        }
    }
    flash = QString();
}

void MenuShop::pad(MenuHost& host, const MenuPad& p)
{
    if (data.part == PartMenu)
    {
        if (p.b) { bye(host, true); return; }
        if (p.dy) { menuFocus = std::clamp(menuFocus + p.dy, 0, 2); host.redraw(); }
        if (p.a) menuChoose(host, menuFocus);
        return;
    }
    if (tells())
    {
        if (p.a || p.b) nextLine(host);
        return;
    }
    const std::vector<Card> cards = cardsNow();
    if (asksSure())
    {
        if (p.b || (p.a && !yes)) { closeSheet(host); return; }
        if (p.dy) { yes = p.dy < 0; host.redraw(); }
        if (p.a) confirm(host, cards);
        return;
    }
    if (sheet)
    {
        const int max = maxQty(cards);
        if (p.b) { closeSheet(host); return; }
        if (p.dy) { setQty(qty - p.dy, max); sheetFocus = p.dy < 0 ? 1 : 0; host.redraw(); }
        if (p.dx) { setQty(qty + 10 * p.dx, max); sheetFocus = p.dx > 0 ? 1 : 0; host.redraw(); }
        if (look && p.select) { setQty(max, max); host.redraw(); }
        if (p.a) agree(host, cards);
        return;
    }
    if (look && filtersNow().pad(p))
    {
        flash = QString();
        filterAgain(picked(cards));
        host.redraw();
        return;
    }
    if (p.b) { leave(host); return; }
    const int tabs = look && !selling ? 1 : int(tabList().size());   // (the new look's filters are no tabs: X goes to them)
    if (p.l || p.r)
    {
        if (tabs > 1) { setTab((tab + (p.r ? 1 : tabs - 1)) % tabs); host.redraw(); }
        return;
    }
    if (p.dx || p.dy)
    {
        padShown = true;
        const int n = int(cards.size()), cols = columns();
        if (n > 0 && !sc.visible(focus / cols))   // (a focus a drag left out of view: to the nearest row in view first)
            focus = std::clamp(sc.nearestVisible(focus / cols) * cols + focus % cols, 0, n - 1);
        else if (n > 0)
        {
            int f = focus + p.dx + p.dy * cols;
            if (p.dx && (f / cols != focus / cols)) f = focus;   // (Left / Right stay in the row)
            focus = std::clamp(f, 0, n - 1);
        }
        sc.show(focus / cols);
        host.redraw();
    }
    if (p.a) openSheet(host, cards);
}

void MenuShop::paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    if (look) paintLook(p, c, host, keep);
    else paintToday(p, c, host, keep);
}

// ---- touch (GUI thread) ----
// the grid follows the finger (MenuScroll: docs/MENUS.md "Scrolling")
void MenuShop::press(MenuHost& host, QPointF at)
{
    targets.press(at);
    if (data.part != PartMenu && !sheet && !asksTypes() && !tells() && sc.press(at, hits.grid, hits.bar)) host.redraw();
}

void MenuShop::drag(MenuHost& host, QPointF, QPointF to)
{
    targets.drag(to);
    if (!sc.drag(to)) return;
    targets.lost();   // (the list follows the finger: no tap)
    host.redraw();
}

void MenuShop::lost(MenuHost&)
{
    targets.lost();
    sc.letGo();
}

void MenuShop::wheel(MenuHost& host, int steps)
{
    if (data.part != PartMenu && !sheet && !asksTypes() && !tells()) { sc.wheel(steps); host.redraw(); }
}

bool MenuShop::scrollStick(MenuHost& host, float y)
{
    if (!look || !host.shell() || data.part == PartMenu || sheet || asksTypes() || tells() || sc.maxTop() <= 0) return false;
    if (sc.stick(y, host.shell()->clock().nowMs())) host.redraw();
    return true;
}

void MenuShop::lift(MenuHost& host, QPointF from, QPointF to)
{
    const bool scrolled = sc.lift(to);
    const QString tapped = look ? tappedInLook(from, to) : tappedToday(from, to);
    if (scrolled) { host.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    if (!tapped.isEmpty()) tap(host, tapped);
}

std::vector<std::pair<QString, QRectF>> MenuShop::todaysTargets() const
{
    static const char* const answers[3] = {"shop.menu.buy", "shop.menu.sell", "shop.menu.bye"};
    std::vector<std::pair<QString, QRectF>> at;
    if (data.part == PartMenu)
    {
        for (int i = 0; i < 3; i++) at.emplace_back(answers[i], hits.menu[i]);
        return at;
    }
    if (sheet) return {{"shop.ask.minus", hits.minus}, {"shop.ask.plus", hits.plus}, {"shop.ask.ok", hits.sheetOk}, {"shop.ask.back", hits.sheetBack}};
    at.emplace_back("shop.close", hits.close);
    const std::vector<Tab> tl = tabList();
    for (size_t i = 0; i < hits.tabs.size() && i < tl.size(); i++) at.emplace_back(targetOf(tl[i]), hits.tabs[i]);
    at.emplace_back("shop.action", hits.action);
    const std::vector<Card> cards = cardsNow();
    for (const auto& [i, r] : hits.cards)
        if (i < int(cards.size())) at.emplace_back(targetOf(cards[i]), r);
    return at;
}

QString MenuShop::tappedToday(QPointF from, QPointF to) const
{
    for (const auto& [name, r] : todaysTargets())
        if (r.contains(from) && r.contains(to)) return name;
    return sheet && !hits.sheet.contains(from) && !hits.sheet.contains(to) ? Beside : QString();
}

QString MenuShop::tappedInLook(QPointF from, QPointF to)
{
    const bool beside = targets.at(from).isEmpty() && targets.at(to).isEmpty();
    const QString tapped = targets.lift(to);
    return beside ? Beside : tapped;
}

QRectF MenuShop::placeOf(const QString& name) const
{
    if (look) return targets.rect(name);
    for (const auto& [key, r] : todaysTargets())
        if (key == name) return r;
    return QRectF();
}

// A tap, by its name, whichever look it was on
void MenuShop::tap(MenuHost& host, const QString& name)
{
    if (data.part == PartMenu)
    {
        const int i = name == "shop.menu.buy" ? 0 : name == "shop.menu.sell" ? 1 : name == "shop.menu.bye" ? 2 : -1;
        if (i >= 0) { menuFocus = i; menuChoose(host, i); }
        return;
    }
    if (tells()) { nextLine(host); return; }   // (anywhere)
    const std::vector<Card> cards = cardsNow();
    if (asksSure())
    {
        if (name == "shop.ask.yes") confirm(host, cards);
        else if (name == "shop.ask.no" || name == Beside) closeSheet(host);
        return;
    }
    if (sheet)
    {
        const int by = name == "shop.ask.minus" ? -1 : name == "shop.ask.plus" ? 1 : 0;
        if (by) { setQty(qty + by, maxQty(cards)); sheetFocus = by > 0; host.redraw(); }
        else if (name == "shop.ask.ok") agree(host, cards);
        else if (name == "shop.ask.back" || name == Beside) closeSheet(host);
        return;
    }
    if (look && filtersNow().tap(Names, name, name == Beside))
    {
        flash = QString();
        filterAgain(picked(cards));
        host.redraw();
        return;
    }
    if (name == "shop.close" || name == "shop.back") { leave(host); return; }
    if (name == "shop.action") { openSheet(host, cards); return; }
    const std::vector<Tab> tl = tabList();
    const int tabs = int(tl.size());
    if (name == "shop.prev" || name == "shop.next") { setTab((tab + (name == "shop.next" ? 1 : tabs - 1)) % tabs); host.redraw(); return; }
    for (int i = 0; i < tabs; i++)
        if (name == targetOf(tl[i]))
        {
            setTab(i);
            host.redraw();
            return;
        }
    // a tap picks (a second tap on the picked one opens the sheet)
    for (int i = 0; i < int(cards.size()); i++)
        if (name == targetOf(cards[i]))
        {
            padShown = false;
            const bool there = focus == i && !(look && filtersNow().inRow());   // (the cursor isn't on a filter)
            filtersNow().leave();
            if (there) openSheet(host, cards);
            else { focus = i; flash = QString(); host.redraw(); }
            return;
        }
}

bool MenuShop::key(MenuHost& host, int qtKey, const QString&)
{
    if (qtKey == Qt::Key_Escape)
    {
        MenuPad b;
        b.b = true;
        pad(host, b);
        return true;
    }
    return false;
}

bool MenuShop::numberKey(MenuHost& host, int digit)
{
    if (data.part != PartMenu || digit < 1 || digit > 3) return false;
    menuChoose(host, digit - 1);
    return true;
}

void MenuShop::refused(int why)
{
    switch (why)
    {
    case WhyNoMoney: flash = "You don't have enough money."; break;
    case WhyNoRoom: flash = "You have no room for that in your Bag."; break;
    case WhyTooMany: flash = "That's more than I can sell you."; break;
    case WhyCantSell: flash = "Oh, I'm sorry, but I can't buy that from you."; break;
    case WhyNotInBag: flash = "You don't have that many."; break;
    default: flash = QString("The shop didn't take that (reason %1).").arg(why); break;
    }
    flashBad = true;
    sheet = sure = false;
    refusals++;
}

QJsonObject MenuShop::state() const
{
    QJsonObject o{{"part", data.part == PartMenu ? "menu" : "page"}, {"shop_id", data.shopId}, {"money", int(data.money)},
                  {"deals", data.deals}, {"rosa", data.rosa}, {"clerk", clerk}, {"flash", flash}, {"refusals", refusals},
                  {"zone", data.zone}, {"badges", data.badges}, {"money_block", int(data.moneyBlock)}, {"bag_addr", int(data.bag)},
                  {"ui", int(data.ui)}, {"look", look != nullptr}, {"held", targets.pressed()}, {"name", data.name}};
    if (data.part == PartMenu)
    {
        QJsonArray b;
        static const char* keys[3] = {"buy", "sell", "bye"};
        for (int i = 0; i < 3; i++) b.append(QJsonObject{{"key", keys[i]}, {"rect", rectJson(placeOf(QString("shop.menu.") + keys[i]))}});
        o["buttons"] = b;
        o["focus"] = menuFocus;
        return o;
    }
    o["mode"] = selling ? "sell" : IsDealer(data.shopId) ? "dealer" : "buy";
    QJsonArray tabsJ;
    const std::vector<Tab> tl = tabList();
    for (size_t i = 0; i < tl.size(); i++)
        tabsJ.append(QJsonObject{{"name", tl[i].name}, {"count", tl[i].count}, {"key", tl[i].key}, {"rect", rectJson(placeOf(targetOf(tl[i])))}});
    o["tabs"] = tabsJ;
    o["tab"] = tab;
    QJsonArray cardsJ;
    const std::vector<Card> cards = cardsNow();
    for (size_t i = 0; i < cards.size(); i++)
    {
        const Card& cd = cards[i];
        QJsonObject co{{"item", cd.item}, {"name", infoName(cd.item)}, {"price", int(cd.price)}, {"in_bag", cd.have},
                       {"index", cd.index}, {"enabled", cd.enabled}};
        if (const QRectF at = placeOf(targetOf(cd)); !at.isEmpty()) co["rect"] = rectJson(at);
        cardsJ.append(co);
    }
    o["cards"] = cardsJ;
    o["focus"] = focus;
    o["scroller"] = sc.json();
    o["scroll_list"] = rectJson(hits.grid);
    o["scroll_bar"] = rectJson(hits.bar);
    o["more"] = more.state();
    o["sheet"] = QJsonObject{{"open", sheet}, {"qty", qty}, {"max", sheet ? maxQty(cards) : 0}, {"rect", rectJson(look ? targets.rect("shop.ask.panel") : hits.sheet)},
                             {"ok", rectJson(placeOf("shop.ask.ok"))}, {"back", rectJson(placeOf("shop.ask.back"))}, {"minus", rectJson(placeOf("shop.ask.minus"))}, {"plus", rectJson(placeOf("shop.ask.plus"))}};
    if (look)
    {
        const MenuFilters& f = filtersNow();
        o["filters"] = f.state(Names, [&](const QString& name) { return placeOf(name); });
        o["told"] = QJsonObject{{"line", tells() ? dealLines.first() : QString()}, {"left", int(dealLines.size())}, {"rect", rectJson(tells() ? placeOf("shop.ask.say") : QRectF())}};
        o["sure"] = QJsonObject{{"open", asksSure()}, {"at", yes ? "yes" : "no"}, {"yes", rectJson(placeOf("shop.ask.yes"))}, {"no", rectJson(placeOf("shop.ask.no"))}};
    }
    o["action"] = rectJson(placeOf("shop.action"));
    o["close"] = rectJson(placeOf("shop.close"));
    o["go_back"] = rectJson(placeOf("shop.back"));
    o["prev"] = rectJson(placeOf("shop.prev"));
    o["next"] = rectJson(placeOf("shop.next"));
    o["last"] = QJsonObject{{"kind", data.lastKind}, {"item", data.lastItem}, {"qty", data.lastQty}, {"bonus", data.lastBonus}, {"total", int(data.lastTotal)}};
    QJsonObject bag;
    for (const auto& [item, n] : data.inBag) bag[QString::number(item)] = n;
    o["bag"] = bag;
    return o;
}

// menu_act: {"act": "menu", "choice": "buy" | "sell" | "bye"}; {"act": "tab", "to": n | name};
// {"act": "buy", "item": id, "qty": n} / {"act": "sell", "item": id, "qty": n} (as the sheet's
// Buy / Sell); {"act": "open", "item": id} (the sheet); {"act": "leave"}; "close" is the framework's
QString MenuShop::act(MenuHost& host, const QJsonObject& a)
{
    const QString what = a["act"].toString();
    if (what == "menu")
    {
        if (data.part != PartMenu) return "not the clerk's menu";
        const QString ch = a["choice"].toString();
        const int i = ch == "buy" ? 0 : ch == "sell" ? 1 : ch == "bye" ? 2 : -1;
        if (i < 0) return "choice: buy, sell or bye";
        menuChoose(host, i);
        return {};
    }
    if (data.part != PartShop) return "not the shop page";
    dealLines.clear();   // (a test goes on without reading them)
    if (what == "tab")
    {
        const std::vector<Tab> tl = tabList();
        const QJsonValue v = a["to"];
        for (size_t i = 0; i < tl.size(); i++)
            if ((v.isDouble() && v.toInt() == int(i)) || (v.isString() && v.toString().compare(tl[i].name, Qt::CaseInsensitive) == 0))
            {
                focus = 0;
                sc.reset();
                if (!look || selling) tab = int(i);
                else   // (in the new look: that filter alone)
                {
                    counterFilters.clear();
                    if (tl[i].key != "all") counterFilters.tap(Names, Names.row + tl[i].key, false);
                }
                host.redraw();
                return {};
            }
        return "no such tab";
    }
    if (what == "leave") { leave(host); return {}; }
    if (what == "deal")   // (tests) a raw answer, unchecked here: the game must refuse what it wouldn't do
    {
        host.answer(u16(a["command"].toInt()), u32(a["a0"].toInt()), u32(a["a1"].toInt()), u32(a["a2"].toInt()));
        return {};
    }
    if (what == "open" || what == "buy" || what == "sell")
    {
        if (what != "open" && (what == "sell") != selling) return selling ? "this page sells" : "this page buys";
        // the card for that item, in any tab (All first)
        const int item = a["item"].toInt();
        for (int t = 0; t < int(tabList().size()); t++)
        {
            const int keepTab = tab;
            tab = t;
            const std::vector<Card> whole = cardsNow(true);
            const bool here = std::any_of(whole.begin(), whole.end(), [&](const Card& cd) { return cd.item == item; });
            if (here && look && !shows(item)) filtersNow().clear();   // (a filter hid it)
            const std::vector<Card> cards = cardsNow();
            for (size_t i = 0; i < cards.size(); i++)
                if (cards[i].item == item)
                {
                    focus = int(i);
                    if (what == "open") { openSheet(host, cards); return {}; }
                    sheet = true;
                    sure = false;
                    qty = std::max(1, a["qty"].toInt(1));   // (unchecked: the game refuses what it wouldn't do)
                    sendDeal(host, cards[i], qty);
                    return {};
                }
            tab = keepTab;
        }
        return "that item isn't on this page";
    }
    return "unknown act (menu, tab, open, buy, sell, leave, close)";
}

// ---- item facts: battle_data.tsv I lines (name, description, price, battle pockets) through the
// game data reader (GameData.h) ----
QString MenuShop::infoName(int item)
{
    const QString n = GameData::ItemName(item);
    return n.isEmpty() ? QString("Item %1").arg(item) : n;
}

DuoItemFacts MenuShop::itemFacts(int item)
{
    DuoItemFacts f{};
    if (item >= 0 && item <= 0xFFFF) duo_data_item(u16(item), &f);
    return f;
}

// ---- the daily dealer's schedule (a/2/8/2 lists, a/2/8/3 entry 0 = the counts) ----
void MenuShop::loadSchedule(const u8* rom, u32 len)
{
    scheduleRom = rom;
    for (auto& l : schedule) l.clear();
    PokeSprite ps;
    ps.setRom(rom, len);
    u32 nl = 0, cl = 0;
    const u8* lists = ps.romFile("a/2/8/2", nl);
    const u8* counts = ps.romFile("a/2/8/3", cl);
    if (!lists || !counts) return;
    const std::vector<u8> cnt = PokeSprite::NarcMember(counts, cl, 0);
    for (int day = 1; day <= 31; day++)
    {
        const int list = DealerFirstList + day - 1;
        const std::vector<u8> l = PokeSprite::NarcMember(lists, nl, list);
        const int n = list < int(cnt.size()) ? std::min<int>(cnt[list], int(l.size() / 2)) : int(l.size() / 2);
        for (int i = 0; i < n; i++) schedule[day].push_back(l[2 * i] | l[2 * i + 1] << 8);
    }
}

// the dealer's day of the month (his shop number = day + 25) as a date in this month
QDate MenuShop::dealerDate() const
{
    const int day = data.shopId - (DealerFirstShop - 1);
    QDate now = QDate::currentDate();
    if (now.day() == day) return now;
    QDate d(now.year(), now.month(), day);
    return d.isValid() ? d : now;
}

// days until the dealer sells `item` again (1..7), 0 = not in the next 7 days
int MenuShop::backInDays(int item) const
{
    const QDate today = dealerDate();
    for (int i = 1; i <= 7; i++)
    {
        const std::vector<u16>& l = schedule[today.addDays(i).day()];
        if (std::find(l.begin(), l.end(), u16(item)) != l.end()) return i;
    }
    return 0;
}

MenuShop::Cat MenuShop::categoryOf(int item) const
{
    if (IsDealer(data.shopId)) return EvolutionNames.count(infoName(item)) ? CatEvolution : CatBattle;
    const int bp = int(itemFacts(item).pockets);
    if (bp & 1) return CatBalls;
    if (TrainingItems.count(item)) return CatTraining;
    if (bp & 12) return CatMedicine;
    if (FieldItems.count(item)) return CatOther;
    return CatBattle;
}

std::vector<MenuShop::Tab> MenuShop::tabList() const
{
    std::vector<Tab> out;
    if (selling)
    {
        for (int p = 0; p < SellPocketCount; p++) out.push_back({SellPockets[p].name, int(data.pockets[p].size()), SellPockets[p].key, 0});
        return out;
    }
    int n[CatCount] = {};
    for (const Stock& s : data.stock) n[categoryOf(s.item)]++;
    if (IsDealer(data.shopId))
    {
        out.push_back({"Battle items", n[CatBattle], "battle", 287});
        if (n[CatEvolution]) out.push_back({"Evolution", n[CatEvolution], "evolution", 82});
        return out;
    }
    out.push_back({"All", int(data.stock.size()), "all", 0});
    static const char* names[CatCount] = {"Poké Balls", "Medicine", "Battle", "Training", "Other", "Evolution"};
    static const int icons[CatCount] = {4, 17, 57, 45, 78, 82};   // Poké Ball, Potion, X Attack, HP Up, Escape Rope, Fire Stone
    for (int ccat = 0; ccat < CatEvolution; ccat++) if (n[ccat]) out.push_back({names[ccat], n[ccat], KindKeys[ccat], icons[ccat]});
    return out;
}

// ---- the filters ----
// The counter's are today's tabs; the pockets' the Bag's
void MenuShop::offerFilters()
{
    std::vector<ItemFilter> kinds;
    if (!selling)
        for (const Tab& t : tabList())
            if (t.key != "all") kinds.push_back({t.key, t.name.toUpper(), t.icon});
    counterFilters.clear();
    counterFilters.offer(kinds);
    for (int p = 0; p < SellPocketCount; p++)
    {
        pocketFilters[p].clear();
        pocketFilters[p].offer(MenuFilters::Of(BagPocket(p)));
    }
}

bool MenuShop::shows(int item) const
{
    if (!filtersNow().any()) return true;
    if (!selling) return counterFilters.shows(KindKeys[categoryOf(item)]);
    const BagPocket pocket = BagPocket(openPocket());
    GameData::MoveInfo mv;
    const int tm = GameBag::TmIndex(item);
    const bool move = pocket == BagPocket::Tms && tm >= 0 && tm < int(tmMoves.size()) && GameData::Move(tmMoves[tm], mv);
    return filtersNow().shows(MenuFilters::KindOf(pocket, item, pocket, move ? mv.category : QString()), move ? mv.type : -1);
}

void MenuShop::filterAgain(int item)
{
    const std::vector<Card> cards = cardsNow();
    if (picked(cards) == item) return;
    focus = 0;
    for (int i = 0; i < int(cards.size()); i++)
        if (cards[i].item == item) focus = i;
    sc.show(focus / columns());
}

std::vector<MenuShop::Card> MenuShop::cardsNow(bool whole) const
{
    std::vector<Card> out;
    const std::vector<Tab> tl = tabList();
    const int t = std::clamp(tab, 0, std::max(0, int(tl.size()) - 1));
    if (selling)
    {
        if (t >= SellPocketCount) return out;
        for (const auto& [item, n] : data.pockets[t])
        {
            if (look && !whole && !shows(item)) continue;
            const int price = int(itemFacts(item).price);
            out.push_back({item, u32(price / 2), n, -1, price > 0});
        }
        return out;
    }
    const QString want = t < int(tl.size()) ? tl[t].name : QString("All");
    for (const Stock& s : data.stock)
    {
        if (look && !whole && !shows(s.item)) continue;
        if (!look && want != "All")
        {
            const Cat ccat = categoryOf(s.item);
            static const char* names[CatCount] = {"Poké Balls", "Medicine", "Battle", "Training", "Other", "Evolution"};
            const QString cn = IsDealer(data.shopId) ? (ccat == CatEvolution ? "Evolution" : "Battle items") : names[ccat];
            if (cn != want) continue;
        }
        auto it = data.inBag.find(s.item);
        out.push_back({s.item, s.price, it != data.inBag.end() ? it->second : 0, s.index, true});
    }
    return out;
}

// The most of the focused item one deal may take (the game's own rule, shop.cpp buyLimit)
int MenuShop::maxQty(const std::vector<Card>& cards) const
{
    if (focus < 0 || focus >= int(cards.size())) return 0;
    const Card& cd = cards[focus];
    if (selling) return std::min(cd.have, 999);
    if (cd.price == 0) return 99;
    if (data.money < cd.price) return 0;
    if (data.money < 2 * cd.price || data.oneAtATime) return 1;
    int max = int(std::min<u32>(data.money / cd.price, 99));
    const int cap = 999;   // (TMs: 1, but the TM shops sell one at a time anyway)
    if (max + cd.have > cap) max = std::max(0, cap - cd.have);
    return max;
}

void MenuShop::setTab(int t)
{
    filtersNow().leave();
    tab = t;
    focus = 0;
    sc.reset();
    flash = QString();
}

// ---- actions ----
void MenuShop::menuChoose(MenuHost& host, int i)
{
    // Buy and Sell both open the game's shop (its Buy, uid 2); Sell then shows this page selling
    if (i == 0 || i == 1) { wantSell = i == 1; host.answer(IronMailbox::Menu::CmdChoose, 2); }
    else bye(host, false);
}

void MenuShop::bye(MenuHost& host, bool b)
{
    visited = false;
    if (b) host.close();                          // as B on the game's list (-2)
    else host.answer(IronMailbox::Menu::CmdChoose, 255); // "See ya!"
}

void MenuShop::leave(MenuHost& host)
{
    sheet = sure = false;
    host.close();   // the game's step 13: back to the clerk
}

void MenuShop::openSheet(MenuHost& host, const std::vector<Card>& cards)
{
    if (focus < 0 || focus >= int(cards.size())) return;
    const Card& cd = cards[focus];
    flashBad = true;
    if (selling && !cd.enabled) { flash = "Oh, I'm sorry, but I can't buy that from you."; host.redraw(); return; }
    if (!selling && data.money < cd.price) { flash = "You don't have enough money."; host.redraw(); return; }
    flashBad = false;
    flash = selling ? QString("%1? I can pay %2 each.").arg(infoName(cd.item), Money(cd.price))
                    : QString("%1? Certainly. How many would you like?").arg(infoName(cd.item));
    filtersNow().leave();
    sheet = true;
    sure = false;
    qty = 1;
    sheetFocus = 1;
    host.redraw();
}

void MenuShop::closeSheet(MenuHost& host)
{
    sheet = sure = false;
    if (look) flash = QString();   // (what was asked is over; today's look leaves it standing)
    host.redraw();
}

void MenuShop::agree(MenuHost& host, const std::vector<Card>& cards)
{
    if (!look) { confirm(host, cards); return; }
    sure = yes = true;
    host.redraw();
}

void MenuShop::confirm(MenuHost& host, const std::vector<Card>& cards)
{
    if (focus < 0 || focus >= int(cards.size())) return;
    sendDeal(host, cards[focus], qty);
}

void MenuShop::sendDeal(MenuHost& host, const Card& cd, int n)
{
    if (selling) host.answer(CmdShopSell, u32(cd.item), u32(n));
    else host.answer(CmdShopBuy, u32(cd.index), u32(n), u32(cd.item));
}

void MenuShop::dealDone()
{
    sheet = sure = false;
    flashBad = false;
    dealLines.clear();
    if (look)
    {
        flash = QString();
        if (data.lastKind == 2) dealLines << QString("Turned over %1 %2\nand received %3.").arg(data.lastQty).arg(GameBag::Plural(infoName(data.lastItem), data.lastQty), Yen(data.lastTotal));
        else dealLines << "Here you are!\nThank you!";
        if (data.lastKind != 2 && data.lastBonus) dealLines << "You also get a Premier Ball\nas an added bonus.";
    }
    else if (data.lastKind == 2) flash = QString("Turned over %1 %2 and received %3.").arg(data.lastQty).arg(infoName(data.lastItem), Money(data.lastTotal));
    else
    {
        flash = "Here you are! Thank you.";
        if (data.lastBonus) flash += " I'll throw in a Premier Ball, too.";
    }
    // the focus stays on a card that's still there
    const int n = int(cardsNow().size());
    if (focus >= n) focus = std::max(0, n - 1);
}
// ---- the new look (MenuShopLook.h) ----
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
    v.filters = f.view(Names, c.phone);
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

using ShopScreen::MenuShop;
DUO_MENU_SCREEN(ScreenShop, "shop", MenuShop);
