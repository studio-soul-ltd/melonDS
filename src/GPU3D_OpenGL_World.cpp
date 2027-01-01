/*
    Duotone: the world pass (GPU3D_OpenGL_World.h).
*/
#include "GPU3D_OpenGL_World.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "GPU.h"
#include "GPU3D_OpenGL_WorldText.h"

namespace melonDS
{

namespace
{
void ScreenTexture(GLuint& tex, int w, int h, GLint filter)
{
    if (!tex) glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
}

// a framebuffer that draws on `tex` alone
void ColourTarget(GLuint& fb, GLuint tex)
{
    if (!fb) glGenFramebuffers(1, &fb);
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    const GLenum to = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &to);
}

void Bind(int unit, GLuint tex)
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}

// the scene's texture units, in the order of the prelude's samplers
enum { UnitScene, UnitDepth, UnitAttr, UnitGlow, UnitSun = UnitGlow + 3, UnitPeople, UnitViews, UnitFar, UnitAir, Units };
// where the pieces' uniform block is bound (0: the renderers' uConfig)
constexpr GLuint PiecesBinding = 1;
constexpr size_t PiecesSize = (WorldLook::MaxPieces * 2 + WorldLook::MaxLines * 4) * 4 * sizeof(float);     // (uPieces: the shader's two lists are as long)
}

void GpuTextures::Read(u32 at, u8* to, u32 bytes) const
{
    for (u32 i = 0; i < bytes; i += 8)      // (a picture is 16 bytes at least, and starts at a multiple of 8)
    {
        const u64 eight = From->ReadVRAM_Texture<u64>(at + i);
        memcpy(to + i, &eight, 8);
    }
}

u16 GpuTextures::Colour(u32 at) const { return From->ReadVRAM_TexPal<u16>(at); }

// Adds the time from here to the end of its block to a CpuTime (none: not measuring).
class GLWorldPass::CpuClock
{
public:
    explicit CpuClock(CpuTime* to) : To(to) { if (To) Start = std::chrono::steady_clock::now(); }
    ~CpuClock() { if (To) To->Picture += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count(); }
    CpuClock(const CpuClock&) = delete;
    CpuClock& operator=(const CpuClock&) = delete;

private:
    CpuTime* To;
    std::chrono::steady_clock::time_point Start;
};

void GLWorldPass::CpuTime::EndPicture()
{
    Last = float(Picture);
    Sum += Picture;
    Highest = std::max(Highest, Picture);
    Picture = 0;
    if (++Pictures < 60) return;
    Mean = float(Sum / Pictures);
    Most = float(Highest);
    Sum = Highest = 0;
    Pictures = 0;
}

GLWorldPass::~GLWorldPass()
{
    if (Painter) Painter->Free();
    for (Shader& s : Shaders) s.Delete();
    if (Paste.Id) glDeleteProgram(Paste.Id);
    glDeleteTextures(1, &PaintedTex);
    glDeleteFramebuffers(1, &PaintedFB);
    glDeleteTextures(1, &SceneTex);
    glDeleteTextures(1, &ViewsTex);
    glDeleteFramebuffers(1, &SceneFB);
    for (GLuint* tex : {&FarTex, &LensTex, &AirTex}) glDeleteTextures(1, tex);
    for (GLuint* fb : {&FarFB, &LensFB, &AirFB}) glDeleteFramebuffers(1, fb);
    glDeleteBuffers(1, &PiecesUBO);
    glDeleteTextures(GlowSizes * 2, &GlowTex[0][0]);
    glDeleteFramebuffers(GlowSizes * 2, &GlowFB[0][0]);
#ifndef MELONDS_GLES
    if (HasTimer) glDeleteQueries(Queries * Parts, &Query[0][0]);
#endif
}

void GLWorldPass::SetShader(const std::string& glsl)
{
    Up = SlotFor(glsl);
    Shaders[Up].Take(glsl);
}

int GLWorldPass::SlotFor(const std::string& glsl)
{
    int slot = -1;
    for (int i = 0; i < Kept; i++)
    {
        if (Shaders[i].Source == glsl) { slot = i; break; }
        if (i != Up && (slot < 0 || Shaders[i].Used < Shaders[slot].Used)) slot = i;
    }
    Shaders[slot].Used = ++Uses;
    return slot;
}

void GLWorldPass::Prepare(const std::string& glsl, const WorldLook& look)
{
    if (glsl.empty()) return;
    Shader& shader = Shaders[SlotFor(glsl)];
    shader.Take(glsl);
    shader.Ahead |= StagesOf(look);
}

