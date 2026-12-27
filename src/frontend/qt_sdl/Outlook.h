/*
    Duotone: what lies behind a room's open ways out (GPL-3.0, same as melonDS): through a gate's far end one
    sees the place its door leads to. Duotone's docs/WORLD_EFFECTS.md "Light in rooms".

    On entering such a room the engine library reads that place from the cart's ROM (duo_outlook_*,
    engine/capi/include/duo_engine.h; on a thread of its own, through a share of the cart's lease) and draws it
    once, on the GUI thread, in an OpenGL context of its own (OffscreenView.h). What comes back is a picture
    with depth, in midday's light; the world pass holds it on the graphics card and the shader looks it up
    (WorldLook::View, duo_view_outside), in the hour's light. Then the context and all the rest are gone.
    Until it is there, or where it can't be made, the shader shows the sky's colours instead.
*/
#ifndef OUTLOOK_H
#define OUTLOOK_H

#include <array>
#include <memory>
#include <mutex>

#include "GPU3D.h"

struct DuoRomLease;

namespace Outlook
{
// A way out of a room, in its world units.
struct Door
{
    int zone = 0, season = 0;
    std::array<float, 3> at {};         // the middle of the opening, on the floor
    std::array<float, 2> out {};        // the way out: east, south, one long
};

// One asked for: held by who asked (letting go of it stops the work) and by who makes it.
class Ask
{
public:
    // null while it is being made, and for ever when it can't be (melonDS's log says why)
    std::shared_ptr<const melonDS::WorldLook::View> view() const { std::lock_guard<std::mutex> g(lock); return made; }
    void put(std::shared_ptr<const melonDS::WorldLook::View> v) { std::lock_guard<std::mutex> g(lock); made = std::move(v); }

private:
    mutable std::mutex lock;
    std::shared_ptr<const melonDS::WorldLook::View> made;
};

// `rom`: a share of the cart's lease (CartLease.h), taken over (null: null comes back). Any thread.
std::shared_ptr<Ask> Look(DuoRomLease* rom, const Door& door);
}

#endif
