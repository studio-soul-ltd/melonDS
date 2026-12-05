/*
    Duotone: a beaten trainer leaving. See IronLeave.h. GPL-3.0, like melonDS.
*/
#include "IronLeave.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "IronDebug.h"
#include "IronFx.h"
#include "NDS.h"

using namespace melonDS;

namespace IronLeave
{
namespace
{
// story variables (src/events_vars.json): event work = *(GameData + 0x1AC), GameData = the player
// state - 0x114, variable v at + (v - 0x4000) * 2
constexpr u32 VarStyle = 0x406B, VarX = 0x406C, VarZ = 0x406D, VarH = 0x406E;

// zz_areas.py LEAVE_STYLES: field frames (30 a second) to the peak / in all
struct Style { int hideAt, length; const char* sound; };
const Style Styles[3] = {{0, 0, nullptr}, {16, 48, "SEQ_SE_W100_01"}, {18, 45, "SEQ_SE_W250_UZUSHIO"}};

// The trainer's sprite on the top screen, from the co-op name tag's fit (BattlePanel::paintCoop):
// the player's head at (127.5, 72.5) DS pixels, 13.5 pixels a tile across on the player's row,
// x = 13.5 dx (1 + 0.037 dz), y = 13.5 dz + 0.6 dz^2 (measured at 16:9; a wider screen fits more
// tiles across). A tile of height lifts the sprite ~12 pixels (the camera looks down at ~60
// degrees). The sprite's middle is ~6 pixels under the head mark, ~26 pixels tall on the
// player's row. (Tune in game: docs/MAP_STUDIO.md "Trainers who leave".)
constexpr float HeadX = 127.5f, HeadY = 72.5f, TilePx = 13.5f, BodyDown = 6.0f, BodyPx = 26.0f, LiftPx = 12.0f;

std::mutex lock;
u16 lastStyle = 0;
bool haveTest = false;
int testStyle = 1;
float testDx = 0, testDz = -2, testDh = 0;
std::string last = "none";

u32 Rd32(NDS* nds, u32 a) { u32 v; std::memcpy(&v, nds->MainRAM + (a & nds->MainRAMMask), 4); return v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; std::memcpy(&v, nds->MainRAM + (a & nds->MainRAMMask), 2); return v; }
bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }

void Place(float dx, float dz, float dh, float topAspect, float& x, float& y, float& size)
{
    const float across = topAspect > 0.1f ? (16.0f / 9.0f) / topAspect : 1.0f;
    const float persp = 1.0f + 0.037f * dz;
    x = HeadX + TilePx * across * dx * persp;
    y = HeadY + TilePx * dz + 0.6f * dz * dz - LiftPx * dh + BodyDown * persp;
    size = BodyPx * persp;
}

void Begin(int style, float dx, float dz, float dh, float topAspect, const char* why)
{
    if (style < 1 || style > 2) return;
    float x, y, size;
    Place(dx, dz, dh, topAspect, x, y, size);
    const Style& st = Styles[style];
    IronFx::StartLeave(style, x, y, size, st.length / 30.0f, float(st.hideAt) / st.length);
    char buf[200];
    std::snprintf(buf, sizeof(buf), "%s %s: (%.2f, %.2f, %.2f) tiles from the player, (%.1f, %.1f) px, %.1f px tall",
                  why, style == 2 ? "rift" : "time", dx, dz, dh, x, y, size);
    last = buf;
    IronDebug::Event(0, "fx", "trainer leaving: %s", buf);
}
}

const char* SoundName(int style)
{
    return style >= 1 && style <= 2 ? Styles[style].sound : nullptr;
}

void Test(int style, float dx, float dz, float dh)
{
    std::lock_guard<std::mutex> g(lock);
    haveTest = true;
    testStyle = style;
    testDx = dx;
    testDz = dz;
    testDh = dh;
}

std::string Describe()
{
    std::lock_guard<std::mutex> g(lock);
    return last;
}

void Frame(NDS* nds, u32 ps, bool field, float topAspect)
{
    std::lock_guard<std::mutex> g(lock);
    if (!field || !ps || !InRAM(ps))
    {
        // off the map (a battle, a map change): nothing carries over
        if (lastStyle && IronFx::LeaveActive()) IronFx::StopLeave();
        lastStyle = 0;
        return;
    }
    if (haveTest)
    {
        haveTest = false;
        Begin(testStyle, testDx, testDz, testDh, topAspect, "test");
    }
    const u32 ew = Rd32(nds, ps - 0x114 + 0x1AC);
    if (!InRAM(ew)) return;
    auto var = [&](u32 v) { return Rd16(nds, ew + (v - 0x4000) * 2); };
    const u16 style = var(VarStyle);
    if (style && !lastStyle)
    {
        // the player's place in tiles (fx32: tile = >> 16), the trainer's tile middle and its
        // ground (1/16 tiles)
        const float px = s32(Rd32(nds, ps + 4)) / 65536.0f, ph = s32(Rd32(nds, ps + 8)) / 65536.0f,
                    pz = s32(Rd32(nds, ps + 0xC)) / 65536.0f;
        const float tx = var(VarX) + 0.5f, tz = var(VarZ) + 0.5f, th = s16(var(VarH)) / 16.0f;
        Begin(style, tx - px, tz - pz, th - ph, topAspect, "game");
    }
    lastStyle = style;
}
}
