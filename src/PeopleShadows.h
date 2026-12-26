/*
    Duotone: which way people's shadows fall in a room (GPL-3.0, same as melonDS): away from its windows,
    wherever they stand. Pure; GPU3D_OpenGL_People.h draws them. Duotone's docs/WORLD_EFFECTS.md "People's
    shadows".

    Each person has one shadow. Its way is the ways from all the windows to them, the nearer the
    more it counts, and a little towards the camera: so it turns as they walk past a window or from one wall to the
    other, and never jumps or flips. Where windows on two sides pull it apart it gets shorter instead.
*/
#pragma once

#include "GPU3D.h"

namespace melonDS
{

struct PersonShadow
{
    float East = 0, South = 0;      // where a unit of their height falls
    float Dark = 0;                 // how dark it is, of the most a shadow can be, 0..1
};

// The shadow of who stands at (x, z), world units. Nothing in a room without windows.
PersonShadow ShadowIn(const WorldLook::RoomShadows& room, float x, float z);

}
