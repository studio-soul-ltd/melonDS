/*
    Duotone: fast forward's keys and picks, the unit tests (FastForward.h; Duotone docs/COOP.md "One fast
    forward for the room"): alone, the hold key among them, and in a room that decides.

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
using Ask = FastForward::Ask;
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what);
}

std::optional<Speed> NoRoom(const Speed&, const Ask&) { return std::nullopt; }

void alone()
{
    FastForward ff;
    ff.start(240);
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
    check(ff.fps() == 120 && ff.times() == 2, "a pick shows before the next frame");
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

void inARoom()
{
    FastForward ff;
    ff.start(240);
    Speed rooms{false, 180};
    Ask asked;
    const auto room = [&](const Speed&, const Ask& ask) -> std::optional<Speed> {
        asked = ask;
        rooms = {ask.on.value_or(rooms.on), ask.fps.value_or(rooms.fps)};
        return rooms;
    };
    ff.frame(false, false, room);
    check(!asked.on && !asked.fps && ff.fps() == 180, "nothing asked: the room's speed");
    rooms.on = true;   // the partner switches it on
    check(ff.frame(false, false, room).on && !asked.on, "the partner's switch runs here");
    check(!ff.frame(true, false, room).on && !rooms.on, "our key switches the partner's off");
    ff.frame(false, true, room);
    check(rooms.on, "held: the room runs fast");
    rooms.on = false;   // the partner switches it off meanwhile
    check(!ff.frame(false, true, room).on && !asked.on, "the partner's off counts while we hold it");
    ff.fromConfig(240);
    ff.frame(false, false, room);
    check(!asked.fps, "melonDS's settings closed with the same speed: no pick");
    ff.pick(120);
    ff.frame(false, false, room);
    check(asked.fps == 120.0 && rooms.fps == 120, "our pick is the room's");
    rooms.fps = 1000;
    ff.frame(false, false, room);
    check(ff.fps() == 1000, "and the partner's ours");
    check(ff.frame(false, false, NoRoom).fps == 120, "out of the room: our own again");
    const auto theirs = [](const Speed&, const Ask&) -> std::optional<Speed> { return Speed{false, 180}; };
    check(!ff.frame(true, false, theirs).on, "a room that isn't ours to switch: nothing");
}
}

int main()
{
    alone();
    held();
    inARoom();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
