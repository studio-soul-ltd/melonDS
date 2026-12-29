/*
    Duotone: the Key Stone going off in the trainer's hand (GPL-3.0, same as melonDS): energy spirals into it, it
    bursts into every colour, and its light turns the picture white, which opens again on the place in
    space (docs/MEGA_SCENE.md "The Key Stone's burst"). MegaCutInPaint.cpp puts these around the trainer:

        Rays (behind them), Lit (them), Stone (in the hand), Gather + Glow (over the hand), Burst (over all)

    Everything is in screen heights from the middle of the game's picture, y up, and drawn in the picture's own
    large pixels. QPainter only, so it looks the same with every renderer, on a phone and in a video.
*/
#ifndef KEYSTONEBURST_H
#define KEYSTONEBURST_H

#include <QImage>
#include <QPainter>
#include <QPointF>

namespace KeyStoneBurst
{
// The beats in the game's frames from the cut-in's first. scene.cpp plays its sounds on the first two
// (tests/test_mega_scene.py keeps them together).
constexpr int ChargeFrame = 37;    // the energy starts coming in
constexpr int BurstFrame = 61;     // it goes off
constexpr int SpreadFrame = 88;    // the light leaves the band
constexpr int WhiteFrame = 120;    // the whole picture is white
constexpr int OpeningFrames = 24;  // how long the white takes to open on the place in space

// One moment of it. `light`: the version for a phone and for a player without battle effects: the same beats and
// colours with fewer pieces, no bloom and no shaking.
struct Moment
{
    double t;         // seconds since the cut-in began
    double aspect;    // the picture's width in its heights
    QPointF at;       // the stone
    bool light;
};

double Spread(double t);                    // 0 .. 1: how far the light has left the band
QPointF Shake(const Moment& m);             // what the trainer trembles by

QImage Stone(const QImage& own, double t);  // the item's picture (a ball filling a square) with its swirl
// `picture` in the light of the stone at `stone` (in its pixels, y down).
QImage Lit(const QImage& picture, QPointF stone, double t);

// A finished layer of light over the whole picture: made once a frame, shown as often as it's needed.
struct Layer
{
    QImage pixels, glow;   // the glow is blurred, and added at `bloom` (null: none)
    double bloom = 0;
    void show(QPainter& to, double strength = 1) const;
};

Layer Rays(const Moment& m);                                // the dark, then the wheel of colours (before the charge: nothing)
void Gather(QPainter& p, const Moment& m);                  // the energy spiralling in, up to the burst
void Glow(QPainter& p, const Moment& m);                    // the light around the stone
void Burst(QPainter& p, const Moment& m);                   // rings, sparks and spikes, then the white

// The white opening again, `frames` after the cut-in ended. `at` of `m` is where the hole grows from.
void Opening(QPainter& p, const Moment& m, double frames);
}

#endif
