/*
    Duotone: a Pokemon's affixes as lines to draw, out of the game's memory (GPL-3.0, same as
    melonDS): the engine's grades and numbers (duo_mon_affix_strengths) and the tables' plain words,
    for AffixLines.h. Every Pokemon outside a battle that a screen of ours shows is the player's own
    (the wild one just caught too), so its EVs count; a battle's are the engine's to say
    (BattlePanel's affix view).
*/
#ifndef AFFIXREAD_H
#define AFFIXREAD_H

#include <vector>

#include "AffixLines.h"
#include "duo_engine.h"

namespace AffixRead
{
std::vector<AffixLines::Line> Of(const DuoMon& mon);
AffixLines::Line Plain(int id, int veteranType);   // an affix alone, without a Pokemon: no numbers

// The same for a screen that asks at every paint: worked out again only for another Pokemon or other EVs
class Kept
{
public:
    const std::vector<AffixLines::Line>& of(const DuoMon& mon);

private:
    DuoMon last{};
    bool any = false;
    std::vector<AffixLines::Line> lines;
};
}

#endif
