/*
    Duotone crash reports: the developer's "crash now" switch (Duotone docs/CRASH_REPORTS.md "The
    developer's crash now switch"; tools/debug/crash_paths.py). Developers only: this file is left
    out of the player build (CMakeLists.txt, IRON_RELEASE), with the control port that calls it, so
    a player's app carries no way to crash itself.

    kind: segv / gui-segv (writes to address 0 on the emulator / the GUI thread), emu-overflow
    (the emulator thread runs out of stack), abort (the GUI thread), emu-freeze /
    gui-freeze (that thread sleeps forever), game-freeze (the game's ARM9 loops at a branch to
    itself), game-crash (the game's ARM9 is sent to its undefined-instruction handler), exit
    (_exit(1): the mark alone).

    GPL-3.0, like melonDS.
*/
#ifndef CRASHNOW_H
#define CRASHNOW_H

#include <string>

namespace melonDS { class NDS; }

namespace CrashNow
{
// "" when `kind` is one of the kinds above, else why not.
std::string Check(const std::string& kind);
// Queues it (the emulator thread's next frame, or the GUI thread a moment later), so the control
// port's answer goes out first.
void Queue(const std::string& kind);
// The emulator thread, each frame before the game runs: the queued kind for it, if any.
void EmuFrame(melonDS::NDS* nds);
}

#endif
