/*
    Duotone: the world pass (GPU3D_OpenGL_World.h).
*/
#include "GPU3D_OpenGL_World.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "GPU3D_OpenGL_World_shaders.h"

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

float Fx(s32 v) { return float(v) / 4096.0f; }

struct Vec { float x, y, z; };
Vec Sub(const s32 a[3], const s32 b[3]) { return {Fx(a[0]) - Fx(b[0]), Fx(a[1]) - Fx(b[1]), Fx(a[2]) - Fx(b[2])}; }
Vec Cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec Unit(Vec v)
{
    const float n = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return n > 0 ? Vec{v.x / n, v.y / n, v.z / n} : Vec{0, 0, 0};
}

// the scene's texture units, in the order of kWorldPrelude's samplers
enum { UnitScene, UnitDepth, UnitAttr, UnitGlow };
}

GLWorldPass::~GLWorldPass()
{
    DeletePrograms();
    glDeleteTextures(1, &SceneTex);
    glDeleteFramebuffers(1, &SceneFB);
    glDeleteTextures(GlowSizes * 2, &GlowTex[0][0]);
    glDeleteFramebuffers(GlowSizes * 2, &GlowFB[0][0]);
#ifndef MELONDS_GLES
    if (Query) glDeleteQueries(1, &Query);
#endif
}

void GLWorldPass::SetShader(const std::string& glsl)
{
    if (glsl == Source) return;
    Source = glsl;
    Dirty = true;
}

WorldStatus GLWorldPass::Status() const
{
    return {Drawn, MeanMs, Error};
}

void GLWorldPass::DeletePrograms()
{
    for (Program* p : {&WorldProgram, &GlowProgram})
    {
        if (p->Id) glDeleteProgram(p->Id);
        *p = Program();
    }
    if (BlurProgram) glDeleteProgram(BlurProgram);
    BlurProgram = 0;
    Built = false;
}

bool GLWorldPass::Build(Program& p, const char* name, const std::string& fragment)
{
    GLuint id = 0;
    if (!OpenGL::CompileVertexFragmentProgram(id, kWorldVS, fragment, name, {{"vPosition", 0}}, {{"oColor", 0}}))
        return false;
    p.Id = id;
    glUseProgram(id);
    // (a sampler the shader doesn't use has no location: -1, ignored)
    glUniform1i(glGetUniformLocation(id, "DuoSceneTex"), UnitScene);
    glUniform1i(glGetUniformLocation(id, "DuoDepthTex"), UnitDepth);
    glUniform1i(glGetUniformLocation(id, "DuoAttrTex"), UnitAttr);
    glUniform1i(glGetUniformLocation(id, "DuoGlowTex0"), UnitGlow);
    glUniform1i(glGetUniformLocation(id, "DuoGlowTex1"), UnitGlow + 1);
    glUniform1i(glGetUniformLocation(id, "DuoGlowTex2"), UnitGlow + 2);
    p.Values = glGetUniformLocation(id, "duo_values");
    p.Time = glGetUniformLocation(id, "duo_time");
    p.Resolution = glGetUniformLocation(id, "duo_resolution");
    p.Aspect = glGetUniformLocation(id, "duo_aspect");
    p.WBuffer = glGetUniformLocation(id, "duo_wbuffer");
    p.Unproject = glGetUniformLocation(id, "duo_unproject");
    p.Pan = glGetUniformLocation(id, "duo_pan");
    p.DepthScale = glGetUniformLocation(id, "duo_depth_scale");
    p.Camera = glGetUniformLocation(id, "duo_camera");
    p.CameraPos = glGetUniformLocation(id, "duo_camera_pos");
    p.CameraTarget = glGetUniformLocation(id, "duo_camera_target");
    return true;
}

