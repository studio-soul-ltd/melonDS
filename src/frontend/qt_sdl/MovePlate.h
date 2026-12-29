/*
    Duotone: a known move's plate in the new look (GPL-3.0, same as melonDS): the game's own shape, in the colours of
    its state. The summary's Moves tab and the party's Moves page draw their moves on it. Only drawing, in the design's pixels.
*/
#ifndef MOVEPLATE_H
#define MOVEPLATE_H

#include <QRect>

#include "UiPage.h"

namespace MovePlateColours
{
// a move's plate, from outside: its edge, its line (lighter at the top, darker at the foot), the line's shade, the face
struct PlateTones { QRgb edge, top, line, foot, shade, inner, face; };
constexpr PlateTones Plain = {0xFF202020, 0xFFC369F3, 0xFFBA59F3, 0xFFB249EB, 0xFF7130AA, 0xFF202020, 0xFF303030},
                     Nate = {0xFF202020, 0xFFA8D8FF, 0xFFA8D8FF, 0xFFA8D8FF, 0xFF1C4F9C, 0xFF202020, 0xFF215A9C},
                     Rosa = {0xFF202020, 0xFFFFB8C8, 0xFFFFB8C8, 0xFFFFB8C8, 0xFF9C2440, 0xFF202020, 0xFFB8304E},
                     Lifted = {0xFF202020, 0xFFF8E038, 0xFFF8E038, 0xFFF8E038, 0xFFA08000, 0xFF202020, 0xFF303030};
}

namespace MovePlate
{
using namespace MovePlateColours;
// A plate pointed at both ends, a column every two rows
void DrawPlate(UiPainter& ui, const QRect& r, const PlateTones& t);
}

#endif
