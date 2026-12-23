/*
    Duotone: whether the world effects slow the game down, the unit tests (EffectsWatch.h; Duotone
    docs/WORLD_EFFECTS.md "On a slow computer"): what makes the watch due, how long it takes, and
    everything that must not: a fast game, a slow one with cheap effects, hiccups, fast forward or the
    window in the back, loading and a laptop waking up, a card without a timer.

        cmake --build <build> --target duotone-effectswatch-tests && <build>/duotone-effectswatch-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include "EffectsWatch.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what.c_str());
}

constexpr double Wanted = 1 / 59.83;

struct Play
{
    EffectsWatch watch;

    // `seconds` of frames of `ms`, `effects` ms of each the effects'; the seconds until it is due, -1 never
    double go(double seconds, double ms, double effects, bool counts = true)
    {
        for (double t = 0; t < seconds; t += ms / 1000)
        {
            watch.frame({ms / 1000, Wanted, effects < 0 ? -1 : effects / 1000, counts});
            if (watch.due()) return t;
        }
        return -1;
    }
};

void slow()
{
    const double at = Play().go(120, 25, 8);
    check(at >= EffectsWatch::Settle + EffectsWatch::Patience && at < 50, "40 fps with 8 ms of effects: due within a minute (" + std::to_string(at) + " s)");
    check(Play().go(120, 33.4, 9) > 0, "30 fps with 9 ms of effects");
    check(Play().go(300, 160, 60) > 0, "6 fps: too few frames in two seconds, longer stretches");
    check(Play().go(120, 18.5, 4) > 0, "54 fps with 4 ms");

    Play p;
    p.go(120, 25, 8);
    for (int i = 0; i < 200; i++) p.watch.frame({0.0167, Wanted, 0.008, true});
    check(!p.watch.due(), "due, and the game runs well again before anything was done: not due");
}

void fine()
{
    check(Play().go(600, 16.7, 8) < 0, "full speed: whatever the effects take");
    check(Play().go(600, 17.6, 8) < 0, "a frame or two a second short: full speed");
    check(Play().go(600, 25, 2.3) < 0, "a slow game with cheap effects");
    check(Play().go(600, 60, 6) < 0, "a very slow game: 6 ms of 60 aren't what is wrong");
    check(Play().go(600, 25, -1) < 0, "no timer on the card: never");
}

void broken()
{
    Play hiccups;
    for (int i = 0; i < 100; i++) { check(hiccups.go(1.7, 16.7, 8) < 0, "a hiccup every two seconds"); hiccups.go(0.2, 200, 8); }

    Play waves;
    for (int i = 0; i < 20; i++) { check(waves.go(20, 25, 8) < 0, "slow for twenty seconds at a time"); waves.go(6, 16.7, 8); }

    check(Play().go(600, 25, 8, false) < 0, "slow frames that don't count: fast forward, the window in the back");
    Play menus;
    double due = -1;
    for (int i = 0; i < 20 && due < 0; i++) { menus.go(3, 16.7, 8, false); due = menus.go(6, 25, 8); }
    check(due >= 0, "slow whenever it counts, with menus and battles between: due");

    Play asleep;
    asleep.go(20, 25, 8);
    asleep.watch.frame({3600, Wanted, 0.008, true});
    check(asleep.watch.slowSince() == 0, "the laptop slept: what was before is forgotten");
    check(asleep.go(EffectsWatch::Settle + EffectsWatch::Patience - 1, 25, 8) < 0, "... and the first seconds after say nothing");
}
}

int main()
{
    slow();
    fine();
    broken();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
