/*
    Duotone: full screen as a setting, the unit tests (FullScreen.h; Duotone docs/EMULATOR_PLATFORM.md
    "Full screen"):
      - what the window says is what is kept, once a change;
      - a start in full screen: the window's messages before it got there don't switch the setting off;
      - a window that is never let into full screen keeps the player's setting for the next start.

        cmake --build <build> --target duotone-fullscreen-tests && <build>/duotone-fullscreen-tests
        (Duotone: make emulator-fullscreen-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>

#include "FullScreen.h"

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

void OnAndOff()
{
    FullScreen f;
    check(!f.atStart() && !f.now(), "a new player's window is a window");
    check(f.windowIs(true) && f.now(), "it fills the screen");
    check(f.toSave() == true, "kept");
    check(!f.windowIs(true) && !f.toSave(), "said twice: nothing new");
    check(f.windowIs(false) && !f.now() && f.toSave() == false, "a window again: kept");
}

void AStart()
{
    FullScreen f(true);
    check(f.atStart() && !f.now(), "the app starts in full screen, and isn't there yet");
    check(!f.windowIs(false) && f.atStart(), "a message before it is there switches nothing off");
    check(f.windowIs(true) && !f.toSave(), "there: the settings file says so already");
    check(f.windowIs(false) && f.toSave() == false && !f.atStart(), "left again: kept");
}

void NeverLetIn()
{
    FullScreen f(true);
    f.windowIs(false);
    check(!f.now() && !f.toSave() && f.atStart(), "the row says Off, the next start tries again");
}
}

int main()
{
    OnAndOff();
    AStart();
    NeverLetIn();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
