/*
    Duotone: the touch screen's frame in portrait (GPL-3.0, same as melonDS). TouchFrame.h.
*/
#include "TouchFrame.h"

#include <algorithm>

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

QRectF TouchFrame::Band(const QRectF& screen)
{
    if (screen.isEmpty()) return QRectF();
    qreal band = screen.height() * 0.10, pad = screen.width() * 0.02;
    return QRectF(screen.left() - pad, screen.top() - band, screen.width() + 2 * pad, band);
}

void TouchFrame::Paint(QPainter& p, const QRectF& screen)
{
    if (screen.isEmpty()) return;
    // in the style of the C-Gear (the Unova device the game shows on its touch screen): a glossy
    // black shell with a dark metal edge, a thin cyan light line, a round emblem of segmented cyan
    // arcs on the top band and a cyan "slide down" chevron on a dark handle
    const QColor cyan(64, 200, 255);
    const QRectF r = screen;
    const qreal band = r.height() * 0.10, pad = r.width() * 0.02, rad = band * 0.55;
    QRectF shell(r.left() - pad, r.top() - band, r.width() + 2 * pad, r.height() + 2 * band);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath outer, hole;
    outer.addRoundedRect(shell, rad, rad);
    hole.addRect(r);
    QPainterPath body = outer.subtracted(hole);
    QLinearGradient g(shell.topLeft(), shell.bottomLeft());
    g.setColorAt(0, QColor(58, 62, 70));
    g.setColorAt(0.08, QColor(30, 32, 38));
    g.setColorAt(0.9, QColor(14, 15, 18));
    g.setColorAt(1, QColor(30, 32, 38));
    p.fillPath(body, g);
    p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.5, band * 0.05)));   // metal edge
    p.setBrush(Qt::NoBrush);
    p.drawPath(outer);
    p.setPen(QPen(QColor(0, 0, 0), std::max<qreal>(2, band * 0.06)));
    p.drawRect(r);                                         // the screen's black rim
    // the light line along the top band, glowing
    QPointF l0(shell.left() + rad * 1.6, r.top() - band * 0.2), l1(shell.right() - rad * 1.6, r.top() - band * 0.2);
    p.setPen(QPen(QColor(cyan.red(), cyan.green(), cyan.blue(), 70), std::max<qreal>(3, band * 0.14), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(l0, l1);
    p.setPen(QPen(cyan, std::max<qreal>(1.2, band * 0.04), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(l0, l1);
    // the emblem: a dark disc with four cyan arc segments round a cyan dot
    qreal br = band * 0.30;
    QPointF bc(shell.left() + rad + br * 1.3, r.top() - band * 0.58);
    p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.2, br * 0.1)));
    p.setBrush(QColor(20, 22, 26));
    p.drawEllipse(bc, br, br);
    p.setPen(QPen(cyan, std::max<qreal>(1.5, br * 0.2), Qt::SolidLine, Qt::FlatCap));
    p.setBrush(Qt::NoBrush);
    QRectF arcBox(bc.x() - br * 0.66, bc.y() - br * 0.66, br * 1.32, br * 1.32);
    for (int k = 0; k < 4; k++) p.drawArc(arcBox, (k * 90 + 15) * 16, 60 * 16);
    p.setPen(Qt::NoPen);
    p.setBrush(cyan);
    p.drawEllipse(bc, br * 0.18, br * 0.18);
    // the handle: tap to slide the touch screen down
    QRectF handle(r.center().x() - band * 1.4, r.top() - band * 0.86, band * 2.8, band * 0.56);
    p.setPen(QPen(QColor(90, 96, 108), std::max<qreal>(1.2, band * 0.04)));
    p.setBrush(QColor(8, 9, 11, 220));
    p.drawRoundedRect(handle, handle.height() / 2, handle.height() / 2);
    QPainterPath arrow;
    qreal aw = handle.height() * 0.36;
    arrow.moveTo(handle.center().x() - aw, handle.center().y() - aw * 0.45);
    arrow.lineTo(handle.center().x(), handle.center().y() + aw * 0.45);
    arrow.lineTo(handle.center().x() + aw, handle.center().y() - aw * 0.45);
    p.setPen(QPen(cyan, std::max<qreal>(2, aw * 0.35), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(arrow);
    // the band below: a short cyan light and metal grip lines
    p.setPen(QPen(QColor(90, 96, 108), std::max<qreal>(1.5, band * 0.05)));
    for (int k = -1; k <= 1; k++)
    {
        qreal x = r.center().x() + k * band * 0.35;
        p.drawLine(QPointF(x, r.bottom() + band * 0.35), QPointF(x, r.bottom() + band * 0.65));
    }
    p.setPen(QPen(cyan, std::max<qreal>(1.2, band * 0.04), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(shell.right() - rad * 1.6 - band * 1.2, r.bottom() + band * 0.5), QPointF(shell.right() - rad * 1.6, r.bottom() + band * 0.5));
    p.restore();
}
