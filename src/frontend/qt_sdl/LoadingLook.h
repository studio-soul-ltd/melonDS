/*
    Duotone: the loading cover in the new look, the player running in a ring of dots (GPL-3.0, same as
    melonDS). Duotone docs/UI_LOOK_BUILD.md; the approved picture: the mock-ups' groupC/brand-loading.

    The paint alone; LoadingScreen.h keeps when it is up and what it shows. Nothing on it is tapped.
*/
#ifndef LOADINGLOOK_H
#define LOADINGLOOK_H

#include <vector>

#include <QImage>
#include <QPainter>
#include <QRectF>

#include "RomArt.h"

struct LoadingView
{
    QImage logo;
    std::vector<QImage> runs;   // the player's steps towards you (PlayerArt). Empty: only the ring
    int step = 0;
    bool rosa = false;
    bool fading = false;        // see-through: drawn as one piece, so what lies over the ground lets no less through
};

namespace LoadingLook
{
void Paint(QPainter& p, const QRectF& window, const RomArt& art, const LoadingView& v);
}

#endif
