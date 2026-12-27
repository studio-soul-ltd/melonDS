/*
    Duotone: a Pokemon's page on a phone, the summary's and the Stats page's (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md "The Summary"; Playwright, 2026-12-27: bigger than a computer's, so it scrolls, and it has
    to be clear that it does.

    The head stays, and at the foot what always has to be read; all between is one long sheet with the sign beside
    it (UiScroll.h). A page gives everything in the design's places: the head's moves up to where the window
    begins, the sheet's (from 136 down) by as much and by how far it is scrolled.

        MonPhone::Page on(p, page, {last, room, rows}, scroll, more, nowMs, keep);
        on.head(PictureKey("stats.phone.head"), [&](UiPainter& ui) { ... });
        on.foot(PictureKey("stats.phone.foot") << v.said, [&](UiPainter& ui) { ... on.bottom() ... });
        on.sheet([&] { on.piece(Left, key, draw); on.bare(FigureAt, figure, draw); });
        on.fixed("party.back", Back);
        on.felt("party.ev.row:1", RowAt(1));
*/
#ifndef MONPHONE_H
#define MONPHONE_H

#include <functional>
#include <vector>

#include "PageScroll.h"
#include "UiPage.h"
#include "UiScroll.h"

namespace MonPhone
{
using Draw = std::function<void(UiPainter&)>;
constexpr int SaidHigh = 90;               // `room` for the white box
constexpr QRect Head(34, 34, 1852, 102);
constexpr QRect HeadButton(int i) { return QRect(944 + 92 * i, 48, 84, 76); }   // i may be more than 2, to the right

struct Sheet
{
    int last = 0, foot = 0;                // where the sheet ends; what stays at the foot takes so much
    std::vector<QRect> rows;               // from the top down: the glass ends in the middle of one, so it is seen to go on
};

class Page
{
public:
    // keep: what the page's paint() was told
    Page(QPainter& p, UiPage& page, const Sheet& sheet, PageScroll& scroll, UiScroll& more, qint64 nowMs, bool keep);

    void head(PictureKey key, const Draw& draw);
    void foot(PictureKey key, const Draw& draw);       // drawn in the page's own rows, from bottom() down
    void sheet(const std::function<void()>& pieces);   // the pieces below in it; the sign comes over them
    void piece(QRect r, PictureKey key, const Draw& draw);        // on the window's ground; from its left or to its right edge it goes on to it
    void bare(const QRect& r, const PictureKey& key, const Draw& draw);

    void fixed(const QString& name, const QRect& r);   // of the head
    void felt(const QString& name, const QRect& r);    // of the sheet: where it shows, once a finger has room on what does
    void here(const QString& name, const QRect& r) { page.touch(name, r); }   // of the foot

    int bottom() const { return end; }
    QRect said() const { return QRect(56, end + 6, 1808, 80); }                  // the white box
    QRectF view() const { return page.toWindow(shown); }                         // what scrolls, window units

private:
    QPainter& p;
    UiPage& page;
    UiScroll& more;
    const int high, end;
    const QRect shown;
    const qint64 nowMs;
    const bool keep;
    UiScroll::Length length;
    int across = 0;                        // the sheet makes room for the sign
    QPointF by;
};
}

#endif
