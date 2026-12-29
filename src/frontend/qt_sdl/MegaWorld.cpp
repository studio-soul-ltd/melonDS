/*
    Duotone: the light of the place where a Pokemon Mega Evolves (MegaWorld.h).
*/
#include "MegaWorld.h"

#include <algorithm>
#include <cmath>

#include "DsRam.h"
#include "GPU.h"
#include "IRONMEGA_reader.h"
#include "IronFx.h"
#include "NDS.h"

using namespace melonDS;
namespace Mega = IronMailbox::Mega;

namespace
{
constexpr u32 BattleView = 0x021F4240, ViewCamera = 0x19C, CameraPlaces = 0x18;     // Duotone's src/code/mega/scene.cpp
constexpr float Fx = 4096;
float Smooth(float from, float to, float x)
{
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
}

bool MegaWorld::frame(NDS* nds, const std::string& shaderDir)
{
    GPU3D& gpu3d = nds->GPU.GPU3D;
    Renderer3D& renderer = nds->GPU.GetRenderer3D();
    const bool wanted = look > 0 && at.part >= Mega::MegaTurn && at.part <= Mega::MegaReturn && renderer.HasWorldPass() && !shaderDir.empty();
    const u32 view = wanted ? Rd32(nds, BattleView) : 0, camera = InMainRam(view) ? Rd32(nds, view + ViewCamera) : 0;
    if (!InMainRam(camera))
    {
        if (on) gpu3d.IronBattleCameraAddr = 0;
        on = false;
        told = nullptr;
        frames = 0;
        return false;
    }
    on = true;
    if (frames++ % 30 == 0 && files.changed({shaderDir + "/include/duo.glsl", shaderDir + "/mega_world.glsl"}))
    {
        std::string helpers, shader;
        if (WatchedFiles::Read(shaderDir + "/include/duo.glsl", helpers) && WatchedFiles::Read(shaderDir + "/mega_world.glsl", shader))
            source = helpers + "\n#line 1 1\n" + shader + "\n";
        else files.refused();
        told = nullptr;
    }
    if (&renderer != told)
    {
        renderer.SetWorldShader(source);
        told = &renderer;
    }
    moveCamera(nds, camera + CameraPlaces);
    gpu3d.IronBattleCameraAddr = camera + CameraPlaces;

    WorldLook light;
    light.On = !source.empty();
    light.Glow = look > 1;
    const float back = at.part == Mega::MegaReturn ? 1 - Smooth(4, 32, float(at.frame)) : 1;
    const float values[][4] = {
        {std::max(at.clock, -1.0f), float(look), back, float(at.part)},
        {0, 0, 5.449f, at.clock < -50 ? 1.0f : 0.0f},                                   // where the Pokemon stands
    };
    light.NumValues = int(std::size(values));
    for (int i = 0; i < light.NumValues; i++) std::copy(values[i], values[i] + 4, light.Values[i]);
    renderer.SetWorldLook(light);
    return true;
}

// The game sets the camera in some frames and leaves it in others: what stands there and isn't ours is its new place.
void MegaWorld::moveCamera(NDS* nds, u32 places)
{
    s32 there[6];
    for (int i = 0; i < 6; i++) there[i] = s32(Rd32(nds, places + 4 * i));
    if (!std::equal(there, there + 6, wrote)) std::copy(there, there + 6, stood);
    if (at.part < Mega::MegaCharge || at.part > Mega::MegaShow) return;

    if (!moves)
    {
        for (int i = 0; i < 6; i++) Wr32(nds, places + 4 * i, u32(wrote[i] = stood[i]));
        return;
    }
    const float t = at.clock, burst = IronFx::MegaScene::StoneBurst, past = t - burst;
    // nearer and nearer to the stone; after the burst from further away to where the game stands
    const float away = past < 0 ? 1 - 0.17f * Smooth(0, burst, t) : 1 + 0.10f * (1 - Smooth(0, 2.2f, past));
    // once round a little, there and back
    const float turn = past < 0 ? 0.10f * Smooth(0, burst, t) : -0.12f * (1 - Smooth(0, 2.4f, past));
    const float shakes = past < 0 ? 0.10f * Smooth(2.2f, burst, t) : 0.75f * std::exp(-past * 4.5f);
    const float dx = (stood[0] - stood[3]) / Fx, dy = (stood[1] - stood[4]) / Fx, dz = (stood[2] - stood[5]) / Fx;
    const float c = std::cos(turn), s = std::sin(turn);
    const float shake[3] = {shakes * std::sin(t * 71), shakes * std::sin(t * 83 + 1), shakes * 0.4f * std::sin(t * 67 + 2)};
    const float target[3] = {stood[3] / Fx + shake[0], stood[4] / Fx + shake[1], stood[5] / Fx + shake[2]};
    const float eye[3] = {target[0] + (dx * c + dz * s) * away, target[1] + dy * away, target[2] + (dz * c - dx * s) * away};
    for (int i = 0; i < 3; i++)
    {
        wrote[i] = s32(eye[i] * Fx);
        wrote[i + 3] = s32(target[i] * Fx);
    }
    for (int i = 0; i < 6; i++) Wr32(nds, places + 4 * i, u32(wrote[i]));
}
