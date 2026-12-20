/*
    Duotone: kept pictures of what the menus draw the same way paint after paint (GPL-3.0, same as
    melonDS). Duotone docs/MENUS.md "Menus at 60 fps"; card fnv34toe.

    A menu page's frame (MenuStyle::Panel) and its tiles (MenuStyle::Tile) are big antialiased
    fills, shadows and glows that don't change while the page is up, yet every repaint drew them
    again: the frame alone was 64-70% of a whole page's paint on the Mac (3200 x 1514 px, 2026-12-20).
    Through Draw they are drawn once into a picture, then copied in:
      - pixel for pixel: the picture is made in device pixels with the painter's own scale (as
        sharp as drawn directly), and the copy lands on whole device pixels. SourceOver of the
        picture is the same as its layers drawn one by one (up to rounding);
      - only where a copy is the same as drawing: a painter that only scales and moves, plain
        SourceOver, full opacity; otherwise `draw` paints directly as before;
      - only for what is asked for twice the same way: the first miss of a key draws directly
        and is remembered, the second makes the picture. Something that changes every paint (a
        card growing in, a page sliding) keeps drawing directly, with no copy added;
      - a key is everything the drawing depends on: the caller's numbers (its rect, colours,
        state) plus the painter's transform less a whole-pixel shift and the device's pixel ratio.
        A screen repainted in parts (Screen.cpp: the same picture shifted by the part's corner)
        hits the window's pictures.
    Kept per painting thread (the emulator thread paints a window, the recorder its video,
    Android's GUI thread its window; a co-op pair is two emulator threads), at most 48 pictures and
    64 MB per thread, the least recently used going first.
*/
#ifndef MENUPICTURES_H
#define MENUPICTURES_H

#include <functional>
#include <vector>

#include <QRectF>

class QPainter;

namespace MenuPictures
{
// `draw` paints within `bounds` (logical coordinates, the painter's own; keep it within the window:
// the picture is that big) and depends on nothing but `key` (and the painter's transform): paint it
// through a kept picture where that is the same
void Draw(QPainter& p, const QRectF& bounds, const std::vector<qreal>& key, const std::function<void(QPainter&)>& draw);

// tests and the state: pictures made / copies drawn / direct draws on this thread
struct Counts { long long made = 0, copied = 0, direct = 0; int kept = 0; long long bytes = 0; };
Counts ThisThread();
}

#endif
