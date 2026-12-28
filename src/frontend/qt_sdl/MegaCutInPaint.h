/*
    Duotone: the drawing of the trainer's cut-in as a Pokemon Mega Evolves (GPL-3.0, same as melonDS):
    MegaCutIn.h says when, this draws one moment of it. Plain QPainter, so it looks the same with every
    renderer, on a phone and in a video.
*/
#ifndef MEGACUTINPAINT_H
#define MEGACUTINPAINT_H

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPointF>
#include <QRectF>

namespace MegaCutInPaint
{
// How a trainer is shown: the band's colour, and where the picture (from its bottom left corner,
// y up, in its pixels) has the eyes and the hand with the stone. `ball`: how large the Poke Ball in that
// hand is, which the Key Stone takes the place of.
struct Trainer { QRgb colour; QPointF eyes, hand; double ball; };

constexpr double Seconds = 1.52;   // from the first line to the last
constexpr double OpenSeconds = 0.28;   // the band is open

// The cut-in `t` seconds after it began, over the game's picture at `screen`. Without a picture the Key Stone is alone
// in the band, large, and of `trainer` only the colour counts.
void Draw(QPainter& p, const QRectF& screen, const Trainer& trainer, const QImage& picture, double t);
}

#endif
