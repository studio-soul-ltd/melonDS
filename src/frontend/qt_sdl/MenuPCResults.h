/*
    Duotone: the store's Search, its results page and its Move-to window (GPL-3.0, same as melonDS;
    docs/POCKET_DIMENSION.md decisions 5, 6). Search on a grid that lists (PcGrid::Search::List:
    the store) opens the results page in place of the filters over the grid:

      the list   every stored Pokemon the filters match (all of them with none set), Place by Place
                 in the order shown, one row each: icon, name, level, its Place, and To party / Move
                 / Release; a tap on the row itself opens its details;
      buttons    ▲ ▼ (a list longer than the window), Clear (filters set), Filters (the Search
                 window, back here on "Show them"), Done;
      Move to    one button per Place with its count; the Place it is in, and a full one, can't be
                 picked.

    PcResults owns what is only this window's: its rows as painted (the keys the tapped rects mean),
    its scroll and list rect, and the rows the filters keep (kept until the store or the filters
    change). The page (MenuPC.cpp) keeps the filters (the Search window is the grids' both), opens
    and closes the windows, and carries out what a tap asks for (Ask): the moves and the Release
    window are the page's own.
*/
#ifndef MENUPCRESULTS_H
#define MENUPCRESULTS_H

#include <QPainter>
#include <QRectF>
#include <QString>
#include <functional>
#include <utility>
#include <vector>

#include "MenuPCGame.h"
#include "MenuScroll.h"
#include "MenuScreens.h"

namespace PcPage
{
class StoreGrid;

class PcResults
{
public:
    explicit PcResults(const StoreGrid& store) : store(store) {}

    // The windows' button ids (the page adds its own base for its hit list): the bottom row, the
    // Move-to Places (PlaceIds + Place), the rows (RowIds + row * RowStride + Row*)
    enum : int { Done = 1, Clear = 3, Filters = 4, Up = 5, Down = 6, PlaceIds = 800, RowIds = 1000 };
    enum Row : int { RowTap = 0, RowParty, RowMove, RowRelease, RowStride };

    // What a tap / A on a window asked for (the page does it): on a row's Pokemon (`key`), or the
    // Place picked in Move to (`place`)
    struct Ask
    {
        enum class Kind { None, Done, Clear, Filters, Party, Move, Release, Details, MoveTo };
        Kind kind = Kind::None;
        int key = -1, place = -1;
    };

    // The filters as the page has them: `match` takes a Pokemon; `key` names the filters (the rows
    // are worked out again only when it or the store changes)
    using Match = std::function<bool(const Mon&)>;
    const std::vector<int>& rows(const Match& match, const QString& key) const;

    // How a window is painted: the page's own focus and hit list (no hit for a button that can't
    // be used: it can't be tapped or reached with the pad)
    struct Paint
    {
        QPainter& p;
        const MenuStyle::Canvas& c;
        const MenuStyle::Theme& t;
        QRectF in;                                       // the window's inside
        qreal buttonH;                                   // the bottom row's height
        bool keep;                                       // a live paint (its rects are the taps')
        std::function<bool(int)> focused;                // the pad's focus is on this id
        std::function<void(int, const QRectF&)> hit;     // record a tappable rect (keep only)
    };
    // The list (title, filters line, rows). `filters`: the filters in words (empty: none);
    // `toParty`: the first row button's words (the left column: the party, or the Battle Box)
    void paintList(Paint& w, const std::vector<int>& found, const QString& filters, const QString& toParty);
    // The bottom row's buttons (id, words)
    std::vector<std::pair<int, QString>> buttons(bool filtersSet) const;
    // Move to, for the stored Pokemon `key`
    void paintMoveTo(Paint& w, int key);

    // A tap / A on the list window, or on Move to (▲ ▼ scroll here: Kind::None)
    Ask hitList(int id);
    Ask hitMoveTo(int id) const;
    // Move to's rule: a Place with room that isn't the one `key` is in
    bool canTake(int key, int place) const;

    // Opened fresh (Search): the top of the list
    void open() { scroll_.reset(); }
    // The focus on the list kept on a row that is there (a row's window closed, a step ended: its
    // row gone, the same button on the row now in its place, the last row, or Filters when none is left)
    int focusBack(int focus, int count) const;
    // the row a focus id is on (-1: not a row)
    static int rowOf(int focus) { return focus >= RowIds ? (focus - RowIds) / RowStride : -1; }

    MenuScroll& scroll() { return scroll_; }
    const MenuScroll& scroll() const { return scroll_; }
    const QRectF& listRect() const { return list; }

private:
    const StoreGrid& store;
    MenuScroll scroll_;
    QRectF list;                    // the list's rect as painted last (the scroll's drag area)
    std::vector<int> shown;         // the rows as painted live (keys): what the kept rects mean
    // the rows kept (rows()): for this store view and these filters
    mutable std::vector<int> found;
    mutable QString foundKey;
    mutable int foundView = -1;
};
}  // namespace PcPage

#endif
