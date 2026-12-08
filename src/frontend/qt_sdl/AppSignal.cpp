/*
    Duotone: telling the game it runs in the Duotone app (see AppSignal.h). GPL-3.0, like melonDS.
*/
#include "AppSignal.h"

#include <QString>
#include <cstdio>

#include "NDS.h"
#include "DsRam.h"
#include "IRONBOOT_reader.h"

using namespace melonDS;

namespace
{
// The game's mailbox (src/code/save/app_check.cpp BootMailbox): IronMailbox::Boot, made from
// src/mailboxes/IRONBOOT.json
using namespace IronMailbox::Boot;

// The scans' pace. No box known: the top of RAM every other frame, all of it every 30th (as
// NewGameSetup.cpp), until it turns up; a ROM without IRONBOOT pays that for good, the price of
// never missing a question. A box known but not waiting: the top of RAM every 30th frame (the game
// asks for 300), all of it every 450th.
constexpr int LookEvery = 1, WatchEvery = 29, FullEvery = 15;

// IRONBOOT is frozen (IRONBOOT.json, docs/MAILBOXES.md): any version >= 1 is read, never refused.
// The game has no fallback here: an app refusing a newer game would show it the "needs the Duotone
// app" screen in the very app it needs. Only the v1 fields are touched.
bool Live(NDS* nds, u32 a)
{
    return Rd32(nds, a) == MagicA && Rd32(nds, a + 4) == MagicB && Rd32(nds, a + OffSelf) == a && Rd32(nds, a + OffVersion) >= 1;
}

// Waiting for an answer: asking, and not answered yet. A copy answered but still in state Ask
// (a reset before the game ended its wait, leaving it behind) counts as not waiting, so it can
// never hide the copy that is.
bool Waiting(NDS* nds, u32 a) { return Rd32(nds, a + OffState) == BootAsk && Rd32(nds, a + OffHere) != AppHere; }

void Answer(NDS* nds, u32 a)
{
    Wr32(nds, a + OffHere, AppHere);
    printf("Duotone: told the game it runs in the app\n");
}
}

void AppSignal::update(NDS* nds)
{
    static const bool disabled = qEnvironmentVariable("IRON_APP_SIGNAL") == "0";
    if (!nds || disabled) return;
    if (box && !Live(nds, box)) { box = 0; scanWait = 0; }   // (a reset: gone, or the module's image before the game set `self`; look again at once)
    if (box && Waiting(nds, box)) { Answer(nds, box); return; }
    if (scanWait > 0) { scanWait--; return; }
    const bool watching = box != 0;
    scanWait = watching ? WatchEvery : LookEvery;
    const bool full = ++scans % FullEvery == 0;
    // watching: only another copy that is waiting replaces the known one (the known one isn't)
    const u32 found = FindMailbox(nds, MagicA, Size, full, [&](u32 a) { return Live(nds, a) && (!watching || Waiting(nds, a)); });
    if (!found) return;
    box = found;
    if (Waiting(nds, box)) Answer(nds, box);
}
