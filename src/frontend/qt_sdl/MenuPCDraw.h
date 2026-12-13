/*
    Duotone: the PC page's small drawing pieces, shared by the page (MenuPC.cpp) and its windows
    (MenuPCResults.cpp) (GPL-3.0, same as melonDS): a Pokemon's icon (an Egg drawn, the game has
    no icon for one in our set) and the fill of the button that can't be undone (Release).
*/
#ifndef MENUPCDRAW_H
#define MENUPCDRAW_H

#include <QColor>
#include <QImage>
#include <QPainter>
#include <algorithm>

#include "MenuIcons.h"
#include "MenuPCGame.h"

namespace PcPage
{
// Release's fill (the action bar's button, a results row's): the one red of the page
const QColor ReleaseFill(120, 36, 40);

inline void DrawEgg(QPainter& p, const QRectF& r)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(60, 60, 60), std::max<qreal>(1, r.width() / 14)));
    p.setBrush(QColor(240, 236, 214));
    p.drawEllipse(r);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(120, 190, 120));
    p.drawEllipse(QRectF(r.left() + r.width() * 0.2, r.top() + r.height() * 0.3, r.width() * 0.22, r.height() * 0.16));
    p.drawEllipse(QRectF(r.left() + r.width() * 0.55, r.top() + r.height() * 0.55, r.width() * 0.25, r.height() * 0.17));
    p.restore();
}

// `m`'s icon in the square `box` (an Egg, or a species without an icon: the drawn egg)
inline void DrawMonIcon(QPainter& p, const QRectF& box, const Mon& m)
{
    const QImage& img = Db().icon(m.species);
    const qreal s = box.width();
    if (m.egg || img.isNull()) DrawEgg(p, QRectF(box.center().x() - s * 0.22, box.center().y() - s * 0.3, s * 0.44, s * 0.56));
    else MenuIcons::Draw(p, box, img);
}
}  // namespace PcPage

#endif
