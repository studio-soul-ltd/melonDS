/*
    Duotone: the title screen in the new look: our Kyurem behind the logo and the game's own PRESS START
    (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the approved picture: the mock-ups'
    groupC/brand-title.

    The paint alone; TitleScreen.h keeps when it is up. Nothing on it is tapped: Start is the game's.
*/
#ifndef TITLELOOK_H
#define TITLELOOK_H

#include <QImage>
#include <QPainter>
#include <QRectF>

#include "RomArt.h"
#include "UiPrompts.h"
#include "UiRoom.h"

struct TitleView
{
    QImage logo;
    bool ours = true;     // our Kyurem stands here; false (he can't be drawn): the game's own scene shows
    QImage kyurem;        // his latest frame; null: he is being made, black until then
    double pressed = 1;   // how strongly PRESS START shows: it pulses
};

namespace TitleLook
{
// window: all of it; room: where what is to be read may stand, on a phone UiPage::Low rows
void Paint(QPainter& p, const QRectF& window, const UiRoom& room, const RomArt& art, const TitleView& v, const UiPrompts& start);
}

#endif
