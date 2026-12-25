/*
    Duotone: when this game says it is free for a battle together, the unit tests (CoopFree.h; Duotone
    docs/COOP.md "The party a battle together uses"):
      - free only once the partner has had our party;
      - a frame it can't be read changes nothing we said;
      - one that stays unreadable: busy after CoopFree::Patience frames, told once, and free again
        with the first frame it reads;
      - what is sent, and when: a change at once, the same every CoopFree::Again frames, "free" not
        while a changed party is on its way.

        cmake --build <build> --target duotone-coopfree-tests && <build>/duotone-coopfree-tests
        (Duotone: make emulator-coopfree-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>

#include "CoopFree.h"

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

void NotBeforeTheParty()
{
    CoopFree w;
    check(w.busy(true, false, false), "nothing sent yet: busy");
    check(!w.busy(true, true, true), "the party sent: free");
    check(w.busy(false, true, true), "something runs: busy");
    check(w.busy(true, false, true), "free again, but the party isn't read: still busy");
    check(!w.busy(true, true, true), "read and sent: free");
    check(w.busy(true, false, false), "somebody new who has nothing from us: busy");
}

void UnreadableForAWhile()
{
    CoopFree w;
    w.busy(true, true, true);
    int gaveUp = 0;
    for (int k = 0; k < CoopFree::Patience; k++)
    {
        check(!w.busy(true, false, true), "a frame it can't be read: still free");
        gaveUp += w.gaveUp();
    }
    check(gaveUp == 0, "not given up yet");
    for (int k = 0; k < 300; k++)
    {
        check(w.busy(true, false, true), "it stays unreadable: busy");
        gaveUp += w.gaveUp();
    }
    check(gaveUp == 1, "told once");
    check(!w.busy(true, true, true), "it reads again: free");
    check(!w.gaveUp(), "nothing to tell then");
}

void NeverReadableFromTheStart()
{
    CoopFree w;
    int gaveUp = 0;
    for (int k = 0; k < 300; k++)
    {
        check(w.busy(true, false, false), "never read: busy");
        gaveUp += w.gaveUp();
    }
    check(gaveUp == 1, "told once, though we never were free");
}

void WhatIsSent()
{
    CoopFree w;
    w.busy(true, false, false);
    check(w.tell(false) && w.lastTold(), "busy: a change goes out at once");
    w.busy(true, true, true);
    check(w.tell(true) && !w.lastTold(), "free: at once");
    for (int k = 1; k < CoopFree::Again; k++) { w.busy(true, true, true); check(!w.tell(true), "said already"); }
    w.busy(true, false, true);
    check(!w.tell(false), "due again, but a changed party is on its way: not yet");
    w.busy(true, true, true);
    check(w.tell(true), "it's there: free again");
    w.tellAgain();
    w.busy(true, true, true);
    check(w.tell(true), "somebody new: at once");
    w.busy(false, false, true);
    check(w.tell(false) && w.lastTold(), "busy: at once, whatever the party");
    w.tellAgain();
    w.busy(false, false, true);
    check(w.tell(false), "busy is told again without the party");
}
}

int main()
{
    NotBeforeTheParty();
    UnreadableForAWhile();
    NeverReadableFromTheStart();
    WhatIsSent();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
