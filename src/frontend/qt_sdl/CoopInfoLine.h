/*
    Duotone: the line under the co-op page's title in today's look (GPL-3.0, same as melonDS).
    Words too long for one line (why a join failed) take as many as they need, and what is under
    them moves down. Apart from CoopPagePaint.cpp so that tests/CoopGearLookTests.cpp can paint it.
*/
#ifndef COOPINFOLINE_H
#define COOPINFOLINE_H

#include <algorithm>

#include <QFontMetrics>
#include <QPainter>

#include "PanelStyle.h"

namespace CoopInfoLine
{

// where the page's buttons start under a one-line text, in units from the card's top
constexpr qreal ButtonsAt = 3.2;

struct Painted
{
    QRect at;    // the text's box
    int more;    // how much taller than one line's it is: what is under it moves down by this
};

// Paints `info` on `card` (`unit`: the page's measure) and leaves its font on `p`
inline Painted Paint(QPainter& p, const QRect& card, int unit, const QString& info)
{
    QFont font = p.font();
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.62)));
    p.setFont(font);
    QRect at(card.x() + unit, card.y() + unit * 1.8, card.width() - 2 * unit, unit * 1.1);
    int flags = Qt::AlignCenter, more = 0;
    if (p.fontMetrics().horizontalAdvance(info) > at.width())
    {
        flags |= Qt::TextWordWrap;
        more = std::max(0, p.fontMetrics().boundingRect(at, flags, info).height() - at.height());
        at.setHeight(at.height() + more);
    }
    PanelStyle::OutlinedText(p, at, flags, info, QColor(200, 240, 220));
    return {at, more};
}

}

#endif
