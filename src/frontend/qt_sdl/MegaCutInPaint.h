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
// A trainer and how they are shown: the band's colour; their picture and its shadow; the fingers that go over the stone
// (null: none); where the picture has the eyes, the hand with the stone and the fingers' corner (from its bottom left corner,
// y up, in its pixels); the Key Stone's own picture. Without a body the stone is alone in the band, larger.
struct Card { QRgb colour = 0; QPointF eyes, hand, fingersAt; QImage body, shadow, fingers, stone; };

constexpr double OpenSeconds = 0.28;   // the band is open
constexpr int Frames = 122;            // how long the game waits: the burst's white (KeyStoneBurst::WhiteFrame) stands two of them

// Makes what the first cut-in would have to stop for, once; any thread.
void Prepare();
// The cut-in in its frame `frame`, over the game's picture at `screen`; `light` as in KeyStoneBurst::Moment.
void Draw(QPainter& p, const QRectF& screen, const Card& card, int frame, bool light);
// The white it ended in opening on the game's scene, `frame` frames into that.
void DrawOpening(QPainter& p, const QRectF& screen, int frame, bool light);
}

#endif
