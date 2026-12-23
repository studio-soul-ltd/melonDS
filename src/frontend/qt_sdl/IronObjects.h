/*
    Duotone: the shaders on what the game draws itself (GPL-3.0, same as melonDS). The game's
    in-game effects (Duotone's src/code/field/effects.cpp, docs/OWN_CODE.md "In-game effects") draw
    the Unown round a boss, the essence off its dark copy, and tag them, and the dark copy's sprite,
    with polygon IDs (the IRONEFFX mailbox's constants). This hands the instance's GL renderer the
    shared shaders' object hooks for those IDs (GLRenderer::SetObjectHooks):
    shaders/unown_glow.glsl, essence_smoke.glsl, dark_copy.glsl (Duotone's shaders/README.md), each
    file's duo_object renamed, one picked by the polygon's ID.

    On only while the game draws its effects (the mailbox's `frames` moved within the last few
    frames), so the same IDs anywhere else keep the DS's look. The hooks' clock is the emulated
    frames (60 a second), so a recording at game speed keeps pace. The software renderer has no
    hooks: the game's own drawing (the DS look) shows.

    One per instance (AppShell's `objects`: a co-op pair is two instances in one process, each with
    its own game, renderer and control port). Emulator thread only: frame() from AppShell::frame,
    state() / setEnabled() from the control port's frame step.

    Replaces the overlays that drew the swarm over the map (FieldSwarm / UnownFlock, 2026-12-14 to
    2026-12-16).

    The save's ring of lights (Duotone's src/code/field/save_lights.cpp, since IRONEFFX version 2):
    the game draws it at the player's feet and reports the save's progress; save() hands that to
    the Save bubble (its bar), through AppShell and MenuHost::saveLights.
*/
#ifndef IRONOBJECTS_H
#define IRONOBJECTS_H

#include <QJsonObject>
#include <string>

#include "types.h"

namespace melonDS { class NDS; class Renderer3D; }

class IronObjects
{
public:
    // One emulated frame: find the mailbox, the hooks on or off and their clock; the shader files
    // read again when they changed (checked once a second); the renderer told (again, when it was
    // replaced). `shaderDir` = IronFx::ShaderDir() (empty: not known yet).
    void frame(melonDS::NDS* nds, const std::string& shaderDir);
    // Control state "effects": the mailbox's address, whether the game draws (on), its state,
    // zone, counts and frames, the save's lights ("save"), and the hooks' (enabled, built, error).
    QJsonObject state() const { return last; }
    // The game's save as its ring of lights shows it (the mailbox's save fields; known = a live
    // mailbox of version 2 or later): progress 0..1, never back while the save runs, 1 once saved.
    struct Save
    {
        bool known = false;
        int stage = 0;          // IronMailbox::Effx::SaveLightsStage
        float progress = 0;
        int lit = 0, quads = 0, sparkles = 0;
    };
    Save save() const { return saveSeen; }
    // The live IRONEFFX mailbox (0 none known): the world effects read it too (IronWorld.h).
    melonDS::u32 mailboxAt() const { return mailbox; }
    // Tests: false keeps the hooks off whatever the game draws, to show the DS's own look beside
    // ours (control "object_shaders").
    void setEnabled(bool e) { enabled = e; }

private:
    void findMailbox(melonDS::NDS* nds);
    void readSave(melonDS::NDS* nds);

    bool enabled = true;
    melonDS::u32 mailbox = 0;           // the live copy's address (0 none known)
    int scanIn = 0, scans = 0;          // frames to the next look for a copy; looks so far
    int checkIn = 0;                    // frames to the next check of the files' times
    int sinceDrawn = 1 << 20;           // frames since the game last drew its effects
    int sinceMoved = 0;                 // frames since the known copy's frame count last changed
    melonDS::u32 lastFrames = 0;
    melonDS::u32 ticks = 0;             // emulated frames since the start: the hooks' clock
    long long stamp = -1;               // the files' times when last read (-1 = not read)
    std::string source;                 // the hooks' GLSL ("" none)
    std::string why;                    // why it couldn't be made ("" = fine)
    melonDS::Renderer3D* toldRenderer = nullptr;   // the renderer `source` was handed to
    QJsonObject last;                   // the control state
    Save saveSeen;                      // the save's lights, this frame
};

#endif
