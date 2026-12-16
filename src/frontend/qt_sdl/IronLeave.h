/*
    Duotone: a beaten trainer leaving (src/events/zz_areas.py trainers_leave). In Floccesy Woods
    the trainers are from other times and fizzle back to their own ("time"); in the Rift Grotto
    they are travellers from other regions whom a tear in space takes home ("rift").

    The game's side: after a won battle the shared trainer script (script file 1239, hooked by
    zz_areas.py) says the trainer's after-battle line, writes the trainer's tile and ground
    height into story variables 0x406C / 0x406D / 0x406E and then the style into 0x406B (1 time,
    2 rift), plays the sound (SEPlay), waits, deletes the character at the effect's peak, waits for
    the end and sets 0x406B back to 0. The character is hidden for good by its own beaten flag.

    This side: each emulated frame on the map, Frame() reads 0x406B; the frame it turns non-zero
    it places the effect (IronFx::StartLeave) on the trainer's sprite: the field camera follows the
    player, so the place on the top screen comes from the trainer's tile minus the player's
    position (player state +4 / +8 / +0xC, fx32: tile = >> 16), mapped as the co-op name tag is
    (AppShell::paintCoop, measured in Aspertia). The software renderer has no effect: the
    sound plays and the trainer vanishes.

    Lengths (seconds) and the peak must match zz_areas.py LEAVE_STYLES (field frames at 30 a
    second: hide_at / length): time 16 / 48, rift 18 / 45.
*/

#ifndef IRONLEAVE_H
#define IRONLEAVE_H

#include <string>
#include "FieldPlace.h"
#include "types.h"

namespace melonDS { class NDS; }

namespace IronLeave
{
// The emulator thread, once per emulated frame. playerState = the zone mailbox's player state
// (0 = not on a map); `field` = on the map, no battle; `view` = what the game's 3D was given
// (FieldPlace.h).
void Frame(melonDS::NDS* nds, melonDS::u32 playerState, bool field, const FieldPlace::View& view);
// Tests (control port `fx` effect "leave"): the effect at (dx, dz) tiles from the player, dh
// tiles above, as if the game had asked (no character goes). style 1 time, 2 rift.
void Test(int style, float dx, float dz, float dh);
// The style's sound (the game plays it through its script; the control port's test asks here)
const char* SoundName(int style);
// What the last one was (tests): style, tile, place on the screen
std::string Describe();
}

#endif
