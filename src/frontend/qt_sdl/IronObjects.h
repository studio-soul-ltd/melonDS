/*
    Duotone: the shaders on what the game draws itself (GPL-3.0, same as melonDS). The game's
    in-game effects (Duotone's src/code/field/effects.cpp, docs/OWN_CODE.md "In-game effects") draw
    the Unown round a boss, the essence off its dark copy, and tag them, and the dark copy's sprite,
    with polygon IDs (the IRONEFFX mailbox's constants). This hands the GL renderer the shared
    shaders' object hooks for those IDs (GPU3D_OpenGL.h DuoObjects): shaders/unown_glow.glsl,
    essence_smoke.glsl, dark_copy.glsl (Duotone's shaders/README.md), each file's duo_object
    renamed, one picked by the polygon's ID.

    On only while the game draws its effects (the mailbox's `frames` moved within the last few
    frames), so the same IDs anywhere else keep the DS's look. The hooks' clock is the emulated
    frames (60 a second), so a recording at game speed keeps pace. The software renderer has no
    hooks: the game's own drawing (the DS look) shows.

    Replaces the overlays that drew the swarm over the map (FieldSwarm / UnownFlock, 2026-12-14 to
    2026-12-16).

    Threads: Frame() on the emulator thread (once per emulated frame); State() from the control
    port (a mutex).
*/
#ifndef IRONOBJECTS_H
#define IRONOBJECTS_H

#include <QJsonObject>
#include <string>

#include "types.h"

namespace melonDS { class NDS; }

namespace IronObjects
{
// One emulated frame: find the mailbox (a scan every 2 s while it's missing), the hooks on or off,
// their clock; the shader files read again when they changed (checked once a second).
// `shaderDir` = IronFx::ShaderDir() (empty: not known yet).
void Frame(melonDS::NDS* nds, const std::string& shaderDir);
// Control state "effects": the mailbox's address, whether the game draws (on), its state, zone,
// counts and frames, and the hooks' (built, error).
QJsonObject State();
// Tests: false keeps the hooks off whatever the game draws, to show the DS's own look beside ours
// (control "object_shaders"). Any thread.
void SetEnabled(bool enabled);
}

#endif
