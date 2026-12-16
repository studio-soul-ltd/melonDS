/*
    Duotone: a beaten trainer leaving. See IronLeave.h. GPL-3.0, like melonDS.
*/
#include "IronLeave.h"

#include <cmath>
#include <cstdio>
#include <mutex>

#include "DsRam.h"
#include "FieldPlace.h"
#include "IronDebug.h"
#include "IronFx.h"
#include "NDS.h"

using namespace melonDS;

namespace IronLeave
{
namespace
{
// story variables (src/events_vars.json; read through DsRam.h)
constexpr u32 VarStyle = 0x406B, VarX = 0x406C, VarZ = 0x406D, VarH = 0x406E;

// zz_areas.py LEAVE_STYLES: field frames (30 a second) to the peak / in all
struct Style { int hideAt, length; const char* sound; };
const Style Styles[3] = {{0, 0, nullptr}, {16, 48, "SEQ_SE_W100_01"}, {18, 45, "SEQ_SE_W250_UZUSHIO"}};

std::mutex lock;
u16 lastStyle = 0;
bool haveTest = false;
int testStyle = 1;
float testDx = 0, testDz = -2, testDh = 0;
std::string last = "none";

void Begin(int style, float dx, float dz, float dh, const FieldPlace::View& view, const char* why)
{
    if (style < 1 || style > 2) return;
    float x, y, size;
    FieldPlace::Place(dx, dz, dh, view, x, y, size);   // (the trainer's sprite on the top screen: FieldPlace.h)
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

void Frame(NDS* nds, u32 ps, bool field, const FieldPlace::View& view)
{
    std::lock_guard<std::mutex> g(lock);
    if (!field || !InMainRam(ps))
    {
        // off the map (a battle, a map change): nothing carries over
        if (lastStyle && IronFx::LeaveActive()) IronFx::StopLeave();
        lastStyle = 0;
        return;
    }
    if (haveTest)
    {
        haveTest = false;
        Begin(testStyle, testDx, testDz, testDh, view, "test");
    }
    const u32 ew = EventWork(nds, ps);
    if (!ew) return;
    auto var = [&](u32 v) { return StoryVar(nds, ew, v); };
    const u16 style = var(VarStyle);
    if (style && !lastStyle)
    {
        // the player's place in tiles (fx32: tile = >> 16), the trainer's tile middle and its
        // ground (1/16 tiles)
        float px = 0, pz = 0, ph = 0;
        FieldPlace::Player(nds, ps, px, pz, ph);
        const float tx = var(VarX) + 0.5f, tz = var(VarZ) + 0.5f, th = s16(var(VarH)) / 16.0f;
        Begin(style, tx - px, tz - pz, th - ph, view, "game");
    }
    lastStyle = style;
}
}
