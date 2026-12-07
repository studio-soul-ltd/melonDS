/*
    Duotone: the touch screen's frame in portrait (GPL-3.0, same as melonDS).
    docs/EMULATOR_UI.md, docs/MENUS.md "App screens in the shell".

    Upright, the touch screen shows over the game in a shell round it: a band above with an
    emblem and the close handle, a band below, thin sides, in the style of the C-Gear (the Unova
    device the game shows on its touch screen): glossy black, a dark metal edge, cyan lights.
    Drawn by the App shell (BattlePanel) under every other overlay; a tap on the top band closes
    the touch screen (the shell's). Refactor 6, branch 4: its own file (it has no state: the
    shell keeps where the touch screen is).
*/
#ifndef TOUCHFRAME_H
#define TOUCHFRAME_H

#include <QRectF>

class QPainter;

namespace TouchFrame
{
// the frame's top band round the touch screen `screen` (window pixels; empty: none shown)
QRectF Band(const QRectF& screen);
// the frame round it (GUI thread)
void Paint(QPainter& p, const QRectF& screen);
}

#endif
