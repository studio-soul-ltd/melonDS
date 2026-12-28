/*
    Duotone: a page whose whole design stands in the middle, on a phone too (GPL-3.0, same as melonDS).

    On a phone a page may have fewer rows than its design (UiRoom's `low`), and what stands in the middle then counts
    from the top. A window or a device that is as high as those rows moves up as one: by what is missing over it.
    The page's own pieces go through this; what keeps to a corner goes to the page itself.
*/
#ifndef UICENTRED_H
#define UICENTRED_H

#include "UiPage.h"

struct UiCentred
{
    // `rows`: the design's own, where a phone has one of fewer
    explicit UiCentred(UiPage& page, int rows = PixelCanvas::High) : page(page), up((page.high() - rows) / 2) {}
    void piece(const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw) const { page.piece(r, key, draw, UiPage::Middle, QPointF(0, up)); }
    void touch(const QString& name, const QRect& r) const { page.touch(name, r, UiPage::Middle, QPointF(0, up)); }
    QRectF toWindow(const QRect& r) const { return page.toWindow(r.translated(0, up)); }

    UiPage& page;
    const int up;   // grid pixels: 0 or less, unless the design has fewer rows than the page
};

#endif
