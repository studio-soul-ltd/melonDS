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

int MegaWorld::wantedLook() const
{
    if (at.part < Mega::MegaTurn || at.part > Mega::MegaReturn) return None;
    return chosenLook();
}

int MegaWorld::chosenLook() const
{
    if (asked >= 0) return asked;
    if (!IronFx::BattleEffects()) return DarkRims;
    return at.level == MegaSceneLevel::Full ? Lens : Lit;
}

// The pass's stages for a look.
static WorldLook StagesFor(int look)
{
    WorldLook light;
    light.Place = true;
    light.Glow = look >= MegaWorld::Lit;
    light.Lens = light.Air = look >= MegaWorld::Lens;
    return light;
}

void MegaWorld::readShader(const std::string& shaderDir)
{
    if (!files.changed({shaderDir + "/include/duo.glsl", shaderDir + "/mega_world.glsl"})) return;
    std::string helpers, shader;
    if (WatchedFiles::Read(shaderDir + "/include/duo.glsl", helpers) && WatchedFiles::Read(shaderDir + "/mega_world.glsl", shader))
        source = helpers + "\n#line 1 1\n" + shader + "\n";
    else files.refused();
    told = nullptr;
}

// A battle that can have the scene: its shader is compiled as the battle begins, as a phone would stand still for it
// (up to 0.3 s) where the cut-in opens on the place. Again when the player chooses another look.
void MegaWorld::prepare(Renderer3D& renderer, const std::string& shaderDir)
{
    if (!at.box) { prepared = nullptr; return; }
    const int look = chosenLook();
    if ((prepared == &renderer && preparedLook == look) || at.level == MegaSceneLevel::Off || !renderer.HasWorldPass() || shaderDir.empty()) return;
    prepared = &renderer;
    preparedLook = look;
    readShader(shaderDir);
    renderer.PrepareWorldShader(source, StagesFor(look));
}

bool MegaWorld::frame(NDS* nds, const std::string& shaderDir)
{
    GPU3D& gpu3d = nds->GPU.GPU3D;
    Renderer3D& renderer = nds->GPU.GetRenderer3D();
    shown = wantedLook();
    if (shown == Lens && renderer.GetWorldStatus().Refused) shown = Lit;     // (its stages are the lighter one's and more)
    const bool wanted = shown != None && renderer.HasWorldPass() && !shaderDir.empty();
    const u32 view = wanted ? Rd32(nds, BattleView) : 0, camera = InMainRam(view) ? Rd32(nds, view + ViewCamera) : 0;
    if (!InMainRam(camera))
    {
        if (on) gpu3d.IronBattleCameraAddr = 0;
        on = false;
        told = nullptr;
        frames = 0;
        if (shown == None) prepare(renderer, shaderDir);
        return false;
    }
    on = true;
    if (frames++ % 30 == 0) readShader(shaderDir);
    if (&renderer != told)
    {
        renderer.SetWorldShader(source);
        told = &renderer;
    }
    if (at.clock > MegaScene::Stopped) clock = at.clock;
    moveCamera(nds, camera + CameraPlaces, shown >= Lit);
    gpu3d.IronBattleCameraAddr = camera + CameraPlaces;

    WorldLook light = StagesFor(shown);
    light.On = !source.empty();
    const float back = at.part == Mega::MegaReturn ? 1 - Smooth(4, 32, float(at.frame)) : 1;
    float stands[3];
    for (int i = 0; i < 3; i++) stands[i] = s32(Rd32(nds, at.box + Mega::OffStands + 4 * i)) / Fx;
    // how high over the ground the light's middle is: the ribbons and the stone at the Pokemon's height, the sign higher
    // up as it leaves
    const float lamp = 5 + 5 * Smooth(0.3f, 1.1f, clock - MegaScene::StoneBurst);
    if (light.Air) addDust(light, stands, lamp);
    light.SpeckFocus = 36;
    light.SpeckBlur = 0.16f;
    const float values[][4] = {
        {std::max(clock, -1.0f), float(shown), back, 0},
        {stands[0], stands[1], stands[2], lamp},
    };
    light.NumValues = int(std::size(values));
    for (int i = 0; i < light.NumValues; i++) std::copy(values[i], values[i] + 4, light.Values[i]);
    renderer.SetWorldLook(light);
    return true;
}

// Dust round the stone, each speck on a circle of its own, rising. Its strength is how much of the light it catches,
// its turn how large it is, in world units.
void MegaWorld::addDust(WorldLook& light, const float* stands, float lamp) const
{
    constexpr int Specks = 34;
    constexpr float High = 17;
    static_assert(Specks <= WorldLook::MaxPieces);
    const auto chance = [](u32 speck, u32 which) {      // 0..1, the same every time
        u32 h = speck * 0x9E3779B1u + which * 0x85EBCA77u;
        h = (h ^ (h >> 15)) * 0x2C1B3C6Du;
        h = (h ^ (h >> 12)) * 0x297A2D39u;
        return float((h ^ (h >> 15)) >> 8) / 16777216.0f;
    };
    for (u32 i = 0; i < Specks; i++)
    {
        const float x = chance(i, 1), y = chance(i, 2), z = chance(i, 3);
        const float turn = x * 6.2832f + clock * (0.10f + 0.12f * z), away = 5 + 17 * y;
        const float rise = z + clock * (0.02f + 0.03f * x), high = (rise - std::floor(rise)) * High;
        WorldLook::Piece& piece = light.Pieces[light.NumPieces++];
        piece.At[0] = stands[0] + std::sin(turn) * away;
        piece.At[1] = stands[1] + high;
        piece.At[2] = stands[2] + std::cos(turn) * away;
        const float d2 = away * away + (lamp - high) * (lamp - high);
        piece.Strength = 1.2f / (1 + d2 / 90) * Smooth(0, 2, high) * (1 - Smooth(High - 4, High, high));
        piece.Turn = 0.10f + 0.14f * x;
    }
}

// The game sets the camera in some frames and leaves it in others: what stands there and isn't ours is its new place.
void MegaWorld::moveCamera(NDS* nds, u32 places, bool moves)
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
    const float t = clock, burst = MegaScene::StoneBurst, past = t - burst;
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
