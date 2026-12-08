/*
    Duotone: reading and writing the DS's main RAM (GPL-3.0, same as melonDS). Little-endian
    values at a game address (0x02xxxxxx; masked into MainRAM, as the DS mirrors it), unaligned
    reads allowed. Emulator thread only, as anything else touching the NDS.
*/
#ifndef DSRAM_H
#define DSRAM_H

#include <cstring>

#include "NDS.h"

inline melonDS::u32 Rd32(melonDS::NDS* nds, melonDS::u32 addr)
{
    melonDS::u32 v = 0;
    std::memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 4);
    return v;
}
inline melonDS::u16 Rd16(melonDS::NDS* nds, melonDS::u32 addr)
{
    melonDS::u16 v = 0;
    std::memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 2);
    return v;
}
inline melonDS::u8 Rd8(melonDS::NDS* nds, melonDS::u32 addr) { return nds->MainRAM[addr & nds->MainRAMMask]; }
inline void Wr32(melonDS::NDS* nds, melonDS::u32 addr, melonDS::u32 v) { std::memcpy(&nds->MainRAM[addr & nds->MainRAMMask], &v, 4); }

// Our game modules live in PMC's pool at the top of main RAM (Duotone's docs/SAVE_BLOCK.md
// "Memory"), so a mailbox scan looks at the top 512 KB; `full` = the whole of RAM (the slow
// fallback a caller runs now and then).
constexpr melonDS::u32 MailboxTopScan = 512 * 1024;

// The first mailbox in main RAM whose first word is `magicA` and that `live(address)` accepts (the
// mailbox's own checks: the second magic word, `self`, the versions it reads); 0 = none. `size` =
// the mailbox's size. `live` is any callable bool(u32), usually a lambda.
template <typename Live>
melonDS::u32 FindMailbox(melonDS::NDS* nds, melonDS::u32 magicA, melonDS::u32 size, bool full, Live live)
{
    const melonDS::u32 ram = nds->MainRAMMask + 1;
    const melonDS::u32 from = full || ram <= MailboxTopScan ? 0 : ram - MailboxTopScan;
    for (melonDS::u32 o = from; o + size <= ram; o += 4)
        if (Rd32(nds, 0x02000000 + o) == magicA && live(0x02000000 + o)) return 0x02000000 + o;
    return 0;
}

#endif
