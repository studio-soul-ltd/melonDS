/*
    Duotone: the trainers of the Mega cut-in (GPL-3.0, same as melonDS): whose card MegaCutInPaint draws.

    A trainer's picture is the game's from before a battle with a leader (the VS pictures, a/2/6/7), read from the
    running game as PokeSprite reads the battle sprites; nothing of it is in this repository. The lead redrew
    whose hand holds a Poke Ball there: that edit is kept as which of the game's own pixels go and which
    are the fingers over the Key Stone (Duotone docs/MEGA_SCENE.md "The trainers' pictures").
*/
#ifndef MEGATRAINERS_H
#define MEGATRAINERS_H

#include "MegaCutInPaint.h"

namespace melonDS { class NDS; }

namespace MegaTrainers
{
enum class Who { Nobody, Nate, Rosa, Foe };

// `who`'s card from the running game: without their picture (a foe, or a game that lacks it) the stone alone.
MegaCutInPaint::Card CardOf(melonDS::NDS* nds, Who who);
}

#endif