void GLWorldPass::Shader::Take(const std::string& glsl)
{
    if (glsl == Source) return;
    Source = glsl;
    Dirty = true;
    Ahead = 0;
}

void GLWorldPass::Shader::Freshen()
{
    if (!Dirty) return;
    Dirty = false;
    Delete();
    Error.clear();
}

WorldStatus GLWorldPass::Status() const
{
    WorldStatus s;
    s.Drawn = Drawn;
    s.GpuMs = MeanMs;
    s.CpuMs = Cpu.Mean;
    s.CpuMostMs = Cpu.Most;
    s.GpuLastMs = LastMs;
    s.CpuLastMs = Cpu.Last;
    s.Surfaces = Drawn ? SurfaceCount : 0;
    if (SunUp) { s.Casters = CasterCount; s.Painted = PaintedCount; }
    if (Painting) s.Fighters = Sprites.Standing();
    s.PlaceKept = Fade.Keep;
    if (RoomUp)
    {
        s.People = PeopleCount;
        s.Discs = DiscCount;
        std::copy(PlayerShadows.begin(), PlayerShadows.end(), s.Player);
    }
    const std::string& error = Shaders[Up].Error;
    s.Late = Late;
    s.Refused = !Shaders[Up].Dirty && !error.empty();
    s.Error = !error.empty() ? error : !SunMap.Error().empty() ? SunMap.Error() : PeopleMap.Error();
    return s;
}

void GLWorldPass::Shader::Delete()
{
    for (Program& p : Programs)
    {
        if (p.Id) glDeleteProgram(p.Id);
        p = Program();
    }
    Tried = 0;
}

bool GLWorldPass::Compile(Program& p, const char* name, const std::string& vertex, const std::string& fragment)
{
    GLuint id = 0;
    if (!OpenGL::CompileVertexFragmentProgram(id, vertex, fragment, name, {{"vPosition", 0}}, {{"oColor", 0}}))
        return false;
    p.Id = id;
    glUseProgram(id);
    // (the glow's program doesn't ask for the fog: no block)
    const GLuint config = glGetUniformBlockIndex(id, "uConfig");
    if (config != GL_INVALID_INDEX) glUniformBlockBinding(id, config, 0);
    // (a sampler the shader doesn't use has no location: -1, ignored)
    glUniform1i(glGetUniformLocation(id, "DuoSceneTex"), UnitScene);
    glUniform1i(glGetUniformLocation(id, "DuoDepthTex"), UnitDepth);
    glUniform1i(glGetUniformLocation(id, "DuoAttrTex"), UnitAttr);
    glUniform1i(glGetUniformLocation(id, "DuoGlowTex0"), UnitGlow);
    glUniform1i(glGetUniformLocation(id, "DuoGlowTex1"), UnitGlow + 1);
    glUniform1i(glGetUniformLocation(id, "DuoGlowTex2"), UnitGlow + 2);
    glUniform1i(glGetUniformLocation(id, "DuoSunTex"), UnitSun);
    glUniform1i(glGetUniformLocation(id, "DuoPeopleTex"), UnitPeople);
    glUniform1i(glGetUniformLocation(id, "DuoViewsTex"), UnitViews);
    glUniform1i(glGetUniformLocation(id, "DuoFarTex"), UnitFar);
    glUniform1i(glGetUniformLocation(id, "DuoAirTex"), UnitAir);
    p.Sun = glGetUniformLocation(id, "duo_sun");
    p.SunSheet = glGetUniformLocation(id, "duo_sun_sheet");
    p.SunFall = glGetUniformLocation(id, "duo_sun_fall");
    p.PlaceKept = glGetUniformLocation(id, "duo_place_kept");
    p.Values = glGetUniformLocation(id, "duo_values");
    p.Lights = glGetUniformLocation(id, "duo_lights");
    p.LightCount = glGetUniformLocation(id, "duo_light_count");
    p.Lamps = glGetUniformLocation(id, "duo_lamps");
    p.LampCount = glGetUniformLocation(id, "duo_lamp_count");
    p.PeopleMap = glGetUniformLocation(id, "duo_people_map");
    p.Views = glGetUniformLocation(id, "duo_views");
    const GLuint pieces = glGetUniformBlockIndex(id, "uPieces");
    if (pieces != GL_INVALID_INDEX) glUniformBlockBinding(id, pieces, PiecesBinding);
    p.PieceCount = glGetUniformLocation(id, "duo_piece_count");
    p.LineCount = glGetUniformLocation(id, "duo_line_count");
    p.SpeckFocus = glGetUniformLocation(id, "duo_speck_focus");
    p.Resolution = glGetUniformLocation(id, "duo_resolution");
    p.Aspect = glGetUniformLocation(id, "duo_aspect");
    p.WBuffer = glGetUniformLocation(id, "duo_wbuffer");
    p.Unproject = glGetUniformLocation(id, "duo_unproject");
    p.Pan = glGetUniformLocation(id, "duo_pan");
    p.DepthScale = glGetUniformLocation(id, "duo_depth_scale");
    p.Camera = glGetUniformLocation(id, "duo_camera");
    p.CameraPos = glGetUniformLocation(id, "duo_camera_pos");
    p.CameraTarget = glGetUniformLocation(id, "duo_camera_target");
    p.Step = glGetUniformLocation(id, "duo_step");
    return true;
}

