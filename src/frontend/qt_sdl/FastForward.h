/*
    Duotone: this window's fast forward (GPL-3.0, same as melonDS): on or off, and how fast. Duotone
    docs/COOP.md "One fast forward for the room"; unit tests: tests/FastForwardTests.cpp.

    Everything that switches it or picks a speed asks here (the keys, >>, the options, a test), and the
    emulator thread settles it once a frame. For a guest in a co-op room the host's counts (Duotone
    coop/client/src/speed.rs): it runs here too, what the guest asks for does nothing, and out of the room
    their own is back, on or off and how fast.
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
    static constexpr const char* StepNames[] = {"2x", "3x", "4x", "Max"};
    static constexpr int StepCount = int(std::size(Steps));
    static int StepOf(double fps)
    {
        for (int i = 0; i < StepCount; i++) if (fps <= Steps[i] + 1) return i;
        return StepCount - 1;
    }

    // On or off, and the frames a second while it is on
    struct Speed { bool on = false; double fps = Steps[StepCount - 1]; };

    // ---- any thread ----
    void toggle() { switching = Toggle; }
    void switchTo(bool on) { switching = on ? On : Off; }
    // our player's own speed (the config's)
    void pick(double fps) { ours = fps; }
    // a co-op room's host says how fast: our player's pick doesn't show until they leave
    bool hostPicks() const { return hosts > 0; }
    // the speed fast forward has now: what the screens show
    double fps() const { const double h = hosts; return h > 0 ? h : ours.load(); }
    // the same as a multiple of the game's speed; 0 = Max
    int times() const { const double f = fps(); return f >= 999 ? 0 : int(f / 60.0 + 0.5); }

    // ---- the emulator thread, once a frame ----
    // toggleKey: pressed now; holdKey: down. `room(own)` is told what this window wants, and gives a guest the
    // host's Speed (fps 0: an older game, which doesn't say how fast), anybody else nothing. Returns what this
    // window runs at.
    template <typename Room> Speed frame(bool toggleKey, bool holdKey, Room&& room)
    {
        const bool before = stays;
        const Switching asked = switching.exchange(None);
        if (asked == On || asked == Off) stays = asked == On;
        else if ((asked == Toggle) != toggleKey) stays = !stays;

        const Speed own{stays || holdKey, ours};
        const std::optional<Speed> theirs = room(own);
        hosts = theirs ? theirs->fps : 0;
        if (!theirs) return own;
        stays = before;   // (a guest's keys and buttons do nothing, also not for when they leave the room)
        return {theirs->on, fps()};
    }

private:
    enum Switching { None, On, Off, Toggle };
    std::atomic<Switching> switching {None};
    std::atomic<double> ours {Steps[StepCount - 1]};
    std::atomic<double> hosts {0};   // the host's speed; 0 = ours counts
    bool stays = false;              // ours, on without the hold key (the emulator thread's)
};

#endif
