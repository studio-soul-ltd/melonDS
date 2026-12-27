// Duotone: the analog stick and grid movement, the emulator's side (IronStickGame.h; the logic is
// IronStick.h, docs/CONTROLLER.md).
#include "IronStickGame.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <QJsonArray>

#include "NDS.h"
#include "Config.h"

using namespace melonDS;

namespace IronStick
{
namespace
{
std::mutex g_mutex;
Settings g_settings;

u32 Rd32(NDS* nds, u32 a) { u32 v; std::memcpy(&v, nds->MainRAM + (a & nds->MainRAMMask), 4); return v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; std::memcpy(&v, nds->MainRAM + (a & nds->MainRAMMask), 2); return v; }
bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }

// The player's FieldActor (swan field/field_mmodel.h; IronCoop.cpp has the same facts): 0x100
// bytes, Flags u32 +0 (bit 0 in use), ActorUID u16 +8 (0xFF = the player), FaceDir u16 +0x18
// (0 up, 1 down, 2 left, 3 right), action command u16 +0x26, GPos s16 x / y / z +0x3C. GPos moves
// to the next tile the frame a step starts (half a step before the player state's position), so
// it tells "a step started" at once; the facing turns the frame a turn starts.
const u32 ActFlags = 0, ActUID = 8, ActFace = 0x18, ActAcmd = 0x26, ActGPos = 0x3C;

struct Inst
{
    Mapper mapper;
    Shaper shaper;
    u32 actor = 0;
    int scanCooldown = 0;
    int lastPadDir = None;
    // the last frame, for DebugState
    Input in;
    Output out;
    int acmd = -1;
    bool managed = false;
    bool slow = false;   // the shaper asked for the game's speed last frame
};
Inst g_inst[8];

u32 findActor(Inst& st, NDS* nds, u32 ps)
{
    const int tx = int(s32(Rd32(nds, ps + 4)) >> 16), tz = int(s32(Rd32(nds, ps + 0xC)) >> 16);
    auto valid = [&](u32 a) {
        if (!InRAM(a) || !(Rd32(nds, a + ActFlags) & 1) || Rd16(nds, a + ActUID) != 0xFF) return false;
        const int gx = s16(Rd16(nds, a + ActGPos)), gz = s16(Rd16(nds, a + ActGPos + 4));
        return std::abs(gx - tx) <= 1 && std::abs(gz - tz) <= 1;   // (mid-step they differ by one)
    };
    if (valid(st.actor)) return st.actor;
    st.actor = 0;
    if (st.scanCooldown > 0) { st.scanCooldown--; return 0; }
    st.scanCooldown = 15;   // a full scan at most every 15 frames
    for (u32 a = 0x02000000; a < 0x02400000 - 0x100; a += 4)
        if (Rd16(nds, a + ActUID) == 0xFF && valid(a)) return st.actor = a;
    return 0;
}

// the D-pad's direction: the one already held keeps it while it's still down, else the first held
int padDir(Inst& st, u32 mask)
{
    const u32 held = ~mask & DpadBits;
    if (!held) { st.lastPadDir = None; return None; }
    if (st.lastPadDir != None && (held & DirBit(st.lastPadDir))) return st.lastPadDir;
    for (int d : {Up, Down, Left, Right})
        if (held & DirBit(d)) return st.lastPadDir = d;
    return None;
}
}  // namespace

Settings Current() { std::lock_guard<std::mutex> l(g_mutex); return g_settings; }
void Set(const Settings& s) { std::lock_guard<std::mutex> l(g_mutex); g_settings = s; }

void Load(Config::Table& cfg)
{
    // The on-screen stick is the phone's default (the lead, 2026-12-03 and again 2026-12-05).
    // melonDS writes every default it reads into melonDS.toml, so a config from before then holds
    // "TouchStick = 0" (the D-pad) without anyone having chosen it: set to the stick once, marked
    // by Duotone.TouchStickDefaultOn (after that, the player's own choice is kept).
    if (!cfg.GetBool("Duotone.TouchStickDefaultOn"))
    {
        cfg.SetInt("Duotone.TouchStick", 1);
        cfg.SetBool("Duotone.TouchStickDefaultOn", true);
    }
    Settings s;
    s.stick = cfg.GetBool("Duotone.Stick");
    s.side = std::clamp(cfg.GetInt("Duotone.StickSide"), 0, 1);
    s.deadzone = std::clamp(cfg.GetInt("Duotone.StickDeadzone"), 5, 60) / 100.f;
    s.strength = cfg.GetBool("Duotone.StickStrength");
    s.exactFF = cfg.GetBool("Duotone.ExactFastForward");
    s.slowStart = !getenv("IRON_NO_TAP_SLOW");
    s.padByLabel = cfg.GetBool("Duotone.PadByLabel");
    s.padHidesTouch = cfg.GetBool("Duotone.PadHidesTouch");
    s.touchStick = std::clamp(cfg.GetInt("Duotone.TouchStick"), 0, 2);
    s.touchLook = std::clamp(cfg.GetInt("Duotone.TouchStickLook"), 0, 1);
    s.touchSolid = cfg.GetBool("Duotone.TouchSolid");
    Set(s);
}

