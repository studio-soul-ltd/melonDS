/*
    Duotone: this window's fast forward (GPL-3.0, same as melonDS): on or off, and how fast. Duotone
    docs/COOP.md "One fast forward for the room"; unit tests: tests/FastForwardTests.cpp.

    Everything that switches it or picks a speed asks here (the keys, >>, the options, a test), and the
    emulator thread settles it once a frame. In a co-op room the room decides, from both players' asks
    (Duotone coop/client/src/speed.rs): what a partner chose runs here too, and is never saved as ours.
*/
#ifndef FASTFORWARD_H
#define FASTFORWARD_H

#include <atomic>
#include <iterator>
#include <optional>

class FastForward
{
public:
    // The options' speeds: 2x, 3x, 4x, as fast as possible
    static constexpr double Steps[] = {120, 180, 240, 1000};
    static constexpr int StepCount = int(std::size(Steps));
    static int StepOf(double fps)
    {
        for (int i = 0; i < StepCount; i++) if (fps <= Steps[i] + 1) return i;
        return StepCount - 1;
    }

    // On or off, and the frames a second while it is on
    struct Speed { bool on = false; double fps = Steps[StepCount - 1]; };
    // What our player asked for since the last frame
    struct Ask { std::optional<bool> on; std::optional<double> fps; };

    // ---- any thread ----
    void toggle() { switching = Toggle; }
    void switchTo(bool on) { switching = on ? On : Off; }
    // our player's own pick: for the room too, and kept after it
    void pick(double fps) { ours = fps; picked = fps; }
    // the config's speed at the start: nobody picked it just now, so a room isn't told
    void start(double fps) { ours = fps; now = fps; }
    // ... after melonDS's own settings window: a pick only when it is another one
    void fromConfig(double fps) { if (fps != ours) pick(fps); }
    // the speed fast forward has now, a pick on its way included: what the screens show
    double fps() const { const double p = picked; return p > 0 ? p : now.load(); }
    // the same as a multiple of the game's speed; 0 = Max
    int times() const { const double f = fps(); return f >= 999 ? 0 : int(f / 60.0 + 0.5); }

    // ---- the emulator thread, once a frame ----
    // toggleKey: pressed now; holdKey: down. `room(speed, ask)` gives the room's Speed, or nothing when there is no
    // room. Returns what this window runs at.
    template <typename Room> Speed frame(bool toggleKey, bool holdKey, Room&& room)
    {
        std::optional<bool> wanted;   // what our player switches it to
        const Switching asked = switching.exchange(None);
        if (asked == On || asked == Off) wanted = asked == On;
        else if ((asked == Toggle) != toggleKey) wanted = !(held ? stays : on);

        // The hold key: fast until it is let go, then as it was. What is switched meanwhile counts from then.
        Ask ask;
        if (!held && !holdKey) ask.on = wanted;
        else
        {
            if (!held) { stays = on; ask.on = true; }
            stays = wanted.value_or(stays);
            if (!holdKey && !stays) ask.on = false;
            held = holdKey;
        }
        double p = picked;
        if (p > 0) ask.fps = p;
        const std::optional<Speed> theRooms = room(Speed{on, now}, ask);
        const Speed next = theRooms ? *theRooms : Speed{ask.on.value_or(on), ours};
        on = next.on;
        now = next.fps;
        picked.compare_exchange_strong(p, 0);   // (another pick since: the next frame's)
        return next;
    }

private:
    enum Switching { None, On, Off, Toggle };
    std::atomic<Switching> switching {None};
    std::atomic<double> picked {0};                    // a speed asked for, until the next frame (0 = none)
    std::atomic<double> ours {Steps[StepCount - 1]};   // our player's own speed (the config's)
    std::atomic<double> now {Steps[StepCount - 1]};    // the speed fast forward has: ours, or the room's
    // the emulator thread's
    bool on = false;
    bool held = false, stays = false;   // the hold key is down; what stays when it is let go
};

#endif