unsigned GLWorldPass::StagesOf(const WorldLook& look)
{
    unsigned stages = 1 << Picture | 1 << Glow | 1 << Blur;
    if (look.Place) stages |= 1 << Place;
    if (look.Place && look.Lens) stages |= 1 << Far | 1 << Lens;
    if (look.Glow && look.Air) stages |= 1 << Air | 1 << Specks;
    return stages;
}

bool GLWorldPass::Shader::Build(int stage)
{
    static constexpr struct { const char* Name; const char* const& Text; } Texts[Stages] = {
        {"WorldPass", WorldText::Picture}, {"WorldGlow", WorldText::Glow}, {"WorldBlur", WorldText::Blur}, {"WorldPlace", WorldText::Place},
        {"WorldFar", WorldText::Far}, {"WorldLens", WorldText::Lens}, {"WorldAir", WorldText::Air}, {"WorldSpecks", WorldText::Specks}};
    if (!(Tried >> stage & 1))
    {
        Tried |= 1 << stage;
        const char* const& text = Texts[stage].Text;
        if (!Compile(Programs[stage], Texts[stage].Name, stage == Specks ? WorldText::SpecksVertex() : WorldText::Vertex, stage == Blur ? text : WorldText::Prelude() + Source + text))
            Error = "the world shader doesn't compile (melonDS's log has the compiler's message)";
    }
    return Programs[stage].Id != 0;
}

bool GLWorldPass::Shader::BuildAhead()
{
    if (!Ahead) return false;
    Freshen();
    Ahead = Error.empty() ? Ahead & ~Tried : 0;
    if (!Ahead) return false;
    int stage = 0;
    while (!(Ahead >> stage & 1)) stage++;
    Build(stage);
    return true;
}

// Takes the look's painter; the one before has to let go of the card first, which only works in here.
void GLWorldPass::HoldPainter()
{
    if (Painter == Look.Painter) return;
    if (Painter) Painter->Free();
    Painter = Look.Painter;
}

bool GLWorldPass::Wanted(const GPU3D::Scene& scene)
{
    HoldPainter();
    for (int i = 0; i < Kept; i++)      // (one stage a picture, the one that is Up first)
        if (Shaders[(Up + i) % Kept].BuildAhead()) break;
    if (!Look.On || !scene.Ours) return false;
    Shader& shader = Shaders[Up];
    shader.Freshen();
    if (shader.Source.empty()) return false;
    if (!PiecesUBO)
    {
        glGenBuffers(1, &PiecesUBO);
        glBindBuffer(GL_UNIFORM_BUFFER, PiecesUBO);
        glBufferData(GL_UNIFORM_BUFFER, PiecesSize, nullptr, GL_DYNAMIC_DRAW);
        glBindBufferBase(GL_UNIFORM_BUFFER, PiecesBinding, PiecesUBO);      // (the glow's program has the block too, and is drawn first)
    }
    const unsigned asked = StagesOf(Look);
    bool built = true;
    for (int s = 0; s < Stages && built; s++)
    {
        if (!(asked >> s & 1)) continue;
        Late += !(shader.Tried >> s & 1);
        built = shader.Build(s);
    }
    return built;
}

