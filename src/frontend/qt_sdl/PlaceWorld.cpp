/*
    Duotone: the world effects on a place the engine library drew (PlaceWorld.h).

    Qt's OpenGL functions only: the core's loader (glad) names them with macros, which Qt's classes can't be included with.
*/
#include "PlaceWorld.h"

#include <algorithm>

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#ifdef __ANDROID__
#include <GLES3/gl3.h>      // (Qt's header stops at OpenGL ES 2's names there)
#endif

#include "GPU3D_OpenGL_WorldText.h"
#include "duo_engine.h"

using namespace melonDS;

namespace
{
constexpr GLuint Corner = 0;    // vPosition's place

// The place is in full colours, so there is no pattern to hide steps as on the DS's picture. Row 0 of the copies is
// the picture's top, as the shader has it; this framebuffer's row 0 is its foot.
const char* const Picture = R"(
#line 1 102
void main()
{
    ivec2 at = ivec2(gl_FragCoord.xy);
    at.y = int(duo_resolution.y) - 1 - at.y;
    float depth = texelFetch(DuoDepthTex, at, 0).r;
    DuoPixel p;
    p.uv = vec2(fUv.x, 1.0 - fUv.y);
    p.at = at;
    p.color = texelFetch(DuoSceneTex, at, 0).bgr;
    p.sky = depth > 0.99996;
    p.distance = duo_distance_of(min(depth, 0.9999));
    p.world = duo_world_at(p.uv, min(depth, 0.9999));
    p.polygon = 0;
    p.surface = 0;
    p.fog = 0.0;
    oColor = vec4(clamp(duo_world(p), 0.0, 1.0), 1.0);
}
)";

GLuint Texture(QOpenGLExtraFunctions* f, GLint inside, QSize size, GLenum order, GLenum type, const void* data, GLint filter)
{
    GLuint id = 0;
    f->glGenTextures(1, &id);
    f->glBindTexture(GL_TEXTURE_2D, id);
    f->glTexImage2D(GL_TEXTURE_2D, 0, inside, size.width(), size.height(), 0, order, type, data);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return id;
}

GLuint DepthTexture(QOpenGLExtraFunctions* f, QSize size, const void* data)
{
    return Texture(f, GL_DEPTH_COMPONENT24, size, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, data, GL_NEAREST);
}

void Bind(QOpenGLExtraFunctions* f, int unit, GLuint texture)
{
    f->glActiveTexture(GLenum(GL_TEXTURE0 + unit));
    f->glBindTexture(GL_TEXTURE_2D, texture);
}

void Fill(QOpenGLExtraFunctions* f) { f->glDrawArrays(GL_TRIANGLES, 0, 6); }
}

unsigned PlaceWorld::program(QOpenGLExtraFunctions* f, const char* name, const std::string& second)
{
    const GLuint id = f->glCreateProgram();
    GLint good = 0;
    char log[1024] = {};
    for (const auto& [kind, text] : {std::pair {GL_VERTEX_SHADER, WorldText::Ready(WorldText::Vertex)}, {GL_FRAGMENT_SHADER, WorldText::Ready(second)}})
    {
        const GLuint stage = f->glCreateShader(GLenum(kind));
        const char* lines = text.c_str();
        f->glShaderSource(stage, 1, &lines, nullptr);
        f->glCompileShader(stage);
        f->glGetShaderiv(stage, GL_COMPILE_STATUS, &good);
        if (!good) f->glGetShaderInfoLog(stage, sizeof log, nullptr, log);
        f->glAttachShader(id, stage);
        f->glDeleteShader(stage);       // (gone with the program)
        if (!good) break;
    }
    if (good)
    {
        f->glBindAttribLocation(id, Corner, "vPosition");
        f->glLinkProgram(id);
        f->glGetProgramiv(id, GL_LINK_STATUS, &good);
        if (!good) f->glGetProgramInfoLog(id, sizeof log, nullptr, log);
    }
    if (!good)
    {
        f->glDeleteProgram(id);
        if (wrong.isEmpty()) wrong = QString("the %1 shader: %2").arg(name, QString::fromUtf8(log).trimmed());
        return 0;
    }
    f->glUseProgram(id);
    const auto sampler = [&](const char* of, int unit) { f->glUniform1i(f->glGetUniformLocation(id, of), unit); };
    sampler("DuoSceneTex", UnitScene);
    sampler("DuoDepthTex", UnitDepth);
    sampler("DuoAttrTex", UnitAttr);
    sampler("DuoGlowTex0", UnitGlow);
    sampler("DuoGlowTex1", UnitGlow + 1);
    sampler("DuoGlowTex2", UnitGlow + 2);
    sampler("DuoSunTex", UnitSun);
    sampler("DuoPeopleTex", UnitPeople);
    sampler("DuoViewsTex", UnitViews);
    return id;
}

