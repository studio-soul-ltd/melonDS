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

bool AppSignal::update(NDS* nds)
{
    static const bool disabled = qEnvironmentVariable("IRON_APP_SIGNAL") == "0";
    if (!nds || disabled) return false;
    // (no box known: a ROM without IRONBOOT pays the fast look for good, the price of never missing a question)
    const u32 box = watch.step(nds, MagicA, Size, [nds](u32 a) { return Live(nds, a); }, [nds](u32 a) { return Waiting(nds, a); });
    if (!box) return false;
    Answer(nds, box);   // (once per boot: answered, the copy is no longer Waiting)
    return true;
}
