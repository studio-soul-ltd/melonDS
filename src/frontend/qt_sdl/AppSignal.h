/*
    Duotone: telling the game it runs in the Duotone app (GPL-3.0, same as melonDS).

    Duotone plays only in the Duotone app (ADR 0001, docs/SAVE_BLOCK.md "Duotone app only"). At
    power-on the game asks through mailbox IRONBOOT (src/code/save/app_check.cpp) and waits ~5 s;
    without an answer it shows a screen saying it needs the Duotone app and goes no further. This
    answers `here` = AppHere whenever the live mailbox is in state Ask: at power-on, and again after
    every reset (the game's own soft reset, L + R + Start + Select, which the emulator never sees,
    and System → Reset). It never stops watching, so it needs no idea of when a boot starts.

    The mailbox is found and kept by a MailboxWatch (DsRam.h: a throttled RAM scan; once found, a
    frame costs a few reads of it, plus a slow scan for another copy that is asking: a reset may
    load the module elsewhere and leave the old copy behind, intact).

    IRON_APP_SIGNAL=0 (tests, the proof of the screen): never answer.

    Threads: update() runs on the emulator thread (AppShell::frame).
*/
#ifndef APPSIGNAL_H
#define APPSIGNAL_H

#include "DsRam.h"

class AppSignal
{
public:
    // Every emulated frame: answers the game's question if it is asking. true = answered this
    // frame: the game has just booted (power-on or any reset), so whatever game was in memory
    // before is gone (AppShell::frame forgets it). Never true with IRON_APP_SIGNAL=0.
    bool update(melonDS::NDS* nds);

private:
    MailboxWatch watch;   // the live IRONBOOT (DsRam.h)
};

#endif
