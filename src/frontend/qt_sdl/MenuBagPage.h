/*
    Duotone: the Bag, its page's class (GPL-3.0, same as melonDS). One class with its data, input and
    state in MenuBag.cpp (what the page is and does: its head) and today's look in MenuBagPaint.cpp.
    paint() is the one way into a look. This header is these files' alone.
*/
#pragma once

#include "MenuScreens.h"

#include <QImage>
#include <array>
#include <vector>

#include "GameBag.h"
#include "GameData.h"
#include "MenuScroll.h"
#include "PanelStyle.h"

// the Bag page's own names (only its files include this header)
namespace BagScreen
{
using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using GameBag::ItemFacts;

// our tabs: the game's five pockets (GameBag.h's numbers), then the Free Space and the Materials
const int PocketCount = 7, FreeSpace = 5, PocketTMs = GameBag::PocketTMs, PocketKey = GameBag::PocketKey, Materials = 6;
inline const char* PocketNames[PocketCount] = {"Items", "Medicine", "TMs & HMs", "Berries", "Key Items", "Free Space", "Materials"};
inline const char* PocketKeys[PocketCount] = {"items", "medicine", "tms", "berries", "key", "free", "materials"};

// What doesn't change while a ROM runs: the items' data (GameBag::Items: every screen's) and the
// bag's own text (the ROM in memory). Names, descriptions and pictures come from the game data
// reader (GameData.h).
struct BagDb
{
    const u8* rom = nullptr;
    std::vector<std::vector<u16>> bagText;        // system text 6, as units (expand fills its codes)
    std::vector<std::array<u8, 13>> tmCompat;     // per species: bit n = TM index n
    QImage catIcons[3];

    void loadRom(const u8* r, u32 len);

    static const ItemFacts& fact(int item) { return GameBag::Items().fact(item); }
    static QString name(int item)
    {
        const QString n = GameData::ItemName(item);
        return n.isEmpty() ? QString("Item %1").arg(item) : n;
    }
    // A line of the bag's text with its words filled in (0xF000, code, count, params: a word by
    // number; 0xBE00 / 0xBE01 = the text box scrolls / a new page; 0xFFFE a new line)
    QString expand(int line, const QStringList& words) const;
};
BagDb& Db();

// "Great Ball" -> "Great Balls" (the game's own plural names aren't in battle_data.tsv)
QString Plural(const QString& name, int count);

class MenuBag : public Menu
{
public:
    void cartGoes() override { Db().loadRom(nullptr, 0); }

    // ---- reading (emulator thread) -------------------------------------------------------------
    bool read(const MenuReader& r) override;
    void tick(MenuHost& h) override;
    void opened() override;

    // ---- the buttons (emulator thread) ---------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override;

    // ---- drawing (GUI thread) ------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override;
    // ---- today's look (MenuBagPaint.cpp) ----------------------------------------
    void paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep);

    // ---- touch (GUI thread) --------------------------------------------------------------------
    void press(MenuHost& h, QPointF at) override;
    void drag(MenuHost& h, QPointF, QPointF to) override;
    void wheel(MenuHost& h, int steps) override;
    bool animating() override { return scroll[pocket].moving(); }
    void lift(MenuHost& h, QPointF from, QPointF to) override;
    void lost(MenuHost& h) override { scroll[pocket].letGo(); h.redraw(); }
    bool key(MenuHost& h, int qtKey, const QString&) override;
    void refused(int why) override;

    // ---- control port --------------------------------------------------------------------------
    QJsonObject state() const override;
    QString act(MenuHost& h, const QJsonObject& a) override;

private:
    // an item of the save's bag; a material of the store's (Materials: `material` its id, `name`
    // the store's, `item` 0)
    struct Slot { int item, count, pocket, slot; bool registered, inFree; int material = -1; QString name; };
    struct Mon { int species; QString nickname; };
    struct Data
    {
        std::vector<Slot> view[PocketCount];   // what each pocket shows, in the save's order
        std::vector<Mon> party;
        u32 money = 0, results = 0;
        QString name;
        bool cycling = false, dowsing = false, keyItemsOff = false;
    };
    enum Zone { Grid, Actions };
    enum Modal { NoModal, TossCount, TossConfirm, SortMenu };
    enum Style { StNeutral, StDanger, StGrey, StFlat, StPrimary };
    enum { SortCount = 5 };
    struct Action { QString key, label; Style style; };
    struct Hits
    {
        QRectF tabs[PocketCount], close, panel, items, pageRect, modalBox;
        std::vector<std::pair<int, QRectF>> cards;
        std::vector<std::pair<QString, QRectF>> actions, modal;
        qreal rowStep = 1;
    };
    struct Layout;   // (MenuBagPaint.cpp)
    Layout layout(const Canvas& c) const;

