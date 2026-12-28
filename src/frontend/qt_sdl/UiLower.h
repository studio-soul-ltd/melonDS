/*
    Duotone: a design's places on a page of fewer rows (UiPage::high; GPL-3.0, same as melonDS). What stands under the
    head is lower by what is missing, and what stands at the foot is higher up by it.

    Not UiPlace's Foot: in a window higher than 16:9 that is the window's edge, and the foot belongs to its page.
*/
#ifndef UILOWER_H
#define UILOWER_H

#include <QRect>

#include "PixelCanvas.h"

namespace UiLower
{
constexpr int Less(int high) { return PixelCanvas::High - high; }   // grid pixels
constexpr QRect Foot(const QRect& r, int high) { return r.translated(0, -Less(high)); }
constexpr QRect Body(const QRect& r, int high) { return r.adjusted(0, 0, 0, -Less(high)); }
}

#endif
