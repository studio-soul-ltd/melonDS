/*
    Duotone: telling the game it runs in the Duotone app (see AppSignal.h). GPL-3.0, like melonDS.
*/
#include "AppSignal.h"

#include <QString>
#include <cstdio>

#include "NDS.h"
#include "DsRam.h"
#include "IronDebug.h"
#include "IRONBOOT_reader.h"

using namespace melonDS;

namespace
{
// The game's mailbox (src/code/save/app_check.cpp BootMailbox): IronMailbox::Boot, made from
// src/mailboxes/IRONBOOT.json
using namespace IronMailbox::Boot;
// where the module lives: PMC's pool at the top of main RAM (docs/SAVE_BLOCK.md "Memory"), so the
// top 512 KB are searched every frame and the whole of RAM every 30th (as NewGameSetup.cpp)
constexpr u32 TopScan = 512 * 1024;

bool Live(NDS* nds, u32 a)
{
    if (Rd32(nds, a) != MagicA || Rd32(nds, a + 4) != MagicB || Rd32(nds, a + OffSelf) != a) return false;
    const u32 v = Rd32(nds, a + OffVersion);
    if (v > Version) IronDebug::MailboxRefused(Magic, v, Version);   // (a newer game: it shows its screen)
    return v >= 1 && v <= Version;
}

u32 FindBox(NDS* nds, bool full)
{
    const u32 size = nds->MainRAMMask + 1;
    const u32 from = full || size <= TopScan ? 0 : size - TopScan;
    for (u32 o = from; o + Size <= size; o += 4)
        if (Rd32(nds, 0x02000000 + o) == MagicA && Live(nds, 0x02000000 + o)) return 0x02000000 + o;
    return 0;
}
}

void AppSignal::update(NDS* nds, bool inField)
{
    if (!nds) return;
    const u32 frame = (u32)nds->NumFrames;
    if (frame < lastFrame) phase = Looking;   // a new boot (reset, another ROM): look again
    lastFrame = frame;
    if (phase == Done) return;
    static const bool disabled = qEnvironmentVariable("IRON_APP_SIGNAL") == "0";
    if (disabled || inField) { phase = Done; return; }   // (on the map: this boot asked long ago)
    const u32 box = FindBox(nds, frame % 30 == 0);
    if (!box) return;
    const u32 st = Rd32(nds, box + OffState);
    if (st == BootAsk)
    {
        Wr32(nds, box + OffHere, AppHere);
        printf("Duotone: told the game it runs in the app\n");
    }
    else if (st == BootNoApp)   // (too late: the game shows its screen for good)
        printf("Duotone: the game stopped waiting for the app's signal\n");
    phase = Done;
}
