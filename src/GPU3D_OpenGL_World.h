/*
    Duotone: the world pass (GPL-3.0, same as melonDS): light and weather effects on the game's map,
    drawn on the finished 3D picture (after the DS's edge marking and fog) and before the 2D layers
    go on top, so text, menus and the HUD are never touched. Duotone's docs/WORLD_EFFECTS.md.

    What it knows: the picture, its depth and attributes, and the camera the game drew it with
    (GPU3D::Scene, taken at the same buffer swap as the polygons), so the shader has every pixel's
    place in the world. What it draws is the frontend's (IronWorld.cpp): the GLSL and its numbers
    (SetShader, WorldLook). Only a picture of the game's map goes through it (Scene.Ours); with the
    look off, nothing here runs and nothing is allocated.

    The stages of a picture:
      1. the picture is copied (a pass can't read what it draws on); depth and attributes are the
         renderer's own copies (GLRenderer::CopyForFinalPasses)
      2. the glow, when the look asks for it: `vec3 duo_glow_source(vec2 uv)` at 256 x 192, then
         three sizes of blur (256 x 192, 128 x 96, 64 x 48: the DS's pixels, so a glow is as wide
         at any resolution)
      3. `vec3 duo_world(DuoPixel p)` over every pixel, onto the picture. The speech bubble's tail
         (a polygon with ID 63 that belongs to the 2D box) is left out.

    The frontend's GLSL may use: struct DuoPixel, duo_scene_at, duo_depth_at, duo_world_at, duo_glow_at,
    duo_values, duo_time, duo_resolution, duo_aspect, duo_camera, duo_camera_pos,
    duo_camera_target, duo_project (GPU3D_OpenGL_World_shaders.h).
*/
#pragma once

#ifdef OGLRENDERER_ENABLED
#include <string>

#include "GPU3D.h"
#include "OpenGLSupport.h"

namespace melonDS
{

class GLWorldPass
{
public:
    GLWorldPass() = default;
    ~GLWorldPass();
    GLWorldPass(const GLWorldPass&) = delete;
    GLWorldPass& operator=(const GLWorldPass&) = delete;

    // The frontend's GLSL (compiled at the next picture that needs it) and this frame's numbers.
    void SetShader(const std::string& glsl);
    void SetLook(const WorldLook& look) { Look = look; }
    WorldStatus Status() const;

    // Whether a picture goes through the pass: the look on, the picture the game's map, the shader
    // fine. Builds the shader the first time (so only with a current context: the renderer's).
    bool Wanted(const GPU3D::Scene& scene);
    // No picture went through this frame.
    void Skip() { Drawn = false; }

    // What the renderer lends for one picture.
    struct Target
    {
        GLuint Framebuffer;             // the 3D picture: colour (BGR), attributes, depth
        GLuint DepthCopy, AttrCopy;     // copies of its depth and attributes, made for this picture
        GLuint QuadBuffer, QuadArray;   // two triangles over the screen
        int Width, Height;
    };
    void Draw(const GPU3D::Scene& scene, const Target& to);

private:
    static constexpr int GlowSizes = 3;
    static constexpr int GlowW = 256, GlowH = 192;   // the largest glow, then halves

    struct Program
    {
        GLuint Id = 0;
        GLint Values = -1, Time = -1, Resolution = -1, Aspect = -1, WBuffer = -1;
        GLint Unproject = -1, Pan = -1, DepthScale = -1, Camera = -1, CameraPos = -1, CameraTarget = -1;
    };

    bool Build(Program& p, const char* name, const std::string& fragment);
    void DeletePrograms();
    void Resize(int width, int height);
    void MakeGlowTargets();
    void Use(const Program& p, const GPU3D::Scene& scene, int width, int height) const;
    void DrawGlow(const GPU3D::Scene& scene, const Target& to);

    std::string Source, Error;
    bool Dirty = false, Built = false;
    WorldLook Look;
    bool Drawn = false;

    Program WorldProgram, GlowProgram;
    GLuint BlurProgram = 0;
    GLint BlurStep = -1;

    GLuint SceneTex = 0, SceneFB = 0;
    int SceneW = 0, SceneH = 0;
    GLuint GlowTex[GlowSizes][2] {}, GlowFB[GlowSizes][2] {};   // each size: the result and the blur's half way

    // the GPU's time (IRON_WORLD_TIMING=1; no timer queries on OpenGL ES)
    bool Timing = false, TimingChecked = false, QueryPending = false;
    GLuint Query = 0;
    double SumMs = 0;
    int SumFrames = 0;
    float MeanMs = -1;
};

}
#endif
