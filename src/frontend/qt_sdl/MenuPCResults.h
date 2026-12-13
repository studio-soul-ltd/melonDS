/*
    Duotone: the store's Search, its results page and its Move-to window (GPL-3.0, same as melonDS;
    docs/POCKET_DIMENSION.md decisions 5, 6; what a window is: MenuPCWindow.h). Search on a grid
    that lists (PcGrid::Search::List: the store) opens the results page in place of the filters
    over the grid:

      the list   every stored Pokemon the filters match (all of them with none set), Place by Place
                 in the order shown, one row each: icon, name, level, its Place, and To party (To
                 Battle Box when the PC was opened as the Battle Box) / Move / Release; a tap on the
                 row itself opens its details;
      buttons    ▲ ▼ (a list longer than the window), Clear (filters set), Filters (the Search
                 window, back here on "Show them"), Done;
      Move to    one button per Place with its count; the Place it is in, and a full one, can't be
                 picked.

    ResultsWindow owns what is only the list's: its rows as painted (the keys the tapped rects
    mean), its scroll and list rect, and the rows the filters keep (kept until the store or the
    filters change). The page keeps the filters (MenuPCFilters.h: one Search window for both
    grids) and carries out what a tap asks for (Ask): the moves and the Release and Details
    windows are the page's own.
*/
#ifndef MENUPCRESULTS_H
#define MENUPCRESULTS_H

#include <QRectF>
#include <QString>
#include <functional>
#include <utility>
#include <vector>

#include "MenuPCFilters.h"
#include "MenuPCGame.h"
#include "MenuPCWindow.h"
#include "MenuScroll.h"

namespace PcPage
{
class StoreGrid;

// What a tap / A on the results page or Move to asked for (the page does it): on a row's Pokemon
// (`key`), or the Place picked in Move to (`place`)
struct ResultsAsk
{
    enum class Kind { None, Done, Clear, Filters, Party, Move, Release, Details, MoveTo };
    Kind kind = Kind::None;
    int key = -1, place = -1;
};

class ResultsWindow : public PcWindow
{
public:
    // The window's ids: the bottom row, the rows (RowIds + row * RowStride + Row*)
    enum : int { Done = 1, Clear = 3, Filters = 4, Up = 5, Down = 6, RowIds = 1000 };
    enum Row : int { RowTap = 0, RowParty, RowMove, RowRelease, RowStride };
    using Ask = ResultsAsk;

    ResultsWindow(PcView& view, const StoreGrid& store, const PcFilters& filters, const PcGame& game, std::function<void(const Ask&)> ask)
        : PcWindow(view), store(store), filters(filters), game(game), ask(std::move(ask)) {}

    // The rows: the stored Pokemon the filters take (all of them with none set), Place by Place as
    // shown; worked out again only when the store or the filters change
    const std::vector<int>& rows() const;
    // Opened fresh (Search): the top of the list
    void open() { scroll.reset(); }
    // The focus kept on a row that is there (a row's window closed, a step ended: its row gone, the
    // same button on the row now in its place, the last row, or Filters when none is left)
    int focusBack(int focus) const;
    // the row a focus id is on (-1: not a row); a row's button's id
    static int rowOf(int focus) { return focus >= RowIds ? (focus - RowIds) / RowStride : -1; }
    static int idOf(int row, Row button) { return RowIds + row * RowStride + button; }
    // the list's scroll (the control port's "results_scroller")
    const MenuScroll& scrolled() const { return scroll; }

    void paint(WinPaint& w) override;
    void hit(int id) override;
    ShownList list(int focus) override { return {&scroll, listRect, rowOf(focus)}; }

private:
    const StoreGrid& store;
    const PcFilters& filters;
    const PcGame& game;
    std::function<void(const Ask&)> ask;
    MenuScroll scroll;
    QRectF listRect;                // the list's rect as painted last (the scroll's drag area)
    std::vector<int> shown;         // the rows as painted live (keys): what the kept rects mean
    // the rows kept (rows()): for this store view and these filters
    mutable std::vector<int> found;
    mutable QString foundKey;
    mutable int foundView = -1;
};

class MoveToWindow : public PcWindow
{
public:
    enum : int { Back = 1, PlaceIds = 800 };
    MoveToWindow(PcView& view, const StoreGrid& store, std::function<void(const ResultsAsk&)> ask)
        : PcWindow(view), store(store), ask(std::move(ask)) {}
    // Move to's rule: a Place with room that isn't the one `key` is in
    bool canTake(int key, int place) const;
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void hit(int id) override;

private:
    const StoreGrid& store;
    std::function<void(const ResultsAsk&)> ask;
};
}  // namespace PcPage

#endif
