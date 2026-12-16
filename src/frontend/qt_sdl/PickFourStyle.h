/*
    Duotone: the drawing Pick four's screens share (GPL-3.0, same as melonDS): the team preview
    (TeamPreview.h) and its question and tutorial on top (PickLesson.h). The Duotone look's tokens
    only (PanelStyle.h): no colours of their own.
*/
#ifndef PICKFOURSTYLE_H
#define PICKFOURSTYLE_H

#include <QFontMetrics>
#include <QJsonArray>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <algorithm>

#include "PanelStyle.h"

namespace PickFourStyle
{
// A canvas rectangle in window pixels: the screens are laid out on a canvas of fixed units
// (TeamPreview: 640 x 360 sideways), scaled by `s` and placed at `o`.
struct Canvas
{
    QPointF o;
    qreal s = 1;
    QRectF r(qreal x, qreal y, qreal w, qreal h) const { return QRectF(o.x() + x * s, o.y() + y * s, w * s, h * s); }
};

// The pixel font at `px` canvas units, with the panels' faint shadow. Elided to fit unless word
// wrapped (Qt::TextWordWrap) or `elide` is false.
inline void Text(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, qreal scale, const QColor& c, bool elide = true)
{
    QFont f = p.font();
    PanelStyle::SetGameFont(f, std::max(6, int(px * scale + 0.5)));
    p.setFont(f);
    const QString t = elide && !(flags & Qt::TextWordWrap) ? QFontMetrics(f).elidedText(s, Qt::ElideRight, int(r.width())) : s;
    const qreal sh = std::max<qreal>(1, scale * 0.8);
    p.setPen(QColor(0, 0, 0, 150));
    p.drawText(r.translated(sh, sh), flags, t);
    p.setPen(c);
    p.drawText(r, flags, t);
}

// A rounded tag with a word on it (LEAD, the tutorial's "1 / 4"): `col` filled, the logo's dark
// edge for the letters
inline void Pill(QPainter& p, const QRectF& r, const QString& s, const QColor& col)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(col);
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.restore();
    QFont f = p.font();
    PanelStyle::SetGameFont(f, std::max(6, int(r.height() * 0.85)));
    p.setFont(f);
    p.setPen(PanelStyle::Duo::Edge);
    p.drawText(r, Qt::AlignCenter, s);
}

// [x, y, w, h] in window pixels, for the control port
inline QJsonArray RectJson(const QRectF& r)
{
    return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())};
}
}

#endif
