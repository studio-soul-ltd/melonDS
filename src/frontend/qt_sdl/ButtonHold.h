/*
    Duotone: a button held on past the screen its press was for (GPL-3.0, same as melonDS).
    Duotone's docs/EMULATOR_UI.md "Button edges", card ahzuyiib.

    B closes the Keys and buttons page while the finger is still on it. The next frame the page is
    gone and the Menus behind it are asked: B is down, and by their own count it wasn't before, so
    it closed Options too. Every screen that closes on a press had that behind it.

    So a press belongs to the screen that had the buttons when it came. Once that screen no longer
    takes them, what is still down is nobody's: the shell hides it from every screen until it is let
    go. The game isn't a screen: it gets the buttons as they are (the player walks on with a direction
    held as a menu closes), but for those a screen on the way keeps from it (AppScreen::keepsButtons) and
    those that stay with the screen that had them (AppScreen::eatsButtons: eaten() until they are let go).

    One frame: begin(); then, front to back, reach() before each screen is asked, which gets held()
    and pressed() and never leftOver(); then end() with the screen the walk ended at. A frame in which
    no screen is asked (the emulator paused): paused(). No Qt, no shell (tests/ButtonHoldTests.cpp).
    Emulator thread only.
*/
#ifndef BUTTONHOLD_H
#define BUTTONHOLD_H

#include "types.h"

class ButtonHold
{
public:
    // This frame's buttons (active high). finger: the direction the player really holds; in menus
    // the stick's, and in fast forward the D-pad's, comes in `buttons` as short presses with gaps
    // (IronStick.h), and a gap isn't a letting go
    void begin(melonDS::u32 buttons, melonDS::u32 finger)
    {
        next(buttons, buttons | finger);
        passed = false;
    }

    // `screen` is asked next. The walk has come past the one that had the buttons last frame: it
    // didn't take them, so what it leaves held is nobody's.
    void reach(const void* screen)
    {
        if (passed) left |= wasReal & real;
        passed = owner && screen == owner;
    }

    // the walk ended: the screen that took the buttons or stopped them (null: none did); of those it
    // had, the game doesn't get `eats` either, however long they are held after it has gone
    void end(const void* by, melonDS::u32 eats = 0)
    {
        owner = by;
        gone |= real & ~left & eats;
    }

    // the emulator stands still: a button pressed meanwhile (the report page's) is no screen's
    void paused(melonDS::u32 buttons)
    {
        next(buttons, buttons);
        left |= real & ~wasReal;
    }

    // after begin(): a page only stands there until the next one comes (StatsTrip.h). All that is down is
    // nobody's, and stays so on the next one until it is let go
    void nobodys() { left |= real | down; }

    melonDS::u32 leftOver() const { return down & left; }   // down, and nobody's
    melonDS::u32 eaten() const { return down & gone; }      // down, and not the game's either
    melonDS::u32 held() const { return down & ~left; }
    melonDS::u32 pressed() const { return held() & ~wasDown; }

private:
    void next(melonDS::u32 buttons, melonDS::u32 really)
    {
        wasDown = down;
        wasReal = real;
        down = buttons;
        real = really;
        left &= real;
        gone &= real;
    }

    melonDS::u32 down = 0, wasDown = 0;   // as they come, with the gaps
    melonDS::u32 real = 0, wasReal = 0;   // as the player holds them
    melonDS::u32 left = 0;                // ... and nobody's
    melonDS::u32 gone = 0;                // ... and kept from the game until they are let go
    const void* owner = nullptr;
    bool passed = false;
};

#endif
