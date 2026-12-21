/*
    Duotone: the shaders on what the game draws itself (IronObjects.h).
*/
#include "IronObjects.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

#include "DsRam.h"
#include "GPU.h"
#include "IRONEFFX_reader.h"
#include "NDS.h"

namespace Effx = IronMailbox::Effx;
using melonDS::u16;
using melonDS::u32;
using melonDS::u64;

namespace
{
// the files: each with the name its duo_object takes, the polygon IDs it's for (`first`, `count`)
// and whether those polygons are drawn in the translucent pass too (GLRenderer::SetObjectHooks:
// the Unown's glow lies in their quads' empty texels)
struct Hook { const char* file; const char* name; int first, count; bool translucent; };
const Hook Hooks[] = {
    {"unown_glow.glsl", "duo_object_unown", Effx::PolyIdUnown, 1, true},
    {"essence_smoke.glsl", "duo_object_essence", Effx::PolyIdEssence, Effx::PolyIdEssenceIds, false},
    {"dark_copy.glsl", "duo_object_dark", Effx::PolyIdDarkCopy, 1, false},
};
constexpr int OnFrames = 4;      // the hooks stay on this many frames after the game last drew its effects
constexpr int LookEvery = 120;   // frames between looks for a copy of the mailbox (none known, or the known one idle)
constexpr int FullEvery = 15;    // every 15th look covers all of RAM (else the top 512 KB: DsRam.h)
constexpr int CheckEvery = 60;   // frames between checks of the files' times

u64 TranslucentIds()
{
    u64 ids = 0;
    for (const Hook& h : Hooks)
        if (h.translucent)
            for (int i = 0; i < h.count; i++) ids |= u64(1) << (h.first + i);
    return ids;
}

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
// texture coordinate, not its place in the world: world / normal / to_eye / distance are 0; `seed`
// from the polygon's texture slot and ID; `uv_rect` the polygon's own part of its texture, from its
// vertices' texture coordinates before clipping (Polygon::TexRect), `local` 0..1 across it,
// `texel_size` one texel in uv; untextured: `local` and `texel_size` 0), duo_ds_colour (what the DS draws) and duo_texel_at
// (the polygon's texture elsewhere: melonDS's own lookup), then each file,
// then the dispatch on the polygon's ID. Appended after the renderer's own code, so fPolygonAttr
// is there.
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
    vec4 uv_rect;
    vec2 local, texel_size;
    vec4 color, texel;
    bool textured;
    int poly_mode;
    bool lit;
    float seed;
};
vec4 duo_ds_out;
vec4 duo_ds_colour(DuoFragment f) { return duo_ds_out; }
vec4 duo_texel_at(vec2 uv) {
    vec2 size = vec2(float(8 << ((fPolygonAttr.y >> 20) & 0x7)), float(8 << ((fPolygonAttr.y >> 23) & 0x7)));
    return TextureLookup_Nearest(uv * size);
}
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
vec4 DuoObjects(vec4 ds, vec4 vcol, vec4 texel, bool textured, vec2 uv, vec4 rect, vec2 texelSize) {
    if (duo_objects_on == 0) return ds;
    int id = (fPolygonAttr.x >> 24) & 0x3F;
    duo_ds_out = ds;
    DuoFragment f;
    f.world = vec3(0.0); f.normal = vec3(0.0); f.face_normal = vec3(0.0); f.to_eye = vec3(0.0);
    f.distance = 0.0;
    f.uv = uv;
    f.uv_rect = rect;
    // (a polygon with no width in S or T, e.g. a line: 0 across it; untextured: 0)
    f.local = textured ? clamp((uv - rect.xy) / max(rect.zw - rect.xy, texelSize * 0.0625), 0.0, 1.0) : vec2(0.0);
    f.texel_size = texelSize;
    f.color = vcol;
    f.texel = texel;
    f.textured = textured;
    f.poly_mode = (fPolygonAttr.x >> 4) & 0x3;
    f.lit = false;
    // (the texture's slot in 1 KB steps: the same for an Unown's two frames, different per letter)
    f.seed = duo_hash(vec2(float((fPolygonAttr.y & 0xFFFF) >> 7), float(id)));
)";
    for (const Hook& h : Hooks)
    {
        char line[128];
        std::snprintf(line, sizeof line, "    if (id >= %d && id < %d) return %s(f);\n", h.first, h.first + h.count, h.name);
        s += line;
    }
    s += "    return ds;\n}\n";
    return s;
}
}

