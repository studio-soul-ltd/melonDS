/*
    Duotone: where a page in the new look may draw, whether that is a phone, and the fewest rows it can be laid out
    on (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md, "Larger pages on a phone".

    One value, made in one place: a menu page asks its canvas for it (MenuStyle::Canvas::room). The page
    (UiPage) and the keyboard that slides up over it (UiKeySheet) both take it, so they are equally large.
*/
#ifndef UIROOM_H
#define UIROOM_H

#include <QRectF>

#include "PixelCanvas.h"

struct UiRoom
{
    // A computer's window, or a picture of any size: the whole design, never a phone's sign (UiScroll).
    // Not explicit: a plain rectangle can be given for it
    // cppcheck-suppress noExplicitConstructor
    UiRoom(const QRectF& window) : at(window) {}
    // A phone's clear area (TouchControls::ContentArea). low: the fewest rows the page can do with
    static UiRoom Phone(const QRectF& clear, int low = PixelCanvas::High)
    {
        UiRoom r(clear);
        r.phone = true;
        r.low = low;
        return r;
    }

    QRectF at;            // the painter's units
    bool phone = false;
    int low = PixelCanvas::High;
};

#endif
