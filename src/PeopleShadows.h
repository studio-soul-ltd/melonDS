/*
    Duotone: which way people's shadows fall in a room (GPL-3.0, same as melonDS): away from its windows,
    wherever they stand. Pure; GPU3D_OpenGL_People.h draws them. Duotone's docs/WORLD_EFFECTS.md "People's
    shadows".

    The windows of one wall are a side: the light comes in one way there, so a person has one shadow from it,
    that keeps its way wherever they go. Lit from two sides they have two. The side that gives them more light (its
    windows' strength, and how near they are) throws the darker, sharper one, the other's is lighter and softer
    by as much as it gives less; so walking from one to the other the two change over little by little.
*/
#pragma once

#include <array>

#include "GPU3D.h"

namespace melonDS
{

// The shadows of who stands at (x, z), world units, the stronger side's first. Dark 0: there is none (one
// side, or no windows at all). In a room lit from three sides the third is fainter yet, less so the nearer it
// comes to the second: so the two change places unseen.
using PersonShadows = std::array<PersonShadow, 4>;
PersonShadows ShadowsIn(const WorldLook::RoomShadows& room, float x, float z);

}