bool PlaceWorld::make(QOpenGLExtraFunctions* f, const PlaceLook& look)
{
    made = true;
    const std::string before = WorldText::Prelude() + look.source;
    gpu.world = program(f, "world", before + Picture);
    if (look.look.Glow)
    {
        gpu.glow = program(f, "glow", before + WorldText::Glow);
        gpu.blur = program(f, "blur", WorldText::Blur);
    }
    if (!wrong.isEmpty()) return false;

    static const float corners[] = {-1, -1, 1, -1, 1, 1, -1, -1, 1, 1, -1, 1};
    f->glGenVertexArrays(1, &gpu.array);
    f->glBindVertexArray(gpu.array);
    f->glGenBuffers(1, &gpu.corners);
    f->glBindBuffer(GL_ARRAY_BUFFER, gpu.corners);
    f->glBufferData(GL_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
    f->glEnableVertexAttribArray(Corner);
    f->glVertexAttribPointer(Corner, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    f->glBindBuffer(GL_ARRAY_BUFFER, 0);

    // The DS's registers and the wind's pieces: the shader has them, this place doesn't
    GLint largest = 16;
    for (const GLuint p : {gpu.world, gpu.glow})
        for (const char* const name : {"uConfig", "uPieces"})
        {
            const GLuint block = p ? f->glGetUniformBlockIndex(p, name) : GL_INVALID_INDEX;
            if (block == GL_INVALID_INDEX) continue;
            GLint size = 0;
            f->glGetActiveUniformBlockiv(p, block, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
            f->glUniformBlockBinding(p, block, 0);
            largest = std::max(largest, size);
        }
    const std::vector<char> nothing(size_t(largest), 0);
    f->glGenBuffers(1, &gpu.zeros);
    f->glBindBuffer(GL_UNIFORM_BUFFER, gpu.zeros);
    f->glBufferData(GL_UNIFORM_BUFFER, largest, nothing.data(), GL_STATIC_DRAW);
    f->glBindBuffer(GL_UNIFORM_BUFFER, 0);

    f->glActiveTexture(GL_TEXTURE0);
    const quint32 none = 0;
    gpu.blank = Texture(f, GL_RGBA8, {1, 1}, GL_RGBA, GL_UNSIGNED_BYTE, &none, GL_NEAREST);
    gpu.blankDepth = DepthTexture(f, {1, 1}, &none);
    f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    f->glGenFramebuffers(1, &gpu.copy);
    for (int s = 0; look.look.Glow && s < GlowSizes; s++)
        for (int half = 0; half < 2; half++)
        {
            gpu.glows[s][half] = Texture(f, GL_RGBA8, {GlowW >> s, GlowH >> s}, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR);
            f->glGenFramebuffers(1, &gpu.glowTo[s][half]);
            f->glBindFramebuffer(GL_FRAMEBUFFER, gpu.glowTo[s][half]);
            f->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gpu.glows[s][half], 0);
        }
    return true;
}

// The picture in `from` and its depth, the top row first
void PlaceWorld::copyPicture(QOpenGLExtraFunctions* f, unsigned from, const DuoPlaceView& seen, QSize pixels)
{
    if (gpu.size != pixels)
    {
        f->glDeleteTextures(1, &gpu.scene);
        f->glDeleteTextures(1, &gpu.depth);
        f->glActiveTexture(GL_TEXTURE0);
        gpu.scene = Texture(f, GL_RGBA8, pixels, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, GL_LINEAR);
        // (the shader takes the DS's picture, which is blue first)
        f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
        f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
        gpu.depth = DepthTexture(f, pixels, nullptr);
        f->glBindFramebuffer(GL_FRAMEBUFFER, gpu.copy);
        f->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gpu.scene, 0);
        f->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, gpu.depth, 0);
        gpu.size = pixels;
    }
    const int w = pixels.width(), h = pixels.height();
    f->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, gpu.copy);
    f->glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
    f->glBlitFramebuffer(0, 0, w, h, 0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    f->glBindFramebuffer(GL_READ_FRAMEBUFFER, seen.framebuffer);
    f->glBlitFramebuffer(0, 0, seen.w, seen.h, 0, h, w, 0, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
}

void PlaceWorld::setNumbers(QOpenGLExtraFunctions* f, unsigned program, const PlaceLook& look, const DuoPlaceView& seen, const Moment& moment, QSize pixels, float aspect) const
{
    f->glUseProgram(program);
    const auto at = [&](const char* name) { return f->glGetUniformLocation(program, name); };
    const WorldLook& l = look.look;
    const float* const v = seen.view;
    const float* const p = seen.proj;
    f->glUniform1i(at("duo_wbuffer"), 0);
    f->glUniform1f(at("duo_depth_scale"), 1);
    // (duo_distance_of reads the DS's Z, a 16384th off OpenGL's)
    f->glUniform4f(at("duo_unproject"), p[0], p[5], p[10] - 1 / 16384.0f, p[14]);
    f->glUniform2f(at("duo_pan"), 0, 0);
    const float axes[9] = {v[0], v[4], v[8], v[1], v[5], v[9], v[2], v[6], v[10]};     // right, up, back
    f->glUniformMatrix3fv(at("duo_camera"), 1, GL_FALSE, axes);
    f->glUniform3fv(at("duo_camera_pos"), 1, seen.eye);
    f->glUniform3fv(at("duo_camera_target"), 1, moment.about.data());
    f->glUniform1f(at("duo_aspect"), aspect);
    f->glUniform2f(at("duo_resolution"), float(pixels.width()), float(pixels.height()));

    float values[WorldLook::MaxValues][4];
    std::copy_n(&l.Values[0][0], WorldLook::MaxValues * 4, &values[0][0]);
    for (const PlaceLook::Run& r : look.runs) values[r.slot][r.at] = r.speed * moment.seconds;
    f->glUniform4fv(at("duo_values"), WorldLook::MaxValues, &values[0][0]);
    f->glUniform1i(at("duo_light_count"), l.NumLights);
    if (l.NumLights) f->glUniform4fv(at("duo_lights"), l.NumLights * WorldLook::LightSize, &l.Lights[0][0][0]);
    f->glUniform1i(at("duo_lamp_count"), l.NumLamps);
    if (l.NumLamps) f->glUniform4fv(at("duo_lamps"), l.NumLamps * WorldLook::LampSize, &l.Lamps[0][0][0]);
}

// The bright parts, small, then blurred at three sizes, each from the one before (as GLWorldPass::DrawGlow)
void PlaceWorld::drawGlow(QOpenGLExtraFunctions* f, float aspect) const
{
    f->glBindFramebuffer(GL_FRAMEBUFFER, gpu.glowTo[0][0]);
    f->glViewport(0, 0, GlowW, GlowH);
    Fill(f);
    f->glUseProgram(gpu.blur);
    const GLint step = f->glGetUniformLocation(gpu.blur, "duo_step");
    const float narrow = (4.0f / 3.0f) / aspect;    // (a wide picture's pixels are wide: fewer of them across)
    for (int s = 0; s < GlowSizes; s++)
    {
        f->glViewport(0, 0, GlowW >> s, GlowH >> s);
        f->glBindFramebuffer(GL_FRAMEBUFFER, gpu.glowTo[s][1]);
        Bind(f, UnitScene, gpu.glows[s ? s - 1 : 0][0]);
        f->glUniform2f(step, narrow / float(GlowW >> s), 0);
        Fill(f);
        f->glBindFramebuffer(GL_FRAMEBUFFER, gpu.glowTo[s][0]);
        Bind(f, UnitScene, gpu.glows[s][1]);
        f->glUniform2f(step, 0, 1.0f / float(GlowH >> s));
        Fill(f);
    }
}

bool PlaceWorld::draw(QOpenGLContext* ctx, const PlaceLook& look, const DuoPlaceView& seen, const Moment& moment, QSize pixels)
{
    if (!wrong.isEmpty()) return false;
    QOpenGLExtraFunctions* const f = ctx->extraFunctions();
    GLint bound = 0;
    f->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
    const bool first = !made;
    if (first) while (f->glGetError() != GL_NO_ERROR && ctx->isValid()) {}      // (only what happens in here counts)
    if (first && !make(f, look))
    {
        f->glUseProgram(0);
        f->glBindFramebuffer(GL_FRAMEBUFFER, GLuint(bound));
        return false;
    }
    for (const GLenum off : {GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE, GL_BLEND}) f->glDisable(off);
    f->glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    f->glDepthMask(GL_TRUE);
    copyPicture(f, GLuint(bound), seen, pixels);
    // Nothing is drawn over the picture before it is known that this works
    const bool good = !first || f->glGetError() == GL_NO_ERROR;
    if (good)
    {
        const float aspect = float(pixels.width()) / float(pixels.height());
        f->glBindVertexArray(gpu.array);
        f->glBindBufferBase(GL_UNIFORM_BUFFER, 0, gpu.zeros);
        for (const int unit : {int(UnitAttr), UnitGlow + 0, UnitGlow + 1, UnitGlow + 2, int(UnitPeople), int(UnitViews)}) Bind(f, unit, gpu.blank);
        Bind(f, UnitSun, gpu.blankDepth);
        Bind(f, UnitDepth, gpu.depth);
        Bind(f, UnitScene, gpu.scene);
        if (look.look.Glow)
        {
            setNumbers(f, gpu.glow, look, seen, moment, {GlowW, GlowH}, aspect);
            drawGlow(f, aspect);
            for (int s = 0; s < GlowSizes; s++) Bind(f, UnitGlow + s, gpu.glows[s][0]);
            Bind(f, UnitScene, gpu.scene);
        }
        setNumbers(f, gpu.world, look, seen, moment, pixels, aspect);
        f->glBindFramebuffer(GL_FRAMEBUFFER, GLuint(bound));
        f->glViewport(0, 0, pixels.width(), pixels.height());
        Fill(f);
    }
    else wrong = "copying the picture";
    for (int unit = Units - 1; unit >= 0; unit--) Bind(f, unit, 0);     // (ends on unit 0, as the library leaves it)
    f->glBindBufferBase(GL_UNIFORM_BUFFER, 0, 0);
    f->glBindVertexArray(0);
    f->glUseProgram(0);
    f->glBindFramebuffer(GL_FRAMEBUFFER, GLuint(bound));
    return good;
}

void PlaceWorld::free(QOpenGLContext* ctx)
{
    if (!ctx || !made) return;
    QOpenGLExtraFunctions* const f = ctx->extraFunctions();
    for (const GLuint p : {gpu.world, gpu.glow, gpu.blur}) if (p) f->glDeleteProgram(p);
    f->glDeleteVertexArrays(1, &gpu.array);
    for (const GLuint b : {gpu.corners, gpu.zeros}) f->glDeleteBuffers(1, &b);
    for (const GLuint t : {gpu.scene, gpu.depth, gpu.blank, gpu.blankDepth}) f->glDeleteTextures(1, &t);
    f->glDeleteTextures(GlowSizes * 2, &gpu.glows[0][0]);
    f->glDeleteFramebuffers(1, &gpu.copy);
    f->glDeleteFramebuffers(GlowSizes * 2, &gpu.glowTo[0][0]);
    lose();
}

void PlaceWorld::lose()
{
    gpu = {};
    made = false;
}
