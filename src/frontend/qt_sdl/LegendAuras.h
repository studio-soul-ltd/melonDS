/*
    Duotone: the 24 legendaries' auras in battle, each in the room round the Pokemon (GPL-3.0, same as melonDS;
    AuraSpace.h). Playwright's picks (Kanban ch49nyxu), in three dimensions since 85wu6isr. Their colours:
    AffixLooks.cpp; when one shows, bursts and flares: AffixGlow.cpp.

    Pure.
*/
#ifndef LEGENDAURAS_H
#define LEGENDAURAS_H

#include "GlowPaint.h"
#include "SpriteTrail.h"

namespace LegendAuras
{
// The legendaries' affixes (their ids in Duotone's src/affixes.json).
enum Affix
{
    Dialga = 1, Palkia, Giratina, Reshiram, Zekrom, Kyurem, Cresselia, Cobalion, Terrakion, Virizion, Tornadus, Thundurus, Landorus,
    Jirachi, HoOh, Meloetta, Victini, Darkrai, Regigigas = 37, Latias, Manaphy, Entei, Raikou, Suicune
};

struct Brush
{
    GlowPaint::Layer &back, &front, &over;      // behind the Pokemon, round it before it, and on it
    const SpriteShape& m;
    double t;           // seconds
    double on;          // 0-1, how much it shows
    double power;       // 1; more as it comes on and while its affix acts: every aura grows with it in its own way
    double woke;        // since it came on, while it does (< 0: it is there)
    double acting;      // 0-1, how much its affix acts now
    const SpriteShape::OwnColours& own;
    SpriteTrail& trail; // Dialga's notes where the sprite is
};
void Draw(const Brush& e, int affix, const GlowPaint::Palette& p);
}

#endif
