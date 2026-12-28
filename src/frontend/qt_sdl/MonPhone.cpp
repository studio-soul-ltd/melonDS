/*
    Duotone: a Pokemon's page on a phone (GPL-3.0, same as melonDS; what it is for: MonPhone.h)
*/
#include "MonPhone.h"

#include <algorithm>

#include "MonShapes.h"

namespace
{
constexpr int Up = 18, Under = Up + 100, Rim = 26, Frame = 8;   // the window starts so much higher than the design's; the head's end; what the window's rim takes at the foot; its frame
constexpr int From = 136;                            // where the design's sheet begins
constexpr int SignRoom = 22;

// What of `room` the sheet shows: to the middle of the last row that has as much (UiScroll::cut)
int Seen(const UiPage& page, const MonPhone::Sheet& sheet, int room)
{
    int seen = room;
    for (const QRect& row : sheet.rows)
        if (row.y() - From + row.height() / 2 <= room) seen = UiScroll::cut(page, room, sheet.last - From, row.height(), row.y() - From);
    return seen;
}
}

MonPhone::Page::Page(QPainter& p, UiPage& page, const Sheet& sheet, PageScroll& scroll, UiScroll& more, qint64 nowMs, bool keep)
    : p(p), page(page), more(more), high(page.high()), end(high - Rim - sheet.foot), shown(36, Under, 1848, Seen(page, sheet, end - Under)), nowMs(nowMs), keep(keep)
{
    const int all = sheet.last - From;
    if (keep) { scroll.layout(page.unit(), all, shown.height()); scroll.step(nowMs); }
    length = {qreal(all), qreal(shown.height()), std::min<qreal>(scroll.at(), std::max(0, all - shown.height()))};
    if (UiScroll::shows(page, length)) across = -SignRoom;
    by = QPointF(across, -Up - length.at);
}

void MonPhone::Page::head(PictureKey key, const Draw& draw)
{
    page.piece(Head, key << high, [&](UiPainter& ui) {
        ui.window(QRect(34, 34, 1852, high - 32), UiGround::Blueprint(), UiColours::RimViolet);
        MonShapes::Beams(ui);
        draw(ui);
    }, UiPage::Middle, QPointF(0, -Up));
}

void MonPhone::Page::foot(PictureKey key, const Draw& draw)
{
    const int from = shown.y() + shown.height();   // (where the sheet is cut)
    page.piece(QRect(34, from, 1852, high - 16 - from), key << high << from << end, [&](UiPainter& ui) {
        ui.window(QRect(34, 16, 1852, high - 32), UiGround::Blueprint(), UiColours::RimViolet);
        MonShapes::Beams(ui, QPoint(0, -Up), high - 16 - Frame);
        draw(ui);
    });
}

void MonPhone::Page::sheet(const std::function<void()>& pieces)
{
    p.save();
    p.setClipRect(page.toWindow(shown.adjusted(-2, 0, 2, 0)), Qt::IntersectClip);
    pieces();
    p.restore();
    more.paint(page, shown, length, nowMs, keep);
}

void MonPhone::Page::piece(QRect r, PictureKey key, const Draw& draw)
{
    if (r.left() == Head.left()) r.setLeft(r.left() - across);
    if (r.right() == Head.right()) r.setRight(r.right() - across);
    page.piece(r, key << across, [&](UiPainter& ui) {
        // (one long window, so none of its corners shows)
        ui.window(QRect(34 - across, 34, 1852, 2400), UiGround::Blueprint(), UiColours::RimViolet);
        MonShapes::Beams(ui, QPoint(-across, 0));
        draw(ui);
    }, UiPage::Middle, by);
}

void MonPhone::Page::bare(const QRect& r, const PictureKey& key, const Draw& draw) { page.piece(r, key, draw, UiPage::Middle, by); }

void MonPhone::Page::fixed(const QString& name, const QRect& r) { page.touch(name, r.translated(0, -Up)); }

void MonPhone::Page::felt(const QString& name, const QRect& r)
{
    const QRect at = r.translated(across, qRound(by.y())), seen = at & shown;
    if (seen.height() >= std::min({at.height(), page.finger(), shown.height()})) page.touch(name, seen);
}
