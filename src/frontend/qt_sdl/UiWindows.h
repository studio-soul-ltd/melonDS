/*
    Duotone: the two windows our own pages stand in, as the approved pictures have them (GPL-3.0, same as melonDS).
    Both are laid out in the game's pixels, 4 wide, from the corner inside the frame:
        UiWhole   nearly the whole screen, 460 x 250: Credits, the PC, the gadgets. The last 24 rows are the black foot.
        UiSmall   in the middle, 400 x 208, a blue bar at its top and the black foot: the report page, the account's.
*/
#ifndef UIWINDOWS_H
#define UIWINDOWS_H

#include "UiPainter.h"

// What A does goes on from here: the game's gold arrow head, eight of its pixels each way
namespace UiSigns
{
inline void Onward(UiPainter& ui, QPoint at)
{
    ui.pixels(at, 4, {" oo     ", "o##oo   ", "o####oo ", "o######o", "o######o", "o####oo ", "o##oo   ", " oo     "}, {{'#', UiColours::More()[1].second}, {'o', UiColours::More()[0].second}});
}
}

namespace UiWhole
{
constexpr int Dot = 4;
constexpr int P(int at) { return 40 + at * Dot; }
constexpr QRect At(int x, int y, int w, int h) { return QRect(P(x), P(y), w * Dot, h * Dot); }

constexpr QRect Window(34, 34, 1852, 1012), Foot = At(0, 226, 460, 24);
constexpr QRect Close(1674, 950, 84, 84), Back(1770, 950, 84, 84);   // the cross and the arrow
}

namespace UiSmall
{
constexpr int Dot = 4;
constexpr int X(int at) { return 160 + at * Dot; }
constexpr int Y(int at) { return 124 + at * Dot; }
constexpr QRect At(int x, int y, int w, int h) { return QRect(X(x), Y(y), w * Dot, h * Dot); }

constexpr QRect Window(154, 118, 1612, 844), Title = At(0, 0, 400, 24), Foot = At(0, 184, 400, 24);
constexpr QRect Close(1558, 870, 84, 84), Back(1654, 870, 84, 84);
// The pieces: the bar at the top, what is under it, the bar at the foot
constexpr QRect Top(154, 118, 1612, 102), Middle(154, 220, 1612, 636), Bottom(154, 856, 1612, 106);

// The foot's buttons, `count` of them in the middle
constexpr QRect ButtonAt(int i, int count) { return At(202 - 67 * count + 134 * i, 186, 130, 20); }

inline void Frame(UiPainter& ui)
{
    ui.window(Window, UiGround::Flat(UiColours::Well), UiColours::RowOf(UiState::Plain).line);
    ui.at(Dot).titleBar(Title);
    ui.at(Dot).promptBar(Foot);
}
inline void Signs(UiPainter& ui)
{
    ui.part(Close.topLeft() + QPoint(10, 10), Dot, "sign.close");
    ui.part(Back.topLeft() + QPoint(10, 10), Dot, "sign.back");
}
}

#endif
