/*
    Duotone: what has just opened takes no second click (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md.

    A window, or a next page, may open under the finger that asked for it. The second click of a double click would then
    choose something there unread. So it takes only a press that BEGAN when it had stood for a moment; the ways back (B,
    NO, the cross) count at once, and so does what does no harm. The same for touch, the mouse, A and Enter.

        fresh.opened();                 a window or a page comes up
        fresh.pressed();                a finger, the mouse or a button goes down, on whatever
        if (fresh.counts()) ...         at the end of that press

    Real time: how fast a hand is has nothing to do with the game's speed. A test says how long it has stood instead.
*/
#ifndef UIFRESHGUARD_H
#define UIFRESHGUARD_H

#include <QElapsedTimer>

class UiFreshGuard
{
public:
    static constexpr int StandsMs = 500;

    void opened() { clock.start(); stood = -1; }
    void pressed() { stood = asIf >= 0 ? asIf : clock.isValid() ? clock.elapsed() : StandsMs; }
    bool counts() const { return stood >= StandsMs; }
    void standFor(qint64 ms) { asIf = ms; }   // tests: every press comes this long after the opening; less than 0: real time

private:
    QElapsedTimer clock;
    qint64 stood = -1, asIf = -1;             // how long it had stood when the press began; -1: no press since it opened
};

#endif
