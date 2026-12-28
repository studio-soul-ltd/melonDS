/*
    Duotone: a key of our keyboards in the new look (GPL-3.0, same as melonDS), as those of the game's naming
    screen: the keyboard that slides up (SlidingKeys.h) and the page with all the keys (UiNamePage.h). Duotone
    docs/UI_LOOK_BUILD.md. The paint alone.
*/
#ifndef UIKEYS_H
#define UIKEYS_H

#include "UiPainter.h"

namespace KeyColours
{
// behind the keys, and the lines there
inline constexpr QRgb Behind = 0xFF081828, Top = 0xFFCBFBFB, Band = 0xFF41798A;
// on a key: a sign, a word, one that can't be used; a count beside a name
inline constexpr UiInk Letter = {0xFFF3F3F3, 0xFF797979}, Word = {0xFFCBEBE3, 0xFF182838}, Dead = {0xFF486070, 0xFF182838}, Count = {0xFFAACBCB, 0xFF081828};
}

namespace UiKeys
{
inline constexpr int Dot = 4;          // a key's own pixel, grid pixels

enum class Kind { Sign, Word };        // what is on it: a sign it types, or what it does
struct State { bool can = true, lit = false, on = false; };   // lit: under the finger, or the controller's; on: Shift, held down
void Draw(UiPainter& ui, const QRect& r, const QString& label, Kind kind, State state, bool rosa);
void Enter(UiPainter& ui, QPoint at);  // OK's arrow, 40 x 28

// What is typed, a line under each letter's place, the one where the next goes brighter. at: the first letter's corner
inline constexpr int PlaceStep = 64, PlaceWide = 56, PlaceHigh = 76;
void Letters(UiPainter& ui, QPoint at, const QString& text, int most);
}

#endif
