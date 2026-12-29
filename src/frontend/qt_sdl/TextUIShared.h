/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).
    What the parts of TextUI (TextUI*.cpp) share; no one else includes it.
*/

#pragma once

#include <cstring>

#include <QColor>
#include <QString>

#include "GameData.h"
#include "NDS.h"

namespace TextUIShared
{
using namespace melonDS;

inline const int LinePx = 16;   // a text line in the game's window (DS pixels)
// The pixel font (Pixelbasel) is drawn on a 16-pixel em (64 units per pixel), the size of the
// game's own text. Scaled by a whole number of window pixels per font pixel, without
// antialiasing, it stays crisp.
inline const int FontEm = 16;
// the drop shadow is faint: at full strength it smears the pixel font
inline const QColor TextColor(64, 64, 72), ShadowColor(120, 128, 150, 55), HighlightColor(40, 104, 224);

inline const u32 BtnB = 1 << 1;
inline const u32 BtnA = 1 << 0, BtnRight = 1 << 4, BtnLeft = 1 << 5, BtnUp = 1 << 6, BtnDown = 1 << 7,
          BtnR = 1 << 8, BtnL = 1 << 9;

// The data doesn't always start the same distance after the name (alignment): 0x1C for the
// choice lists, 0x18 for the Poke Mart's Buy / Sell menu (state 2 of 2026-11-18), so both
// are tried. The block is in use while its header (name - 0x14) reads 0x5544.
inline const u32 HeapNameToData[2] = {0x1C, 0x18}, HeapNameFromHeader = 0x14;
inline const u16 HeapUsed = 0x5544;

inline bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
inline u32 Rd32(NDS* nds, u32 a) { u32 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; }
inline void Wr32(NDS* nds, u32 a, u32 v) { memcpy(&nds->MainRAM[a & nds->MainRAMMask], &v, 4); }
inline u16 Rd16(NDS* nds, u32 a) { u16 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 2); return v; }
inline u8  Rd8 (NDS* nds, u32 a) { return nds->MainRAM[a & nds->MainRAMMask]; }

// `data` belongs to a heap block named `name` that is in use (see HeapNameToData).
inline bool HeapBlockUsed(NDS* nds, u32 data, const char* name)
{
    if (!InRAM(data)) return false;
    for (u32 d : HeapNameToData)
    {
        u32 at = data - d;
        if (memcmp(&nds->MainRAM[at & nds->MainRAMMask], name, strlen(name)) == 0)
            return Rd16(nds, at - HeapNameFromHeader) == HeapUsed;
    }
    return false;
}

// The starter screen's steps (TextUIStarter.cpp) both looks ask for: choosing, and Yes or No
inline const u32 PselTouched = 0x08, PselStep = 0x0C, PselCursor = 0x224;   // its work (TextUIStarter.cpp)
inline const u32 PselChoose = 4, PselAsk = 11;

// A species' name from the reader's tables, `fallback` when they don't have it.
inline QString SpeciesOr(int species, const QString& fallback)
{
    const QString n = GameData::SpeciesName(species);
    return n.isEmpty() ? fallback : n;
}
}
