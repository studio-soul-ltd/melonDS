/*
    Duotone: how long a VS question lives, the unit tests (CoopVs.h; Duotone docs/COOP.md "A VS question's life"):
      - each ends with its answer, and after a minute;
      - the partner leaves: theirs is gone at once and can't be answered, ours after a second;
      - one who is reconnecting, or we are: both stay.

        cmake --build <build> --target duotone-coopvs-tests && <build>/duotone-coopvs-tests
        (Duotone: make emulator-coopvs-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>

#include "CoopVs.h"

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

void frames(CoopVs& vs, int n, bool somebody) { for (int k = 0; k < n; k++) vs.frame(somebody); }

void answers()
{
    CoopVs vs;
    check(!vs.asked() && !vs.waiting() && !vs.answer(), "nobody asked anything");
    vs.ask(7, false);
    check(vs.asked() && !vs.answered(6) && vs.asked(), "an answer to another question isn't ours");
    const auto ours = vs.answered(7);
    check(ours && ours->number == 7 && !ours->level50 && !vs.asked() && !vs.answered(7), "ours is answered once");
    vs.asks({9, true, "Rosa"});
    vs.frame(true);
    check(vs.waiting() && vs.waiting()->name == "Rosa", "theirs waits");
    vs.asks({10, false, "Rosa"});
    check(vs.waiting()->number == 10, "a newer one stands in its place");
    const auto theirs = vs.answer();
    check(theirs && theirs->number == 10 && !theirs->level50 && !vs.waiting() && !vs.answer(), "theirs is answered once");
}

void aMinute()
{
    CoopVs vs;
    vs.ask(1, true);
    vs.asks({2, true, "Rosa"});
    frames(vs, CoopVs::Lasts, true);
    check(vs.asked() && vs.waiting(), "a minute long both wait");
    vs.frame(true);
    check(!vs.asked() && !vs.waiting(), "then no longer");
    vs.asks({3, true, "Rosa"});
    frames(vs, CoopVs::Lasts, true);
    check(vs.waiting(), "the next has its own minute");
}

void theyLeave()
{
    CoopVs vs;
    vs.ask(1, true);
    vs.asks({2, true, "Rosa"});
    frames(vs, 10, true);
    vs.frame(false);
    check(!vs.waiting() && !vs.answer(), "nobody is there: gone at once, and no answer goes out");
    vs.frame(true);
    check(vs.waiting() && vs.asked(), "a moment only, as our connection comes back: it is there again");
    frames(vs, CoopVs::Alone, false);
    vs.frame(true);
    check(vs.waiting() && vs.asked(), "a second is still a moment");
    frames(vs, CoopVs::Alone + 1, false);
    check(!vs.asked(), "longer: ours is forgotten");
    vs.frame(true);
    check(!vs.waiting(), "... and theirs, whoever comes next");
}
}

int main()
{
    answers();
    aMinute();
    theyLeave();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
