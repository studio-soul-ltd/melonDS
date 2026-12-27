/*
    Duotone: what each legendary's affix looks like in battle (GPL-3.0, same as melonDS): its colours,
    its Pokemon and the words of its cut-in. Playwright's picks (Kanban ch49nyxu); the aura each one
    draws: AffixGlow.cpp; Duotone's docs/BATTLE_ENGINE.md "Affix effects".
*/
#ifndef AFFIXLOOKS_H
#define AFFIXLOOKS_H

#include "types.h"

struct AffixLook
{
    int affix;                      // its id (src/affixes.json)
    int species;                    // the legendary
    melonDS::u32 deep, main, light; // 0xRRGGBB
    int faceX, faceY;               // the middle of its face, from the top left of its first front picture's pixels
    const char* does;               // what the cut-in says happens
    // Null: this affix has no look (it isn't a legendary's).
    static const AffixLook* Of(int affix);
};

#endif