void GLWorldPass::Begin(const GPU& gpu)
{
    static const bool always = getenv("IRON_WORLD_TIMING") != nullptr;
    Timing = Asked || always;
    if (Timing && !TimerChecked) CheckTimer();
    const CpuClock clock(Timing ? &Cpu : nullptr);
    SunUp = Look.Sun > 0 && !gpu.GPU3D.IronSent.empty() && SunMap.Ready();
    Textures.Set(gpu);
    RoomUp = !SunUp && Look.Shadows.Any() && !gpu.GPU3D.IronSent.empty() && PeopleMap.Ready();
    const bool asked = SunUp || RoomUp || Look.Standing;
    if (asked && !(CastersKnow && gpu.GPU3D.RenderFrameIdentical)) Casters.Begin(Textures, gpu.GPU3D.IronScene);
    CastersKnow = asked;
    PaintedCount = DiscCount = 0;
    if (HasTimer) ReadTimes();
    Timed = Timing && HasTimer && !Waiting[NextQuery][PlacePart] && !Waiting[NextQuery][PicturePart];
    Sent = &gpu.GPU3D;
    Kinds.Begin(Textures);
    SurfaceCount = 0;
    if (Painter && !PasteTried)
    {
        PasteTried = true;
        Compile(Paste, "WorldPaste", WorldText::Vertex, WorldText::Paste);
        PasteTexels = glGetUniformLocation(Paste.Id, "duo_texels");
        PasteRim = glGetUniformLocation(Paste.Id, "duo_rim");
        PasteFade = glGetUniformLocation(Paste.Id, "duo_fade");
    }
    Painting = Painter && !Look.PainterWaits && Paste.Id && Painter->Ready();
    if (!Painting)
    {
        Fade = PlaceFade();
        return;
    }
    FindSprites(gpu.GPU3D);
    Fade.Gather(Textures, gpu.GPU3D.IronSent);
}

void GLWorldPass::FindSprites(const GPU3D& gpu3d)
{
    PlaceLight = Painter->Light();
    Sprites.Gather(Textures, gpu3d.IronScene, gpu3d.IronSentFlat, gpu3d.IronSent);
    for (int n = 0; n < BattleFighters::Most; n++)
    {
        const auto row = [](float up) { return (1 - up) * 96; };
        Tint& tint = Tints[n];
        std::copy(std::begin(PlaceLight.Tint), std::end(PlaceLight.Tint), tint.Colour);
        tint.Top = row(Sprites[n].Top);
        tint.Bottom = row(Sprites[n].Bottom);
    }
}

// A little more light on the head than on the feet.
float GLWorldPass::Tint::At(float row, int channel) const
{
    const float down = Bottom > Top ? std::clamp((row - Top) / (Bottom - Top), 0.0f, 1.0f) : 0;
    return Colour[channel] * (1.04f - 0.16f * down);
}

const GLWorldPass::Tint* GLWorldPass::TintOf(const Polygon& p) const
{
    const int n = Painting ? BattleFighters::Of(p.TexParam, p.TexPalette) : -1;
    return n >= 0 && Sprites[n].There ? &Tints[n] : nullptr;
}

GLWorldPass::Share GLWorldPass::Shown(const Polygon& p)
{
    if (Painting && p.Translucent && (PlaceFade::OfThePlace(p.Attr) || BattleFighters::IsShadow(p.TexParam, p.TexPalette))) return {0, false};
    if (!SunUp && !RoomUp) return {};
    const CpuClock clock(Timing ? &Cpu : nullptr);
    if (RoomUp)
    {
        if (!Casters.UnderPerson(p, Sent->IronSent, Kinds)) return {};
        DiscCount++;
        return {1 - Look.Shadows.Up, false};
    }
    const SunCasters::Paint paint = Casters.Painted(p);
    if (paint == SunCasters::Paint::None) return {};
    PaintedCount++;
    return {1 - Look.Sun, paint == SunCasters::Paint::ShadowAndSolid};
}

u32 GLWorldPass::Surface(const Polygon& p)
{
    if (Painting)
    {
        if (p.Translucent || PlaceFade::OfThePlace(p.Attr)) return 0;
        const int n = BattleFighters::Of(p.TexParam, p.TexPalette);
        return n >= 0 ? 1 + n : SurfaceKinds::Standing;     // (as the paste's shader reads them)
    }
    if (!Look.Surfaces && !Look.Standing) return 0;
    const CpuClock clock(Timing ? &Cpu : nullptr);
    const u32 kind = Look.Surfaces ? Kinds.Of(p.TexParam, p.TexPalette) : 0;
    SurfaceCount += kind != 0;
    return !kind && Look.Standing && Casters.Stands(p) ? SurfaceKinds::Standing : kind;
}

// Whether the card has a timer (OpenGL 3.3: glad loads its functions from there on), and its queries.
void GLWorldPass::CheckTimer()
{
    TimerChecked = true;
#ifndef MELONDS_GLES
    GLint bits = 0;
    if (glGetQueryObjectui64v) glGetQueryiv(GL_TIME_ELAPSED, GL_QUERY_COUNTER_BITS, &bits);
    // (a driver that doesn't know the question; one that lost its context may answer with an error for ever)
    for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; i++) {}
    HasTimer = bits > 0;
    if (HasTimer) glGenQueries(Queries * Parts, &Query[0][0]);
    else std::fprintf(stderr, "Duotone: world effects: this graphics card has no timer\n");
#endif
}