void Save(Config::Table& cfg, const Settings& s)
{
    cfg.SetBool("Duotone.Stick", s.stick);
    cfg.SetInt("Duotone.StickSide", s.side);
    cfg.SetInt("Duotone.StickDeadzone", int(s.deadzone * 100 + 0.5f));
    cfg.SetBool("Duotone.StickStrength", s.strength);
    cfg.SetBool("Duotone.ExactFastForward", s.exactFF);
    cfg.SetBool("Duotone.PadByLabel", s.padByLabel);
    cfg.SetBool("Duotone.PadHidesTouch", s.padHidesTouch);
    cfg.SetInt("Duotone.TouchStick", s.touchStick);
    cfg.SetInt("Duotone.TouchStickLook", s.touchLook);
    cfg.SetBool("Duotone.TouchSolid", s.touchSolid);
    Set(s);
}

bool WantsGameSpeed(int instance) { return g_inst[instance & 7].slow; }
uint32_t HeldDirection(int instance) { return DirBit(g_inst[instance & 7].in.dir); }

void Frame(int instance, NDS* nds, uint32_t& mask, const FrameIn& f)
{
    Inst& st = g_inst[instance & 7];
    const Settings s = Current();
    const int stickDir = (s.stick || f.touch) && f.stickValid ? st.mapper.update(f.sx, f.sy, s.deadzone) : (st.mapper.dir = None);
    const int pad = padDir(st, mask);

    Input in;
    in.nowMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    in.dir = pad != None ? pad : stickDir;
    in.stick = pad == None && stickDir != None;
    in.band = in.stick ? st.mapper.band : Walk;
    in.fast = f.fast || (st.slow && s.exactFF);   // (while slowed the emulator's own speed reads as 1x: keep the mode)
    in.context = f.context;
    st.acmd = -1;
    if (f.context == Field && f.playerState)
        if (u32 a = findActor(st, nds, f.playerState))
        {
            in.facing = Rd16(nds, a + ActFace) & 3;
            in.posKnown = true;
            in.gx = s16(Rd16(nds, a + ActGPos));
            in.gz = s16(Rd16(nds, a + ActGPos + 4));
            st.acmd = Rd16(nds, a + ActAcmd);
        }
    const Output out = st.shaper.step(in, s);
    // the D-pad as it is unless the stick is in use, fast forward shapes it, or the shaper still
    // finishes something (a tap's step, a menu pulse)
    const bool manage = in.stick || (f.fast && s.exactFF && f.context != Raw) || out.dir != None;
    if (manage)
    {
        mask = (mask | DpadBits) & ~DirBit(out.dir);
        if (out.run) mask &= ~BitB;
    }
    st.slow = out.slow;
    st.in = in;
    st.out = out;
    st.managed = manage;
}

// ---- a controller on Android -------------------------------------------------------------------
namespace
{
std::mutex g_padMutex;
PadState g_pad;
}

PadState Pad() { std::lock_guard<std::mutex> l(g_padMutex); return g_pad; }

void PadAxes(float lx, float ly, float rx, float ry, float hx, float hy, float lt, float rt)
{
    std::lock_guard<std::mutex> l(g_padMutex);
    g_pad.lx = lx; g_pad.ly = ly; g_pad.rx = rx; g_pad.ry = ry;
    g_pad.hx = hx; g_pad.hy = hy; g_pad.lt = lt; g_pad.rt = rt;
    // (a resting stick's events don't count as "in use": a pad that only drifts never hides anything)
    if (std::fabs(lx) > 0.3f || std::fabs(ly) > 0.3f || std::fabs(rx) > 0.3f || std::fabs(ry) > 0.3f
        || std::fabs(hx) > 0.5f || std::fabs(hy) > 0.5f)
        g_pad.used = true;
}

bool PadKey(int keyCode, bool down)
{
    const uint32_t bit = PadKeyBit(keyCode);
    if (!bit) return false;
    std::lock_guard<std::mutex> l(g_padMutex);
    if (down) { g_pad.bits |= bit; g_pad.used = true; }
    else g_pad.bits &= ~bit;
    return true;
}

