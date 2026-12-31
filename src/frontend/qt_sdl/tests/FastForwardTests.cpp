/*
    Duotone: fast forward's keys and picks, the unit tests (FastForward.h; Duotone docs/COOP.md "One fast
    forward for the room"): alone, the hold key among them, and in a co-op room.

        cmake --build <build> --target duotone-fastforward-tests && <build>/duotone-fastforward-tests
        (Duotone: make emulator-fastforward-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <optional>

#include "FastForward.h"

namespace
{
using Speed = FastForward::Speed;
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what);
}

std::optional<Speed> NoRoom(const Speed&) { return std::nullopt; }

void alone()
{
    FastForward ff;
    ff.pick(240);
    const auto frame = [&](bool toggle = false, bool hold = false) { return ff.frame(toggle, hold, NoRoom); };
    check(!frame().on && ff.fps() == 240, "off at the start, at the config's speed");
    check(frame(true).on && frame().on, "the key: on, and it stays");
    ff.toggle();
    check(!frame().on, ">>: off again");
    ff.toggle();
    check(!frame(true).on, "the key and >> in one frame: nothing");
    ff.switchTo(true);
    check(frame().on, "switched on");
    ff.switchTo(true);
    check(frame().on, "on when it is on: nothing");
    ff.pick(120);
    check(ff.fps() == 120 && ff.times() == 2, "a pick shows at once");
    check(frame().fps == 120, "... and runs from it");
    ff.pick(1000);
    check(ff.times() == 0 && FastForward::StepOf(ff.fps()) == 3 && FastForward::StepOf(119.65) == 0, "Max, and a speed between two steps");
}

void held()
{
    FastForward ff;
    const auto frame = [&](bool toggle, bool hold) { return ff.frame(toggle, hold, NoRoom).on; };
    check(frame(false, true) && frame(false, true) && !frame(false, false), "held: fast until it is let go");
    check(frame(true, false) && frame(false, true) && frame(false, false), "held while it is on: on after it too");
    check(frame(false, true) && frame(true, true) && !frame(false, false), "switched off while held: off once it is let go");
    check(frame(false, true) && frame(true, true) && frame(false, false), "switched on while held: stays on");
    check(!frame(true, false), "off");
    check(frame(true, true) && frame(false, false), "both keys at once: on, and it stays");
}

void hosting()
{
    FastForward ff;
    ff.pick(240);
    Speed told;
    const auto room = [&](const Speed& own) -> std::optional<Speed> { told = own; return std::nullopt; };
    check(ff.frame(true, false, room).on && told.on && told.fps == 240, "the host's switch: here, and the room is told");
    ff.pick(180);
    check(ff.frame(false, false, room).fps == 180 && told.fps == 180, "the host's pick too");
    ff.frame(true, true, room);
    check(told.on, "held: the room runs fast");
    ff.frame(false, false, room);
    check(!told.on, "... until it is let go");
}

void aGuest()
{
    FastForward ff;
    ff.pick(240);
    Speed hosts{false, 180};
    const auto room = [&](const Speed&) -> std::optional<Speed> { return hosts; };
    const auto runs = [&](bool toggle = false, bool hold = false) { return ff.frame(toggle, hold, room); };
    check(!ff.hostPicks(), "alone our pick counts");
    check(!runs().on && ff.fps() == 180 && ff.hostPicks(), "in the room: the host's speed");
    check(!runs(true).on && !runs().on, "our key does nothing");
    ff.toggle();
    check(!runs().on && !runs().on, "nor does >>");
    ff.switchTo(true);
    check(!runs().on && !runs().on, "nor a switch");
    check(!runs(false, true).on && !runs().on, "nor the hold key");
    hosts.on = true;
    check(runs().on && runs(true).on && runs().on, "the host's on runs here, whatever our key says");
    ff.pick(120);
    check(runs().fps == 180 && ff.fps() == 180, "our pick doesn't show");
    hosts = {true, 0};
    check(runs().fps == 120 && !ff.hostPicks(), "an older host: its switch, our speed");
    hosts = {false, 1000};
    runs(true, true);   // (a key left held, and one pressed, as we leave)
    const Speed after = ff.frame(false, false, NoRoom);
    check(!after.on && after.fps == 120 && !ff.hostPicks(), "out of the room: our own speed");
}

// Our own on / off is as it was before the room, whatever the host's was and our keys tried
void leaving()
{
    for (const bool own : {false, true})
        for (const double says : {180.0, 0.0})   // (0: an older host, which doesn't say how fast)
        {
            FastForward ff;
            ff.switchTo(own);
            check(ff.frame(false, false, NoRoom).on == own, "before the room");
            const auto room = [&](const Speed&) -> std::optional<Speed> { return Speed{!own, says}; };
            check(ff.frame(false, false, room).on == !own && ff.frame(true, false, room).on == !own, "in it the host's, whatever our key says");
            ff.switchTo(!own);
            ff.frame(false, true, room);
            check(ff.frame(false, false, NoRoom).on == own, "out of it: our own on or off again");
        }
}
}

int main()
{
    alone();
    held();
    hosting();
    aGuest();
    leaving();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
