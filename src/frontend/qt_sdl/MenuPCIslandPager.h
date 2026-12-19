/*
    Duotone: a card's rows a page at a time (GPL-3.0, same as melonDS; Duotone docs/MENUS.md "The
    island's cards", docs/POCKET_DIMENSION.md "Built: Build's rows a page at a time").

    A card's list (Build's offers, a route's carriers, the Crate Terminal's things, …) may hold
    more rows than the card has room for: the catalog grows, the window may be a phone's. The card
    says how many rows it has room for; when the list is longer, a page shows one row fewer and
    ends with "More (a–b of n)", whose choice shows the next rows (after the last page: the
    first). So a list of any length is reached, and a card never paints more rows than its room:
    the rows' hit ids stay inside the card's range for rows.

    Which list is shown is the owner's `list` number: another list starts on its first page.
*/
#ifndef MENUPCISLANDPAGER_H
#define MENUPCISLANDPAGER_H

#include <algorithm>
#include <functional>
#include <vector>

#include <QString>

namespace PcPage
{
class RowPager
{
public:
    // The fewest rows a page holds: one of the list's and More
    static constexpr int RoomLeast = 2;

    // The rows of `all` (list number `list`) that a page with room for `room` rows shows (at least
    // RoomLeast): all of them when they fit, else one fewer from the page's first and a last row
    // made by `more(words, next)`, `next` turning the page. `Row` is the owner's row type.
    template <class Row, class More>
    std::vector<Row> page(const std::vector<Row>& all, int room, int list, More more)
    {
        if (list != shownList) first = 0;
        shownList = list;
        const int n = int(all.size());
        room = std::max(room, RoomLeast);
        if (n <= room)
        {
            first = 0;
            return all;
        }
        const int per = room - 1;
        if (first >= n) first = 0;
        std::vector<Row> out(all.begin() + first, all.begin() + std::min(n, first + per));
        const QString words = QString("More (%1–%2 of %3)").arg(first + 1).arg(first + int(out.size())).arg(n);
        out.push_back(more(words, std::function<void()>([this, per, n] { first = first + per >= n ? 0 : first + per; })));
        return out;
    }
    // back to the first page
    void reset() { first = 0; }

private:
    int first = 0;        // the first row shown
    int shownList = -1;   // the list paged last
};
}  // namespace PcPage

#endif