bool GLWorldPass::Wanted(const GPU3D::Scene& scene)
{
    if (!Look.On || !scene.Ours) return false;
    if (Dirty)
    {
        Dirty = false;
        DeletePrograms();
        Built = !Source.empty()
            && Build(WorldProgram, "WorldPass", std::string(kWorldPrelude) + Source + kWorldFS)
            && Build(GlowProgram, "WorldGlow", std::string(kWorldPrelude) + Source + kWorldGlowFS)
            && OpenGL::CompileVertexFragmentProgram(BlurProgram, kWorldVS, kWorldBlurFS, "WorldBlur", {{"vPosition", 0}}, {{"oColor", 0}});
        if (Built)
        {
            glUseProgram(BlurProgram);
            glUniform1i(glGetUniformLocation(BlurProgram, "DuoFrom"), 0);
            BlurStep = glGetUniformLocation(BlurProgram, "duo_step");
        }
        Error = Built || Source.empty() ? "" : "the world shader doesn't compile (melonDS's log has the compiler's message)";
    }
    return Built;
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

void GLWorldPass::Use(const Program& p, const GPU3D::Scene& scene, int width, int height) const
{
    const s32* m = scene.Projection;
    const Vec back = Unit(Sub(scene.Camera.Eye, scene.Camera.Target));
    const Vec up0 = {Fx(scene.Camera.Up[0]), Fx(scene.Camera.Up[1]), Fx(scene.Camera.Up[2])};
    const Vec right = Unit(Cross(up0, back));
    const Vec up = Cross(back, right);
    const float axes[9] = {right.x, right.y, right.z, up.x, up.y, up.z, back.x, back.y, back.z};

    glUseProgram(p.Id);
    if (Look.NumValues > 0) glUniform4fv(p.Values, Look.NumValues, &Look.Values[0][0]);
    glUniform1f(p.Time, Look.Seconds);
    glUniform2f(p.Resolution, float(width), float(height));
    // (both scales are cot(half the field of view): the wider the picture, the smaller the x one)
    glUniform1f(p.Aspect, m[0] ? float(m[5]) / float(m[0]) : 4.0f / 3.0f);
    glUniform1i(p.WBuffer, scene.WBuffer ? 1 : 0);
    glUniform4f(p.Unproject, Fx(m[0]), Fx(m[5]), Fx(m[10]), Fx(m[14]));
    glUniform2f(p.Pan, Fx(m[8]), Fx(m[9]));
    glUniform1f(p.DepthScale, Fx(-m[11]));
    glUniformMatrix3fv(p.Camera, 1, GL_FALSE, axes);
    glUniform3f(p.CameraPos, Fx(scene.Camera.Eye[0]), Fx(scene.Camera.Eye[1]), Fx(scene.Camera.Eye[2]));
    glUniform3f(p.CameraTarget, Fx(scene.Camera.Target[0]), Fx(scene.Camera.Target[1]), Fx(scene.Camera.Target[2]));
}

void GLWorldPass::DrawGlow(const GPU3D::Scene& scene, const Target& to)
{
    MakeGlowTargets();
    // the bright parts at the largest size, into its half-way picture's partner
    glBindFramebuffer(GL_FRAMEBUFFER, GlowFB[0][0]);
    glViewport(0, 0, GlowW, GlowH);
    Bind(UnitScene, SceneTex);
    Bind(UnitDepth, to.DepthCopy);
    Bind(UnitAttr, to.AttrCopy);
    Use(GlowProgram, scene, GlowW, GlowH);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // each size: across from the size above (the first: from itself), then down
    const s32* m = scene.Projection;
    const float shown = m[0] ? float(m[5]) / float(m[0]) : 4.0f / 3.0f;
    const float narrow = (4.0f / 3.0f) / shown;   // (a wide picture's pixels are wide: fewer of them across)
    glUseProgram(BlurProgram);
    for (int s = 0; s < GlowSizes; s++)
    {
        glViewport(0, 0, GlowW >> s, GlowH >> s);
        glBindFramebuffer(GL_FRAMEBUFFER, GlowFB[s][1]);
        Bind(0, GlowTex[s ? s - 1 : 0][0]);
        glUniform2f(BlurStep, narrow / float(GlowW >> s), 0);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindFramebuffer(GL_FRAMEBUFFER, GlowFB[s][0]);
        Bind(0, GlowTex[s][1]);
        glUniform2f(BlurStep, 0, 1.0f / float(GlowH >> s));
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
}

void GLWorldPass::Draw(const GPU3D::Scene& scene, const Target& to)
{
#ifndef MELONDS_GLES
    if (!TimingChecked)
    {
        TimingChecked = true;
        Timing = getenv("IRON_WORLD_TIMING") != nullptr;
        if (Timing) glGenQueries(1, &Query);
    }
    if (Timing)
    {
        if (QueryPending)
        {
            GLuint64 ns = 0;
            glGetQueryObjectui64v(Query, GL_QUERY_RESULT, &ns);
            SumMs += double(ns) / 1e6;
            if (++SumFrames == 60) { MeanMs = float(SumMs / SumFrames); SumMs = 0; SumFrames = 0; }
        }
        glBeginQuery(GL_TIME_ELAPSED, Query);
    }
#endif
    Resize(to.Width, to.Height);

    // the picture, copied
    glBindFramebuffer(GL_READ_FRAMEBUFFER, to.Framebuffer);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, SceneFB);
    glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlitFramebuffer(0, 0, to.Width, to.Height, 0, 0, to.Width, to.Height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, to.QuadBuffer);
    glBindVertexArray(to.QuadArray);

    if (Look.Glow) DrawGlow(scene, to);

    // onto the picture: its colour alone (its alpha is the compositor's: where the 2D shows through)
    glBindFramebuffer(GL_FRAMEBUFFER, to.Framebuffer);
    glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glViewport(0, 0, to.Width, to.Height);
    Bind(UnitScene, SceneTex);
    Bind(UnitDepth, to.DepthCopy);
    Bind(UnitAttr, to.AttrCopy);
    for (int s = 0; s < GlowSizes; s++) Bind(UnitGlow + s, GlowTex[s][0]);
    Use(WorldProgram, scene, to.Width, to.Height);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // as the renderer has them after a picture
    for (int unit = UnitGlow + GlowSizes - 1; unit >= 0; unit--) Bind(unit, 0);
    glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_STENCIL_TEST);
    glEnable(GL_BLEND);
    Drawn = true;

#ifndef MELONDS_GLES
    if (Timing)
    {
        glEndQuery(GL_TIME_ELAPSED);
        QueryPending = true;
    }
#endif
}

}
