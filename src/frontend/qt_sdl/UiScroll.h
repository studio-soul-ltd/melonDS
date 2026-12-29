/*
    Duotone: the sign that a page or a list scrolls, on a phone (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md, "It scrolls"; Playwright, 2026-12-27: "Make sure it's clear that it's scrollable".

    A column at the right of what scrolls: a gold arrow at its top while there is more above, one at its foot while
    there is more below, and between them the route Pokedex's yellow bar, its handle as long as the part that
    shows. The lower arrow bobs for some seconds, or until the player scrolls: then a page that is only
    looked at is painted no more. All of it is here: a page has one UiScroll for each thing on it that scrolls, and
    says how long that is.

        void opened() override { more.opened(); }
        ...
        const UiScroll::Length length{1290, qreal(view.height()), at};
        const QRect words = UiScroll::beside(page, view, length);          // what the content may use
        page.piece(...);
        more.paint(page, view, length, host.shell()->clock().nowMs(), keep);

    On a computer, or when all of it shows, there is no sign and beside() is all of `view`.
*/
#ifndef UISCROLL_H
#define UISCROLL_H

#include <QJsonObject>
#include <QRect>

#include "MenuScroll.h"
#include "UiPage.h"

class UiScroll
{
public:
    // How long the content is, how much of it shows, how far down that begins: all three in rows, or all in pixels
    struct Length
    {
        qreal all = 0, shown = 0, at = 0;
        bool over() const { return at > 0.01; }                     // there is more above
        bool under() const { return at + shown < all - 0.01; }      // ... and below
    };
    static constexpr int Bobs = 6;    // of 1.4 s
    static constexpr int Wide = 56;   // the column's width, grid pixels

    // The page comes up: the arrow bobs, Bobs times or until it is scrolled
    void opened() { *this = UiScroll(); }

    static bool shows(const UiPage& page, const Length& l) { return page.onPhone() && l.all > l.shown + 0.01; }
    // `view` without the sign's column. All of it when there is no sign
    static QRect beside(const UiPage& page, const QRect& view, const Length& l) { return view.adjusted(0, 0, shows(page, l) ? -Wide : 0, 0); }
    // A page of rows that scrolls freely is cut in the middle of one, so that it is seen to go on: how much of `room`
    // it shows, `step` a row, `first` what stands over the first. All of it if `all` fits. (A list that moves by rows
    // shows whole ones, and doesn't ask). On a computer all of it: no sign, no cut
    static int cut(const UiPage& page, int room, int all, int step, int first = 0);

    // The sign, in the last Wide pixels of `view`. nowMs: the overlay clock's; keep: what the page's paint was told
    void paint(UiPage& page, const QRect& view, const Length& l, qint64 nowMs, bool keep, UiPlace place = UiPage::Middle);

    // The bar for MenuScroll::press(): taken hold of anywhere in `felt`, the arrows' room too; the sign's handle, when
    // there is a sign, follows the finger
    MenuScroll::Bar grip(const QRectF& felt) const { return drawn ? MenuScroll::Bar(felt, bar, handle.height()) : MenuScroll::Bar(felt); }
    // ... felt in the sign's own column; nothing to take hold of when there is no sign (a page whose look on a computer has no bar)
    MenuScroll::Bar grip() const { return drawn ? grip(column) : MenuScroll::Bar(); }

    QJsonObject state() const;        // for a test: as it was last painted for the window

private:
    static constexpr int ArrowDot = 6, ArrowSide = 8 * ArrowDot, ArrowRoom = 60;
    bool known = false, scrolled = false, rests = false;   // rests: it has bobbed enough
    qint64 since = -1;                // the bob it began in
    Length first;                     // as the page came up
    bool drawn = false, bobs = false;
    Length last;
    QRectF column, bar, handle;       // window units
};

#endif
