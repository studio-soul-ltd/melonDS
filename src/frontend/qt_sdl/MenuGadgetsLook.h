/*
    Duotone: what the gadgets' pages share in the new look (GPL-3.0, same as melonDS): the Pal Pad, the
    Xtransceiver and the Medal Box. Duotone docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups'
    groupC/gad2-*.

    A page is laid out in the game's pixels, 4 wide: 460 x 250 of them inside the window, the last 24 rows
    the black bar with the prompts, the cross and the arrow.
*/
#ifndef MENUGADGETSLOOK_H
#define MENUGADGETSLOOK_H

#include "UiLower.h"
#include "UiPage.h"
#include "UiPrompts.h"

namespace GadgetsLook
{
constexpr int Dot = 4;
constexpr int P(int at) { return 40 + at * Dot; }
constexpr QRect At(int x, int y, int w, int h) { return QRect(P(x), P(y), w * Dot, h * Dot); }

constexpr QRect Window(34, 34, 1852, 1012), Page = At(0, 0, 460, 226), Foot = At(0, 226, 460, 24);
constexpr QRect Close(1674, 950, 84, 84), Back(1770, 950, 84, 84);

// The window with its ring and the black bar at its foot, the signs on it; `close`: the cross too
// high: the page's rows (UiPage::high)
void Frame(UiPainter& ui, int high, QRgb ground, bool close = true);
// One line from `at` (grid pixels), at most `wide`; words that aren't ours (UiRun::theirs) by default
int Write(UiPainter& ui, QPoint at, int wide, const QString& words, UiInk ink, UiType type, bool theirs = true);
// ... that ends at `right`
int WriteTo(UiPainter& ui, QPoint right, int wide, const QString& words, UiInk ink, UiType type, bool theirs = true);
// The prompts at the foot, up to `right` and from `left` on
void Prompts(UiPage& page, const char* key, int left, int right, const UiPrompts& tips);
}

#endif
