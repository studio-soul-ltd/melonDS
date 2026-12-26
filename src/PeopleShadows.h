/*
    Duotone: which way people's shadows fall in a room (GPL-3.0, same as melonDS): away from its windows,
    wherever they stand. Pure; GPU3D_OpenGL_People.h draws them. Duotone's docs/WORLD_EFFECTS.md "People's
    shadows".

    The windows of one wall are a side: the light comes in one way there, so a person has one shadow from it,
    that keeps its way wherever they go. Lit from two sides they have two. The side that gives them more light (its
    windows' strength, and how near they are) throws the darker, sharper one, the other's is lighter and softer
    by as much as it gives less; so walking from one to the other the two change over little by little.

    Ways out without a door are wide open to the sky. One to the north or south is as a window. Through one to the east
    or west the light comes from where the sun stands: by day a person has one shadow there, away from it, long when it is low, short and
    to the south at midday, when it goes from one side to the other. It is daylight, not the sun itself: fainter and softer.

    A lamp is a point: a person's shadow falls away from it, longer the further they are, and there is none right
    under it. Of all the lamps near them the two brightest throw one. In a room with both, the light that is the
    brighter where they stand has the shadows, and the other's fade.
*/
#pragma once

#include <array>

#include "GPU3D.h"

namespace melonDS
{

// The shadows of who stands at (x, z), world units, the stronger side's first. Dark 0: there is none (one
// side, or no windows at all). In a room lit from three sides the third is fainter yet, less so the nearer it
// comes to the second: so the two change places unseen. Up to four from the windows, two from the lamps.
using PersonShadows = std::array<PersonShadow, 6>;
PersonShadows ShadowsIn(const WorldLook::RoomShadows& room, float x, float z);

}