void GLWorldPass::ReadTimes()
{
#ifndef MELONDS_GLES
    for (int q = 0; q < Queries; q++)
    {
        // (the picture's part ends last: with it both are there)
        GLuint ready = 0;
        if (Waiting[q][PicturePart]) glGetQueryObjectuiv(Query[q][PicturePart], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) continue;
        GLuint64 all = 0;
        for (int part = 0; part < Parts; part++)
        {
            GLuint64 ns = 0;
            if (Waiting[q][part]) glGetQueryObjectui64v(Query[q][part], GL_QUERY_RESULT, &ns);
            Waiting[q][part] = false;
            all += ns;
        }
        LastMs = float(double(all) / 1e6);
        SumMs += LastMs;
        if (++SumFrames < 60) continue;
        MeanMs = float(SumMs / SumFrames);
        SumMs = 0;
        SumFrames = 0;
    }
#endif
}

void GLWorldPass::StartTimer(int part)
{
#ifndef MELONDS_GLES
    if (Timed) glBeginQuery(GL_TIME_ELAPSED, Query[NextQuery][part]);
#endif
}

void GLWorldPass::StopTimer(int part)
{
#ifndef MELONDS_GLES
    if (!Timed) return;
    glEndQuery(GL_TIME_ELAPSED);
    Waiting[NextQuery][part] = true;
    if (part == PicturePart) NextQuery = (NextQuery + 1) % Queries;
#endif
}

void GLWorldPass::Resize(int width, int height)
{
    if (width == SceneW && height == SceneH) return;
    SceneW = width;
    SceneH = height;
    ScreenTexture(SceneTex, width, height, GL_NEAREST);
    ColourTarget(SceneFB, SceneTex);
}

void GLWorldPass::MakeGlowTargets()
{
    if (GlowTex[0][0]) return;
    for (int s = 0; s < GlowSizes; s++)
        for (int half = 0; half < 2; half++)
        {
            ScreenTexture(GlowTex[s][half], GlowW >> s, GlowH >> s, GL_LINEAR);
            ColourTarget(GlowFB[s][half], GlowTex[s][half]);
        }
}

void GLWorldPass::MakeSoftTarget(GLuint& fb, GLuint& tex)
{
    if (tex) return;
    ScreenTexture(tex, SoftW, SoftH, GL_LINEAR);
    ColourTarget(fb, tex);
}

// The views the look has, in the texture (each is there for as long as the player is in the room).
void GLWorldPass::HoldViews()
{
    constexpr int W = WorldLook::View::Width, H = WorldLook::View::Height;
    for (int i = 0; i < WorldLook::MaxViews; i++)
    {
        if (Look.Views[i] == Held[i]) continue;
        Held[i] = Look.Views[i];
        if (!Held[i] || Held[i]->Picture.size() != size_t(W) * H * 8) continue;
        if (!ViewsTex) ScreenTexture(ViewsTex, W * WorldLook::MaxViews, H * 2, GL_LINEAR);  // (2048 is the most OpenGL ES 3 promises)
        glBindTexture(GL_TEXTURE_2D, ViewsTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, W * i, 0, W, H * 2, GL_RGBA, GL_UNSIGNED_BYTE, Held[i]->Picture.data());
    }
}

