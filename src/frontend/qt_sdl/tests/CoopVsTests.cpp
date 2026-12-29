/*
    Duotone: how long a VS question lives, the unit tests (CoopVs.h; Duotone docs/COOP.md "A VS question's life"):
      - each ends with its answer, and after a minute;
      - the partner leaves: theirs is gone at once and can't be answered, ours after a second;
      - one who is reconnecting, or we are: both stay;
      - agreed on, then a connection drops: the battle doesn't start, and the partner is told once they are back;
      - a minute after a DECLINE that partner's next questions are quiet, nobody else's.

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
    check(!vs.asked() && !vs.waiting() && !vs.answer(true), "nobody asked anything");
    vs.ask(7, false);
    check(vs.asked() && !vs.answered(6) && vs.asked(), "an answer to another question isn't ours");
    const auto ours = vs.answered(7);
    check(ours && ours->number == 7 && !ours->level50 && !vs.asked() && !vs.answered(7), "ours is answered once");
    vs.asks({9, true, "Rosa"});
    vs.frame(true);
    check(vs.waiting() && vs.waiting()->name == "Rosa", "theirs waits");
    vs.asks({10, false, "Rosa"});
    check(vs.waiting()->number == 10, "a newer one stands in its place");
    const auto theirs = vs.answer(true);
    check(theirs && theirs->number == 10 && !theirs->level50 && !vs.waiting() && !vs.answer(true), "theirs is answered once");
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
    check(!vs.waiting() && !vs.answer(true), "nobody is there: gone at once, and no answer goes out");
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

void agreed()
{
    CoopVs vs;
    check(!vs.isAgreed() && !vs.start(true) && !vs.start(false) && !vs.owesWord(true), "nothing agreed on: nothing starts, nothing is owed");
    vs.agree({7, false});
    const auto battle = vs.isAgreed() ? vs.start(true) : std::nullopt;
    check(battle && battle->number == 7 && !battle->level50 && !vs.isAgreed() && !vs.owesWord(true), "it starts, once");
    vs.agree({8, true});
    check(!vs.start(false) && !vs.isAgreed(), "a connection dropped since: it doesn't start");
    frames(vs, 600, true);
    check(!vs.owesWord(false) && vs.owesWord(true) && !vs.owesWord(true), "the partner is told once they are back, once");
    check(!vs.start(true), "and it doesn't start then");
    vs.agree({9, true});
    vs.start(false);
    frames(vs, CoopVs::Alone + 1, false);
    check(!vs.owesWord(true), "they left for good: whoever comes next isn't told");
}

void quiet()
{
    CoopVs vs;
    const auto next = [&](const char* name, long long at) { vs.asks({1, true, name}, at); return vs.waiting()->quiet; };
    check(!next("Rosa", 1000), "the first question isn't quiet");
    vs.answer(true, 1000);
    check(!next("Rosa", 1001), "nor one after an ACCEPT");
    vs.answer(false, 2000);
    check(next("Rosa", 2001) && next("Rosa", 2000 + CoopVs::QuietMs - 1), "for a minute after a DECLINE they are");
    check(!next("Nate", 2002), "not somebody else's");
    check(!next("Rosa", 2000 + CoopVs::QuietMs), "and after the minute they aren't");
    vs.answer(false, 90000);
    vs.endQuiet();
    check(!next("Rosa", 90001), "nor once it is ended");
}
}

int main()
{
    answers();
    aMinute();
    theyLeave();
    agreed();
    quiet();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
