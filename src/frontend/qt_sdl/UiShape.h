/*
    Duotone: the shapes UiPainter draws its windows and controls from (GPL-3.0, same as melonDS). UiPainter.cpp
    uses it, and BeforeGameLook.cpp for a line round a slanted card.

    A shape = rows of the game's pixels in a rectangle, each from its first to its last column; `dot` = grid
    pixels per game pixel.
*/
#ifndef UISHAPE_H
#define UISHAPE_H

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <vector>

#include <QRect>
#include <QRegion>

#include "UiPainter.h"

class UiShape
{
public:
    // `r` with a corner cut one column a row, `cut` rows high
    static UiShape Stepped(const QRect& r, int dot, int cut)
    {
        UiShape s(r, dot);
        for (int y = 0; y < s.high(); y++)
        {
            const int in = std::max({0, cut - y, cut - (s.high() - 1 - y)});
            s.rows[y] = {in, s.wide() - 1 - in};
        }
        return s;
    }
    // `r` with the slanted card's two corners cut: top left and bottom right, a column every two rows
    static UiShape Slanted(const QRect& r, int dot)
    {
        UiShape s(r, dot);
        auto in = [](int row) { return row == 0 ? 7 : row < SlantHigh ? 6 - (row - 1) / 2 : 0; };
        for (int y = 0, last = s.high() - 1; y <= last; y++) s.rows[y] = {in(y), s.wide() - 1 - in(last - y) - (y == last ? 1 : 0)};
        return s;
    }
    static constexpr int SlantHigh = 15;
    // `r` with the speech box's two corners cut, top left and bottom right, a column a row
    static UiShape Spoken(const QRect& r, int dot)
    {
        constexpr int Cut = 8;
        UiShape s(r, dot);
        for (int y = 0, last = s.high() - 1; y <= last; y++) s.rows[y] = {std::max(0, Cut - y), s.wide() - 1 - std::max(0, Cut - (last - y))};
        return s;
    }
    // `r` with the summary's long corners: aslant, straight down, aslant again
    static UiShape Sheet(const QRect& r, int dot, UiCuts cuts)
    {
        UiShape s(r, dot);
        const std::vector<int> top = LongCorner(cuts.topRight), bottom = LongCorner(cuts.bottomLeft);
        auto in = [](const std::vector<int>& corner, int row) { return row < int(corner.size()) ? corner[row] : 0; };
        for (int y = 0; y < s.high(); y++) s.rows[y] = {in(bottom, s.high() - 1 - y), s.wide() - 1 - in(top, y)};
        return s;
    }
    // `r` with the Bag's bent ends: 4 columns in at its first row, then 3, 2 and 1
    static UiShape Bent(const QRect& r, int dot)
    {
        constexpr int In[] = {4, 3, 3, 2, 2, 2, 1, 1, 1};
        UiShape s(r, dot);
        for (int y = 0; y < s.high(); y++)
        {
            const int end = std::min(y, s.high() - 1 - y), in = end < int(std::size(In)) ? In[end] : 0;
            s.rows[y] = {in, s.wide() - 1 - in};
        }
        return s;
    }
    // The largest circle in `r`, which is as high as it is wide: every pixel whose middle lies in it
    static UiShape Round(const QRect& r, int dot)
    {
        UiShape s(r, dot);
        const int n = s.high();
        for (int y = 0; y < n; y++)
        {
            const int down = 2 * y + 1 - n;
            int in = 0;
            while ((2 * in + 1 - n) * (2 * in + 1 - n) + down * down > n * n) in++;
            s.rows[y] = {in, n - 1 - in};
        }
        return s;
    }
    // `r` running out into a point at its left, its right or both, so many pixels long; 0: a straight end, its corners cut
    static UiShape Pointed(const QRect& r, int dot, int left, int right)
    {
        UiShape s(r, dot);
        const int n = s.high();
        for (int y = 0; y < n; y++)
        {
            const double off = double(std::abs(2 * y + 1 - n)) / n;   // 0 in the middle row, nearly 1 in the first and the last
            const int corner = y == 0 || y == n - 1 ? 1 : 0;
            auto in = [&](int point) { return point ? std::max(0, int(std::ceil(point * off - 0.5))) : corner; };
            s.rows[y] = {in(left), s.wide() - 1 - in(right)};
        }
        return s;
    }
    // A cross as large as `r`, its arms `arm` wide (even when `r` is, odd when `r` is), the arms' corners cut
    static UiShape Cross(const QRect& r, int dot, int arm)
    {
        UiShape s(r, dot);
        const int last = s.high() - 1, from = (s.wide() - arm) / 2, to = from + arm - 1;
        for (int y = 0; y <= last; y++)
        {
            const bool across = y >= from && y <= to;
            const int corner = y == 0 || y == last || y == from || y == to ? 1 : 0;
            s.rows[y] = across ? Row{corner, s.wide() - 1 - corner} : Row{from + corner, to - corner};
        }
        return s;
    }
    // One of the game's pixels less all round, the slanted edges too
    UiShape smaller() const
    {
        UiShape s(at, dot);
        for (int y = 1; y + 1 < high(); y++)
            s.rows[y] = {std::max({rows[y].from + 1, rows[y - 1].from, rows[y + 1].from}), std::min({rows[y].to - 1, rows[y - 1].to, rows[y + 1].to})};
        return s;
    }
    // The same where an edge that steps keeps a line two pixels wide, as the slanted boxes have it
    UiShape thinner() const
    {
        UiShape s(at, dot);
        for (int y = 1; y + 1 < high(); y++)
            s.rows[y] = {std::max({rows[y].from, rows[y - 1].from, rows[y + 1].from}) + 1, std::min({rows[y].to, rows[y - 1].to, rows[y + 1].to}) - 1};
        return s;
    }
    // The same, but a line of it is two pixels wide where its edge steps, as the Bag's rows have it
    UiShape smallerWide() const
    {
        UiShape s = smaller();
        for (int y = 1; y + 1 < high(); y++)
            for (int beside : {y - 1, y + 1})
                if (beside > 0 && beside + 1 < high())
                    s.rows[y] = {std::max(s.rows[y].from, rows[beside].from + 1), std::min(s.rows[y].to, rows[beside].to - 1)};
        return s;
    }
    QRegion region() const
    {
        QRegion region;
        for (int y = 0; y < high(); y++)
            if (rows[y].from <= rows[y].to) region += dots(rows[y].from, y, rows[y].to - rows[y].from + 1);
        return region;
    }
    QRect dots(int column, int row, int n) const { return QRect(at.x() + column * dot, at.y() + row * dot, n * dot, dot); }
    int wide() const { return at.width() / dot; }
    int high() const { return at.height() / dot; }

    struct Row { int from = 0, to = -1; };
    std::vector<Row> rows;

private:
    UiShape(const QRect& r, int dot) : rows(std::max(0, r.height() / dot)), at(r), dot(dot) {}
    static std::vector<int> LongCorner(int cut)
    {
        std::vector<int> in;
        int left = cut;
        for (int n = qRound(cut * 0.4); n > 0; n--) in.push_back(left--);
        in.insert(in.end(), qRound(cut * 0.5), left);
        while (left > 0) in.push_back(left--);
        return in;
    }
    QRect at;
    int dot;
};

#endif
