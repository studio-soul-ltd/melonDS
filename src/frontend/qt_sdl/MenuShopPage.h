/*
    Duotone: the Poke Mart, its page's class (GPL-3.0, same as melonDS). One class with its data, input and
    state in MenuShop.cpp (what the page is and does: its head), today's look in MenuShopPaint.cpp and the new
    one in MenuShopLook.cpp, filled by MenuShopView.cpp (which one: UiLook.h). paint() is the one way into a look. This header is these files' alone.
*/
#pragma once

#include "MenuScreens.h"

#include <QDate>
#include <QJsonArray>
#include <map>
#include <vector>

#include "GameData.h"
#include "MenuFilters.h"
#include "MenuScroll.h"
#include "MenuShopLook.h"
#include "PanelStyle.h"
#include "UiLook.h"
#include "UiPrompts.h"

// the shop page's own names (only its files include this header)
namespace ShopScreen
{
using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

const u16 ItemPokeBall = 4;
const int SellPocketCount = 4;   // (MenuShop.cpp SellPockets)

// the daily dealer: shop n = day of the month + 25, Poke Mart list = n + 6 (src/events/daily_dealer.py)
const int DealerFirstShop = 26, DealerLastShop = 56, DealerFirstList = 32;
inline bool IsDealer(int shopId) { return shopId >= DealerFirstShop && shopId <= DealerLastShop; }

inline QString Money(u32 v) { return QString("₽%L1").arg(v); }
inline QString Yen(u32 v) { return "₽" + QLocale(QLocale::English).toString(v); }   // the new look's
const u32 MostMoney = 999999;

class MenuShop : public Menu
{
public:
    // ---- the game's data (emulator thread) ----
    bool read(const MenuReader& r) override;
    void opened() override;
    void pad(MenuHost& host, const MenuPad& p) override;
    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override;
    // ---- today's look (MenuShopPaint.cpp) ----------------------------------------
    void paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep);
    void press(MenuHost& host, QPointF at) override;
    void drag(MenuHost& host, QPointF, QPointF to) override;
    void wheel(MenuHost& host, int steps) override;
    bool scrollStick(MenuHost& host, float y) override;   // the new look, where there is more than shows
    bool animating() override { return data.part != PartMenu && sc.moving(); }
    void lift(MenuHost& host, QPointF from, QPointF to) override;
    void lost(MenuHost& host) override;
    bool key(MenuHost& host, int qtKey, const QString&) override;
    bool numberKey(MenuHost& host, int digit) override;
    void refused(int why) override;
    QJsonObject state() const override;
    QString act(MenuHost& host, const QJsonObject& a) override;

private:
    struct Stock { u16 item; u32 price; int index; };
    struct Data
    {
        int part = 0, kind = 0, oneAtATime = 0, lastKind = 0, shopId = 0, deals = 0, lastItem = 0, lastQty = 0, lastBonus = 0;
        int badges = 0, zone = -1;
        u32 ui = 0, bag = 0, moneyBlock = 0, money = 0, lastTotal = 0;
        QString name;
        bool rosa = false;
        std::vector<Stock> stock;
        std::map<int, int> inBag;
        std::vector<std::pair<u16, u16>> pockets[SellPocketCount];
    };
    struct Card { int item; u32 price; int have; int index; bool enabled; };
    struct Tab { QString name; int count; QString key; int icon; };   // key: in its target; icon: the item it shows in the new look
    struct Hits
    {
        QRectF menu[3], close, action, grid, bar, sheet, sheetOk, sheetBack, minus, plus;
        std::vector<QRectF> tabs;
        std::vector<std::pair<int, QRectF>> cards;
        qreal cardStep = 0;
    };

    // ---- item facts: battle_data.tsv I lines (name, description, price, battle pockets) through the
    // game data reader (GameData.h) ----
    static QString infoName(int item);
    static DuoItemFacts itemFacts(int item);

    // ---- the daily dealer's schedule (a/2/8/2 lists, a/2/8/3 entry 0 = the counts) ----
    void loadSchedule(const u8* rom, u32 len);
    QDate dealerDate() const;
    int backInDays(int item) const;

    // ---- what the page shows ----
    enum Cat { CatBalls, CatMedicine, CatBattle, CatTraining, CatOther, CatEvolution, CatCount };
    Cat categoryOf(int item) const;
    std::vector<Tab> tabList() const;
    std::vector<Card> cardsNow(bool whole = false) const;   // whole: what a filter hides too
    int maxQty(const std::vector<Card>& cards) const;
    void setQty(int v, int max) { qty = std::clamp(v, 1, std::max(1, max)); }

    int columns() const { return look ? BagShapes::Columns : std::max(1, gridCols); }
    void setTab(int t);