void GLWorldPass::Use(const Program& p, const GPU3D::Scene& scene, int width, int height) const
{
    const ScenePlaces view(scene);
    const float axes[9] = {view.Right.x, view.Right.y, view.Right.z, view.Up.x, view.Up.y, view.Up.z,
                           view.Back.x, view.Back.y, view.Back.z};

    glUseProgram(p.Id);
    if (Look.NumValues > 0) glUniform4fv(p.Values, Look.NumValues, &Look.Values[0][0]);
    if (Look.NumLights > 0) glUniform4fv(p.Lights, Look.NumLights * WorldLook::LightSize, &Look.Lights[0][0][0]);
    glUniform1i(p.LightCount, Look.NumLights);
    if (Look.NumLamps > 0) glUniform4fv(p.Lamps, Look.NumLamps * WorldLook::LampSize, &Look.Lamps[0][0][0]);
    glUniform1i(p.LampCount, Look.NumLamps);
    float views[WorldLook::MaxViews * 4][4] {};     // the eye and the first scale; right, the other; up, near; back, far
    for (int i = 0; i < WorldLook::MaxViews; i++)
    {
        if (!Held[i]) continue;
        const WorldLook::View& v = *Held[i];
        const float* rows[] = {v.Eye, v.Axes[0], v.Axes[1], v.Axes[2]};
        const float last[] = {v.Scale[0], v.Scale[1], v.Range[0], v.Range[1]};
        for (int r = 0; r < 4; r++)
        {
            std::copy(rows[r], rows[r] + 3, views[i * 4 + r]);
            views[i * 4 + r][3] = last[r];
        }
    }
    glUniform4fv(p.Views, WorldLook::MaxViews * 4, &views[0][0]);
    glUniform3f(p.PeopleMap, PeopleMap.West(), PeopleMap.North(), RoomUp ? GLPeopleShadows::Size : 0);
    glUniform2f(p.Resolution, float(width), float(height));
    glUniform1f(p.Aspect, view.Aspect());
    glUniform2f(p.SpeckFocus, Look.SpeckFocus, Look.SpeckBlur);
    glUniform1i(p.WBuffer, scene.WBuffer ? 1 : 0);
    glUniform4f(p.Unproject, view.ScaleX, view.ScaleY, view.DepthScale, view.DepthShift);
    glUniform2f(p.Pan, view.PanX, view.PanY);
    glUniform1f(p.DepthScale, view.WScale);
    glUniformMatrix3fv(p.Camera, 1, GL_FALSE, axes);
    glUniform3f(p.CameraPos, view.Eye.x, view.Eye.y, view.Eye.z);
    glUniform3f(p.CameraTarget, view.Target.x, view.Target.y, view.Target.z);
    glUniform1f(p.PlaceKept, Fade.Keep);
    glUniform1f(p.Sun, SunUp ? Look.Sun : 0.0f);
    glUniform3f(p.SunSheet, SunMap.Where().X, SunMap.Where().Z, SunMap.Where().Size);
    glUniform2f(p.SunFall, Look.SunFall[0], Look.SunFall[1]);
    if (p.PieceCount >= 0 || p.LineCount >= 0) UsePieces(p, view);
}

// The pieces in the air where they are on the picture (duo_project, once for all pixels), in two vec4s: the place, its
// distance and how high a world unit is there; the colour (6 bits each) in one number, how much there is of it (and 2,
// for one outside), what it is, how it lies. The wind's lines in four: the head as a piece's place; the tail, with the
// colour in place of the height; the way it waves on the picture (heights of it), by which sine; how much there is of it
// (and 2, when what is past its room's end is seen there), how thick it is, from where on it is outside, and until where.
void GLWorldPass::UsePieces(const Program& p, const ScenePlaces& view) const
{
    float pieces[WorldLook::MaxPieces * 2][4] {};
    const auto shown = [&](const float* world, float* to) {
        const float x = world[0] - view.Eye.x, y = world[1] - view.Eye.y, z = world[2] - view.Eye.z;
        const float d = -(x * view.Back.x + y * view.Back.y + z * view.Back.z);
        if (d <= 1) return false;
        const float w = d * view.WScale;
        to[0] = ((x * view.Right.x + y * view.Right.y + z * view.Right.z) * view.ScaleX - d * view.PanX) / w * 0.5f + 0.5f;
        to[1] = 0.5f - ((x * view.Up.x + y * view.Up.y + z * view.Up.z) * view.ScaleY - d * view.PanY) / w * 0.5f;
        to[2] = d;
        to[3] = view.ScaleY / w * 0.5f;
        return true;
    };
    const auto packed = [](const float* colour) {
        const auto six = [&](int c) { return std::floor(std::clamp(colour[c], 0.0f, 1.0f) * 63 + 0.5f); };
        return six(0) + six(1) * 64 + six(2) * 4096;
    };
    int count = 0;
    for (int i = 0; i < Look.NumPieces; i++)
    {
        const WorldLook::Piece& piece = Look.Pieces[i];
        float (*to)[4] = &pieces[count * 2];
        if (piece.Strength <= 0.01f || !shown(piece.At, to[0])) continue;
        to[1][0] = packed(piece.Colour);
        to[1][1] = piece.Strength + (piece.Outside ? 2 : 0);
        to[1][2] = float(piece.Kind);
        to[1][3] = piece.Turn;
        count++;
    }
    float lines[WorldLook::MaxLines * 4][4] {};
    int drawn = 0;
    for (int i = 0; i < Look.NumLines; i++)
    {
        const WorldLook::WindLine& line = Look.Lines[i];
        float (*to)[4] = &lines[drawn * 4];
        float middle[3], waved[3], from[4], side[4];
        for (int a = 0; a < 3; a++)
        {
            middle[a] = (line.Head[a] + line.Tail[a]) / 2;
            waved[a] = middle[a] + line.Across[a];
        }
        if (line.Strength <= 0.01f) continue;
        if (!shown(line.Head, to[0]) || !shown(line.Tail, to[1]) || !shown(middle, from) || !shown(waved, side)) continue;
        to[1][3] = packed(line.Colour);
        to[2][0] = (side[0] - from[0]) * view.Aspect();
        to[2][1] = side[1] - from[1];
        to[2][2] = line.Phase;
        to[2][3] = line.Waves;
        to[3][0] = line.Strength + (line.View ? 2 : 0);
        to[3][1] = line.Thick;
        to[3][2] = line.Door;
        to[3][3] = line.End;
        drawn++;
    }
    glUniform1i(p.PieceCount, count);
    glUniform1i(p.LineCount, drawn);
    glBindBuffer(GL_UNIFORM_BUFFER, PiecesUBO);
    if (count > 0) glBufferSubData(GL_UNIFORM_BUFFER, 0, count * 2 * sizeof(pieces[0]), pieces);
    if (drawn > 0) glBufferSubData(GL_UNIFORM_BUFFER, sizeof pieces, drawn * 4 * sizeof(lines[0]), lines);
    glBindBufferBase(GL_UNIFORM_BUFFER, PiecesBinding, PiecesUBO);
}

