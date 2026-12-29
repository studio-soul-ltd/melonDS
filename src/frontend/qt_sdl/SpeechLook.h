/*
    Duotone: the map's text in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved pictures: the mock-ups' groupA/popups-*.

    The box somebody speaks in and the one a sign is read in, in the game's own look (UiLook::Screen::Popups):
    as wide as the design, along the top or the foot of the window, with the game's letters at six times
    their size. Drawn from a View: nothing here knows the game's memory (TextUI reads it) or its input.

    Two lines fill it; more of them make it higher, away from its edge. A line too long for it goes on in
    the next one. While the game scrolls, the lines move up by its own count.
*/
#ifndef SPEECHLOOK_H
#define SPEECHLOOK_H

#include <optional>
#include <vector>

#include "UiPage.h"
#include "UiText.h"

namespace SpeechLook
{
enum class Kind { Talk, Sign };

struct View
{
    std::vector<UiLine> lines;
    bool atTop = false;              // along the top, else along the foot
    Kind kind = Kind::Talk;
    int scrolled = 0;                // the game's pixels the lines have moved up, of LineHigh; not 0: lines has one more than is seen
    bool more = false;               // it waits for A
    std::optional<qreal> speaker;    // where the speaker is, window units from the left; none: no tail
};
constexpr int LineHigh = 16;         // of the game's pixels
constexpr int Pitch = 100;           // ... and of the design's

// Where it was drawn, on the design's 1080 rows: what else is on the map keeps clear of it
struct Placed
{
    QRect box, tail;                 // tail: empty without one
    UiPlace place = UiPage::Foot;
    std::vector<UiLine> lines;       // as they were broken
};
Placed Paint(UiPage& page, const RomArt& art, const View& v);
QRect Box(bool atTop, int rows = 2);     // where it is with so many lines in it

// A game's text colour (TextUI's Run::color) as the letters' ink
constexpr UiInk Ink(int colour) { return colour ? UiInks::Name : UiInks::Speech; }

// For every box with the game's lines in it (FieldPopupsLook's too): `key` with the lines added, and the
// arrow that says it waits for A
PictureKey Lines(PictureKey key, const std::vector<UiLine>& lines);
void MoreArrow(UiPainter& ui, QPoint at, QRgb colour);
}

#endif