    // ---- what is tapped, by name: the one thing the two looks tell the rest of the page ----------------
    // "shop.menu.buy", ".sell", ".bye"; "shop.kind.<key>", "shop.pocket.<key>", "shop.item.<id>", "shop.action",
    // "shop.prev", "shop.next", "shop.close", "shop.back"; "shop.ask.plus", ".minus", ".ok", ".back", ".yes", ".no";
    // the filters' (Names); or Beside: nothing of the page's (of the question's, while there is one)
    static inline const QString Beside = "beside";
    std::vector<std::pair<QString, QRectF>> todaysTargets() const;
    QString tappedToday(QPointF from, QPointF to) const;
    QString tappedInLook(QPointF from, QPointF to);
    void tap(MenuHost& host, const QString& name);
    QRectF placeOf(const QString& name) const;   // where the look that is on last drew it
    static QString targetOf(const Card& cd) { return QString("shop.item.%1").arg(cd.item); }
    QString targetOf(const Tab& t) const { return (selling ? "shop.pocket." : "shop.kind.") + t.key; }

    // ---- the filters (MenuFilters.h; the new look's: they are its tabs while buying) -------------
    static inline const FilterNames Names = {"shop.kind.", "shop.ask."};
    MenuFilters& filtersNow() { return selling ? pocketFilters[openPocket()] : counterFilters; }
    const MenuFilters& filtersNow() const { return const_cast<MenuShop*>(this)->filtersNow(); }
    bool asksTypes() const { return look && filtersNow().asksTypes(); }
    int openPocket() const { return std::clamp(tab, 0, SellPocketCount - 1); }
    bool shows(int item) const;
    void offerFilters();
    void filterAgain(int item);          // the list as they leave it; the picked item stays picked while it is there
    int picked(const std::vector<Card>& cards) const { return focus >= 0 && focus < int(cards.size()) ? cards[focus].item : 0; }

    // ---- the new look (MenuShopLook.h) ----------------------------------------------------------
    void paintLook(QPainter& p, const Canvas& c, MenuHost& host, bool keep);
    BagRow rowOf(const Card& cd) const;
    BagAsk asked(const Card& cd) const;
    ShopView::Sums sums(const Card& cd, int most) const;
    QString said(const std::vector<Card>& cards) const;
    std::vector<UiPrompt> prompts() const;

    // ---- actions ----
    void menuChoose(MenuHost& host, int i);
    void bye(MenuHost& host, bool b);
    void leave(MenuHost& host);
    void openSheet(MenuHost& host, const std::vector<Card>& cards);
    void closeSheet(MenuHost& host);
    void agree(MenuHost& host, const std::vector<Card>& cards);   // the number is right: the new look asks once more
    bool asksSure() const { return look && sheet && sure; }
    void confirm(MenuHost& host, const std::vector<Card>& cards);
    void sendDeal(MenuHost& host, const Card& cd, int n);
    void dealDone();
    bool tells() const { return look && !dealLines.isEmpty(); }
    void nextLine(MenuHost& host) { dealLines.removeFirst(); host.redraw(); }

    // ---- drawing ----
    void paintMenu(QPainter& p, const Canvas& c, MenuHost& host, Hits& h);
    void bigButton(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, int style, const QString& label, bool focused, qreal font);
    void keyChip(QPainter& p, const Canvas& c, QPointF centre, const QString& k, const QColor& fill, const QColor& text);
    void paintPage(QPainter& p, const Canvas& c, MenuHost& host, Hits& h);
    void tag(QPainter& p, const Canvas& c, QPointF topCentre, const QString& s, const QColor& fill);
    static QJsonArray rectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }

    Data data;
    const RomArt* look = nullptr;   // the new look's parts while it is on, else null: asked once a frame (read()), the answer for all of the page
    UiTargets targets;              // the new look's, as last painted
    // the page
    bool wantSell = false, selling = false, visited = false;
    int menuFocus = 0, tab = 0, focus = 0, gridCols = 6;
    MenuScroll sc;   // the grid's scroll (rows)
    UiScroll more;   // on a phone: the sign that it scrolls
    bool sheet = false, padShown = false, flashBad = false;
    bool sure = false, yes = true;   // over the sheet, the new look's: YES or NO, and which is picked
    QStringList dealLines;           // after a deal in the new look: what the clerk has still to say, a page each. Only NEXT until then
    MenuFilters counterFilters, pocketFilters[SellPocketCount];
    std::vector<int> tmMoves;        // the game's table (GameBag::TmTable)
    int qty = 1, sheetFocus = 1, refusals = 0;
    QString clerk, flash;
    Hits hits;
    // facts
    const u8* scheduleRom = nullptr;
    std::vector<u16> schedule[32];   // the dealer's list for each day of the month (1-31)
};
}  // namespace ShopScreen