void GLWorldPass::DrawGlow(const GPU3D::Scene& scene, const Target& to)
{
    MakeGlowTargets();
    // the bright parts at the largest size, into its half-way picture's partner
    DrawStage(Glow, GlowFB[0][0], GlowW, GlowH, scene, to);

    // each size: across from the size above (the first: from itself), then down
    const float narrow = (4.0f / 3.0f) / ScenePlaces(scene).Aspect();   // (a wide picture's pixels are wide: fewer of them across)
    const Program& blur = Shaders[Up].Programs[Blur];
    glUseProgram(blur.Id);
    for (int s = 0; s < GlowSizes; s++)
    {
        glViewport(0, 0, GlowW >> s, GlowH >> s);
        glBindFramebuffer(GL_FRAMEBUFFER, GlowFB[s][1]);
        Bind(UnitScene, GlowTex[s ? s - 1 : 0][0]);
        glUniform2f(blur.Step, narrow / float(GlowW >> s), 0);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindFramebuffer(GL_FRAMEBUFFER, GlowFB[s][0]);
        Bind(UnitScene, GlowTex[s][1]);
        glUniform2f(blur.Step, 0, 1.0f / float(GlowH >> s));
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
}

// The picture, copied for the stages to read.
void GLWorldPass::CopyPicture(const Target& to)
{
    Resize(to.Width, to.Height);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, to.Framebuffer);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, SceneFB);
    glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebuffer(0, 0, to.Width, to.Height, 0, 0, to.Width, to.Height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    BeginStages(to);
}

// The state the stages are drawn in.
void GLWorldPass::BeginStages(const Target& to)
{
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, to.QuadBuffer);
    glBindVertexArray(to.QuadArray);
}

void GLWorldPass::DrawStage(Stage stage, GLuint fb, int width, int height, const GPU3D::Scene& scene, const Target& to, int times) const
{
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glViewport(0, 0, width, height);
    Bind(UnitScene, SceneTex);
    Bind(UnitDepth, to.DepthCopy);
    Bind(UnitAttr, to.Attributes);
    Use(Shaders[Up].Programs[stage], scene, width, height);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, times);
}

void GLWorldPass::DrawAir(const GPU3D::Scene& scene, const Target& to)
{
    MakeSoftTarget(AirFB, AirTex);
    DrawStage(Air, AirFB, SoftW, SoftH, scene, to);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    DrawStage(Specks, AirFB, SoftW, SoftH, scene, to, Look.NumPieces);
    glDisable(GL_BLEND);
    Bind(UnitAir, AirTex);
}

// The next stage changes the picture's colour alone (its alpha is the compositor's: where the 2D shows through).
void GLWorldPass::OntoPicture(const Target& to) const
{
    glBindFramebuffer(GL_FRAMEBUFFER, to.Framebuffer);
    glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
}

// As the renderer has them after a picture.
void GLWorldPass::ReturnState()
{
    for (int unit = Units - 1; unit >= 0; unit--) Bind(unit, 0);
    glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_STENCIL_TEST);
    glEnable(GL_BLEND);
}

