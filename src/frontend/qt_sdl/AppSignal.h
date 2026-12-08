/*
    Duotone: telling the game it runs in the Duotone app (GPL-3.0, same as melonDS).

    Duotone plays only in the Duotone app (ADR 0001, docs/SAVE_BLOCK.md "Duotone app only"). At
    power-on the game asks through mailbox IRONBOOT (src/code/save/app_check.cpp) and waits ~5 s;
    without an answer it shows a screen saying it needs the Duotone app and goes no further. This
    answers `here` = AppHere whenever the live mailbox is in state Ask: at power-on, and again after
    every reset (the game's own soft reset, L + R + Start + Select, which the emulator never sees,
    and System → Reset). It never stops watching, so it needs no idea of when a boot starts.

    The mailbox is found by a RAM scan (FindMailbox, DsRam.h), throttled; once found, a frame costs
    a few reads of it, plus a slow scan for another copy that is asking (a reset may load the
    module elsewhere and leave the old copy behind, intact).

    IRON_APP_SIGNAL=0 (tests, the proof of the screen): never answer.

    Threads: update() runs on the emulator thread (BattlePanel::frame).
*/
#ifndef APPSIGNAL_H
#define APPSIGNAL_H

#include "types.h"

namespace melonDS { class NDS; }

class AppSignal
{
public:
    // Every emulated frame: answers the game's question if it is asking.
    void update(melonDS::NDS* nds);

private:
    melonDS::u32 box = 0;   // the live IRONBOOT's address (0 = none known)
    int scanWait = 0;       // frames until the next scan
    int scans = 0;          // scans so far (every FullEvery-th covers all of RAM)
};

#endif
