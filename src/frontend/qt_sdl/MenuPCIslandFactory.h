/*
    Duotone: the island's factory cards (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md
    "Plan: piece 4c-2, machines and one carried chain", "Plan: the fit piece", "Plan: 4c-3b branch 1",
    "Built: More space in the Build menu").

    Machines stand on cleared land, take things in and make others; Pokemon work them (faster)
    and carry along routes between the Crates (the house and every crate, linked: one store of
    things) and the machines. The things on the island page:
      Build        the top bar's button opens this panel: how full the Crates are, and each
                   machine and crate on offer with its cost (paid from the Crates first, then the
                   Materials in the Bag: a cost line says when the Bag pays part; locked: the
                   badges it needs; too dear: dimmed); a tap on one starts placing it; after
                   them the island's upgrades not built yet (More space: "More space (+8
                   Pokemon) · 12 Stone"), built at once by a tap (duo_pocket_pc's build_upgrade;
                   the row is gone once built);
      placing      the next tap on the land puts the machine there, its middle on the tapped tile
                   (PocketIsland::CornerFor); with the pad, a marker the pad moves and A puts it
                   there, the island answering each tick whether it fits (duo_island_can_place:
                   said beside the marker). A place it doesn't fit is said and placing goes on; B
                   stops. The store checks again (the cost, the land) and says why it refused;
      a building   a building over a node (the ore piece: the Mine over an ore stone) is in Build
       over a node with the node it goes over; choosing it says to tap such a node: its card's
                   Build button builds it there (the node keeps its number, boxes, worker and
                   routes; the building runs it from then on). The node's card then shows the
                   building's upgrades (Upgrade: the next step, at once) and Take down (asked
                   first: half of it and its upgrades come back; the node stays as it was);
      the machine  a tap on a machine (no Pokemon in front) opens its card beside it: what it
       card        makes, its boxes and how far its batch is, its worker (Stop) and who could work
                   it (any Pokemon may: the store offers the best eight, those that fit first; the
                   card shows three, then More Pokemon (all eight) and Recommend, MenuPCIslandFit.h;
                   "not a good fit" for one without a star, "leaves its job" for a busy one; a tap
                   sets one working, after the "isn't a good fit" heads-up when it doesn't fit),
                   its routes (Stop on each), and its buttons, by the card's kind
                   (duo_pocket_factory's `card`, decided once): a machine's Bring (a route from the
                   house with what it takes), Send (a route with what it makes: to the house or a
                   machine that takes it), Move (placing again, the same machine), Pick up (asked
                   first: half its cost comes back); a node's Bring, Send and Build (the building
                   that fits it; never Move or Pick up: the land placed it); a node with a
                   building's Bring, Send, Upgrade, Take down. Bring and Send ask which thing
                   (when it takes or makes more than one; a group input is "Apricorn (any)"),
                   where from (Bring: the house or a crate, once there are crates) or where to
                   (Send: the house, a crate, or a machine that takes it), then who carries (the
                   best carriers, as the store ranks them);
      the Crate    (4c-3b) a tap on the house opens it; a crate's card is one too, with its
       Terminal    routes, Move and Pick up (asked first: half its cost comes back, what it holds
                   goes to the other Crates): "n of m kinds", the Crates' things as one list (a
                   tap takes some out), Collect all and Put in (branch 2: their pages are
                   CratePages', MenuPCIslandCrates.h);
      a plant's    (4c-3b) an Apricorn tree or a berry bush the land placed: its ripe fruit and
       card        how fast it ripens (its Place's Grow helpers), who picks it (its Place's free
                   Pokemon; the types that pick it faster). Nobody works it; no buttons.
    The facts come from the store (MenuHost::storeFactory: duo_pocket_factory), asked when a card
    opens, when the store changes and every RefreshTicks while one is open (the bar moves). The
    changes go through PcView::factory (PcStore::FactoryOrder: a store step; a Pokemon sent to a
    job is on its way till the step is done). Every list of rows (Build's offers, the route pages,
    the fit pages, the Crate Terminal's) shows as many rows as the card has room for in the window
    (at most RowsMax), a page at a time past that with More last (MenuPCIslandPager.h).
*/
#ifndef MENUPCISLANDFACTORY_H
#define MENUPCISLANDFACTORY_H

#include <functional>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QPainter>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QStringList>
#include <QString>

#include "IslandView.h"
#include "MenuPCIslandCard.h"
#include "MenuPCIslandCrates.h"
#include "MenuPCIslandFit.h"
#include "MenuPCIslandPager.h"
#include "MenuScreens.h"