void GLWorldPass::PaintPlace(const GPU3D::Scene& scene, const Target& to)
{
    if (to.Width != PaintedW || to.Height != PaintedH)
    {
        PaintedW = to.Width;
        PaintedH = to.Height;
        ScreenTexture(PaintedTex, PaintedW, PaintedH, GL_LINEAR);
        ColourTarget(PaintedFB, PaintedTex);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, PaintedFB);
    glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    Painting = Painter->Paint(scene, Sprites, PaintedW, PaintedH);

    BeginStages(to);
    OntoPicture(to);
    if (!Painting) return;      // (nothing to put on the picture)
    glViewport(0, 0, to.Width, to.Height);
    Bind(UnitScene, PaintedTex);
    Bind(UnitAttr, to.Attributes);
    glUseProgram(Paste.Id);
    // a texel to the side the sun is on, and one up, in pixels
    const float side = Dot(ScenePlaces(scene).Right, {PlaceLight.From[0], PlaceLight.From[1], PlaceLight.From[2]}) < 0 ? -1.0f : 1.0f;
    float texels[BattleFighters::Most][2];
    for (int n = 0; n < BattleFighters::Most; n++)
    {
        texels[n][0] = side * std::max(1.0f, Sprites[n].TexelW * to.Width / 2);
        texels[n][1] = -std::max(1.0f, Sprites[n].TexelH * to.Height / 2);     // (the first row is the top)
    }
    glUniform2fv(PasteTexels, BattleFighters::Most, &texels[0][0]);
    glUniform3fv(PasteRim, 1, PlaceLight.Rim);
    glUniform4f(PasteFade, Fade.Add[0], Fade.Add[1], Fade.Add[2], Fade.Keep);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDisable(GL_BLEND);
}

void GLWorldPass::DrawPlace(const GPU3D& gpu3d, const Target& to)
{
    StartTimer(PlacePart);
    const GPU3D::Scene& scene = gpu3d.IronScene;
    if (Painting) PaintPlace(scene, to);
    if (Look.Place) DrawPlaceStages(scene, to);
    ReturnState();
    StopTimer(PlacePart);
}

void GLWorldPass::DrawPlaceStages(const GPU3D::Scene& scene, const Target& to)
{
    CopyPicture(to);
    if (Look.Lens)
    {
        MakeSoftTarget(FarFB, FarTex);
        MakeSoftTarget(LensFB, LensTex);
        DrawStage(Far, FarFB, SoftW, SoftH, scene, to);
        Bind(UnitFar, FarTex);
        DrawStage(Lens, LensFB, SoftW, SoftH, scene, to);
        Bind(UnitFar, LensTex);
    }
    OntoPicture(to);
    DrawStage(Place, to.Framebuffer, to.Width, to.Height, scene, to);
}

void GLWorldPass::Draw(const GPU3D& gpu3d, const Target& to)
{
    StartTimer(PicturePart);
    const GPU3D::Scene& scene = gpu3d.IronScene;
    if (SunUp)
    {
        const CpuClock clock(Timing ? &Cpu : nullptr);
        const std::vector<SunCasters::Corner>& corners = Casters.Gather(gpu3d.IronSent, Kinds);
        CasterCount = int(corners.size() / 3);
        SunMap.Draw(corners, Casters.Places(), Look.SunFall, to.Textures, to.Palettes);
    }
    else if (RoomUp)
    {
        const CpuClock clock(Timing ? &Cpu : nullptr);
        const std::vector<SunCasters::Person>& people = Casters.People(gpu3d.IronSent, Kinds);
        PeopleCount = int(people.size());
        const WorldVec looksAt = Casters.Places().Target;
        const auto away = [&](const SunCasters::Person& p) { return Dot(p.Feet - looksAt, p.Feet - looksAt); };
        const auto player = std::min_element(people.begin(), people.end(), [&](const auto& a, const auto& b) { return away(a) < away(b); });
        PlayerShadows = player == people.end() ? PersonShadows {} : ShadowsIn(Look.Shadows, player->Feet.x, player->Feet.z);
        PeopleMap.Draw(people, Look.Shadows, Casters.Places(), to.Textures, to.Palettes);
    }
    if (Timing) Cpu.EndPicture();
    Drawn = !PlaceMissing();
    if (!Drawn) return StopTimer(PicturePart);
    HoldViews();
    CopyPicture(to);
    if (Look.Glow) DrawGlow(scene, to);
    // (no glow asked for: none to read either, not the last one another look drew)
    for (int s = 0; s < GlowSizes; s++) Bind(UnitGlow + s, Look.Glow ? GlowTex[s][0] : 0);
    if (Look.Glow && Look.Air) DrawAir(scene, to);
    if (SunUp) Bind(UnitSun, SunMap.Texture());
    if (RoomUp) Bind(UnitPeople, PeopleMap.Texture());
    if (ViewsTex) Bind(UnitViews, ViewsTex);
    OntoPicture(to);
    DrawStage(Picture, to.Framebuffer, to.Width, to.Height, scene, to);
    ReturnState();
    StopTimer(PicturePart);
}

}
