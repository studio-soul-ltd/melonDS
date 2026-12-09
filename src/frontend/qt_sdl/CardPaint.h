/*
    Duotone: the drawing helpers of the caught screen's cards and a phone's name card (GPL-3.0,
    same as melonDS). Moved out of CaughtScreenPaint.cpp (card ku0k6y6i's review, 2026-12-09) so
    the new game's name screens on a phone paint with the same text, buttons and card frame:
    CaughtScreenPaint.cpp and PhoneNameCard.cpp use them. Sizes are design pixels times `s`
    (window pixels per design pixel); colours are the Duo tokens (PanelStyle::Duo).
*/
#ifndef CARDPAINT_H
#define CARDPAINT_H

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

#include "MenuScreens.h"
#include "PanelStyle.h"
#include "TouchControls.h"

namespace CardPaint
{
// a phone's card: 776 x 362 design pixels (the 844 x 390 mock-ups less their margins), the same
// for every step of the caught screen and the name screens
const qreal PhoneW = 776, PhoneH = 362;

// a phone's card centred in `safe` (the window's safe rect: inside the cutout and the corners,
// MenuStyle::MakeCanvas(winW, winH, true).safe) as large as it fits; `s` = its scale
inline QRectF PlacePhoneCard(const QRectF& safe, qreal& s)
{
    s = std::min(safe.width() / PhoneW, safe.height() / PhoneH);
    return QRectF(safe.center().x() - PhoneW * s / 2, safe.center().y() - PhoneH * s / 2, PhoneW * s, PhoneH * s);
}

// a rect `w` x `h` design pixels at (x, y) in `card`
inline QRectF At(const QRectF& card, qreal s, qreal x, qreal y, qreal w, qreal h)
{
    return QRectF(card.x() + x * s, card.y() + y * s, w * s, h * s);
}

// the smallest text, in window pixels: on a phone the menus' rule (MenuStyle::PhoneTextMin, 12:
// a phone smaller than the 844 x 390 design shrinks every size), else none
inline qreal TextMin()
{
    static const qreal min = TouchControls::PhoneLayout() ? MenuStyle::PhoneTextMin() : 0;
    return min;
}

// The pixel font at `px` painter units (at least TextMin()), set in device pixels (crisp on a
// Retina Mac and a phone: PanelStyle::DeviceScale); one line elided to the rect unless wrapped
inline void Write(QPainter& p, const QRectF& r, int flags, const QString& t, qreal px, const QColor& c)
{
    px = std::max(px, TextMin());
    const qreal d = PanelStyle::DeviceScale(p);
    const QFont f = PanelStyle::DeviceGameFont(p, px, d);
    const QRectF rd(r.x() * d, r.y() * d, r.width() * d, r.height() * d);
    const QString shown = flags & Qt::TextWordWrap ? t : QFontMetrics(f).elidedText(t, Qt::ElideRight, int(rd.width()));
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(f);
    p.setPen(c);
    p.drawText(rd, flags, shown);
    p.restore();
}

inline qreal WriteWidth(const QPainter& p, const QString& t, qreal px)
{
    px = std::max(px, TextMin());
    const qreal d = PanelStyle::DeviceScale(p);
    return QFontMetricsF(PanelStyle::DeviceGameFont(p, px, d)).horizontalAdvance(t) / d;
}

inline qreal WrappedHeight(const QPainter& p, const QString& t, qreal w, qreal px)
{
    px = std::max(px, TextMin());
    const qreal d = PanelStyle::DeviceScale(p);
    return QFontMetricsF(PanelStyle::DeviceGameFont(p, px, d)).boundingRect(QRectF(0, 0, w * d, 1e6), Qt::TextWordWrap, t).height() / d;
}

inline void Rounded(QPainter& p, const QRectF& r, qreal radius, const QBrush& fill, const QColor& line = QColor(), qreal width = 0)
{
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    p.fillPath(path, fill);
    if (line.isValid() && width > 0)
    {
        p.setPen(QPen(line, width));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

// a card: its shadow, then a DuoCard (dark, the blue-to-pink line along its top) with a thin edge
inline void Frame(QPainter& p, const QRectF& card, qreal s)
{
    using namespace PanelStyle;
    QColor sh = Duo::Edge;
    sh.setAlpha(140);
    Rounded(p, card.translated(0, 12 * s).adjusted(-6 * s, -2 * s, 6 * s, 10 * s), 24 * s, sh);
    DuoCard(p, card, 18 * s, 255);
    Rounded(p, card, 18 * s, Qt::NoBrush, Duo::Line, std::max<qreal>(1, s));
}

// a button: the primary one tinted blue with a blue line, the others plain; the controller's
// place (`focused`) a DuoHighlight round it
inline void Button(QPainter& p, const QRectF& r, qreal s, const QString& label, bool primary, bool focused)
{
    using namespace PanelStyle;
    const qreal radius = 12 * s;
    if (primary) Rounded(p, r, radius, Tint(Duo::Card, Duo::Blue, 0.2), Duo::Blue, 2 * s);
    else Rounded(p, r, radius, Duo::Card, Duo::Line, std::max<qreal>(1, s));
    Write(p, r, Qt::AlignCenter, label, (primary ? 17 : 16) * s, Duo::Text);
    if (focused) DuoHighlight(p, r.adjusted(-4 * s, -4 * s, 4 * s, 4 * s), radius + 4 * s, 3 * s);
}
}  // namespace CardPaint

#endif
