/*
    Duotone: the foot of a page that may be low (GPL-3.0, same as melonDS). What stands there keeps its distance to
    the page's own end. In a window higher than the design UiPage::Foot is the window's end, apart from the page.
*/
#ifndef PAGEFOOT_H
#define PAGEFOOT_H

#include "UiPage.h"

inline UiPlace FootOf(const UiPage& page) { return page.high() < PixelCanvas::High ? UiPage::Foot : UiPage::Middle; }

#endif
