/*
    Duotone: a button held on past the screen its press was for, the unit tests (ButtonHold.h;
    Duotone docs/EMULATOR_UI.md "Button edges", card ahzuyiib):
      - what is held as a screen goes is hidden from those behind until it is let go, and its next
        press is theirs;
      - a button pressed as the screen goes is a press like any other;
      - while no screen had the buttons, or the same one keeps them, nothing is hidden;
      - a screen that comes up in front is no reason to hide anything from the one behind it;
      - a direction that comes in pulses (the stick) is held through the gaps, also when the screen goes in one;
      - what a screen eats the game doesn't get after it has gone, until it is let go; the rest it does;
      - while a page only stands there until the next one comes, all that is down is nobody's, on that one too;
      - what is pressed while the emulator is paused is no screen's; what was held before it is as it was.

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

struct Screen { bool takes = false; u32 held = 0, pressed = 0, eats = 0; };

// One frame of the shell's walk over `screens`, front to back
void Frame(ButtonHold& hold, std::initializer_list<Screen*> screens, u32 down, u32 finger = 0)
{
    hold.begin(down, finger);
    for (Screen* s : screens)
    {
        hold.reach(s);
        s->held = hold.held();
        s->pressed = hold.pressed();
        if (s->takes) { hold.end(s, s->eats); return; }
    }
    hold.end(nullptr);
}
}

int main()
{
    {
        ButtonHold hold;
        Screen page{true}, next{true};
        Frame(hold, {&page}, B);
        hold.begin(B | A, 0);
        hold.nobodys();
        hold.reach(&page);
        check(hold.held() == 0 && hold.pressed() == 0 && hold.leftOver() == (A | B), "a page that only stands there gets no button");
        hold.end(&page);
        Frame(hold, {&next}, B | A | Down);
        check(next.held == Down && next.pressed == Down, "... nor does the next one, until it is let go");
        Frame(hold, {&next}, 0);
        Frame(hold, {&next}, A);
        check(next.pressed == A, "... and pressed again it is the next one's");
    }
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
    for (const bool inGap : {false, true})
    {
        ButtonHold hold;
        Screen page{true}, menu{true};
        Frame(hold, {&page, &menu}, Down, Down);
        page.takes = false;
        Frame(hold, {&page, &menu}, inGap ? 0 : Down, Down);
        Frame(hold, {&page, &menu}, Down, Down);
        Frame(hold, {&page, &menu}, 0, Down);
        check(hold.leftOver() == 0, "in a gap there is nothing down to give the game");
        Frame(hold, {&page, &menu}, Down, Down);
        check(menu.held == 0 && menu.pressed == 0, inGap ? "the stick, the page gone in a gap: not the menu's" : "the stick's next pulse: not the menu's");
        Frame(hold, {&page, &menu}, 0, 0);
        Frame(hold, {&page, &menu}, Down, Down);
        check(menu.pressed == Down, "the stick let go and pushed again: the menu's");
        Frame(hold, {&page, &menu}, 0, Down);
        Frame(hold, {&page, &menu}, Down, Down);
        check(menu.pressed == Down, "its pulses are presses, as ever");
    }
    {
        ButtonHold hold;
        Screen question{true}, map;
        question.eats = A | B;
        Frame(hold, {&question, &map}, Down);
        Frame(hold, {&question, &map}, Down | A);
        question.takes = false;   // (A answered it)
        for (int k = 0; k < 20; k++)
        {
            Frame(hold, {&question, &map}, Down | A);
            check(hold.eaten() == A && hold.leftOver() == (Down | A), "the A that answered: not the game's while it is held; the direction is");
        }
        Frame(hold, {&question, &map}, Down | A | B);
        check(hold.eaten() == A && map.pressed == B, "B pressed after it has gone: a press like any other");
        Frame(hold, {&question, &map}, Down);
        check(hold.eaten() == 0, "let go");
        Frame(hold, {&question, &map}, Down | A);
        check(hold.eaten() == 0 && map.pressed == A, "... and pressed again: the game's");
    }
    {
        ButtonHold hold;
        Screen question{true}, map;
        question.eats = A | B;
        Frame(hold, {&map}, A);
        Frame(hold, {&question, &map}, A);
        question.takes = false;
        Frame(hold, {&question, &map}, A);
        check(hold.eaten() == A, "an A held from before it came is no new press for the game either");
        Frame(hold, {&question, &map}, 0);
        Frame(hold, {&question, &map}, A);
        question.takes = true;
        question.eats = 0;
        Frame(hold, {&question, &map}, A);
        question.takes = false;
        Frame(hold, {&question, &map}, A);
        check(hold.eaten() == 0 && hold.leftOver() == A, "a screen that eats nothing: the game gets it, as ever");
    }
    {
        ButtonHold hold;
        Screen menu{true};
        Frame(hold, {&menu}, Down);
        hold.paused(Down | B);
        hold.paused(Down | B);
        Frame(hold, {&menu}, Down | B);
        check(menu.pressed == 0 && menu.held == Down, "pressed in the pause: not the menu's; held before it: as it was");
        hold.paused(0);
        Frame(hold, {&menu}, B);
        check(menu.pressed == B, "let go in the pause, pressed after it: the menu's");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
