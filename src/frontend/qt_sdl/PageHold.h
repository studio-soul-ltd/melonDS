/*
    Duotone: no page of the level-up card goes unseen (GPL-3.0, same as melonDS). LevelUpCard.h;
    Duotone's docs/EMULATOR_BATTLE_UI.md "The level-up card's pages".

    The game turns its stats box on A, B or a touch as soon as the box is drawn, a few frames after
    it opens. Our card is still on its way up then, so a player who taps on quickly turned the gains
    before seeing them, or closed the new totals the same way. So the game doesn't get those presses
    until the page has been on the screen whole for Seen frames. What is pressed meanwhile stays
    from it until it is let go: the hold's end is no press.

    Most is the way out when nothing paints (the window is hidden): the battle never waits for a
    picture nobody makes.

    One frame: page() when the game's page has been read; painted() from the paint that has it whole;
    keep() with what is down before the game gets it. No Qt, no shell (tests/PageHoldTests.cpp).
    With the shell's mutex held.
*/
#ifndef PAGEHOLD_H
#define PAGEHOLD_H

#include "types.h"

class PageHold
{
public:
    static constexpr int Seen = 12, Most = 60;   // the game's frames

    void page(int now)   // 0: none up
    {
        if (now != up) { up = now; frames = seen = 0; whole = false; return; }
        frames++;
        if (whole) seen++;
    }
    void painted() { whole = true; }
    bool holds() const { return up && seen < Seen && frames < Most; }

    // `down`: what the player holds that turns a page. Answers what of it the game doesn't get
    melonDS::u32 keep(melonDS::u32 down)
    {
        kept &= down;
        if (holds()) kept |= down;
        return kept;
    }

private:
    int up = 0;
    int frames = 0, seen = 0;   // since it came up / since it was whole on the screen
    bool whole = false;
    melonDS::u32 kept = 0;
};

#endif
