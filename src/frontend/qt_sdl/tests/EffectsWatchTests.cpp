/*
    Duotone: whether the world effects slow the game down, the unit tests (EffectsWatch.h; Duotone
    docs/WORLD_EFFECTS.md "On a slow computer"): what starts a trial, how long it takes, how each trial
    ends, everything that must not count, and what is made of a frame's readings. The numbers are written
    out here, not taken from the class: a rule that changes must turn one of these red.

        cmake --build <build> --target duotone-effectswatch-tests && <build>/duotone-effectswatch-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <string>

#include "EffectsWatch.h"

namespace
{
using Phase = EffectsWatch::Phase;

int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what.c_str());
}

constexpr double Wanted = 1 / 59.83;

// A computer: a frame's time with the effects and without, and the effects' own reading, ms.
struct Computer { double with, effects, without; };
constexpr Computer SlowCard {25, 8, 17};        // the graphics card is what it waits for
constexpr Computer SlowProcessor {22, 5, 21.6}; // the card is idle beside it
constexpr Computer Fine {16.7, 8, 16.7};

struct Play
{
    EffectsWatch watch;

    void frame(double ms, double effects, bool counts = true)
    {
        watch.frame({ms / 1000, Wanted, effects < 0 ? -1 : effects / 1000, counts, !watch.effectsOff()});
    }
    // `seconds` of play, or until the phase changes; how long that took, -1 when it didn't
    double go(double seconds, const Computer& c, bool counts = true)
    {
        const Phase was = watch.phase();
        for (double t = 0; t < seconds;)
        {
            const double ms = watch.effectsOff() ? c.without : c.with;
            if (ms <= 0) { check(false, "a computer's frame takes time"); return -1; }
            frame(ms, c.effects, counts);
            t += ms / 1000;
            if (watch.phase() != was) return t;
        }
        return -1;
    }
    Phase after(double seconds, const Computer& c) { go(seconds, c); return watch.phase(); }
};

// A trial on its way
Play onTrial(const Computer& c) { Play p; p.go(120, c); check(p.watch.phase() == Phase::Trial, "a trial starts"); return p; }

bool between(double t, double from, double to) { return t >= from && t <= to; }

void slow()
{
    const double at = Play().go(120, SlowCard);
    check(between(at, 40, 41.5), "40 fps with 8 ms of effects: ten seconds' rest, thirty of play, a trial (" + std::to_string(at) + " s)");
    check(Play().go(120, {33.4, 9, 24}) > 0, "30 fps with 9 ms of effects");
    check(Play().go(300, {160, 60, 100}) > 0, "6 fps: too few frames in two seconds, longer stretches");
    check(Play().go(120, {18.35, 4, 16.7}) > 0, "54.5 fps with 4 ms");
    check(Play().go(120, {25, 5.3, 20}) > 0, "effects of 21%");

    Play few;
    few.go(10.1, {250, 100, 150});
    few.go(4, {250, 100, 150});
    check(few.watch.slowSince() == 0, "4 fps: sixteen frames in four seconds aren't a stretch");
    few.go(1.5, {250, 100, 150});
    check(few.watch.slowSince() == 5, "... twenty are, of five seconds");

    Play well;
    well.go(35, SlowCard);
    check(well.watch.slowSince() > 20, "slow for twenty seconds and more");
    well.go(4, Fine);
    check(well.watch.slowSince() == 0, "one good stretch starts it over");
}

void fine()
{
    check(Play().go(600, Fine) < 0, "full speed: whatever the effects take");
    check(Play().go(600, {17.6, 8, 16.7}) < 0, "a frame or two a second short: full speed");
    check(Play().go(600, {25, 2.3, 23}) < 0, "a slow game with cheap effects");
    check(Play().go(600, {25, 3.75, 21}) < 0, "effects of 15%");
    check(Play().go(600, {25, 4.8, 20}) < 0, "effects of 19%");
    check(Play().go(600, {60, 6, 54}) < 0, "a very slow game: 6 ms of 60 aren't what is wrong");
    check(Play().go(600, {25, -1, 17}) < 0, "no timer on the card: never");
}

// Something else on the computer makes some of the readings long: a low one is taken.
void busyReadings()
{
    Play p, q;
    for (int i = 0; i < 20000; i++) p.frame(25, i % 3 ? 9 : 2);
    check(p.watch.phase() == Phase::Watching && p.watch.slowSince() == 0, "two readings of three are long: the third says what the effects take");
    for (int i = 0; i < 1700; i++) q.frame(25, i % 6 ? 9 : 2);
    check(q.watch.phase() == Phase::Trial, "... one short one of six doesn't");
}

void broken()
{
    Play hiccups;
    for (int i = 0; i < 100; i++) { check(hiccups.go(1.7, Fine) < 0, "a hiccup every two seconds"); hiccups.go(0.2, {200, 8, 200}); }

    Play waves;
    for (int i = 0; i < 20; i++) { check(waves.go(20, SlowCard) < 0, "slow for twenty seconds at a time"); waves.go(6, Fine); }

    check(Play().go(600, SlowCard, false) < 0, "slow frames that don't count: fast forward, the window in the back");
    Play menus;
    double at = -1;
    for (int i = 0; i < 20 && at < 0; i++) { menus.go(3, Fine, false); at = menus.go(6, SlowCard); }
    check(at >= 0, "slow whenever it counts, with menus and battles between: a trial");

    Play rested;
    rested.go(10.1, SlowCard);
    rested.go(0.1, SlowCard, false);
    rested.go(2.8, SlowCard);
    check(rested.watch.slowSince() == 0, "the first second after a menu says nothing");
    rested.go(0.4, SlowCard);
    check(rested.watch.slowSince() > 0, "... the two after it do");

    Play notDrawn;
    for (int i = 0; i < 4000; i++) notDrawn.watch.frame({0.025, Wanted, 0.008, true, false});
    check(notDrawn.watch.phase() == Phase::Watching, "a picture without the effects says nothing about them");

    Play loaded;
    loaded.go(35, SlowCard);
    loaded.frame(3600e3, 8);
    check(loaded.watch.slowSince() == 0, "an hour in one frame: what was before is forgotten");
    const double again = loaded.go(120, SlowCard);
    check(between(again, 40, 41.5), "... and it starts as at the start (" + std::to_string(again) + " s)");
}

void trials()
{
    Play p = onTrial(SlowCard);
    check(p.watch.effectsOff(), "a trial: they are off");
    const double took = p.go(60, SlowCard);
    check(between(took, 5, 5.5), "a second's rest and four of play (" + std::to_string(took) + " s)");
    check(p.watch.phase() == Phase::TooMuch && p.watch.effectsOff(), "8 ms won back of 8: too much, off");
    check(std::abs(p.watch.with().took - 0.025) < 1e-6 && std::abs(p.watch.without().took - 0.017) < 1e-6, "... and both sides are told");
    check(p.go(600, Fine) < 0 && p.watch.phase() == Phase::TooMuch, "... for good");

    Play q = onTrial(SlowProcessor);
    check(q.after(60, SlowProcessor) == Phase::Kept && !q.watch.effectsOff(), "a slow processor: 0.4 ms won back of 5: they stay");
    check(q.go(600, SlowCard) < 0, "... and it isn't tried again");

    check(onTrial({25, 8, 20}).after(60, {25, 8, 20}) == Phase::TooMuch, "5 ms of 8 won back");
    check(onTrial({25, 8, 20.5}).after(60, {25, 8, 20.5}) == Phase::Kept, "4.5 of 8 isn't enough");
    check(onTrial({18.5, 4, 16.71}).after(60, {18.5, 4, 16.71}) == Phase::TooMuch, "54 fps: all there was to win, back at full speed");
    check(onTrial({18.5, 4, 18.3}).after(60, {18.5, 4, 18.3}) == Phase::Kept, "... and hardly any of it");
    check(onTrial({25, 8, 27}).after(60, {25, 8, 27}) == Phase::Kept, "slower without them: the computer is busy");
    check(onTrial(SlowCard).after(60, {25, 8, 20.5}) == Phase::Kept, "off, and not much quicker");

    // The quickest of the last ten seconds is what the trial is held against.
    Play uneven;
    uneven.go(31, {30, 8, 22});
    uneven.go(4.2, {20, 8, 19});
    uneven.go(60, {30, 8, 22});
    check(uneven.watch.phase() == Phase::Trial && uneven.after(60, {30, 8, 19}) == Phase::Kept, "a computer now busier, now less: the quick stretch counts");
    Play before;
    before.go(16, {20, 8, 19});
    before.go(60, {30, 8, 22});
    check(before.watch.phase() == Phase::Trial && before.after(60, {30, 8, 22}) == Phase::TooMuch, "... but not one from half a minute before");
}

void trialsBrokenOff()
{
    Play p = onTrial(SlowCard);
    p.go(3, SlowCard);
    check(p.watch.phase() == Phase::Trial, "three seconds of a trial");
    p.frame(17, 8, false);
    check(p.watch.phase() == Phase::Watching && !p.watch.effectsOff(), "a battle, a menu or fast forward in it: they are back at once");
    check(p.watch.slowSince() == 0, "... and nothing of it is kept");
    const double again = p.go(120, SlowCard);
    check(between(again, 31, 33) && p.watch.phase() == Phase::Trial, "... the next trial after another thirty seconds (" + std::to_string(again) + " s)");

    p.frame(700, 8);
    check(p.watch.phase() == Phase::Watching, "a stall in it, the same");
    check(between(p.go(120, SlowCard), 40, 41.5), "... with the longer rest");
    p.frame(17, 8, false);
    check(p.watch.phase() == Phase::Kept, "the third one broken off: they stay");

    Play first = onTrial(SlowCard);
    first.frame(17, 8, false);
    check(first.watch.phase() == Phase::Watching, "broken off in its first second, while it rests");

    Play told;
    told.watch.giveUp();
    check(told.watch.phase() == Phase::TooMuch && told.watch.effectsOff(), "known from another window");
}

// What is made of the readings
EffectsWatch::Reading reading()
{
    EffectsWatch::Reading r;
    r.took = 0.02;
    r.gameFps = r.askedFps = 60;
    r.graphicsMs = 5;
    r.processorMs = 1;
    return r;
}

template <class Change> EffectsWatch::Frame of(Change change)
{
    EffectsWatch::Reading r = reading();
    change(r);
    return EffectsWatch::Of(r);
}

void readings()
{
    using R = EffectsWatch::Reading;
    const auto same = [](double a, double b) { return std::abs(a - b) < 1e-9; };
    const EffectsWatch::Frame f = EffectsWatch::Of(reading());
    check(same(f.took, 0.02) && same(f.wanted, 1 / 60.0) && same(f.effects, 0.005) && f.counts && f.drawn, "an ordinary frame");

    check(same(of([](R& r) { r.processorMs = 7; }).effects, 0.007), "the processor's time when it is the longer");
    check(same(of([](R& r) { r.processorMs = -1; }).effects, 0.005), "no processor's time (no sun): the card's");
    check(of([](R& r) { r.graphicsMs = -1; }).effects < 0, "no timer on the card: not known, whatever the processor took");

    check(same(of([](R& r) { r.refresh = 30; }).wanted, 1 / 60.0), "a 30 Hz display without vsync holds nothing back");
    check(same(of([](R& r) { r.refresh = 48; r.vsync = 1; }).wanted, 1 / 48.0), "a 48 Hz display with vsync does");
    check(same(of([](R& r) { r.refresh = 60; r.vsync = 2; }).wanted, 1 / 30.0), "vsync every second refresh of 60 Hz: 30 a second");
    check(same(of([](R& r) { r.refresh = 144; r.vsync = 1; }).wanted, 1 / 60.0), "a 144 Hz display: the game's speed");
    check(same(of([](R& r) { r.vsync = 1; }).wanted, 1 / 60.0), "a display nobody knows: the game's speed");
    check(same(of([](R& r) { r.gameFps = r.askedFps = 50; }).wanted, 0.02), "another game speed in the settings");

    check(!of([](R& r) { r.fastForward = true; }).counts, "fast forward doesn't count");
    check(!of([](R& r) { r.askedFps = 30; }).counts, "nor slow motion");
    check(!of([](R& r) { r.recording = true; }).counts, "nor a recording");
    check(!of([](R& r) { r.front = false; }).counts, "nor the app in the back");
    check(!of([](R& r) { r.free = false; }).counts, "nor a battle, a script or a menu");
    check(!of([](R& r) { r.drawn = false; }).drawn && of([](R& r) { r.drawn = false; }).counts, "a picture without the effects counts in a trial only");
}
}

int main()
{
    slow();
    fine();
    busyReadings();
    broken();
    trials();
    trialsBrokenOff();
    readings();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
