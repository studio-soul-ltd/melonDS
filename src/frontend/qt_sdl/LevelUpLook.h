/*
    Duotone: the level-up card in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved picture: the mock-ups' groupB/ask07-levelup.

    A black bar with the Pokemon, its levels and what the page tells, over ruled paper with the six stats.
    The paint alone: LevelUpCard.cpp reads the levels and says where the card stands. Nothing on it is tapped.
*/
#ifndef LEVELUPLOOK_H
#define LEVELUPLOOK_H

#include <QImage>
#include <QRect>
#include <QString>

#include "UiPage.h"

namespace LevelUpLook
{
struct View
{
    QString name;                        // the Pokemon's
    QImage icon;                         // its 32 x 32 picture
    int species = 0, from = 0, to = 0;   // (species: which icon it is)
    int before[6] = {}, after[6] = {};   // HP, ATK, DEF, SPA, SPD, SPE
    bool totals = false;                 // the second page: the new stats
};

constexpr QRect Card(36, 462, 855, 270);
constexpr int Over = 27;                 // the icon stands out this far over the card
// The room to give the page, so that the card stands on `foot` (its bottom left corner) and is at most `wide`
// wide; unit = the battle screen's units for a grid pixel
QRectF Room(QPointF foot, qreal wide, qreal unit);
void Paint(UiPage& page, const View& v, bool rosa, QPointF shift = {});
}

#endif
