/*
    Duotone: what an affix draws on and round a Pokemon in battle (GPL-3.0, same as melonDS; Duotone's
    docs/BATTLE_ENGINE.md "Affix effects"): a legendary's aura, its burst as it comes on, its flare as it acts again, and the entrance of
    a Trained / Gifted / Champion / Legendary one. Playwright's picks from the mock-ups (Kanban ch49nyxu).

    Everything is drawn at the sprite's own pixels, from its shape (SpriteShape.h) and the time alone,
    except Dialga's echo, which needs where the sprite was a moment ago (Trail). Two pictures come out:
    the one round the Pokemon, which never covers it, and the one on it (its own pixels tinted).

    Pure: no game, no window. Who shows what, and when: AffixStage.h; into the picture: BattleAffixes.h.
*/
#ifndef AFFIXGLOW_H
#define AFFIXGLOW_H

#include <array>
#include <deque>
#include <vector>

#include "SpriteShape.h"

namespace AffixGlow
{
// What a Pokemon shows now. Times in seconds.
struct Moment
{
    double now = 0;         // the effects' own clock
    int affix = 0;          // whose aura (0: none)
    double strength = 0;    // 0-1: the aura fading in
    double woke = -1;       // since the aura came on, the first time its affix acted (< 0: it was there already)
    double acted = -1;      // since the affix acted (< 0: not lately)
    int tier = 0;           // 1 Trained .. 4 Legendary: its entrance
    double entered = -1;    // since it came out (< 0: long ago)
};
constexpr double WakeTime = 1.5;            // the aura coming on: a burst of its own idea, then it settles
constexpr double ActTime = 1.3;             // the flash of an act after that, and what comes of it
constexpr double BallTime = 0.3;            // the game's own white shape out of the ball
double EntranceTime(int tier);              // how long it goes on (tier 0: the ball alone)

// A picture on SpriteShape's canvas: one byte a pixel in the DS's format 1 (A3I5: the colour's number, 8
// steps of see-through), and its colours from number 1 on.
struct Picture
{
    std::array<melonDS::u8, SpriteShape::Side * SpriteShape::Side> texels;
    std::vector<melonDS::u16> colours;
    SpriteShape::Box used;      // the pixels that aren't clear
};

// Where the sprite was a moment ago, for an aura that shows it.
class Trail
{
public:
    struct Shape { double at = 0; std::vector<int> echo; };     // the pixels an echo of it shows
    void note(const SpriteShape& shape, double now);
    const Shape* before(double now, double ago) const;          // null: not seen yet
    void clear() { shapes.clear(); }

private:
    std::deque<Shape> shapes;
};

// The sprite's own colours by number (SpriteShape::colour), for what moves its pixels.
using OwnColours = std::array<melonDS::u16, 16>;

// Draws `m` round and on the sprite. `depth`: a trial of auras that go round the Pokemon, behind it and
// before it (Tornadus, Regigigas, Suicune). (Both pictures are empty when it shows nothing now.)
void Draw(const SpriteShape& shape, const Moment& m, Trail& trail, const OwnColours& own, Picture& around, Picture& on, bool depth = false);
}

#endif
