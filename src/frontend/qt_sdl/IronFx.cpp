/*
    Duotone: screen effects with the shared shaders. See IronFx.h.
*/

#include "IronFx.h"
#include "IronDebug.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <sstream>
#include <sys/stat.h>

#include "NDS.h"

namespace IronFx
{
static Fade DecodeFade(melonDS::u16 mb)
{
    Fade f;
    const int factor = std::min(16, mb & 0x1F);
    if ((mb >> 14) == 1) f.white = factor;
    else if ((mb >> 14) == 2) f.black = factor;
    return f;
}

Fade TopFade(melonDS::NDS* nds)
{
    const bool aOnTop = nds->PowerControl9 & (1 << 15);
    return DecodeFade(aOnTop ? nds->GPU.GPU2D_A.MasterBrightness : nds->GPU.GPU2D_B.MasterBrightness);
}

Fade BottomFade(melonDS::NDS* nds)
{
    const bool aOnTop = nds->PowerControl9 & (1 << 15);
    return DecodeFade(aOnTop ? nds->GPU.GPU2D_B.MasterBrightness : nds->GPU.GPU2D_A.MasterBrightness);
}

namespace
{
std::mutex lock;
std::string shaderDir;
bool battleEffects = true;

// The effect's clock runs in emulated frames (Tick), so it stays with the game whatever the speed.
constexpr float Frame = 1.0f / 60.0f;
constexpr float Length = 1.5f;              // seconds, start to end
constexpr float FlashTime = FlashAt * Length;   // 0.45 s: the build-up's end, the flash's peak
constexpr float HoldTime = 0.15f;           // a held build-up waits here (a soft glow) for Swap
constexpr float MaxHold = 6.0f;             // waits no longer than this (then bursts anyway)

struct Effect
{
    bool active = false;
    float t = 0;            // seconds on the effect's clock
    float age = 0;          // seconds since it started (holding included)
    float held = 0;         // seconds spent waiting at HoldTime
    bool hold = false;      // waiting for Swap
    float rate = 1;         // clock speed until the flash (Swap with a delay stretches the build-up)
    float x = 0.5f, y = 0.5f;   // DS pixels / 256, 192 (4:3, y down)
    float color[3] = {0, 0, 0};
    bool hasColor = false;
} fx;

// Where a battle Pokemon's body is on the top screen, in DS pixels of the 4:3 picture (y down),
// as the game frames it during the form change (its camera moves in on the Pokemon; measured
// from Mega Charizard X on our left in a double, 2026-11-30; the other places by the same
// framing). [side][slot]; single = the middle of the side.
struct Spot { float x, y; };
const Spot SingleSpot[2] = {{66, 96}, {190, 66}};
const Spot DoubleSpot[2][2] = {{{36, 90}, {116, 98}}, {{170, 70}, {214, 64}}};

// The rarity flashes: where a Pokemon's body is with the battle's usual camera (send-outs), DS
// pixels of the 4:3 picture, y down. Measured 2026-12-01 from screenshots of wild / trainer
// singles and doubles (see docs/BATTLE_ENGINE.md "Rarity flashes").
const Spot RareSingle[2] = {{70, 122}, {190, 72}};
const Spot RareDouble[2][2] = {{{40, 124}, {112, 130}}, {{160, 76}, {218, 70}}};
const float RareLength[5] = {0, 0.6f, 0.9f, 1.2f, 1.5f};

struct Rare
{
    bool active = false;
    int tier = 0;
    int side = 0, slot = 0;
    bool single = true, ours = false;
    float t = 0;            // seconds on its clock
    float x = 0.5f, y = 0.5f;   // / 256, / 192, y down
    bool shown = false;     // x, y are already places in the shown picture (no widening correction)
    float seed = 0;
    int id = 0;
};
Rare rares[MaxSpots];
int rareCount = 0;          // (seeds)
// A trainer leaving (StartLeave): its own clock in emulated frames, so it stays in step with the
// game's script, which deletes the character at hideAt and waits for the end
struct Leave
{
    bool active = false;
    int style = 1;
    float t = 0, length = 1.6f, hideAt = 0.33f;
    float x = 0.5f, y = 0.5f, size = 0.15f;   // / 256, / 192 (y down), height / 192
    float seed = 0;
} leave;
int leaveCount = 0;

// the real-time cap on the rarity clock (RarityMaxSpeed): wall time banked between Ticks
std::chrono::steady_clock::time_point lastTick;
bool haveTick = false;
float budget = 0;
}

void StartMega(int side, int slot, bool single, bool hold, int typeColor)
{
    std::lock_guard<std::mutex> g(lock);
    if (!battleEffects) return;
    side = side ? 1 : 0;
    slot = slot ? 1 : 0;
    Spot s = single ? SingleSpot[side] : DoubleSpot[side][slot];
    fx = Effect();
    fx.active = true;
    fx.hold = hold;
    fx.x = s.x / 256.0f;
    fx.y = s.y / 192.0f;
    if (typeColor >= 0)
    {
        fx.hasColor = true;
        fx.color[0] = ((typeColor >> 16) & 0xFF) / 255.0f;
        fx.color[1] = ((typeColor >> 8) & 0xFF) / 255.0f;
        fx.color[2] = (typeColor & 0xFF) / 255.0f;
    }
}

void Swap(int delayFrames)
{
    std::lock_guard<std::mutex> g(lock);
    if (!fx.active) return;
    fx.hold = false;
    if (fx.t >= FlashTime) return;
    // the flash `delayFrames` from now: the rest of the build-up is stretched (or squeezed) to fit
    float left = std::max(delayFrames, 1) * Frame;
    fx.rate = (FlashTime - fx.t) / left;
}

float RarityLength(int tier)
{
    return RareLength[std::clamp(tier, 1, 4)];
}

namespace
{
// (under the lock) a free place for a new one: the same battle place again, else a free one,
// else the one furthest through
Rare* RareSlot(int side, int slot, bool single, bool keyed)
{
    Rare* r = nullptr;
    if (keyed) for (Rare& q : rares) if (q.active && q.side == side && q.slot == slot && q.single == single) r = &q;
    if (!r) for (Rare& q : rares) if (!q.active) { r = &q; break; }
    if (!r)
    {
        r = &rares[0];
        for (Rare& q : rares) if (q.t / RareLength[q.tier] > r->t / RareLength[r->tier]) r = &q;
    }
    return r;
}

int RareBegin(Rare* r, int tier, bool ours)
{
    *r = Rare();
    r->active = true;
    r->tier = std::min(tier, 4);
    r->ours = ours;
    r->seed = std::fmod(0.37f + 0.618034f * float(++rareCount), 1.0f);
    r->id = rareCount;
    return r->id;
}
}

void StartRarity(int tier, int side, int slot, bool single, bool ours)
{
    std::lock_guard<std::mutex> g(lock);
    if (!battleEffects || tier < 1) return;
    side = side ? 1 : 0;
    slot = slot ? 1 : 0;
    Rare* r = RareSlot(side, slot, single, true);
    RareBegin(r, tier, ours);
    Spot s = single ? RareSingle[side] : RareDouble[side][slot];
    r->side = side;
    r->slot = slot;
    r->single = single;
    r->x = s.x / 256.0f;
    r->y = s.y / 192.0f;
}

int StartRarityAt(int tier, float x, float y, bool ours)
{
    std::lock_guard<std::mutex> g(lock);
    if (!battleEffects || tier < 1) return 0;
    Rare* r = RareSlot(-1, -1, false, false);
    const int id = RareBegin(r, tier, ours);
    r->side = r->slot = -1;
    r->shown = true;
    r->x = x / 256.0f;
    r->y = y / 192.0f;
    return id;
}

bool MoveRarity(int id, float x, float y)
{
    std::lock_guard<std::mutex> g(lock);
    for (Rare& q : rares)
        if (q.active && q.id == id)
        {
            q.x = x / 256.0f;
            q.y = y / 192.0f;
            return true;
        }
    return false;
}

bool RarityActive()
{
    std::lock_guard<std::mutex> g(lock);
    for (const Rare& q : rares) if (q.active) return true;
    return false;
}

void StopAll()
{
    std::lock_guard<std::mutex> g(lock);
    fx.active = false;
    for (Rare& q : rares) q.active = false;
}

void StartLeave(int style, float x, float y, float size, float length, float hideAt)
{
    std::lock_guard<std::mutex> g(lock);
    if (!battleEffects) return;
    leave = Leave();
    leave.active = true;
    leave.style = style == 2 ? 2 : 1;
    leave.length = std::max(length, 0.1f);
    leave.hideAt = std::clamp(hideAt, 0.0f, 1.0f);
    leave.x = x / 256.0f;
    leave.y = y / 192.0f;
    leave.size = std::max(size, 4.0f) / 192.0f;
    leave.seed = std::fmod(0.21f + 0.618034f * float(++leaveCount), 1.0f);
}

void MoveLeave(float x, float y)
{
    std::lock_guard<std::mutex> g(lock);
    if (!leave.active) return;
    leave.x = x / 256.0f;
    leave.y = y / 192.0f;
}

void StopLeave()
{
    std::lock_guard<std::mutex> g(lock);
    leave.active = false;
}

bool LeaveActive()
{
    std::lock_guard<std::mutex> g(lock);
    return leave.active;
}

void Tick()
{
    std::lock_guard<std::mutex> g(lock);
    // the rarity flashes: one emulated frame, but no more than RarityMaxSpeed x the real time
    // since the last Tick (fast forward: faster, never skipped)
    {
        auto now = std::chrono::steady_clock::now();
        float wall = haveTick ? std::chrono::duration<float>(now - lastTick).count() : Frame;
        lastTick = now;
        haveTick = true;
        budget = std::min(budget + std::clamp(wall, 0.0f, 0.25f) * RarityMaxSpeed, 2 * Frame);
        float step = std::min(Frame, budget);
        bool any = false;
        for (Rare& q : rares)
        {
            if (!q.active) continue;
            q.t += step;
            if (q.t >= RareLength[q.tier]) q.active = false;
            any = true;
        }
        if (any) budget -= step;
    }
    if (leave.active)
    {
        leave.t += Frame;
        if (leave.t >= leave.length) leave.active = false;
    }
    if (!fx.active) return;
    fx.age += Frame;
    if (fx.hold && fx.t >= HoldTime)
    {
        fx.held += Frame;
        if (fx.held > MaxHold) fx.hold = false;   // the form change never came: burst anyway
        return;
    }
    if (fx.t < FlashTime)
    {
        fx.t = std::min(fx.t + Frame * fx.rate, fx.hold ? HoldTime : FlashTime);
        if (fx.t >= FlashTime - 1e-4f) { fx.t = FlashTime; fx.rate = 1; }
    }
    else fx.t += Frame;
    if (fx.t >= Length) fx.active = false;
}

void SetBattleEffects(bool on)
{
    std::lock_guard<std::mutex> g(lock);
    battleEffects = on;
    if (!on)
    {
        fx.active = false;
        leave.active = false;
        for (Rare& q : rares) q.active = false;
    }
}

bool BattleEffects()
{
    std::lock_guard<std::mutex> g(lock);
    return battleEffects;
}

void SetShaderDir(const std::string& dir)
{
    std::lock_guard<std::mutex> g(lock);
    shaderDir = dir;
}

std::string ShaderDir()
{
    std::lock_guard<std::mutex> g(lock);
    return shaderDir;
}

bool Current(float shownAspect, Params& out)
{
    std::lock_guard<std::mutex> g(lock);
    if (!battleEffects) return false;
    // the game widens its 3D camera to the shown shape (widescreen.cpp): across the middle, a
    // place's distance from the centre shrinks by (4/3) / shown
    float k = shownAspect > 0.1f ? (4.0f / 3.0f) / shownAspect : 1.0f;
    for (int i = 0; i < MaxSpots; i++) out.spots[i][2] = -1;
    if (!fx.active && leave.active)
    {
        // a trainer leaving (on the map: never with a battle's effects)
        out.progress = std::clamp(leave.t / leave.length, 0.0f, 0.999f);
        out.time = leave.t;
        out.focusX = leave.x;       // a place in the shown picture already (IronLeave widens it)
        out.focusY = 1.0f - leave.y;
        out.spotInfo[0][0] = leave.size;
        out.spotInfo[0][1] = leave.hideAt;
        out.spotInfo[0][2] = leave.seed;
        out.spotInfo[0][3] = leave.length;
        if (leave.style == 2) { out.color[0] = 1.0f; out.color[1] = 122 / 255.0f; out.color[2] = 168 / 255.0f; }   // Duo Pink
        else { out.color[0] = 110 / 255.0f; out.color[1] = 168 / 255.0f; out.color[2] = 1.0f; }                  // Duo Blue
        out.color[3] = 0;
        out.strength = 1;
        out.effect = leave.style == 2 ? 3 : 2;
        return true;
    }
    if (!fx.active)
    {
        // the rarity flashes (Mega's burst wins while it runs: they never meet in practice, a
        // Mega Evolution being a move)
        int n = 0;
        float longest = 0;
        for (const Rare& q : rares)
        {
            if (!q.active || n >= MaxSpots) continue;
            out.spots[n][0] = q.shown ? q.x : 0.5f + (q.x - 0.5f) * k;
            out.spots[n][1] = 1.0f - q.y;
            out.spots[n][2] = std::clamp(q.t / RareLength[q.tier], 0.0f, 0.999f);
            out.spots[n][3] = q.t;
            out.spotInfo[n][0] = float(q.tier);
            out.spotInfo[n][1] = q.ours ? 0.7f : 1.0f;
            out.spotInfo[n][2] = q.seed;
            out.spotInfo[n][3] = RareLength[q.tier];
            longest = std::max(longest, q.t);
            n++;
        }
        if (!n) return false;
        out.progress = 0;
        out.time = longest;
        out.focusX = out.spots[0][0];
        out.focusY = out.spots[0][1];
        out.color[0] = out.color[1] = out.color[2] = 1;
        out.color[3] = 0;
        out.strength = 1;
        out.effect = 1;
        return true;
    }
    out.progress = std::clamp(fx.t / Length, 0.0f, 1.0f);
    out.time = fx.age;
    out.focusX = 0.5f + (fx.x - 0.5f) * k;
    out.focusY = 1.0f - fx.y;
    if (fx.hasColor) { out.color[0] = fx.color[0]; out.color[1] = fx.color[1]; out.color[2] = fx.color[2]; out.color[3] = 1; }
    else { out.color[0] = 110 / 255.0f; out.color[1] = 168 / 255.0f; out.color[2] = 1.0f; out.color[3] = 0; }   // Duo blue, a = no type colour
    out.strength = 1;
    out.effect = 0;
    return true;
}

namespace
{
bool ReadFile(const std::string& path, std::string& out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

long long MTime(const std::string& path)
{
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return 0;
    return (long long)st.st_mtime;
}
}

long long FilesStamp()
{
    std::string dir = ShaderDir();
    if (dir.empty()) return 0;
    return ((MTime(dir + "/include/duo.glsl") * 31 + MTime(dir + "/mega_burst.glsl")) * 31 + MTime(dir + "/rarity_flash.glsl")) * 31
           + MTime(dir + "/trainer_leave.glsl");
}

// The host's part of the shared shader interface (shaders/README.md, "What a hook can use"),
// for melonDS's post stage: the common uniforms, duo_sample over the stacked screen texture,
// and the effect uniforms (DUO_HAS_FX: duo_progress, duo_focus).
std::string BuildFragment(bool es, const char* varying, std::string& error, long long* stamp)
{
    std::string dir = ShaderDir();
    std::string include, effect, rarity, leaving;
    if (dir.empty()) { error = "no shader folder"; return ""; }
    if (!ReadFile(dir + "/include/duo.glsl", include)) { error = "can't read " + dir + "/include/duo.glsl"; return ""; }
    if (!ReadFile(dir + "/mega_burst.glsl", effect)) { error = "can't read " + dir + "/mega_burst.glsl"; return ""; }
    if (!ReadFile(dir + "/rarity_flash.glsl", rarity)) { error = "can't read " + dir + "/rarity_flash.glsl"; return ""; }
    if (!ReadFile(dir + "/trainer_leave.glsl", leaving)) { error = "can't read " + dir + "/trainer_leave.glsl"; return ""; }
    if (stamp) *stamp = FilesStamp();
    const float pad = 1.0f / (192 * 2 + 2);
    char padText[64];
    std::snprintf(padText, sizeof(padText), "%.9f", 0.5 - pad);
    std::string s = es ? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"
                       : "#version 140\n";
    s += "#define DUO_STAGE_POST 1\n#define DUO_HOOK_POST 1\n#define DUO_HOST_MELONDS 1\n#define DUO_HAS_FX 1\n";
    s += R"(
uniform float duo_time;
uniform vec2  duo_resolution;
uniform mat4  duo_view;
uniform mat4  duo_proj;
uniform vec3  duo_camera_pos;
uniform vec4  duo_color;
uniform float duo_strength;
uniform int   duo_effect;
uniform vec4  duo_fog_color;
uniform vec2  duo_fog_range;
uniform vec2  duo_scene_size;
uniform float duo_progress;    // 0..1 through the effect (melonDS's effects: DUO_HAS_FX)
uniform vec2  duo_focus;       // the effect's centre, uv ((0,0) bottom-left)
uniform vec4  duo_spots[4];    // the rarity flashes: (focus uv, progress (< 0 none), seconds)
uniform vec4  duo_spot_info[4];   // (tier 1-4, strength, seed, length s)
uniform sampler2D ScreenTex;   // both DS screens stacked, colours B, G, R
const float DUO_TOP_V = )" + std::string(padText) + R"(;
vec4 duo_sample(vec2 uv) {
    uv = clamp(uv, vec2(0.0), vec2(1.0));
    return vec4(texture(ScreenTex, vec2(uv.x, (1.0 - uv.y) * DUO_TOP_V)).bgr, 1.0);
}
)";
    // every effect in one program: each file's duo_post under its own name (sources 1, 2 and 3 in
    // the compiler's messages)
    s += include;
    s += "\n#define duo_post duo_post_mega\n#line 1 1\n";
    s += effect;
    s += "\n#undef duo_post\n#define duo_post duo_post_rarity\n#line 1 2\n";
    s += rarity;
    s += "\n#undef duo_post\n#define duo_post duo_post_leave\n#line 1 3\n";
    s += leaving;
    s += "\n#undef duo_post\n";
    s += "\nin vec2 ";
    s += varying;
    s += ";\nout vec4 oColor;\nvoid main() {\n    vec2 uv = vec2(";
    s += varying;
    s += ".x, 1.0 - ";
    s += varying;
    s += ".y / DUO_TOP_V);\n    oColor = vec4((duo_effect >= 2 ? duo_post_leave(uv) : duo_effect == 1 ? duo_post_rarity(uv) : duo_post_mega(uv)).rgb, 1.0);\n}\n";
    return s;
}

void ReportError(const std::string& what)
{
    static std::string last;
    if (what == last) return;
    last = what;
    std::fprintf(stderr, "Duotone: screen effect shader: %s\n", what.c_str());
    IronDebug::Event(0, "fx", "shader: %s", what.substr(0, 400).c_str());
}
}
