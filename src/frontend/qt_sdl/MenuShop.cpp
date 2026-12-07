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
#include "MenuScreens.h"

#include <QDate>
#include <QFile>
#include <QFontMetricsF>
#include <QImage>
#include <QJsonArray>
#include <QPainterPath>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "MenuIcons.h"
#include "MenuScroll.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PokeSprite.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

namespace
{
// src/code/menu/shop.cpp (its commands, refusals and parts: IronMailbox::Menu)
const u16 ItemPokeBall = 4;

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
const int SellPocketCount = 4;
const Pocket KeyPocket = {"Key Items", 0x4D8, 83};

// the daily dealer: shop n = day of the month + 25, Poke Mart list = n + 6 (src/events/daily_dealer.py)
const int DealerFirstShop = 26, DealerLastShop = 56, DealerFirstList = 32;
bool IsDealer(int shopId) { return shopId >= DealerFirstShop && shopId <= DealerLastShop; }

QString Money(u32 v) { return QString("₽%L1").arg(v); }

// the shop's frame: the area (its page is inset 20 units); a phone: the safe rect plus those 20, so
// the page lies on the safe rect, clear of the cutout and the corners (2026-12-03)
QRectF ShopArea(const MenuStyle::Canvas& c)
{
    return c.phone ? c.safe.adjusted(-c.u(20), -c.u(20), c.u(20), c.u(20)) : c.area;
}

struct ItemInfo { QString name, desc; int price = 0, battlePocket = 0; };
}

class MenuShop : public MenuScreen
{
public:
    // ---- the game's data (emulator thread) ----
    bool read(const MenuReader& r) override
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

    void opened() override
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

