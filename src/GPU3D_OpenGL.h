/*
    Copyright 2016-2025 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#pragma once

#ifdef OGLRENDERER_ENABLED
#include "GPU3D.h"
#include "GPU3D_OpenGL_World.h"
#include "GPU_OpenGL.h"
#include "OpenGLSupport.h"

namespace melonDS
{
class GPU;

class GLRenderer : public Renderer3D
{
public:
    // Duotone: the object hooks: the shared shaders' `duo_object` (Duotone's shaders/README.md
    // "Object stage") for the polygons the game tags with a polygon ID (Duotone's in-game effects,
    // IRONEFFX: its Unown, the essence, a boss's dark copy). The frontend (IronObjects.cpp) hands
    // over the GLSL: the hooks and `vec4 DuoObjects(vec4 ds, vec4 vcol, vec4 texel, bool textured,
    // vec2 uv, vec4 rect, vec2 texelSize)`, which picks one by the polygon's ID and returns the
    // pixel's colour (`ds`: what the DS draws; `uv` over the polygon's whole texture, `rect` the
    // polygon's own part of it (its vertices' lowest and highest uv before clipping: per
    // polygon, so a sprite's frame, not a mesh's picture), `texelSize` one texel in uv (0 when
    // untextured): so no hook assumes how a texture is laid out). The polygon programs are built again at the next frame when the source changes
    // (one that doesn't compile: ObjectHooksError says so and the plain programs are kept).
    // `translucentIds`: polygons with those IDs are also drawn in the translucent pass while the
    // hooks are on (an opaque one, as the DS's alpha-31 translucent polygons: its opaque pixels,
    // then the ones its hook gave some alpha, e.g. a glow in its empty texels). SetObjectFrame
    // each frame: the clock (duo_time) and whether the hooks apply (`on`: only while the game
    // draws its effects, so the same IDs elsewhere stay the DS's). Emulator thread only (the
    // renderer's own).
    void SetObjectHooks(const std::string& glsl, u64 translucentIds) override;
    void SetObjectFrame(float seconds, bool on) override { ObjectsSeconds = seconds; ObjectsOn = on; }
    std::string ObjectHooksError() const override { return ObjectsError; }

    // Duotone: the world pass (GPU3D_OpenGL_World.h). Emulator thread only, as the hooks above.
    bool HasWorldPass() const override { return true; }
    void SetWorldShader(const std::string& glsl) override { World.SetShader(glsl); }
    void PrepareWorldShader(const std::string& glsl, const WorldLook& look) override { World.Prepare(glsl, look); }
    void SetWorldLook(const WorldLook& look) override { World.SetLook(look); }
    void SetWorldTimed(bool on) override { World.SetTimed(on); }
    void SetWorldSurfaces(const SurfaceKinds& kinds) override { World.SetSurfaces(kinds); }
    WorldStatus GetWorldStatus() const override { return World.Status(); }

    ~GLRenderer() override;
    void Reset(GPU& gpu) override;

    void SetRenderSettings(bool betterpolygons, int scale) noexcept;
    void SetBetterPolygons(bool betterpolygons) noexcept;
    void SetScaleFactor(int scale) noexcept;
    [[nodiscard]] bool GetBetterPolygons() const noexcept { return BetterPolygons; }
    [[nodiscard]] int GetScaleFactor() const noexcept { return ScaleFactor; }

    void VCount144(GPU& gpu) override {};
    void RenderFrame(GPU& gpu) override;
    bool IronDrawsAdded() const override { return true; }
    void Stop(const GPU& gpu) override;
    u32* GetLine(int line) override;

    void SetupAccelFrame() override;
    void PrepareCaptureFrame() override;
    void Blit(const GPU& gpu) override;

    void BindOutputTexture(int buffer) override;
    unsigned GetOutputTextureID(int buffer) const;   // Duotone Android: drawn by the screen view

    static std::unique_ptr<GLRenderer> New() noexcept;
private:
    // Used by New()
    GLRenderer(GLCompositor&& compositor) noexcept;

    // GL version requirements
    // * texelFetch: 3.0 (GLSL 1.30)     (3.2/1.50 for MS)
    // * UBO: 3.1

    struct RendererPolygon
    {
        Polygon* PolyData;
        // (Duotone: a picture with a shadow painted round something solid is drawn as two: the solid
        // part, and the rest, fainter or not at all)
        enum { Whole, SolidOnly, SeeThroughOnly } Parts;
        u32 Alpha;          // (Duotone: Attr's, or less: a painted shadow under the world pass's sun)
        u32 Surface;        // (Duotone: what it is made of, SurfaceKinds.h: 0 nothing the world pass knows)
        const GLWorldPass::Tint* Tint;  // (Duotone: the light on it, or null)

        u32 NumIndices;
        u32 IndicesOffset;
        GLuint PrimType;

        u32 NumEdgeIndices;
        u32 EdgeIndicesOffset;

        u32 RenderKey;
        bool Translucent;   // drawn in the translucent pass: the DS's own, or (Duotone) an object hook's ID that asks for it
        bool Fogged;        // the fog lies on it (Attr bit 15; Duotone: a test takes it off, WorldLook::Unfogged)
    };

    GLCompositor CurGLCompositor;
    RendererPolygon PolygonList[2048] {};

    bool BuildRenderShader(u32 flags, const std::string& vs, const std::string& fs, const std::string& objects);
    bool BuildRenderShaders(const std::string& objects);   // all eight (Duotone: with the object hooks, or none)

    // Duotone: the object hooks, per renderer (each instance of a co-op pair has its own).
    std::string ObjectsSource;     // the hooks' GLSL ("" none)
    bool ObjectsDirty = false;     // ObjectsSource changed: the programs are built again next frame
    u64 ObjectsTransIds = 0;       // bit n: polygon ID n drawn in the translucent pass too, while on
    float ObjectsSeconds = 0;
    bool ObjectsOn = false;
    std::string ObjectsError;      // the last build's ("" = fine)
    GLint DuoTimeLoc[16] {}, DuoOnLoc[16] {};
    void UseRenderShader(u32 flags);
    void SetupPolygon(RendererPolygon* rp, Polygon* polygon, u32 surface) const;
    u32* SetupVertex(const Polygon* poly, int vid, const Vertex* vtx, u32 alpha, u32 vtxattr, const u32 texRect[2], const GLWorldPass::Tint* tint, u32* vptr) const;
    static void TexRect(const Polygon* poly, u32 out[2]);
    void BuildPolygons(RendererPolygon* polygons, int npolys);
    int RenderSinglePolygon(int i) const;
    int RenderPolygonBatch(int i) const;
    int RenderPolygonEdgeBatch(int i) const;
    void RenderSceneChunk(const GPU3D& gpu3d, int y, int h);
    void CopyDepth();

    enum
    {
        RenderFlag_WBuffer     = 0x01,
        RenderFlag_Trans       = 0x02,
        RenderFlag_ShadowMask  = 0x04,
        RenderFlag_Edge        = 0x08,
    };


    GLuint ClearShaderPlain {};

    GLuint RenderShader[16] {};
    GLuint CurShaderID = -1;

    GLuint FinalPassEdgeShader {};
    GLuint FinalPassFogShader {};

    // std140 compliant structure
    struct
    {
        float uScreenSize[2];       // vec2       0 / 2
        u32 uDispCnt;               // int        2 / 1
        u32 __pad0;
        float uToonColors[32][4];   // vec4[32]   4 / 128
        float uEdgeColors[8][4];    // vec4[8]    132 / 32
        float uFogColor[4];         // vec4       164 / 4
        float uFogDensity[34][4];   // float[34]  168 / 136
        u32 uFogOffset;             // int        304 / 1
        u32 uFogShift;              // int        305 / 1
        u32 _pad1[2];               // int        306 / 2
    } ShaderConfig {};

    GLuint ShaderConfigUBO {};
    int NumFinalPolys {}, NumOpaqueFinalPolys {};

    GLuint ClearVertexBufferID = 0, ClearVertexArrayID {};
    GLint ClearUniformLoc[4] {};

    // vertex buffer
    // * XYZW: 4x16bit
    // * RGBA: 4x8bit
    // * ST: 2x16bit
    // * polygon data: 3x32bit (polygon/texture attributes)
    // * (Duotone) the polygon's texture rectangle: 4x16bit, the lowest S, T then the highest S, T
    //   of its vertices before clipping (12.4 texels, as ST; Polygon::TexRect): the same on every
    //   vertex of a polygon, so the object hooks know where the polygon's own picture sits in its
    //   texture (DuoObjects `rect`). Per polygon: a sprite drawn as one quad gets its frame's
    //   picture; each triangle of a mesh gets only its own corner of the texture
    //
    // polygon attributes:
    // * bit4-7, 11, 14-15, 24-29: POLYGON_ATTR
    // * bit16-20: Z shift
    // * bit8: front-facing (?)
    // * bit9: W-buffering (?)
    // * bit0-3: (Duotone) the surface's kind

    // (32-bit words a vertex: 7 of melonDS's, 2 for Duotone's texture rectangle)
    static constexpr int VertexWords = 9;
    GLuint VertexBufferID {};
    u32 VertexBuffer[10240 * VertexWords] {};
    u32 NumVertices {};

    GLuint VertexArrayID {};
    GLuint IndexBufferID {};
    u16 IndexBuffer[2048 * 40] {};
    u32 NumIndices {}, NumEdgeIndices {};

    const u32 EdgeIndicesOffset = 2048 * 30;

    GLuint TexMemID {};
    GLuint TexPalMemID {};

    int ScaleFactor {};
    bool BetterPolygons {};
    int ScreenW {}, ScreenH {};

    GLuint ColorBufferTex {}, DepthBufferTex {}, AttrBufferTex {};
    GLuint DownScaleBufferTex {};
    GLuint PixelbufferID {};

    GLuint MainFramebuffer {}, DownscaleFramebuffer {};
    // Duotone: the passes over the finished picture (edge marking, fog, the world pass) read its depth and
    // attributes, and a pass can't read what is attached to the framebuffer it draws on (a feedback loop:
    // undefined in GL, and macOS / Android drivers gave no DS fog at all). So they draw on PictureFramebuffer,
    // MainFramebuffer's colour and depth without the attributes, and read a copy of the depth. Never a copy of
    // the attributes: on a phone's GPU (Adreno 840) each way to make one gave noise.
    GLuint PictureFramebuffer {};
    GLuint DepthCopyFramebuffer {}, DepthCopyTex {};
    bool DepthCopied = false;       // this picture's depth is copied (CopyDepth)
    GLWorldPass World;              // the effects on the game's map
    bool PlacePending = false;      // its look lights this picture's place, and hasn't yet
    void BlendTranslucent(const GPU3D& gpu3d) const;
    void LightPlace(const GPU3D& gpu3d);
    GLWorldPass::Target WorldTarget() const;
    u32 Framebuffer[256*192] {};
};
}
#endif