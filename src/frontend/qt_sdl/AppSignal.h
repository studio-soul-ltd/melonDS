/*
    Duotone: telling the game it runs in the Duotone app (GPL-3.0, same as melonDS).

    Duotone plays only in the Duotone app (ADR 0001, docs/SAVE_BLOCK.md "Duotone app only"). At
    power-on the game asks through mailbox IRONBOOT (src/code/save/app_check.cpp) and waits ~5 s;
    without an answer it shows a screen saying it needs the Duotone app and goes no further. This
    finds the mailbox (a RAM scan, as NewGameSetup does) and answers `here` = AppHere at once.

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
    // Every emulated frame: looks for the game's question while it may still come and answers it.
    void update(melonDS::NDS* nds, bool inField);

private:
    enum Phase { Looking, Done };
    Phase phase = Looking;
    melonDS::u32 lastFrame = 0;   // NumFrames last seen: smaller = a new boot, look again
};

#endif
