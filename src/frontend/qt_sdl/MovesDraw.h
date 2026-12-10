/*
    Duotone: small drawing helpers the offer's card (MoveOfferPaint.cpp) and the anytime page
    (MovesPagePaint.cpp) share (GPL-3.0, same as melonDS). Colours: the Duo tokens and the type
    colours (BattleDraw.h, PanelStyle.h).
*/
#ifndef MOVESDRAW_H
#define MOVESDRAW_H

#include <QPainter>
#include <QRectF>
#include <QString>

#include "BattleDraw.h"
#include "GameData.h"
#include "PanelStyle.h"

namespace MovesDraw
{
inline QString MoveNamed(int move)
{
    const QString s = GameData::MoveName(move);
    return s.isEmpty() ? QString("Move %1").arg(move) : s;
}

// "40 power · PP 21/25" / "Status · PP 9/10" (pp < 0: the move's own PP alone)
inline QString MoveFacts(const GameData::MoveInfo& mi, int pp, int maxPp)
{
    QString s = mi.category == "status" || mi.power <= 0 ? QString("Status") : QString("%1 power").arg(mi.power);
    if (pp >= 0) s += QString::fromUtf8(" · PP %1/%2").arg(pp).arg(maxPp);
    else s += QString::fromUtf8(" · PP %1").arg(mi.pp);
    return s;
}

// a type's pill: the type's colour, its name in capitals
inline void TypePill(QPainter& p, const QRectF& r, int type, qreal k)
{
    p.fillPath(BattleDraw::RoundBox(r, 6 * k), PanelStyle::TypeColour(type));
    BattleDraw::WText(p, r, Qt::AlignCenter, GameData::TypeName(type).toUpper(), 11 * k, Qt::white, false);
}
}

#endif
