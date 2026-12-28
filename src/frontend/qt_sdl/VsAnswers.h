/*
    Duotone: how the partner's VS question on the map is answered in the new look (GPL-3.0, same as melonDS).
    VsPrompt.h; Duotone docs/MENUS.md "The partner's VS question".

    It comes up by itself, while the player walks or talks. So its buttons are its own only where the player stands free
    on the map (`free`): there the D-pad goes between ACCEPT and DECLINE, A is the one picked, B is DECLINE, and the
    game gets none, as with a question of its own. Until then the buttons are the game's, and a finger can answer.
    No press counts that began before the question had stood for a moment (UiFreshGuard): not A, not a finger, and B
    neither, which a player who runs holds down. No shell (tests/VsPromptLookTests.cpp).
*/
#ifndef VSANSWERS_H
#define VSANSWERS_H

#include "UiFreshGuard.h"

class VsAnswers
{
public:
    enum Answer { None = -1, Accept, Decline };

    // Every frame: it is on the map now, and its buttons are its own. number: which question; another one is new again
    void now(bool shown, bool free, unsigned number = 0)
    {
        free = free && shown;
        if ((shown && !up) || (free && !mine) || number != asked) { fresh.opened(); picked = Accept; }
        up = shown;
        mine = free;
        asked = number;
    }
    bool takesButtons() const { return mine; }
    int pointed() const { return mine ? picked : None; }

    // A button was just pressed, while they are its own
    void point(Answer at) { picked = at; }
    Answer a() { return press(picked); }
    Answer b() { return press(Decline); }
    // A finger, or the mouse: down somewhere on it, then lifted on one of the two
    void fingerDown() { fresh.pressed(UiFreshGuard::Hand::Pointer); }
    Answer lifted(Answer on) const { return fresh.counts(UiFreshGuard::Hand::Pointer) ? on : None; }

    void standFor(int ms) { fresh.standFor(ms); }   // tests (UiFreshGuard)

private:
    Answer press(Answer gives)
    {
        fresh.pressed(UiFreshGuard::Hand::Button);
        return fresh.counts(UiFreshGuard::Hand::Button) ? gives : None;
    }
    UiFreshGuard fresh;
    Answer picked = Accept;
    bool up = false, mine = false;
    unsigned asked = 0;
};

#endif
