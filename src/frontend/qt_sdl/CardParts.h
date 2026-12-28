/*
    Duotone: what the cards round a battle have in common in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md. The level-up card, the move offer and the run card draw with these; every
    rectangle is in grid pixels, `dot` of them to one of the game's.
*/
#ifndef CARDPARTS_H
#define CARDPARTS_H

#include <QRect>

#include "UiPage.h"

namespace CardColours
{
// The grey button's plate: Skip, Back, a known move
constexpr UiColours::Octagon Grey = {{0xFF000000, 0xFFCBCBCB, 0xFF414141, 0xFF202020}};
}

namespace CardParts
{
constexpr QRect Inset(const QRect& r, int by, int dot) { return r.adjusted(by * dot, by * dot, -by * dot, -by * dot); }

using CardColours::Grey;

// Two tones, the upper half's and the lower's
void Halves(UiPainter& ui, const QRect& r, int dot, QRgb high, QRgb low);
// A plate with its corners cut aslant, `cut` deep (the game's pixels). tone: edge, rim, upper and lower half
void CutPlate(UiPainter& ui, const QRect& r, int dot, int cut, const UiColours::Octagon& tone);
// A plate with a point at each side, `cut` deep (the game's pixels): Learn, OK. tone: edge, rim, upper and lower half
void PointedPlate(UiPainter& ui, const QRect& r, int dot, int cut, const UiColours::Octagon& tone);
// White paper in a black line, a grey ring outside `r`
void Paper(UiPainter& ui, const QRect& r, int dot);
// The cursor round `r`, a piece of its own over what stands there
void Cursor(UiPage& page, const char* name, const QRect& r, int dot, bool rosa);
}

#endif
