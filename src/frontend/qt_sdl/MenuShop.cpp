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

#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"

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

// the Bag's sell pockets: (name, slots offset, slots)
struct Pocket { const char* name; u32 off; int size; };
const Pocket SellPockets[] = {{"Items", 0x000, 310}, {"Medicine", 0x7D8, 48}, {"TMs", 0x624, 109}, {"Berries", 0x898, 64}};
const Pocket KeyPocket = {"Key Items", 0x4D8, 83};

}

namespace ShopScreen
{

// ---- the game's data (emulator thread) ----
bool MenuShop::read(const MenuReader& r)
{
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
    if (u32 pi = r.d32(ShopData::OffPlayerInfo); MenuReader::ram(pi)) d.rosa = r.rd8(pi + 0x1D) == 1;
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
        sheet = false;
        padShown = false;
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
    const std::vector<Card> cards = cardsNow();
    if (sheet)
    {
        const int max = maxQty(cards);
        if (p.b) { sheet = false; host.redraw(); return; }
        if (p.dy) { setQty(qty - p.dy, max); sheetFocus = p.dy < 0 ? 1 : 0; host.redraw(); }
        if (p.dx) { setQty(qty + 10 * p.dx, max); sheetFocus = p.dx > 0 ? 1 : 0; host.redraw(); }
        if (p.a) confirm(host, cards);
        return;
    }
    if (p.b) { leave(host); return; }
    const int tabs = int(tabList().size());
    if (p.l || p.r)
    {
        if (tabs > 1) { tab = (tab + (p.r ? 1 : tabs - 1)) % tabs; focus = 0; sc.reset(); flash = QString(); host.redraw(); }
        return;
    }
    if (p.dx || p.dy)
    {
        padShown = true;
        const int n = int(cards.size()), cols = std::max(1, gridCols);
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
    paintToday(p, c, host, keep);
}

// the grid follows the finger (MenuScroll: docs/MENUS.md "Scrolling")
void MenuShop::press(MenuHost& host, QPointF at)
{
    if (data.part != PartMenu && !sheet && sc.press(at, hits.grid, hits.bar)) host.redraw();
}

void MenuShop::drag(MenuHost& host, QPointF, QPointF to)
{
    if (sc.drag(to)) host.redraw();
}

void MenuShop::wheel(MenuHost& host, int steps)
{
    if (data.part != PartMenu && !sheet) { sc.wheel(steps); host.redraw(); }
}

void MenuShop::lift(MenuHost& host, QPointF from, QPointF to)
{
    if (sc.lift(to)) { host.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    auto same = [&](const QRectF& r) { return r.contains(from) && r.contains(to); };
    if (data.part == PartMenu)
    {
        for (int i = 0; i < 3; i++)
            if (same(hits.menu[i])) { menuFocus = i; menuChoose(host, i); return; }
        return;
    }
    const std::vector<Card> cards = cardsNow();
    if (sheet)
    {
        const int max = maxQty(cards);
        if (same(hits.minus)) { setQty(qty - 1, max); sheetFocus = 0; host.redraw(); return; }
        if (same(hits.plus)) { setQty(qty + 1, max); sheetFocus = 1; host.redraw(); return; }
        if (same(hits.sheetOk)) { confirm(host, cards); return; }
        if (same(hits.sheetBack)) { sheet = false; host.redraw(); return; }
        if (!hits.sheet.contains(from) && !hits.sheet.contains(to)) { sheet = false; host.redraw(); }
        return;
    }
    if (same(hits.close)) { leave(host); return; }
    for (size_t i = 0; i < hits.tabs.size(); i++)
        if (same(hits.tabs[i])) { tab = int(i); focus = 0; sc.reset(); flash = QString(); host.redraw(); return; }
    if (same(hits.action)) { openSheet(host, cards); return; }
    // the grid: (a drag scrolled it: MenuScroll, above) a tap picks (a second tap on the picked one opens the sheet)
    for (const auto& [i, r] : hits.cards)
        if (same(r))
        {
            padShown = false;
            if (focus == i) openSheet(host, cards);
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
    sheet = false;
    refusals++;
}

QJsonObject MenuShop::state() const
{
    QJsonObject o{{"part", data.part == PartMenu ? "menu" : "page"}, {"shop_id", data.shopId}, {"money", int(data.money)},
                  {"deals", data.deals}, {"rosa", data.rosa}, {"clerk", clerk}, {"flash", flash}, {"refusals", refusals},
                  {"zone", data.zone}, {"badges", data.badges}, {"money_block", int(data.moneyBlock)}, {"bag_addr", int(data.bag)},
                  {"ui", int(data.ui)}};
    if (data.part == PartMenu)
    {
        QJsonArray b;
        static const char* keys[3] = {"buy", "sell", "bye"};
        for (int i = 0; i < 3; i++) b.append(QJsonObject{{"key", keys[i]}, {"rect", rectJson(hits.menu[i])}});
        o["buttons"] = b;
        o["focus"] = menuFocus;
        return o;
    }
    o["mode"] = selling ? "sell" : IsDealer(data.shopId) ? "dealer" : "buy";
    QJsonArray tabsJ;
    const std::vector<Tab> tl = tabList();
    for (size_t i = 0; i < tl.size(); i++)
        tabsJ.append(QJsonObject{{"name", tl[i].name}, {"count", tl[i].count}, {"rect", rectJson(i < hits.tabs.size() ? hits.tabs[i] : QRectF())}});
    o["tabs"] = tabsJ;
    o["tab"] = tab;
    QJsonArray cardsJ;
    const std::vector<Card> cards = cardsNow();
    for (size_t i = 0; i < cards.size(); i++)
    {
        const Card& cd = cards[i];
        QJsonObject co{{"item", cd.item}, {"name", infoName(cd.item)}, {"price", int(cd.price)}, {"in_bag", cd.have},
                       {"index", cd.index}, {"enabled", cd.enabled}};
        for (const auto& [j, r] : hits.cards) if (j == int(i)) co["rect"] = rectJson(r);
        cardsJ.append(co);
    }
    o["cards"] = cardsJ;
    o["focus"] = focus;
    o["scroller"] = sc.json();
    o["scroll_list"] = rectJson(hits.grid);
    o["scroll_bar"] = rectJson(hits.bar);
    o["sheet"] = QJsonObject{{"open", sheet}, {"qty", qty}, {"max", sheet ? maxQty(cards) : 0}, {"rect", rectJson(hits.sheet)},
                             {"ok", rectJson(hits.sheetOk)}, {"back", rectJson(hits.sheetBack)}, {"minus", rectJson(hits.minus)}, {"plus", rectJson(hits.plus)}};
    o["action"] = rectJson(hits.action);
    o["close"] = rectJson(hits.close);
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
    if (what == "tab")
    {
        const std::vector<Tab> tl = tabList();
        const QJsonValue v = a["to"];
        for (size_t i = 0; i < tl.size(); i++)
            if ((v.isDouble() && v.toInt() == int(i)) || (v.isString() && v.toString().compare(tl[i].name, Qt::CaseInsensitive) == 0))
            { tab = int(i); focus = 0; sc.reset(); host.redraw(); return {}; }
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
        if ((what == "sell") != selling) return selling ? "this page sells" : "this page buys";
        // the card for that item, in any tab (All first)
        const int item = a["item"].toInt();
        for (int t = 0; t < int(tabList().size()); t++)
        {
            const int keepTab = tab;
            tab = t;
            const std::vector<Card> cards = cardsNow();
            for (size_t i = 0; i < cards.size(); i++)
                if (cards[i].item == item)
                {
                    focus = int(i);
                    if (what == "open") { openSheet(host, cards); return {}; }
                    sheet = true;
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
        for (int p = 0; p < SellPocketCount; p++) out.push_back({SellPockets[p].name, int(data.pockets[p].size())});
        return out;
    }
    int n[CatCount] = {};
    for (const Stock& s : data.stock) n[categoryOf(s.item)]++;
    if (IsDealer(data.shopId))
    {
        out.push_back({"Battle items", n[CatBattle]});
        if (n[CatEvolution]) out.push_back({"Evolution", n[CatEvolution]});
        return out;
    }
    out.push_back({"All", int(data.stock.size())});
    static const char* names[CatCount] = {"Poké Balls", "Medicine", "Battle", "Training", "Other", "Evolution"};
    for (int ccat = 0; ccat < CatEvolution; ccat++) if (n[ccat]) out.push_back({names[ccat], n[ccat]});
    return out;
}

std::vector<MenuShop::Card> MenuShop::cardsNow() const
{
    std::vector<Card> out;
    const std::vector<Tab> tl = tabList();
    const int t = std::clamp(tab, 0, std::max(0, int(tl.size()) - 1));
    if (selling)
    {
        if (t >= SellPocketCount) return out;
        for (const auto& [item, n] : data.pockets[t])
        {
            const int price = int(itemFacts(item).price);
            out.push_back({item, u32(price / 2), n, -1, price > 0});
        }
        return out;
    }
    const QString want = t < int(tl.size()) ? tl[t].name : QString("All");
    for (const Stock& s : data.stock)
    {
        if (want != "All")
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
    sheet = false;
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
    sheet = true;
    qty = 1;
    sheetFocus = 1;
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
    sheet = false;
    flashBad = false;
    if (data.lastKind == 2)
        flash = QString("Turned over %1 %2 and received %3.").arg(data.lastQty).arg(infoName(data.lastItem), Money(data.lastTotal));
    else
    {
        flash = "Here you are! Thank you.";
        if (data.lastBonus) flash += " I'll throw in a Premier Ball, too.";
    }
    // the focus stays on a card that's still there
    const int n = int(cardsNow().size());
    if (focus >= n) focus = std::max(0, n - 1);
}
}  // namespace ShopScreen

using ShopScreen::MenuShop;
DUO_MENU_SCREEN(ScreenShop, "shop", MenuShop);
