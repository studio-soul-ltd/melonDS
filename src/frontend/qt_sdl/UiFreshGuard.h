/*
    Duotone: what has just opened takes no second click (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md.

    A window, or a next page, may open under the finger that asked for it. The second click of a double click would then
    choose something there unread. So it takes only a press that BEGAN when it had stood for a moment; the ways back (B,
    NO, the cross) count at once, and so does what does no harm. The same for touch, the mouse, A and Enter.

        fresh.opened();                 a window or a page comes up
        fresh.pressed(Hand::Pointer);        a finger or the mouse goes down, on whatever (Hand::Button: A, Enter)
        if (fresh.counts(Hand::Pointer)) ...  at the end of that press

    Each hand has its own time: A pressed later doesn't make a finger count that came down too soon and still rests there.

    Real time: how fast a hand is has nothing to do with the game's speed. A test says how long it has stood instead.
*/
#ifndef UIFRESHGUARD_H
#define UIFRESHGUARD_H

#include <QElapsedTimer>

class UiFreshGuard
{
public:
    static constexpr int StandsMs = 500;

    enum class Hand { Pointer, Button };

    void opened() { clock.start(); stood[0] = stood[1] = -1; }
    void pressed(Hand by) { stood[int(by)] = asIf >= 0 ? asIf : clock.isValid() ? clock.elapsed() : StandsMs; }
    bool counts(Hand by) const { return stood[int(by)] >= StandsMs; }
    void standFor(qint64 ms) { asIf = ms; }   // tests: every press comes this long after the opening; less than 0: real time

private:
    QElapsedTimer clock;
    qint64 stood[2] = {-1, -1};               // of each hand: how long it had stood when the press began; -1: no press since it opened
    qint64 asIf = -1;
};

#endif
