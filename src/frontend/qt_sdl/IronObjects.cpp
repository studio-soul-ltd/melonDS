/*
    Duotone: the shaders on what the game draws itself (IronObjects.h).
*/
#include "IronObjects.h"

#include <cstdio>
#include <fstream>
#include <atomic>
#include <mutex>
#include <sstream>
#include <sys/stat.h>

#include "DsRam.h"
#include "GPU3D_OpenGL.h"
#include "IRONEFFX_reader.h"
#include "NDS.h"

namespace Effx = IronMailbox::Effx;
using melonDS::u16;
using melonDS::u32;

namespace IronObjects
{
namespace
{
// the files, each with the name its duo_object takes and the polygon ID it's for
struct Hook { const char* file; const char* name; int id; };
const Hook Hooks[] = {
    {"unown_glow.glsl", "duo_object_unown", Effx::PolyIdUnown},
    {"essence_smoke.glsl", "duo_object_essence", Effx::PolyIdEssence},
    {"dark_copy.glsl", "duo_object_dark", Effx::PolyIdDarkCopy},
};
constexpr int OnFrames = 4;      // the hooks stay on this many frames after the game last drew its effects
constexpr int ScanEvery = 120;   // frames between scans for a missing mailbox
constexpr int CheckEvery = 60;   // frames between checks of the files' times

std::mutex lock;
std::atomic<bool> enabled{true};   // (SetEnabled: tests' DS look)
u32 mailbox = 0;
int scanIn = 0, checkIn = 0, sinceDrawn = 1 << 20;
u32 lastFrames = 0;
u32 ticks = 0;          // emulated frames since the start
long long stamp = -1;   // the files' times when last read (-1 = not read)
bool built = false;
std::string error;
QJsonObject last;       // the control state (under lock)

long long MTime(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 ? (long long)st.st_mtime : 0;
}

bool ReadFile(const std::string& path, std::string& out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream s;
    s << f.rdbuf();
    out = s.str();
    return true;
}

long long FilesStamp(const std::string& dir)
{
    long long s = MTime(dir + "/include/duo.glsl");
    for (const Hook& h : Hooks) s = s * 31 + MTime(dir + "/" + h.file);
    return s;
}

// The host's part of the shared interface for melonDS's object stage (shaders/README.md "Object
// stage"): the uniforms a hook may read (the ones melonDS has no value for are constants: white,
// full strength, no camera, no fog), DuoFragment (melonDS knows a pixel's colour, texel and
// texture coordinate, not its place in the world: world / normal / to_eye / distance are 0) and
// duo_ds_colour (what the DS draws), then each file, then the dispatch on the polygon's ID.
// Appended after the renderer's own code, so fPolygonAttr is there.
std::string Build(const std::string& dir, std::string& why)
{
    std::string include;
    if (!ReadFile(dir + "/include/duo.glsl", include)) { why = "can't read " + dir + "/include/duo.glsl"; return ""; }
    std::string s = R"(
#define DUO_STAGE_OBJECT 1
#define DUO_HOST_MELONDS 1
uniform float duo_time;
uniform int duo_objects_on;
const vec2 duo_resolution = vec2(256.0, 192.0);
const mat4 duo_view = mat4(1.0);
const mat4 duo_proj = mat4(1.0);
const vec3 duo_camera_pos = vec3(0.0);
const vec4 duo_color = vec4(1.0);
const float duo_strength = 1.0;
const int duo_effect = 0;
const vec4 duo_fog_color = vec4(0.0);
const vec2 duo_fog_range = vec2(0.0);
struct DuoFragment {
    vec3 world, normal, face_normal, to_eye;
    float distance;
    vec2 uv;
    vec4 color, texel;
    bool textured;
    int poly_mode;
    bool lit;
};
vec4 duo_ds_out;
vec4 duo_ds_colour(DuoFragment f) { return duo_ds_out; }
)";
    s += include;
    int source = 1;
    for (const Hook& h : Hooks)
    {
        std::string text;
        if (!ReadFile(dir + "/" + h.file, text)) { why = std::string("can't read ") + dir + "/" + h.file; return ""; }
        char head[96];
        std::snprintf(head, sizeof head, "\n#define duo_object %s\n#line 1 %d\n", h.name, source++);
        s += head;
        s += text;
        s += "\n#undef duo_object\n";
    }
    s += R"(
vec4 DuoObjects(vec4 ds, vec4 vcol, vec4 texel, bool textured, vec2 uv) {
    if (duo_objects_on == 0) return ds;
    int id = (fPolygonAttr.x >> 24) & 0x3F;
    duo_ds_out = ds;
    DuoFragment f;
    f.world = vec3(0.0); f.normal = vec3(0.0); f.face_normal = vec3(0.0); f.to_eye = vec3(0.0);
    f.distance = 0.0;
    f.uv = uv;
    f.color = vcol;
    f.texel = texel;
    f.textured = textured;
    f.poly_mode = (fPolygonAttr.x >> 4) & 0x3;
    f.lit = false;
)";
    for (const Hook& h : Hooks)
    {
        char line[96];
        std::snprintf(line, sizeof line, "    if (id == %d) return %s(f);\n", h.id, h.name);
        s += line;
    }
    s += "    return ds;\n}\n";
    return s;
}
}

