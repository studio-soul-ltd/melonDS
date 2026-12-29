/*
    Duotone: no page of the level-up card goes unseen, the unit tests (PageHold.h; Duotone's
    docs/EMULATOR_BATTLE_UI.md "The level-up card's pages"):
      - a press before the page has been seen isn't the game's, and stays from it until it is let go;
      - once it has been seen for a moment, the next press is the game's;
      - the next page starts over;
      - when nothing paints, the hold ends by itself;
      - with no page up nothing is held.

        cmake --build <build> --target duotone-pagehold-tests && <build>/duotone-pagehold-tests
        (Duotone: make emulator-pagehold-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>

#include "PageHold.h"

namespace
{
constexpr melonDS::u32 A = 1, B = 2, Touch = 1u << 31;
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    printf("FAILED: %s\n", what);
}

void frames(PageHold& hold, int page, int n) { for (int i = 0; i < n; i++) hold.page(page); }
}

int main()
{
    {
        PageHold hold;
        frames(hold, 0, 5);
        check(hold.keep(A | Touch) == 0, "no page up: every press is the game's");
    }
    {
        PageHold hold;
        hold.page(1);
        check(hold.keep(A) == A, "a press as the page comes up is held back");
        frames(hold, 1, 20);
        check(hold.keep(A) == A, "... and longer while the page isn't whole on the screen");
        hold.painted();
        frames(hold, 1, PageHold::Seen);
        check(hold.keep(A) == A, "still down once it has been seen: not a press");
        check(hold.keep(A | B) == A, "... but another button is");
        check(hold.keep(0) == 0 && hold.keep(A) == 0, "let go and pressed again: the game's");
    }
    {
        PageHold hold;
        hold.page(1);
        hold.painted();
        frames(hold, 1, PageHold::Seen);
        check(hold.keep(Touch) == 0, "a page that has been seen turns at once");
        hold.page(2);
        check(hold.keep(Touch) == Touch, "the finger that turned it doesn't close the next");
        hold.keep(0);
        check(hold.keep(Touch) == Touch, "... nor does a second tap before that one has been seen");
        hold.painted();
        frames(hold, 2, PageHold::Seen);
        hold.keep(0);
        check(hold.keep(Touch) == 0, "... then it does");
        hold.page(0);
        check(hold.keep(A) == 0, "the card gone: nothing is held");
    }
    {
        PageHold hold;
        frames(hold, 1, PageHold::Most);
        check(hold.holds(), "nothing painted: held for a while");
        hold.page(1);
        check(!hold.holds() && hold.keep(A) == 0, "... never for ever");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
