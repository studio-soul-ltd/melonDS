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
        card growing in, a page sliding) keeps drawing directly, with no copy added.
        Keep::AtOnce is for a `draw` that itself makes a picture and draws only that (the new
        look's PixelCanvas): drawing it "directly" costs as much as keeping it, so the first
        miss keeps it, and it may fade (one picture fades like its copy);
      - a key is everything the drawing depends on: the caller's numbers (its rect, colours,
        state) plus the painter's transform less a whole-pixel shift and the device's pixel ratio.
        A screen repainted in parts (Screen.cpp: the same picture shifted by the part's corner)
        hits the window's pictures.
    Kept per painting thread (the emulator thread paints a window, the recorder its video,
    Android's GUI thread its window; a co-op pair is two emulator threads), at most MaxKept
    pictures and MaxBytes per thread, the least recently used going first (so what changes at every
    paint pushes out its own older pictures, not those drawn beside it each time, as long as all of one
    paint's fit: PixelCanvas::MostCovered); Expire drops those not used for a while (a menu closed:
    its pictures go).

    Check mode (IRON_MENU_PICTURES_CHECK=1, or SetCheck; the unit tests:
    tests/MenuPicturesTests.cpp): every copy is also drawn again directly into a fresh picture and
    compared; a difference (a key that misses something the drawing depends on) is counted
    (Counts::stale) and logged.
*/
#ifndef MENUPICTURES_H
#define MENUPICTURES_H

#include <cstddef>
#include <functional>
#include <vector>

#include <QRectF>

class QPainter;

namespace MenuPictures
{
// `draw` paints within `bounds` (logical coordinates, the painter's own; keep it within the window:
// the picture is that big) and depends on nothing but `key` (and the painter's transform): paint it
// through a kept picture where that is the same
enum class Keep { SecondTime, AtOnce };
void Draw(QPainter& p, const QRectF& bounds, const std::vector<qreal>& key, const std::function<void(QPainter&)>& draw, Keep keep = Keep::SecondTime);

constexpr std::size_t MaxKept = 48;
#ifdef __ANDROID__
constexpr long long MaxBytes = 32LL << 20;   // (a phone: one full-screen page frame is ~10 MB)
#else
constexpr long long MaxBytes = 64LL << 20;
#endif
constexpr double UnusedFor = 2.0;   // (s) Expire drops a picture not drawn for this long

// Drop this thread's pictures not drawn for UnusedFor seconds (AppShell: after every paint and
// every emulated frame, so a closed menu's pictures go while nothing paints them)
void Expire();

// tests and the state: pictures made / copies drawn / direct draws / stale copies (check mode) /
// draws into empty bounds (nothing drawn) on this thread; check mode on
struct Counts { long long made = 0, copied = 0, direct = 0, stale = 0, empty = 0; int kept = 0; long long bytes = 0; bool check = false; };
Counts ThisThread();

// tests: check mode on / off (else IRON_MENU_PICTURES_CHECK); the clock Expire and Draw read
// (seconds; null = the steady clock); forget this thread's pictures and counts
void SetCheck(bool on);
void SetClock(double (*now)());
void ClearThisThread();
}

#endif