void Frame(melonDS::NDS* nds, const std::string& shaderDir)
{
    ticks++;
    // the mailbox: lost (a reset, another ROM) or not found yet
    auto valid = [&](u32 a) { return Rd32(nds, a) == Effx::MagicA && Rd32(nds, a + 4) == Effx::MagicB; };
    if (mailbox && !valid(mailbox)) mailbox = 0;
    if (!mailbox && --scanIn <= 0)
    {
        scanIn = ScanEvery;
        const u32 size = nds->MainRAMMask + 1;
        for (u32 o = 0; o + Effx::Size <= size; o += 4)
            if (valid(0x02000000 + o)) { mailbox = 0x02000000 + o; break; }
    }
    bool on = false;
    QJsonObject st;
    if (mailbox)
    {
        const u32 frames = Rd32(nds, mailbox + Effx::OffFrames);
        const u16 state = Rd16(nds, mailbox + Effx::OffState);
        sinceDrawn = frames != lastFrames && state == Effx::StateReady ? 0 : sinceDrawn + 1;
        lastFrames = frames;
        on = enabled && sinceDrawn < OnFrames;
        st["mailbox"] = qint64(mailbox);
        st["frames"] = qint64(frames);
        st["state"] = int(state);
        st["zone"] = int(Rd16(nds, mailbox + Effx::OffZone));
        st["unown"] = int(Rd16(nds, mailbox + Effx::OffUnown));
        st["puffs"] = int(Rd16(nds, mailbox + Effx::OffPuffs));
    }
    st["on"] = on;
    st["enabled"] = bool(enabled);
    // the hook files: (again) when they changed
    if (!shaderDir.empty() && --checkIn <= 0)
    {
        checkIn = CheckEvery;
        const long long now = FilesStamp(shaderDir);
        if (now != stamp)
        {
            stamp = now;
            std::string why;
            const std::string source = Build(shaderDir, why);
            melonDS::DuoObjects::SetSource(source);
            std::lock_guard<std::mutex> l(lock);
            built = !source.empty();
            error = why;
            if (!why.empty()) std::fprintf(stderr, "Duotone: object hooks: %s\n", why.c_str());
        }
    }
    melonDS::DuoObjects::SetFrame(float(ticks) / 60.0f, on);
    std::lock_guard<std::mutex> l(lock);
    st["built"] = built;
    const std::string compile = melonDS::DuoObjects::LastError();
    st["error"] = QString::fromStdString(!error.empty() ? error : compile);
    last = st;
}

void SetEnabled(bool e) { enabled = e; }

QJsonObject State()
{
    std::lock_guard<std::mutex> l(lock);
    return last;
}
}
