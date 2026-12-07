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

#endif