namespace PcPage
{
class PcView;

class FactoryCards final : public IslandCard
{
public:
    // its hit ids, among the island's (MenuPCIsland.h): the panel (its gaps: nothing behind is
    // tapped), the machine card's buttons, the rows (the offers, the workers, the destinations,
    // the carriers: what the page shows), each route's Stop
    // (the Crate Terminal's buttons after the route stops, 4c-3b: CratePages::Button's, in its
    // order from CollectAll; its Back is No)
    enum : int { Panel = 40, Stop = 41, Bring = 42, Send = 43, Move = 44, PickUp = 45, Yes = 46, No = 47, MoreRoutes = 48,
                 Rows = 50, BuildOn = 58, Upgrade = 59, TakeDown = 60, RouteStops = 61, CollectAll = 65, PutIn = 66,
                 CrateLess10 = 67, CrateLess = 68, CrateMore = 69, CrateMore10 = 70, CrateConfirm = 71 };
    // the rows a page shows at most, the routes (a list longer than the card's room is shown a
    // page at a time, More last: RowPager, so neither takes more ids than these; the routes'
    // More is MoreRoutes)
    static constexpr int RowsMax = 8, RoutesMax = 4;
    static_assert(Rows + RowsMax <= BuildOn && TakeDown < RouteStops, "the rows' hit ids end before the buttons'");
    static_assert(RouteStops + RoutesMax <= CollectAll, "the route stops end before the terminal's buttons");
    bool owns(int id) const override { return id >= Panel && id <= CrateConfirm; }
    int panel() const override { return Panel; }

    // a card is shown (Build's panel, or a machine's)
    bool open() const override { return shows != Shows::Nothing; }
    // the machine whose card is shown, a crate's Crate Terminal too (-1: none)
    qint64 machineShown() const { return cardId(); }
    // a machine is being placed: its footprint (tiles, as turned; empty: none), the one moved
    // (its id; -1: a new one), its name
    bool placing() const { return place.kind >= 0; }
    QSize placingSize() const { return placing() ? place.size : QSize(); }
    qint64 placingMoved() const { return place.moved; }
    const QString& placingName() const { return place.name; }

    // Build's panel (below its button: `buildButton` as paint() is given it); a machine's card
    // (a crate's: its Crate Terminal, once the store says it is a crate), or the house's Crate
    // Terminal, beside `at` (the page's pixels: where it was tapped). Each stops placing.
    void openBuild();
    void openMachine(qint64 id, QPointF at);
    void openTerminal(QPointF at);
    // a tap on a machine (openMachine) or the house (openTerminal)
    bool openOn(const PocketIsland::Under& under, QPointF at, PcView& view) override;
    void close() override
    {
        shows = Shows::Nothing;
        machine = -1;
        crate.reset();
        page = Page::Main;
        draft = {};
        info = {};
        askedRevision = -2;
        rowsPainted.clear();
        pager.reset();
        routesPainted = {};
        routePager.reset();
        fit.close();
        terminal.close();
    }
    void stopPlacing() { place = {}; }
    // B: a page back (the fit pages: to the page they came from; the others: to the machine
    // card's main page), else closed
    Went back() override;
    // once a tick: the store asked again when a card opened or placing began, the store changed
    // (`storeRevision`), or every RefreshTicks; a machine's card closes once the machine has gone
    void tick(const Tick& k) override;
    // a tap (or A) on one of its ids (press's Placing: the pad's focus lets go)
    Then act(int id, bool byPad, PcView& view) override;
    // the machine being placed put where `under` (the island's answer for a tap or the pad's
    // marker) says, when it fits there (placing ends); else why not said (placing goes on)
    void placeAt(const PocketIsland::Under& under, PcView& view);
    // the words for where the placed machine would stand ("The Sawmill fits here"; empty: not asked)
    QString fitWords(const PocketIsland::Under& under) const;

    // the card over the island, kept inside `clear` (the picture above the strip) and `safe` (the
    // controls' area; Build's panel below the Build button, as this paint draws it)
    void paint(const Paint& k) override;

    // the control port: {shows ("build" / "machine" / "terminal"), page ("main" / "workers" /
    // "want" / "from" / "where" / "carrier" / "pick_up" / "take_down"), fit (FitPages::state;
    // null: not shown), terminal (the Crate Terminal's CratePages::state; null: not shown),
    // machine (machineShown), placing ({kind, size [w, d], moved} or null),
    // materials and crates (duo_pocket_factory's), facts (that machine's, as duo_pocket_factory
    // says it; null: none), rows [{hit, label, enabled, rect}],
    // buttons [{hit, label, enabled, rect}], lines [the card's text as painted], rect} (shows null
    // when closed)
    QJsonObject state(const PcView& view) const;
    // the island's state's `factory`: state()
    void stateInto(QJsonObject& into, const PcView& view) const override { into["factory"] = state(view); }

private:
    // What press() or a row's choice did: nothing, something (the card stays or closes as it
    // says), or placing began (act() turns that into the island's Then::Is::Placing)
    enum class Acted { Nothing, Done, Placing };
    // a tap (or A) on one of its ids, what it did
    Acted press(int id, PcView& view);
    // Machine: a machine's card (a machine, a node, a node with a building, a plant:
    // duo_pocket_factory's `card`), `machine`'s; Terminal: the Crate Terminal, the house's
    // (`crate` none) or a crate's (its card: Move and Pick up too). One state each (review of
    // 4c-3b branch 1, finding 11).
    enum class Shows { Nothing, Build, Machine, Terminal };
    // the machine card's pages: its facts and the offer (More Pokemon and the fit pages are
    // FitPages'); which thing, where from (Bring), where to (Send), who carries; Pick up asked;
    // Take down asked (a building over a node)
    enum class Page { Main, Want, From, Where, Carrier, PickUp, TakeDown };
    // a route being made (Bring, Send): its ends ("house", a machine's id or {"crate": id};
    // undefined: not chosen yet), what it carries (duo_pocket_factory's packed `want`; -1: not
    // chosen yet), whether it is a Send
    struct Draft
    {
        QJsonValue from = QJsonValue(QJsonValue::Undefined), to = QJsonValue(QJsonValue::Undefined);
        int want = -1;
        bool send = false;
    };
    // a machine being placed: its kind (-1: none), footprint, name, the one moved and its turn
    struct Placing
    {
        int kind = -1;
        QSize size;
        QString name;
        qint64 moved = -1;
        int turn = 0;
    };
    // a row of the shown page: its words, whether it can be chosen, and what choosing does
    struct Row
    {
        QString label;
        bool enabled = true;
        std::function<Acted(PcView&)> choose;
    };

