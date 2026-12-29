/*
    Duotone: the DS buttons as a menu screen gets them (GPL-3.0, same as melonDS). docs/MENUS.md.
    Its own small header so a screen outside the menus (the Moves screen's parts, Moves.h) can take
    the menus' button handling without all of MenuScreens.h. MenuPadRepeat::step is in
    MenuScreens.cpp.
*/
#ifndef MENUPAD_H
#define MENUPAD_H

#include <QtGlobal>

#include "types.h"

// The DS buttons of one frame, as the screen gets them (presses, with repeats for held directions)
struct MenuPad
{
    int dx = 0, dy = 0;                   // a step (D-pad / stick, repeated while held)
    bool a = false, b = false, x = false, y = false, l = false, r = false, start = false, select = false;
    bool any() const { return dx || dy || a || b || x || y || l || r || start || select; }
};

// An A that would forget a move does nothing this soon after the A before it: neither a quick double
// press nor A mashed answers its own question (MoveOfferScreen, MovesPage). now: the overlay clock's.
class DoublePress
{
public:
    static constexpr int Ms = 400;
    void pressed(qint64 now) { last = now; }   // the question is up, or A came again too soon
    bool tooSoon(qint64 now) const { return now - last < Ms; }
private:
    qint64 last = -Ms;
};

// The DS buttons of each frame turned into a MenuPad: presses, and a held direction as a step at
// once, then after 18 frames every 5 (the analog stick and fast forward already pace it in real
// time: IronStick pulses it, so each pulse is a fresh press). The menus' screens get theirs from
// MenuScreens; a screen outside the menus (the Moves page, MovesPage.h) keeps its own.
class MenuPadRepeat
{
public:
    // the DS buttons of this frame (active low, bits 0-11)
    MenuPad step(melonDS::u32 mask);
    // the buttons down now are not presses (the ones that opened a screen)
    void swallow() { prevPressed = 0xFFF; }
private:
    melonDS::u32 prevPressed = 0;
    int repeatDir = 0, repeatFrames = 0;
};

#endif
