#include "UiScroll.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>

namespace
{
constexpr int Dot = 4, BarWide = 7 * Dot, LeastHandle = 12 * Dot;   // the route Pokedex's bar, at its size
constexpr int Bob = 6;              // how far the arrow goes, either way (ArrowRoom has the room)
constexpr qint64 BobMs = 1400;

QJsonArray Json(const QRectF& r) { return {r.x(), r.y(), r.width(), r.height()}; }
}

int UiScroll::cut(const UiPage& page, int room, int all, int step, int first)
{
    if (!page.onPhone() || all <= room || step <= 0) return room;
    const int half = first + step / 2, rows = (room - half) / step;
    return room < half ? room : half + rows * step;
}

void UiScroll::paint(UiPage& page, const QRect& view, const Length& l, qint64 nowMs, bool keep, UiPlace place)
{
    const bool shown = shows(page, l);
    if (keep)
    {
        // (another length is the page's doing: turned, sorted. Then what it shows now is the start)
        if (!known || (!scrolled && (l.all != first.all || l.shown != first.shown))) { known = true; first = l; }
        scrolled = scrolled || std::fabs(l.at - first.at) > 0.01;
        drawn = shown;
        last = l;
        if (shown && since < 0) since = nowMs / BobMs;
        rests = rests || (since >= 0 && nowMs / BobMs - since >= Bobs);   // (at a bob's end, where the arrow is in its place)
        bobs = shown && !scrolled && !rests && l.under();
    }
    if (!shown) return;

    const QRect whole(view.x() + view.width() - Wide, view.y(), Wide, view.height());
    const QRect groove(whole.x() + (Wide - BarWide) / 2, whole.y() + ArrowRoom, BarWide, (whole.height() - 2 * ArrowRoom) / Dot * Dot);
    const int high = std::clamp(int(groove.height() * l.shown / l.all) / Dot * Dot, std::min(LeastHandle, groove.height()), groove.height());
    const int down = int(std::lround((groove.height() - high) / Dot * std::clamp(l.at / (l.all - l.shown), 0.0, 1.0))) * Dot;
    const QRect hold(groove.x(), groove.y() + down, BarWide, high);
    page.piece(groove, PictureKey("scroll.bar") << hold.y() << high, [&](UiPainter& ui) {
        ui.fill(groove.adjusted(Dot, 0, -Dot, 0), UiColours::ScrollGold.frame);
        ui.fill(groove.adjusted(2 * Dot, 0, -2 * Dot, 0), UiColours::ScrollGold.groove);
        ui.fill(hold, UiColours::ScrollGold.frame);
        ui.fill(hold.adjusted(Dot, Dot, -Dot, -Dot), UiColours::ScrollGold.handle);
    }, place);
    if (keep) { column = page.toWindow(whole, place); bar = page.toWindow(groove, place); handle = page.toWindow(hold, place); }

    for (const bool under : {false, true})
    {
        if (!(under ? l.under() : l.over())) continue;
        const QRect room(whole.x(), under ? whole.y() + whole.height() - ArrowRoom : whole.y(), Wide, ArrowRoom);
        const QRect at(room.x() + (Wide - ArrowSide) / 2, room.y() + (ArrowRoom - ArrowSide) / 2, ArrowSide, ArrowSide);
        qreal by = 0;
        if (under && !scrolled && !rests)
        {
            by = Bob * std::sin(2 * M_PI * qreal(nowMs % BobMs) / BobMs);
            page.moves(room, place);
        }
        page.piece(at, PictureKey("scroll.arrow") << under, [&](UiPainter& ui) { ui.at(ArrowDot).moreArrow(at.topLeft(), under); }, place, QPointF(0, by));
    }
}

QJsonObject UiScroll::state() const
{
    if (!drawn) return {{"shown", false}};
    return {{"shown", true}, {"over", last.over()}, {"under", last.under()}, {"bobs", bobs}, {"bar", Json(bar)}, {"handle", Json(handle)},
            {"all", last.all}, {"seen", last.shown}, {"at", last.at}};
}
