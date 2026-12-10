/*
    Duotone: a drawing helper the offer's card (MoveOfferPaint.cpp) and the anytime page
    (MovesPagePaint.cpp) share (GPL-3.0, same as melonDS).
*/
#ifndef MOVESDRAW_H
#define MOVESDRAW_H

#include <QString>

#include "GameData.h"

namespace MovesDraw
{
// "40 power · PP 21/25" / "Status · PP 9/10" (pp < 0: the move's own PP alone)
inline QString MoveFacts(const GameData::MoveInfo& mi, int pp, int maxPp)
{
    QString s = mi.category == "status" || mi.power <= 0 ? QString("Status") : QString("%1 power").arg(mi.power);
    if (pp >= 0) s += QString::fromUtf8(" · PP %1/%2").arg(pp).arg(maxPp);
    else s += QString::fromUtf8(" · PP %1").arg(mi.pp);
    return s;
}
}

#endif