    static bool listLayout(int pocket) { return pocket == PocketTMs || pocket == PocketKey; }
    // moving and sorting: the game's pockets (not the Free Space, not the store's Materials)
    static bool canArrange(int pocket) { return pocket != FreeSpace && pocket != Materials; }
    bool pocketShown(int p) const { return p != Materials || materialsOn; }
    int nextPocket(int dir) const;
    static QString nameOf(const Slot& s) { return s.material >= 0 ? s.name : Db().name(s.item); }
    const Slot* selected() const;
    int visibleRows(int p) const { return (listLayout(p) ? 7 + int(extraU / ((host && host->phone()) ? 56 : 52)) : (host && host->phone() ? 3 : 4) + int(extraU / ((host && host->phone()) ? 122 : 90))); }
    qreal extraU = 0;   // (the canvas's extra height, from the last paint: Canvas::extraH)
    int columns(int p) const { return listLayout(p) ? 1 : (host && host->phone() ? 4 : 5); }
    void clampCursor(int p, bool show = true);
    void setPocket(int p);
    void stepCursor(const MenuPad& p);
    void nextPage();

    // ---- what the game offers for an item (overlay 142 0x219BF58, in its order) ----------------
    bool canRegister(const Slot& s) const;
    std::vector<Action> actions() const;
    void perform(MenuHost& h, const QString& key);
    void toss(MenuHost& h);
    void modalTap(MenuHost& h, const QString& key);
    void dropMove(MenuHost& h);
    void startSort(MenuHost& h, int by);
    void sendSortMoves();
    QString sortDone(int by) const;

    // ---- a command's result (bag_screen.h BagResult) -------------------------------------------
    void takeResult(int result, int line, int item, int count);

    // ---- drawing helpers -----------------------------------------------------------------------
    QString stripText(const Slot* s) const;
    int tmIndex(int item) const;
    bool tmMove(int item, GameData::MoveInfo& out) const;
    QStringList learners(int item) const;
    void paintMaterialIcon(QPainter& p, const Theme& t, const QRectF& box);
    void paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Slot& s);
    void paintRow(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Slot& s);
    void paintY(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r);
    void paintDetails(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, const Slot* s);
    void paintButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, Style style, bool focused, bool centre = false);
    void paintModal(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, const Slot* s, Hits& hits);

    Data data;
    MenuHost* host = nullptr;            // the framework (set by the first paint / pad)
    std::vector<int> tmMoves, registrable;
    int pocket = 0, cursor[PocketCount] = {};
    MenuScroll scroll[PocketCount];   // each pocket's scroll (rows; MenuScroll.h)
    Zone zone = Grid;
    Modal modal = NoModal;
    int actionFocus = 0, tossCount = 1, moving = -1, sortFocus = 0, sortBy = 0;
    bool confirmYes = false;
    QString message;
    struct Sent { QString key; int item = 0, count = 0; } sent;
    bool resultsKnown = false;
    u32 lastResults = 0;
    int lastResult = 0, lastLine = 0;
    int leaveItem = 0, leaveKind = 0, leaveWait = 0;
    std::vector<u32> sortMoves;
    int sortWait = 0;
    bool sortLast = false;
    Hits lastHits;
    // the Materials tab (tick()): whether the store serves, its revision when last read, what it held
    bool materialsOn = false;
    int materialsRevision = -1, materialsMost = 0;   // (most: each material's, the store's)
    std::vector<Slot> materials;
};
}  // namespace BagScreen
