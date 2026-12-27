/*
    Duotone: the Poke Mart, its page's class (GPL-3.0, same as melonDS). One class with its data, input and
    state in MenuShop.cpp (what the page is and does: its head) and today's look in MenuShopPaint.cpp.
    paint() is the one way into a look. This header is these files' alone.
*/
#pragma once

#include "MenuScreens.h"

#include <QDate>
#include <QJsonArray>
#include <map>
#include <vector>

#include "GameData.h"
#include "MenuScroll.h"
#include "PanelStyle.h"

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
    bool animating() override { return data.part != PartMenu && sc.moving(); }
    void lift(MenuHost& host, QPointF from, QPointF to) override;
    void lost(MenuHost& host) override { sc.letGo(); host.redraw(); }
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
    std::vector<Card> cardsNow() const;
    int maxQty(const std::vector<Card>& cards) const;
    void setQty(int v, int max) { qty = std::clamp(v, 1, std::max(1, max)); }

    // ---- actions ----
    void menuChoose(MenuHost& host, int i);
    void bye(MenuHost& host, bool b);
    void leave(MenuHost& host);
    void openSheet(MenuHost& host, const std::vector<Card>& cards);
    void confirm(MenuHost& host, const std::vector<Card>& cards);
    void sendDeal(MenuHost& host, const Card& cd, int n);
    void dealDone();

    // ---- drawing ----
    void paintMenu(QPainter& p, const Canvas& c, MenuHost& host, Hits& h);
    void bigButton(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, int style, const QString& label, bool focused, qreal font);
    void keyChip(QPainter& p, const Canvas& c, QPointF centre, const QString& k, const QColor& fill, const QColor& text);
    void paintPage(QPainter& p, const Canvas& c, MenuHost& host, Hits& h);
    void tag(QPainter& p, const Canvas& c, QPointF topCentre, const QString& s, const QColor& fill);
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
    const u8* scheduleRom = nullptr;
    std::vector<u16> schedule[32];   // the dealer's list for each day of the month (1-31)
};
}  // namespace ShopScreen
