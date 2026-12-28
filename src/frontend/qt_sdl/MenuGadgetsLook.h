/*
    Duotone: what the gadgets' pages share in the new look (GPL-3.0, same as melonDS): the Pal Pad, the
    Xtransceiver and the Medal Box. Duotone docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups'
    groupC/gad2-*.

    A page stands in UiWhole's window: on its foot the prompts, the cross and the arrow.
*/
#ifndef MENUGADGETSLOOK_H
#define MENUGADGETSLOOK_H

#include "UiLower.h"
#include "UiPage.h"
#include "UiPrompts.h"
#include "UiWindows.h"

namespace GadgetsLook
{
using namespace UiWhole;
constexpr QRect Page = At(0, 0, 460, 226);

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