void PadDevices(int count, const QString& lastName)
{
    std::lock_guard<std::mutex> l(g_padMutex);
    if (!lastName.isEmpty()) g_pad.name = lastName;
    if (count < g_pad.devices || count == 0)
    {
        // one went away: let go of everything it held; with none left the on-screen buttons return
        g_pad.bits = 0;
        g_pad.lx = g_pad.ly = g_pad.rx = g_pad.ry = g_pad.hx = g_pad.hy = g_pad.lt = g_pad.rt = 0;
        if (count == 0) g_pad.used = false;
    }
    g_pad.devices = count;
}

namespace
{
std::mutex g_touchMutex;
TouchStick g_touch;   // the GUI thread's stick as last published
TouchStick TouchCopy()
{
    std::lock_guard<std::mutex> l(g_touchMutex);
    return g_touch;
}
}
void TouchSet(const TouchStick& stick)
{
    std::lock_guard<std::mutex> l(g_touchMutex);
    g_touch = stick;
}
bool TouchGet(float& x, float& y)
{
    std::lock_guard<std::mutex> l(g_touchMutex);
    x = g_touch.x; y = g_touch.y;   // (0 when no finger holds it: TouchStick::end)
    return g_touch.active;
}

void PadShowTouch() { std::lock_guard<std::mutex> l(g_padMutex); g_pad.used = false; }

bool PadHidesTouch()
{
    bool used;
    { std::lock_guard<std::mutex> l(g_padMutex); used = g_pad.used; }
    return used && Current().padHidesTouch;
}

QJsonObject DebugState(int instance)
{
    const Inst& st = g_inst[instance & 7];
    const Settings s = Current();
    const PadState pad = Pad();
    static const char* phases[] = {"idle", "tap", "hold"};
    return QJsonObject{
        {"settings", QJsonObject{{"stick", s.stick}, {"side", s.side}, {"deadzone", s.deadzone},
                                 {"strength", s.strength}, {"exact_ff", s.exactFF},
                                 {"touch_stick", s.touchStick}, {"touch_look", s.touchLook}, {"touch_solid", s.touchSolid}}},
        {"touch", [] {   // (window units: centre for the maths, base as drawn, home, radius, leash)
             const TouchStick t = TouchCopy();
             return QJsonObject{{"on", t.active}, {"x", t.x}, {"y", t.y},
                                {"centre", QJsonArray{t.ox, t.oy}}, {"base", QJsonArray{t.bx, t.by}},
                                {"home", QJsonArray{t.hx, t.hy}}, {"radius", t.r}, {"leash", t.leash}};
         }()},
        {"mapper", QJsonObject{{"dir", st.mapper.dir}, {"band", st.mapper.band}, {"push", st.mapper.push}}},
        {"in", QJsonObject{{"dir", st.in.dir}, {"stick", st.in.stick}, {"fast", st.in.fast}, {"context", st.in.context},
                           {"facing", st.in.facing}, {"pos", st.in.posKnown ? QJsonValue(QJsonArray{st.in.gx, st.in.gz}) : QJsonValue()}}},
        {"out", QJsonObject{{"dir", st.out.dir}, {"run", st.out.run}, {"managed", st.managed}, {"slow", st.out.slow}}},
        {"phase", phases[st.shaper.phase]},
        {"acmd", st.acmd},
        {"actor", QString::number(st.actor, 16)},
        {"android_pad", QJsonObject{{"used", pad.used}, {"devices", pad.devices}, {"bits", double(pad.bits)},
                                    {"axes", QJsonArray{pad.lx, pad.ly, pad.rx, pad.ry, pad.hx, pad.hy, pad.lt, pad.rt}},
                                    {"name", pad.name}, {"by_label", s.padByLabel}, {"hides_touch", s.padHidesTouch},
                                    {"touch_hidden", pad.used && s.padHidesTouch}}},
    };
}

}  // namespace IronStick

#ifdef __ANDROID__
// The activity's natives (android/package/src/com/duotone/melonds/DuotoneActivity.java), found by
// their names: called on Android's UI thread for every controller event
#include <jni.h>

extern "C" JNIEXPORT void JNICALL Java_com_duotone_melonds_DuotoneActivity_nativePadAxes(
    JNIEnv*, jclass, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jfloat hx, jfloat hy, jfloat lt, jfloat rt)
{
    IronStick::PadAxes(lx, ly, rx, ry, hx, hy, lt, rt);
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_duotone_melonds_DuotoneActivity_nativePadKey(
    JNIEnv*, jclass, jint keyCode, jboolean down)
{
    return IronStick::PadKey(keyCode, down) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_com_duotone_melonds_DuotoneActivity_nativePadDevices(
    JNIEnv* env, jclass, jint count, jstring name)
{
    QString n;
    if (name)
    {
        const char* c = env->GetStringUTFChars(name, nullptr);
        n = QString::fromUtf8(c);
        env->ReleaseStringUTFChars(name, c);
    }
    IronStick::PadDevices(count, n);
}
#endif