    void pad(MenuHost& host, const MenuPad& p) override
    {
        ensureInfo(host);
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

    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override
    {
        ensureInfo(host);
        Hits h;
        if (data.part == PartMenu) paintMenu(p, c, host, h);
        else paintPage(p, c, host, h);
        if (keep) hits = h;
    }

    // the grid follows the finger (MenuScroll: docs/MENUS.md "Scrolling")
    void press(MenuHost& host, QPointF at) override
    {
        if (data.part != PartMenu && !sheet && sc.press(at, hits.grid, hits.bar)) host.redraw();
    }
    void drag(MenuHost& host, QPointF, QPointF to) override
    {
        if (sc.drag(to)) host.redraw();
    }
    void wheel(MenuHost& host, int steps) override
    {
        if (data.part != PartMenu && !sheet) { sc.wheel(steps); host.redraw(); }
    }
    bool animating() override { return data.part != PartMenu && sc.moving(); }

    void lift(MenuHost& host, QPointF from, QPointF to) override
    {
        ensureInfo(host);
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

    bool key(MenuHost& host, int qtKey, const QString& text) override
    {
        if (qtKey == Qt::Key_Escape)
        {
            MenuPad b;
            b.b = true;
            pad(host, b);
            return true;
        }
        if (data.part == PartMenu && text.size() == 1 && text[0] >= '1' && text[0] <= '3') { menuChoose(host, text[0].digitValue() - 1); return true; }
        return false;
    }

    void refused(int why) override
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

    QJsonObject state() const override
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
    QString act(MenuHost& host, const QJsonObject& a) override
    {
        ensureInfo(host);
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

private:
    struct Stock { u16 item; u32 price; int index; };
    struct Data
    {
        int part = 0, kind = 0, oneAtATime = 0, lastKind = 0, shopId = 0, deals = 0, lastItem = 0, lastQty = 0, lastBonus = 0;
        int badges = 0, zone = -1;
        u32 ui = 0, bag = 0, moneyBlock = 0, money = 0, lastTotal = 0;
        bool rosa = false;
        std::vector<Stock> stock;
        std::map<int, int> inBag;
        std::vector<std::pair<u16, u16>> pockets[SellPocketCount];
    };
    struct Card { int item; u32 price; int have; int index; bool enabled; };
    struct Tab { QString name; int count; };
    struct Hits
    {
        QRectF menu[3], close, action, grid, bar, sheet, sheetOk, sheetBack, minus, plus;
        std::vector<QRectF> tabs;
        std::vector<std::pair<int, QRectF>> cards;
        qreal cardStep = 0;
    };

    // ---- item facts: battle_data.tsv I lines (id, name, description, price, battle pocket), Z lines ----
    void ensureInfo(MenuHost& host)
    {
        if (infoLoaded) return;
        infoLoaded = true;
        QFile f(QString::fromStdString(host.dataDir() + "/battle_data.tsv"));
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
        QTextStream in(&f);
        while (!in.atEnd())
        {
            const QString line = in.readLine();
            if (line.startsWith("I\t"))
            {
                const QStringList c = line.split('\t');
                if (c.size() < 5) continue;
                ItemInfo ii;
                ii.name = c[2];
                ii.desc = c[3];
                ii.price = c[4].toInt();
                ii.battlePocket = c.size() > 5 ? c[5].toInt() : 0;
                info[c[1].toInt()] = ii;
            }
            else if (line.startsWith("Z\t"))
            {
                const QStringList c = line.split('\t');
                if (c.size() >= 4) places[c[1].toInt()] = c[3];
            }
        }
    }
    QString infoName(int item) const { auto it = info.find(item); return it != info.end() ? it->second.name : QString("Item %1").arg(item); }
    const ItemInfo* infoOf(int item) const { auto it = info.find(item); return it != info.end() ? &it->second : nullptr; }

    // ---- the daily dealer's schedule (a/2/8/2 lists, a/2/8/3 entry 0 = the counts) ----
    void loadSchedule(const u8* rom, u32 len)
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
    QDate dealerDate() const
    {
        const int day = data.shopId - (DealerFirstShop - 1);
        QDate now = QDate::currentDate();
        if (now.day() == day) return now;
        QDate d(now.year(), now.month(), day);
        return d.isValid() ? d : now;
    }
    // days until the dealer sells `item` again (1..7), 0 = not in the next 7 days
    int backInDays(int item) const
    {
        const QDate today = dealerDate();
        for (int i = 1; i <= 7; i++)
        {
            const std::vector<u16>& l = schedule[today.addDays(i).day()];
            if (std::find(l.begin(), l.end(), u16(item)) != l.end()) return i;
        }
        return 0;
    }

    // ---- what the page shows ----
    enum Cat { CatBalls, CatMedicine, CatBattle, CatTraining, CatOther, CatEvolution, CatCount };
    Cat categoryOf(int item) const
    {
        if (IsDealer(data.shopId)) return EvolutionNames.count(infoName(item)) ? CatEvolution : CatBattle;
        const ItemInfo* ii = infoOf(item);
        const int bp = ii ? ii->battlePocket : 0;
        if (bp & 1) return CatBalls;
        if (TrainingItems.count(item)) return CatTraining;
        if (bp & 12) return CatMedicine;
        if (FieldItems.count(item)) return CatOther;
        return CatBattle;
    }
    std::vector<Tab> tabList() const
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
    std::vector<Card> cardsNow() const
    {
        std::vector<Card> out;
        const std::vector<Tab> tl = tabList();
        const int t = std::clamp(tab, 0, std::max(0, int(tl.size()) - 1));
        if (selling)
        {
            if (t >= SellPocketCount) return out;
            for (const auto& [item, n] : data.pockets[t])
            {
                const ItemInfo* ii = infoOf(item);
                const int price = ii ? ii->price : 0;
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
    int maxQty(const std::vector<Card>& cards) const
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
    void setQty(int v, int max) { qty = std::clamp(v, 1, std::max(1, max)); }

    // ---- actions ----
    void menuChoose(MenuHost& host, int i)
    {
        // Buy and Sell both open the game's shop (its Buy, uid 2); Sell then shows this page selling
        if (i == 0 || i == 1) { wantSell = i == 1; host.answer(IronMailbox::Menu::CmdChoose, 2); }
        else bye(host, false);
    }
    void bye(MenuHost& host, bool b)
    {
        visited = false;
        if (b) host.close();                          // as B on the game's list (-2)
        else host.answer(IronMailbox::Menu::CmdChoose, 255); // "See ya!"
    }
    void leave(MenuHost& host)
    {
        sheet = false;
        host.close();   // the game's step 13: back to the clerk
    }
    void openSheet(MenuHost& host, const std::vector<Card>& cards)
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
    void confirm(MenuHost& host, const std::vector<Card>& cards)
    {
        if (focus < 0 || focus >= int(cards.size())) return;
        sendDeal(host, cards[focus], qty);
    }
    void sendDeal(MenuHost& host, const Card& cd, int n)
    {
        if (selling) host.answer(CmdShopSell, u32(cd.item), u32(n));
        else host.answer(CmdShopBuy, u32(cd.index), u32(n), u32(cd.item));
    }
    void dealDone()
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

    // ---- drawing ----
    void paintMenu(QPainter& p, const Canvas& c, MenuHost& host, Hits& h)
    {
        const Theme& t = host.theme();
        const QRectF A = ShopArea(c);
        const qreal W = A.width() / c.k;
        auto R = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(A.left() + c.u(x), A.top() + c.u(y), c.u(w), c.u(hh)); };
        p.setRenderHint(QPainter::Antialiasing);
        // the money, top left
        Font(p, c, 15);
        const QString m = Money(data.money);
        const qreal mw = QFontMetricsF(p.font()).horizontalAdvance(m) / c.k + 28;
        const QRectF chip = R(20, 20, mw, 34);
        QPainterPath cp;
        cp.addRoundedRect(chip, c.u(8), c.u(8));
        { QColor chipFill = t.surfaceRaised; chipFill.setAlpha(225); p.fillPath(cp, chipFill); }
        Text(p, chip, Qt::AlignCenter, m, Duo::Amber);
        // the three buttons on the right
        const qreal bw = c.phone ? 300 : 224, bh = c.phone ? 72 : 60, gap = c.phone ? 12 : 10;
        const qreal by = c.phone ? 170 : 248;
        static const char* labels[3] = {"Buy", "Sell", "See you!"};
        for (int i = 0; i < 3; i++)
        {
            const QRectF r = R(W - 18 - bw, by + i * (bh + gap), bw, bh);
            h.menu[i] = r;
            bigButton(p, c, r, t, i == 0 ? 0 : i == 1 ? 1 : 2, labels[i], menuFocus == i, c.phone ? 26 : 22);
        }
        // the clerk's line in a strip along the bottom
        const QRectF strip = R(20, 450, W - 40, 106);
        MenuStyle::Panel(p, c, strip, t);
        const QRectF face = R(42, 476, 56, 56);
        p.setPen(QPen(t.textDim, std::max<qreal>(1, c.u(2)), Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(face);
        Font(p, c, 11);
        Text(p, face, Qt::AlignCenter, IsDealer(data.shopId) ? "dealer" : "clerk", t.textDim);
        Font(p, c, 11);
        Text(p, R(111, 474, 400, 18), Qt::AlignLeft | Qt::AlignVCenter, "POKÉ MART CLERK", t.textDim);
        Font(p, c, 18);
        Text(p, R(111, 496, W - 170, 40), Qt::AlignLeft | Qt::AlignVCenter, clerk, t.text);
    }

    // a big button: 0 the primary (the player's colour), 1 Sell (amber), 2 plain
    void bigButton(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, int style, const QString& label, bool focused, qreal font)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const qreal rad = c.u(14);
        QPainterPath edge;
        edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3), rad + c.u(3));
        p.fillPath(edge, Duo::Edge);
        QPainterPath path;
        path.addRoundedRect(r, rad, rad);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        QColor rim;
        if (style == 0) { g.setColorAt(0, t.you.lighter(115)); g.setColorAt(1, t.youDark); rim = t.youLight; }
        else if (style == 1) { g.setColorAt(0, mixColour(Duo::Amber, t.surfaceRaised, 0.45)); g.setColorAt(1, mixColour(Duo::Amber, t.surface, 0.22)); rim = Duo::Amber; }
        else { g.setColorAt(0, t.surfaceRaised); g.setColorAt(1, t.surface); rim = t.frame; }
        p.fillPath(path, g);
        p.setPen(QPen(rim, std::max<qreal>(1, c.u(3))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.restore();
        if (focused)
        {
            QPainterPath f;
            const qreal o = c.u(4);
            f.addRoundedRect(r.adjusted(-o, -o, o, o), rad + o, rad + o);
            DrawSelection(p, f, std::max<qreal>(1.5, c.u(4)), t, true);
        }
        Font(p, c, font);
        Text(p, r, Qt::AlignCenter, label, t.onAccent);
    }

    // a small key chip ("A", "B") in a button
    void keyChip(QPainter& p, const Canvas& c, QPointF centre, const QString& k, const QColor& fill, const QColor& text)
    {
        if (c.phone) return;   // (no buttons on a phone)
        const QRectF r(centre.x() - c.u(11), centre.y() - c.u(11), c.u(22), c.u(22));
        QPainterPath path;
        path.addRoundedRect(r, c.u(5), c.u(5));
        p.fillPath(path, fill);
        Font(p, c, 11);
        Text(p, r, Qt::AlignCenter, k, text);
    }

    // An item icon (the game's own, 32 x 32 from item_icons/) centred in `box` by its visible
    // pixels (the trimmed bounding box), at the whole-pixel scale a full 32 x 32 icon would get, so
    // every icon has the same pixel size and none sits towards a corner.
    void drawItemIcon(QPainter& p, MenuHost& host, int item, const QRectF& box)
    {
        auto it = icons.find(item);
        if (it == icons.end())
        {
            const QImage full(QString::fromStdString(host.dataDir() + "/item_icons/" + std::to_string(item) + ".png"));
            it = icons.emplace(item, full.isNull() ? QImage() : PokeSprite::Trim(full)).first;
        }
        const QImage& img = it->second;
        if (img.isNull())
        {
            p.setPen(QPen(Duo::Line, 1, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(box.adjusted(box.width() * 0.15, box.height() * 0.15, -box.width() * 0.15, -box.height() * 0.15));
            return;
        }
        const int sc = std::max(1, int(std::floor(std::min(box.width(), box.height()) / 32.0)));
        const int w = img.width() * sc, h = img.height() * sc;
        const int x = int(std::round(box.center().x() - w / 2.0)), y = int(std::round(box.center().y() - h / 2.0));
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(QRect(x, y, w, h), img);
        p.restore();
    }

    void paintPage(QPainter& p, const Canvas& c, MenuHost& host, Hits& h)
    {
        const bool dealer = IsDealer(data.shopId) && !selling;
        // the dealer's page in pink (the Rosa tokens), else the player's
        const Theme t = dealer ? MenuStyle::ForPlayer(true) : host.theme();
        const QRectF A = ShopArea(c);
        const qreal W = A.width() / c.k, H = A.height() / c.k;
        auto R = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(A.left() + c.u(x), A.top() + c.u(y), c.u(w), c.u(hh)); };
        p.setRenderHint(QPainter::Antialiasing);
        MenuStyle::Dim(p, QRectF(0, 0, p.device()->width(), p.device()->height()), 0.55);
        const QRectF panel = R(20, 20, W - 40, H - 40);
        MenuStyle::Panel(p, c, panel, t);
        // the header: title in the page's colour, where / when beside it, the money on the right
        const QString title = selling ? "Sell" : dealer ? "Daily dealer" : "Poké Mart";
        const QString place = places.count(data.zone) ? places.at(data.zone) : QString();
        QString sub;
        if (selling) sub = place.isEmpty() ? "Poké Mart" : "Poké Mart · " + place;
        else if (dealer) sub = dealerDate().toString("dddd") + "'s stock · new stock at midnight";
        else sub = place;
        Font(p, c, c.phone ? 30 : 28);
        const QRectF titleR = R(46, 38, 400, 48);
        Text(p, titleR, Qt::AlignLeft | Qt::AlignVCenter, title, t.title);
        const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(title) / c.k;
        Font(p, c, 15);
        Text(p, R(46 + tw + 14, 42, 460, 44), Qt::AlignLeft | Qt::AlignVCenter, sub, t.textDim);
        const qreal closeW = c.phone ? 56 : 0;
        if (c.phone)
        {
            h.close = R(W - 46 - closeW, 34, closeW, closeW);
            MenuStyle::Flat(p, c, h.close, c.u(14), t);
            p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
            const QRectF x = h.close.adjusted(h.close.width() * 0.32, h.close.height() * 0.32, -h.close.width() * 0.32, -h.close.height() * 0.32);
            p.drawLine(x.topLeft(), x.bottomRight());
            p.drawLine(x.topRight(), x.bottomLeft());
        }
        Font(p, c, c.phone ? 26 : 26);
        Text(p, R(W - 46 - closeW - (c.phone ? 20 : 0) - 300, 38, 300, 48), Qt::AlignRight | Qt::AlignVCenter, Money(data.money), Duo::Amber);

        // the tabs
        const std::vector<Tab> tl = tabList();
        tab = std::clamp(tab, 0, std::max(0, int(tl.size()) - 1));
        const qreal tabH = c.phone ? 52 : 40, tabY = c.phone ? 102 : 90;
        qreal tx = 46;
        h.tabs.clear();
        for (size_t i = 0; i < tl.size(); i++)
        {
            Font(p, c, c.phone ? 18 : 17);
            const qreal nameW = QFontMetricsF(p.font()).horizontalAdvance(tl[i].name) / c.k;
            const QString cnt = c.phone ? QString() : QString::number(tl[i].count);
            Font(p, c, 12);
            const qreal cntW = cnt.isEmpty() ? 0 : QFontMetricsF(p.font()).horizontalAdvance(cnt) / c.k + 8;
            const qreal w = nameW + cntW + 36;
            const QRectF r = R(tx, tabY, w, tabH);
            h.tabs.push_back(r);
            const bool sel = int(i) == tab;
            QPainterPath path;
            path.addRoundedRect(r, c.u(10), c.u(10));
            p.fillPath(path, sel ? MenuStyle::White : t.surface);
            p.setPen(QPen(sel ? MenuStyle::White : t.frame, std::max<qreal>(1, c.u(3))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            if (sel)
            {
                p.save();
                p.setClipPath(path);
                p.fillRect(QRectF(r.left(), r.bottom() - c.u(6), r.width(), c.u(6)), t.you);
                p.restore();
            }
            Font(p, c, c.phone ? 18 : 17);
            Text(p, QRectF(r.left() + c.u(18), r.top(), c.u(nameW + 2), r.height() - c.u(2)), Qt::AlignLeft | Qt::AlignVCenter, tl[i].name,
                 sel ? t.surface : t.textDim);
            if (!cnt.isEmpty())
            {
                Font(p, c, 12);
                Text(p, QRectF(r.left() + c.u(18 + nameW + 8), r.top(), c.u(cntW), r.height()), Qt::AlignLeft | Qt::AlignVCenter, cnt,
                     sel ? t.youDark : t.textDim);
            }
            tx += w + 16;
        }
        if (!c.phone && tl.size() > 1)
        {
            Font(p, c, 12);
            Text(p, R(W - 46 - 200, tabY, 200, tabH), Qt::AlignRight | Qt::AlignVCenter, selling ? "L / R pockets" : "L / R tabs", t.textDim);
        }

        // the details panel (or the quantity sheet) on the right; the grid fills the left
        // the clerk's strip along the bottom (desk: 56 high, phone: 64), the grid above it
        const qreal stripH = c.phone ? 64 : 56, stripY = H - 42 - stripH;
        const qreal detW = c.phone ? 420 : 320, detX = W - 42 - detW, detY = c.phone ? 166 : 150, detH = c.phone ? 336 : 312;
        const qreal gridX = 46, gridY = c.phone ? 178 : 154, gridR = detX - 32, gridB = stripY - 8;
        const qreal card = c.phone ? 104 : 88, cgap = c.phone ? 12 : 10;
        gridCols = std::max(1, int((gridR - gridX + cgap) / (card + cgap)));
        const int rowsShown = std::max(1, int((gridB - gridY + cgap) / (card + cgap)));
        const std::vector<Card> cards = cardsNow();
        focus = std::clamp(focus, 0, std::max(0, int(cards.size()) - 1));
        // (the view is never pulled to the focus here: only a focus that moves asks, sc.show)
        const int rows = (int(cards.size()) + gridCols - 1) / gridCols;
        h.grid = R(gridX, gridY, gridR - gridX, gridB - gridY);
        h.cardStep = c.u(card + cgap);
        sc.layout(h.cardStep, rowsShown, rows);
        sc.step();
        h.cards.clear();
        p.save();
        p.setClipRect(h.grid.adjusted(-c.u(8), -c.u(8), c.u(8), 0));   // (cards half scrolled out are cut at the grid's edge)
        for (size_t i = 0; i < cards.size(); i++)
        {
            const int row = int(i) / gridCols - sc.top(), col = int(i) % gridCols;
            if (row < 0 || row >= sc.drawCount()) continue;
            const Card& cd = cards[i];
            const QRectF r = R(gridX + col * (card + cgap), gridY + row * (card + cgap), card, card).translated(0, -sc.offsetPx());
            h.cards.push_back({int(i), r.intersected(h.grid)});
            const bool sel = int(i) == focus;
            p.save();
            if (sheet && !sel) p.setOpacity(0.55);
            MenuStyle::Tile(p, c, r, c.u(12), t, cd.enabled, sel);
            const qreal ic = c.phone ? 44 : 38;
            drawItemIcon(p, host, cd.item, QRectF(r.center().x() - c.u(ic / 2), r.top() + c.u(c.phone ? 10 : 8), c.u(ic), c.u(ic)));
            if (cd.have > 0 && !dealer)
            {
                Font(p, c, 11);
                Text(p, QRectF(r.left(), r.top() + c.u(4), r.width() - c.u(7), c.u(14)), Qt::AlignRight | Qt::AlignVCenter,
                     QString("×%1").arg(cd.have), t.textDim);
            }
            Font(p, c, c.phone ? 13 : 11);
            Text(p, QRectF(r.left() + c.u(3), r.bottom() - c.u(c.phone ? 44 : 38), r.width() - c.u(6), c.u(18)), Qt::AlignCenter,
                 fitText(p, infoName(cd.item), r.width() - c.u(6)), cd.enabled ? t.text : t.textDim);
            const bool cantAfford = !selling && data.money < cd.price;
            Text(p, QRectF(r.left(), r.bottom() - c.u(c.phone ? 24 : 21), r.width(), c.u(16)), Qt::AlignCenter,
                 cd.enabled ? Money(cd.price) : QString("—"), cantAfford ? Duo::Pink : Duo::Amber);
            // tags: NEW (none in the Bag), TODAY ONLY (the dealer: not back in the next 7 days)
            if (!selling && !dealer && cd.have == 0) tag(p, c, QPointF(r.right() - c.u(30), r.top()), "NEW", Duo::Green);
            if (dealer && backInDays(cd.item) == 0) tag(p, c, QPointF(r.left() + c.u(34), r.top()), "TODAY", Duo::Amber);
            p.restore();
        }
        p.restore();
        if (cards.empty())
        {
            Font(p, c, 15);
            Text(p, h.grid, Qt::AlignCenter, selling ? "Nothing in this pocket." : "Nothing here.", t.textDim);
        }
        if (rows > rowsShown)   // a thin scroll bar right of the grid
        {
            const QRectF bar = R(gridR + 8, gridY, 4, gridB - gridY);
            h.bar = bar.adjusted(-c.u(12), 0, c.u(14), 0);   // (grab it: wider than it's drawn)
            p.fillRect(bar, t.frame);
            p.fillRect(sc.thumb(bar, c.u(16)), t.you);
        }
        if (padShown && !cards.empty() && !sheet)
            for (const auto& [i, r] : h.cards) if (i == focus) MenuStyle::Focus(p, c, r, c.u(12), t);

        // the clerk's line
        const QRectF strip = R(46, stripY, detX - 16 - 46, stripH);
        QPainterPath sp;
        sp.addRoundedRect(strip, c.u(14), c.u(14));
        p.fillPath(sp, t.surfaceRaised);
        Font(p, c, c.phone ? 17 : 15);
        Text(p, strip.adjusted(c.u(16), c.u(6), -c.u(16), -c.u(6)), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
             flash.isEmpty() ? clerk : flash, flash.isEmpty() || !flashBad ? t.text : Duo::Pink);

        // Close (desk: bottom right, with the hint; phone: the top's ✕)
        if (!c.phone)
        {
            h.close = R(W - 40 - 124, H - 20 - 72, 124, 52);
            MenuStyle::Flat(p, c, h.close, c.u(14), t);
            keyChip(p, c, QPointF(h.close.left() + c.u(30), h.close.center().y()), "B", t.surface, t.text);
            Font(p, c, 18);
            Text(p, h.close.adjusted(c.u(46), 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, "Close", t.text);
            Font(p, c, 12);
            Text(p, R(W - 40 - 124 - 220, H - 20 - 72, 210, 52), Qt::AlignRight | Qt::AlignVCenter,
                 sheet ? "↑↓ 1 · ←→ 10" : selling ? "A sell · B close" : "A buy · B close", t.textDim);
        }

        const QRectF det = R(detX, detY, detW, detH);
        if (cards.empty() || focus >= int(cards.size())) { h.action = QRectF(); return; }
        const Card& cd = cards[focus];
        const ItemInfo* ii = infoOf(cd.item);
        if (!sheet)
        {
            QPainterPath dp;
            dp.addRoundedRect(det, c.u(16), c.u(16));
            p.fillPath(dp, t.surface);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(dp);
            const QRectF big = R(detX + 18, detY + 18, 72, 72);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.setBrush(t.surfaceRaised);
            p.drawEllipse(big);
            drawItemIcon(p, host, cd.item, big.adjusted(c.u(4), c.u(4), -c.u(4), -c.u(4)));
            Font(p, c, c.phone ? 22 : 20);
            Text(p, R(detX + 104, detY + 20, detW - 118, 30), Qt::AlignLeft | Qt::AlignVCenter, infoName(cd.item), t.text);
            Font(p, c, c.phone ? 17 : 15);
            const QString priceLine = selling ? Money(cd.price) + " each" : Money(cd.price);
            Text(p, R(detX + 104, detY + 50, detW - 118, 22), Qt::AlignLeft | Qt::AlignVCenter, cd.enabled ? priceLine : QString("Can't be sold"),
                 !selling && data.money < cd.price ? Duo::Pink : Duo::Amber);
            Font(p, c, 11);
            if (dealer)
            {
                const int back = backInDays(cd.item);
                if (back == 0) tag(p, c, QPointF(ShopArea(c).left() + c.u(detX + 104 + 42), ShopArea(c).top() + c.u(detY + 76)), "TODAY ONLY", Duo::Amber);
                else Text(p, R(detX + 104, detY + 72, detW - 118, 18), Qt::AlignLeft | Qt::AlignVCenter,
                          QString("BACK IN %1 DAY%2").arg(back).arg(back == 1 ? "" : "S"), t.textDim);
            }
            else Text(p, R(detX + 104, detY + 72, detW - 118, 18), Qt::AlignLeft | Qt::AlignVCenter,
                      QString(selling ? "YOU HAVE ×%1" : "IN BAG ×%1").arg(cd.have), t.textDim);
            Font(p, c, c.phone ? 16 : 14);
            Text(p, R(detX + 18, detY + 104, detW - 36, c.phone ? 110 : 120), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                 ii ? ii->desc : QString(), t.text);
            if (dealer)
            {
                const int back = backInDays(cd.item);
                const QDate when = dealerDate().addDays(back);
                Font(p, c, 11);
                Text(p, R(detX + 18, detY + 214, detW - 36, 18), Qt::AlignLeft | Qt::AlignVCenter,
                     back ? "BACK IN STOCK: " + when.toString("dddd").toUpper() : QString("BACK IN STOCK: NOT IN THE NEXT 7 DAYS"), t.textDim);
            }
            h.action = R(detX + 18, detY + detH - 18 - (c.phone ? 60 : 56), detW - 36, c.phone ? 60 : 56);
            bigButton(p, c, h.action, t, selling ? 1 : 0, "", false, 0);
            keyChip(p, c, QPointF(h.action.center().x() - c.u(32), h.action.center().y()), "A", chipOn(t), t.text);
            Font(p, c, c.phone ? 24 : 22);
            Text(p, h.action.adjusted(c.phone ? 0 : c.u(20), 0, 0, 0), Qt::AlignCenter, selling ? "Sell" : "Buy", t.onAccent);
            h.sheet = h.sheetOk = h.sheetBack = h.minus = h.plus = QRectF();
            return;
        }
        // the quantity sheet: raised over the details
        h.action = QRectF();
        const qreal sx = detX - 8, sy = detY - 8, sw = detW + 16, sh = detH + 16;
        const QRectF sr = R(sx, sy, sw, sh);
        h.sheet = sr;
        for (int i = 4; i >= 1; i--)
        {
            QPainterPath shp;
            const qreal g = c.u(4.0 * i);
            shp.addRoundedRect(sr.adjusted(-g, -g * 0.5, g, g), c.u(18) + g, c.u(18) + g);
            p.fillPath(shp, QColor(0, 0, 0, 22));   // (the sheet's shadow)
        }
        QPainterPath shp;
        shp.addRoundedRect(sr, c.u(18), c.u(18));
        p.fillPath(shp, t.surfaceRaised);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(shp);
        const int max = maxQty(cards);
        setQty(qty, max);
        const u32 total = cd.price * u32(qty);
        Font(p, c, c.phone ? 22 : 20);
        Text(p, R(sx + 20, sy + 18, sw - 40, 32), Qt::AlignLeft | Qt::AlignVCenter, infoName(cd.item), t.text);
        Font(p, c, 15);
        Text(p, R(sx + 20, sy + 18, sw - 40, 32), Qt::AlignRight | Qt::AlignVCenter, Money(cd.price) + " each", Duo::Amber);
        Font(p, c, 11);
        Text(p, R(sx + 20, sy + 56, 200, 16), Qt::AlignLeft | Qt::AlignVCenter, selling ? "HOW MANY TO SELL?" : "HOW MANY?", t.textDim);
        const qreal bs = c.phone ? 64 : 56;
        h.minus = R(sx + 20, sy + 78, bs, bs);
        h.plus = R(sx + 20 + bs + 92, sy + 78, bs, bs);
        MenuStyle::Tile(p, c, h.minus, c.u(14), t, qty > 1, false);
        MenuStyle::Tile(p, c, h.plus, c.u(14), t, qty < max, false);
        if (padShown || true) MenuStyle::Focus(p, c, sheetFocus ? h.plus : h.minus, c.u(14), t);
        p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(3)), Qt::SolidLine, Qt::RoundCap));
        const QPointF mc = h.minus.center(), pc = h.plus.center();
        const qreal arm = c.u(9);
        p.drawLine(QPointF(mc.x() - arm, mc.y()), QPointF(mc.x() + arm, mc.y()));
        p.drawLine(QPointF(pc.x() - arm, pc.y()), QPointF(pc.x() + arm, pc.y()));
        p.drawLine(QPointF(pc.x(), pc.y() - arm), QPointF(pc.x(), pc.y() + arm));
        Font(p, c, 30);
        Text(p, QRectF(h.minus.right(), h.minus.top(), h.plus.left() - h.minus.right(), h.minus.height()), Qt::AlignCenter, QString::number(qty), t.text);
        Font(p, c, 12);
        Text(p, R(sx + 20, sy + 78, sw - 40, bs), Qt::AlignRight | Qt::AlignVCenter, QString("MAX %1").arg(max), t.textDim);
        // the sums
        qreal ry = sy + 78 + bs + 18;
        auto row = [&](const QString& l, const QString& v, const QColor& vc) {
            Font(p, c, 15);
            Text(p, R(sx + 20, ry, sw - 40, 26), Qt::AlignLeft | Qt::AlignVCenter, l, t.textDim);
            Text(p, R(sx + 20, ry, sw - 40, 26), Qt::AlignRight | Qt::AlignVCenter, v, vc);
            ry += 28;
        };
        row(selling ? "You get" : "Total", Money(total), Duo::Amber);
        row("Money after", Money(selling ? std::min<u32>(999999, data.money + total) : (data.money >= total ? data.money - total : 0)), t.text);
        if (!selling && cd.item == ItemPokeBall)
            row("Bonus", qty >= 10 ? QString("+1 Premier Ball") : QString("Buy 10 for a Premier Ball"), qty >= 10 ? Duo::Pink : t.textDim);
        // Buy N / Back
        const qreal bh = c.phone ? 60 : 52;
        h.sheetOk = R(sx + 20, sy + sh - 20 - bh, (sw - 40) * 0.6, bh);
        h.sheetBack = R(sx + 20 + (sw - 40) * 0.6 + 10, sy + sh - 20 - bh, (sw - 40) * 0.4 - 10, bh);
        bigButton(p, c, h.sheetOk, t, selling ? 1 : 0, "", false, 0);
        keyChip(p, c, QPointF(h.sheetOk.left() + c.u(36), h.sheetOk.center().y()), "A", chipOn(t), t.text);
        Font(p, c, c.phone ? 22 : 20);
        Text(p, h.sheetOk.adjusted(c.phone ? 0 : c.u(30), 0, 0, 0), Qt::AlignCenter, QString(selling ? "Sell %1" : "Buy %1").arg(qty), t.onAccent);
        MenuStyle::Flat(p, c, h.sheetBack, c.u(14), t);
        keyChip(p, c, QPointF(h.sheetBack.left() + c.u(24), h.sheetBack.center().y()), "B", t.surface, t.text);
        Font(p, c, c.phone ? 20 : 18);
        Text(p, h.sheetBack.adjusted(c.phone ? 0 : c.u(30), 0, 0, 0), Qt::AlignCenter, "Back", t.text);
    }

    void tag(QPainter& p, const Canvas& c, QPointF topCentre, const QString& s, const QColor& fill)
    {
        Font(p, c, 11);
        const qreal w = QFontMetricsF(p.font()).horizontalAdvance(s) + c.u(14), hh = c.u(18);
        const QRectF r(topCentre.x() - w / 2, topCentre.y() - hh / 2, w, hh);
        QPainterPath path;
        path.addRoundedRect(r, c.u(9), c.u(9));
        p.fillPath(path, fill);
        Text(p, r, Qt::AlignCenter, s, Duo::Edge);
    }
    static QColor mixColour(const QColor& a, const QColor& b, qreal k)
    {
        return QColor::fromRgbF(a.redF() * k + b.redF() * (1 - k), a.greenF() * k + b.greenF() * (1 - k), a.blueF() * k + b.blueF() * (1 - k));
    }
    // a key chip on a filled button: the page's surface, see-through
    static QColor chipOn(const Theme& t) { QColor c = t.surface; c.setAlphaF(0.35); return c; }
    static QString fitText(QPainter& p, const QString& s, qreal w)
    {
        return QFontMetricsF(p.font()).elidedText(s, Qt::ElideRight, w);
    }
    static QJsonArray rectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }

    Data data;
    // the page
    bool wantSell = false, selling = false, visited = false;
    int menuFocus = 0, tab = 0, focus = 0, gridCols = 6;
    MenuScroll sc;   // the grid's scroll (rows)
    bool sheet = false, padShown = false, flashBad = false;
    int qty = 1, sheetFocus = 1, refusals = 0;
    QString clerk, flash;
    Hits hits;
    // facts
    bool infoLoaded = false;
    std::map<int, ItemInfo> info;
    std::map<int, QString> places;
    std::map<int, QImage> icons;   // GUI thread
    const u8* scheduleRom = nullptr;
    std::vector<u16> schedule[32];   // the dealer's list for each day of the month (1-31)
};

DUO_MENU_SCREEN(ScreenShop, "shop", MenuShop);
