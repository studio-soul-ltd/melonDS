/*
    Duotone: a tap meant for the message that has just gone, the unit tests (MessageTaps.h;
    Duotone docs/BATTLE_PANEL_DIRECT.md "A tap meant for the last message", card mkh6iv5b):
      - what comes up straight after a tapped message is guarded, and no longer once 12 frames and
        0.2 s have both passed (fast forward runs the frames in no time, a slow device the time);
      - the player who isn't tapping through (0.7 s since the last tap) loses no tap;
      - taps on nothing between the message and what comes up keep the player tapping through;
      - what comes up with no message tapped since the last thing came up is never guarded.

        cmake --build <build> --target duotone-messagetaps-tests && <build>/duotone-messagetaps-tests
        (Duotone: make emulator-messagetaps-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>

#include "MessageTaps.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what);
}

void Frames(MessageTaps& taps, int n) { for (int i = 0; i < n; i++) taps.frame(); }
}

int main()
{
    {
        MessageTaps taps;
        check(!taps.meantForMessage(1000), "nothing tapped yet: not guarded");
        taps.cameUp(1000);
        check(!taps.meantForMessage(1000), "it came up with no message tapped: not guarded");
    }
    {
        MessageTaps taps;
        taps.tapped(1000);
        Frames(taps, 60);
        check(!taps.meantForMessage(1050), "a message tapped, nothing up yet: not guarded");
        taps.cameUp(1100);
        check(taps.meantForMessage(1100), "the frame it comes up: guarded");
        Frames(taps, 12);
        check(taps.meantForMessage(1110), "12 frames of fast forward in 10 ms: still guarded");
        check(!taps.meantForMessage(1300), "12 frames and 200 ms: over");
    }
    {
        MessageTaps taps;
        taps.tapped(1000);
        taps.cameUp(1100);
        Frames(taps, 5);
        check(taps.meantForMessage(1400), "a slow device, 5 frames in 300 ms: still guarded");
        check(!taps.meantForMessage(1700), "0.7 s since the last tap: not guarded");
    }
    {
        MessageTaps taps;
        taps.tapped(1000);
        taps.cameUp(1100);
        Frames(taps, 12);
        taps.cameUp(1350);
        check(!taps.meantForMessage(1350), "a second thing up, no message between: not guarded");
        taps.tapped(1400);
        taps.cameUp(1450);
        check(taps.meantForMessage(1450), "a message tapped again: guarded again");
    }
    {
        MessageTaps taps;
        taps.tappedOn(900);
        taps.cameUp(950);
        check(!taps.meantForMessage(950), "taps on nothing, no message before them: not guarded");
        taps.tapped(1000);
        taps.tappedOn(1600);
        taps.tappedOn(2200);
        taps.cameUp(2300);
        check(taps.meantForMessage(2300), "tapped on from the message until it came up: guarded");
        taps.tappedOn(2400);
        Frames(taps, 12);
        check(!taps.meantForMessage(2550), "tapping on doesn't hold it past its time");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