    // the machine whose facts the card shows: a machine card's, a crate's Crate Terminal's (-1:
    // none); its facts (duo_pocket_factory's machine; empty: none)
    qint64 cardId() const;
    QJsonObject machineInfo() const;
    // what the card's machine offers (FitPages), and setting one of its Pokemon working
    FitPages::Offer offer() const;
    FitPages::SetWorking setWorking() const;
    // the card's routes (to its machine or from it; the house's Crate Terminal: to the house or
    // from it), all of them; the page of them shown (RoutesMax at most, More last)
    std::vector<QJsonObject> routesOf() const;
    struct MoreRow
    {
        QString words;                   // "More (a–b of n)"
        std::function<void()> next;      // the next page
    };
    struct Routes
    {
        std::vector<QJsonObject> rows;   // the routes shown (their Stop: RouteStops + i)
        std::optional<MoreRow> more;     // MoreRoutes (none: all of them shown)
    };
    Routes routesPage();
    // the Crates' ends a Bring may start at (From) or a Send may end at (Where): the house, then
    // each crate (nearest the card's machine first), with their words
    std::vector<std::pair<QJsonValue, QString>> crateEnds() const;
    // the rows of the page shown, all of them (as the store last said things), the page's line
    // above them; which list they are (the card's page, the fit pages', the terminal's: RowPager,
    // another list starts on its first page); the rows a page with room for `room` shows (More
    // last when there are more)
    std::vector<Row> rows(const PcView& view);
    // Build's rows: the machines on offer (a tap starts placing one; a building's says to tap its
    // node), then the island's upgrades not built yet (a tap builds one)
    std::vector<Row> buildRows();
    using ListKey = std::tuple<Shows, Page, int, int>;
    ListKey list() const;
    std::vector<Row> pageOf(const PcView& view, int room);
    QString rowsTitle() const;
    // the route draft's next page (or the carrier's, once the ends and the thing are known)
    void nextDraftPage();
    // the card's insides from the top of `in` with the page of rows `rs` and of routes `routes`
    // (paint() pages each once), painted when `p` is set (else only measured: the card's height);
    // returns the y below them. Its body is one part for each card (Build's, the Crate
    // Terminal's, a plant's, a machine's), laid with a Pen (the .cpp's)
    qreal lay(QPainter* p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const PcView& view, QRectF in, int focusedId,
              bool keep, const Tappable& tappable, const std::vector<Row>& rs, const Routes& routes);
    struct Pen;
    void layBuild(Pen& pen) const;
    void layTerminal(Pen& pen, const PcView& view) const;
    void layPlant(Pen& pen, const PcView& view) const;
    void layMachine(Pen& pen, const PcView& view) const;

    Shows shows = Shows::Nothing;
    Page page = Page::Main;
    qint64 machine = -1;          // a machine card's machine (Shows::Machine)
    std::optional<qint64> crate;  // the Crate Terminal's crate (none: the house's)
    Draft draft;
    Placing place;
    FitPages fit;                 // the offer, More Pokemon, the heads-up, Recommend
    CratePages terminal;          // the Crate Terminal's list, Put in, the count
    QPointF anchor;               // a machine card's tap (the page's pixels)
    QJsonObject info;             // duo_pocket_factory's answer (empty: not read yet)
    int askedRevision = -2;       // the store's revision when last asked (-2: ask again)
    int ticks = 0;                // since it was last asked
    // as painted last
    QRectF shownRect;
    struct Shown
    {
        int hit;
        QString label;
        bool enabled;
        QRectF rect;
    };
    std::vector<Shown> rowsShown, buttonsShown;
    QStringList linesShown;                   // the card's lines of text as painted (state's `lines`: tests)
    std::vector<Row> rowsPainted;             // the rows as painted (a tap acts on these)
    RowPager<ListKey> pager;                  // the page of rows shown
    Routes routesPainted;                     // the routes as painted (their Stop, More)
    RowPager<qint64> routePager;              // the page of routes shown (the card's machine: cardId)
};
}  // namespace PcPage

#endif
