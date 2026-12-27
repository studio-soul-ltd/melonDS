/*
    Duotone: a button held on past the screen its press was for (GPL-3.0, same as melonDS).
    Duotone's docs/EMULATOR_UI.md "Button edges", card ahzuyiib.

    B closes the Keys and buttons page while the finger is still on it. The next frame the page is
    gone and the Menus behind it are asked: B is down, and by their own count it wasn't before, so
    it closed Options too. Every screen that closes on a press had that behind it.

    So a press belongs to the screen that had the buttons when it came. Once that screen no longer
    takes them, what is still down is nobody's: the shell hides it from every screen until it is let
    go. The game is not a screen: with none over it, it gets the buttons as they are (the player
    walks on with a direction held as a menu closes).

    One frame: begin(), then before each screen is asked (front to back) reach() and shown(), then
    end() with the screen the walk ended at. No Qt, no shell (tests/ButtonHoldTests.cpp).
    Emulator thread only.
*/
#ifndef BUTTONHOLD_H
#define BUTTONHOLD_H

#include "types.h"

class ButtonHold
{
public:
    // this frame's buttons (active high)
    void begin(melonDS::u32 down)
    {
        before = now;
        now = down;
        left &= down;
        passed = false;
    }

    // `screen` is asked next. The walk has come past the one that had the buttons last frame: it
    // didn't take them, so what it leaves held is nobody's.
    void reach(const void* screen)
    {
        if (passed) left |= before & now;
        passed = owner && screen == owner;
    }

    // the walk ended: the screen that took the buttons or stopped them (null: none did)
    void end(const void* by) { owner = by; }

    melonDS::u32 leftOver() const { return left; }   // down, and nobody's
    melonDS::u32 held() const { return now & ~left; }
    melonDS::u32 pressed() const { return held() & ~before; }

private:
    melonDS::u32 now = 0, before = 0, left = 0;
    const void* owner = nullptr;
    bool passed = false;
};

#endif