void IronObjects::findMailbox(melonDS::NDS* nds)
{
    // a live copy: its `self` is its own address (the module's image, or a copy a reset left
    // behind before the module ran again, don't count)
    auto live = [&](u32 a) { return Rd32(nds, a + 4) == Effx::MagicB && Rd32(nds, a + Effx::OffSelf) == a; };
    if (mailbox && !live(mailbox)) mailbox = 0;
    // none known, or the known one has stopped counting frames for a while (a copy a reset left
    // behind keeps a valid `self` but never moves): look for another. A running copy that only
    // draws nothing (no effects in this zone) still counts, so it is kept.
    if (--scanIn > 0 || (mailbox && sinceMoved < LookEvery)) return;
    scanIn = LookEvery;
    const bool full = ++scans % FullEvery == 0;
    const u32 other = FindMailbox(nds, Effx::MagicA, Effx::Size, full, [&](u32 a) { return a != mailbox && live(a); });
    if (!other) return;
    mailbox = other;
    lastFrames = Rd32(nds, mailbox + Effx::OffFrames);
    sinceDrawn = 1 << 20;
    sinceMoved = 0;
}

void IronObjects::readSave(melonDS::NDS* nds)
{
    saveSeen = Save();
    // (a version 1 mailbox, an older ROM's, ends before the save's fields)
    if (!mailbox || Rd32(nds, mailbox + Effx::OffVersion) < 2) return;
    saveSeen.known = true;
    saveSeen.stage = Rd8(nds, mailbox + Effx::OffSaveStage);
    saveSeen.progress = float(Rd16(nds, mailbox + Effx::OffSaveProgress)) / 4096.0f;
    saveSeen.lit = Rd8(nds, mailbox + Effx::OffSaveLit);
    saveSeen.quads = Rd16(nds, mailbox + Effx::OffSaveQuads);
    saveSeen.sparkles = Rd8(nds, mailbox + Effx::OffSaveSparkles);
}

void IronObjects::frame(melonDS::NDS* nds, const std::string& shaderDir)
{
    ticks++;
    findMailbox(nds);
    bool on = false;
    QJsonObject st;
    if (mailbox)
    {
        const u32 frames = Rd32(nds, mailbox + Effx::OffFrames);
        const u16 state = Rd16(nds, mailbox + Effx::OffState);
        const bool moved = frames != lastFrames;
        sinceMoved = moved ? 0 : sinceMoved + 1;
        sinceDrawn = moved && state == Effx::StateReady ? 0 : sinceDrawn + 1;
        lastFrames = frames;
        on = enabled && sinceDrawn < OnFrames;
        st["mailbox"] = qint64(mailbox);
        st["frames"] = qint64(frames);
        st["state"] = int(state);
        st["zone"] = int(Rd16(nds, mailbox + Effx::OffZone));
        st["unown"] = int(Rd16(nds, mailbox + Effx::OffUnown));
        st["puffs"] = int(Rd16(nds, mailbox + Effx::OffPuffs));
    }
    readSave(nds);
    st["save"] = QJsonObject{{"known", saveSeen.known}, {"stage", saveSeen.stage}, {"progress", saveSeen.progress},
                             {"lit", saveSeen.lit}, {"quads", saveSeen.quads}, {"sparkles", saveSeen.sparkles}};
    st["on"] = on;
    st["enabled"] = enabled;
    // the hook files: (again) when they changed
    if (!shaderDir.empty() && --checkIn <= 0)
    {
        checkIn = CheckEvery;
        const long long now = FilesStamp(shaderDir);
        if (now != stamp)
        {
            stamp = now;
            why.clear();
            source = Build(shaderDir, why);
            toldRenderer = nullptr;
            if (!why.empty()) std::fprintf(stderr, "Duotone: object hooks: %s\n", why.c_str());
        }
    }
    melonDS::Renderer3D& renderer = nds->GPU.GetRenderer3D();
    if (&renderer != toldRenderer)   // (new hooks, or the renderer was replaced: a settings change)
    {
        renderer.SetObjectHooks(source, TranslucentIds());
        toldRenderer = &renderer;
    }
    renderer.SetObjectFrame(float(ticks) / 60.0f, on);
    st["built"] = !source.empty();
    const std::string compile = renderer.ObjectHooksError();
    st["error"] = QString::fromStdString(!why.empty() ? why : compile);
    last = st;
}
