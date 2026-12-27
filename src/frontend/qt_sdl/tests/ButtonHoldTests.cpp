/*
    Duotone: a button held on past the screen its press was for, the unit tests (ButtonHold.h;
    Duotone docs/EMULATOR_UI.md "Button edges", card ahzuyiib):
      - what is held as a screen goes is hidden from those behind until it is let go, and its next
        press is theirs;
      - a button pressed as the screen goes is a press like any other;
      - while no screen had the buttons, or the same one keeps them, nothing is hidden;
      - a screen that comes up in front is no reason to hide anything from the one behind it.

        cmake --build <build> --target duotone-buttonhold-tests && <build>/duotone-buttonhold-tests
        (Duotone: make emulator-buttonhold-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <initializer_list>

#include "ButtonHold.h"

namespace
{
using melonDS::u32;
constexpr u32 A = 1, B = 2, Down = 128;
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    printf("FAILED: %s\n", what);
}

struct Screen { bool takes = false; u32 held = 0, pressed = 0; };

// One frame of the shell's walk over `screens`, front to back
void Frame(ButtonHold& hold, std::initializer_list<Screen*> screens, u32 down)
{
    hold.begin(down);
    for (Screen* s : screens)
    {
        hold.reach(s);
        s->held = hold.held();
        s->pressed = hold.pressed();
        if (s->takes) { hold.end(s); return; }
    }
    hold.end(nullptr);
}
}

int main()
{
    {
        ButtonHold hold;
        Screen page{true}, menu{true};
        Frame(hold, {&page, &menu}, 0);
        Frame(hold, {&page, &menu}, B);
        check(page.pressed == B && page.held == B, "the press is the front screen's");
        page.takes = false;   // (it closed on it)
        Frame(hold, {&page, &menu}, B);
        check(menu.held == 0 && menu.pressed == 0, "still held as the page goes: not the menu's behind");
        Frame(hold, {&page, &menu}, B | A);
        check(menu.held == A && menu.pressed == A, "another button meanwhile is the menu's");
        check(hold.leftOver() == B, "the first one is still nobody's");
        Frame(hold, {&page, &menu}, 0);
        Frame(hold, {&page, &menu}, B);
        check(menu.pressed == B && menu.held == B, "let go and pressed again: the menu's");
        Frame(hold, {&page, &menu}, B);
        check(menu.pressed == 0 && menu.held == B, "held on: no second press");
    }
    {
        ButtonHold hold;
        Screen page{true}, menu{true};
        Frame(hold, {&page, &menu}, Down);
        page.takes = false;
        Frame(hold, {&page, &menu}, Down | A);
        check(menu.pressed == A && menu.held == A, "pressed in the frame the page is gone: a press, the held one hidden");
    }
    {
        ButtonHold hold;
        Screen toast, menu;
        Frame(hold, {&toast, &menu}, A);
        Frame(hold, {&toast, &menu}, A);
        check(menu.held == A && menu.pressed == 0, "no screen had them: held stays held");
        menu.takes = true;
        Frame(hold, {&toast, &menu}, A);
        Frame(hold, {&toast, &menu}, A);
        check(menu.held == A && hold.leftOver() == 0, "the same screen keeps them: nothing hidden");
        toast.takes = true;   // (a screen comes up in front, then goes)
        Frame(hold, {&toast, &menu}, A | B);
        check(toast.pressed == B && hold.leftOver() == 0, "one that comes up in front gets its press");
        toast.takes = false;
        Frame(hold, {&toast, &menu}, A | B);
        check(menu.held == 0 && hold.leftOver() == (A | B), "and leaves nothing held behind");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
