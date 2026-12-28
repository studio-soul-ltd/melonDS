/*
    Duotone: ACCOUNT SYNC's sign, two speech bubbles, our own drawing (GPL-3.0, same as melonDS): on the account pages and
    on the X menu's button to them.
*/
#ifndef ACCOUNTSIGN_H
#define ACCOUNTSIGN_H

#include "UiPainter.h"

namespace AccountSign
{
// 28 x 26, `scale` grid pixels each. white: on the blue of a picked button
void Draw(UiPainter& ui, QPoint at, int scale, bool white);
}

#endif
