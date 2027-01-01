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

#ifndef GPU3D_H
#define GPU3D_H

#include <array>
#include <string>
#include <memory>
#include <vector>

#include "Savestate.h"
#include "FIFO.h"

namespace melonDS
{
class GPU;

struct Vertex
{
    s32 Position[4];
    s32 Color[3];
    s16 TexCoords[2];

    bool Clipped;

    // final vertex attributes.
    // allows them to be reused in polygon strips.

    s32 FinalPosition[2];
    s32 FinalColor[3];

    // hi-res position (4-bit fractional part)
    // TODO maybe: hi-res color? (that survives clipping)
    s32 HiresPosition[2];

    void DoSavestate(Savestate* file) noexcept;
};

// Duotone: where a polygon's own vertices are (clip coordinates), 3 or 4 of them, from before clipping like
// Polygon::TexRect: what a polygon is goes by its whole shape (SunCasters::Stands). Not in savestates either: a loaded
// state's are the first four of its stored vertices.
struct WholeShape
{
    s32 At[4][4];
    u32 Count;
};

struct Polygon
{
    Vertex* Vertices[10];
    u32 NumVertices;

    s32 FinalZ[10];
    s32 FinalW[10];
    bool WBuffer;

    u32 Attr;
    u32 TexParam;
    u32 TexPalette;

    bool Degenerate;

    bool FacingView;
    bool Translucent;

    bool IsShadowMask;
    bool IsShadow;

    int Type; // 0=regular 1=line

    u32 VTop, VBottom; // vertex indices
    s32 YTop, YBottom; // Y coords
    s32 XTop, XBottom; // associated X coords

    u32 SortKey;

    // Duotone: the lowest S, T and highest S, T (12.4 texels) of the polygon's own vertices,
    // taken before clipping (GPU3D::SubmitPolygon), so the object hooks know the whole picture a
    // polygon draws even when the screen's edge or the near plane cuts it (GLRenderer: the vertex
    // buffer's words 7-8). Not in savestates (their format stays melonDS's): a loaded state's are
    // taken from its stored, clipped vertices, for the one frame before the game draws again.
    s16 TexRect[4];
    WholeShape Whole;
    // Duotone: the viewport it was sent with (GPU3D::Viewport), for a polygon of ours that goes with it
    // (AddedPolygons.h). Not in savestates: a loaded state's is the viewport the state has.
    u32 Viewport[6];

    void DoSavestate(Savestate* file) noexcept;
};

// Duotone: the bounds of `n` vertices' texture coordinates into `out` (Polygon::TexRect's order).
void TexCoordBounds(const Vertex* const* vertices, u32 n, s16 out[4]) noexcept;
// ... and their places (Polygon::Whole).
WholeShape WholeOf(const Vertex* const* vertices, u32 n) noexcept;

class Renderer3D;
class NDS;
class AddedPolygons;
struct AddedQuad;

class GPU3D
{
public:
    GPU3D(melonDS::NDS& nds, std::unique_ptr<Renderer3D>&& renderer = nullptr) noexcept;
    ~GPU3D() noexcept = default;
    void Reset() noexcept;

    void DoSavestate(Savestate* file) noexcept;

    void SetEnabled(bool geometry, bool rendering) noexcept;

    void ExecuteCommand() noexcept;

    s32 CyclesToRunFor() const noexcept;
    void Run() noexcept;
    void CheckFIFOIRQ() noexcept;
    void CheckFIFODMA() noexcept;

    void VCount144(GPU& gpu) noexcept;
    void VBlank() noexcept;
    void VCount215(GPU& gpu) noexcept;

    void RestartFrame(GPU& gpu) noexcept;
    void Stop(const GPU& gpu) noexcept;

    void SetRenderXPos(u16 xpos) noexcept;
    [[nodiscard]] u16 GetRenderXPos() const noexcept { return RenderXPos; }
    u32* GetLine(int line) noexcept;

    void WriteToGXFIFO(u32 val) noexcept;

    [[nodiscard]] bool IsRendererAccelerated() const noexcept;
    [[nodiscard]] Renderer3D& GetCurrentRenderer() noexcept { return *CurrentRenderer; }
    [[nodiscard]] const Renderer3D& GetCurrentRenderer() const noexcept { return *CurrentRenderer; }
    void SetCurrentRenderer(std::unique_ptr<Renderer3D>&& renderer) noexcept;

    u8 Read8(u32 addr) noexcept;
    u16 Read16(u32 addr) noexcept;
    u32 Read32(u32 addr) noexcept;
    void Write8(u32 addr, u8 val) noexcept;
    void Write16(u32 addr, u16 val) noexcept;
    void Write32(u32 addr, u32 val) noexcept;
    void Blit(const GPU& gpu) noexcept;
private:
    melonDS::NDS& NDS;
    typedef union
    {
        u64 _contents;
        struct
        {
            u32 Param;
            u8 Command;
        };

    } CmdFIFOEntry;

    void UpdateClipMatrix() noexcept;
    void ResetRenderingState() noexcept;
    void AddCycles(s32 num) noexcept;
    void NextVertexSlot() noexcept;
    void StallPolygonPipeline(s32 delay, s32 nonstalldelay) noexcept;
    void SubmitPolygon() noexcept;
    static void VertexToScreen(Vertex& vertex, const u32* viewport) noexcept;
    static void FinishPolygon(Polygon& polygon, bool wbuffer) noexcept;
    void SubmitVertex() noexcept;
    void CalculateLighting() noexcept;
    void BoxTest(const u32* params) noexcept;
    void PosTest() noexcept;
    void VecTest(u32 param) noexcept;
    void CmdFIFOWrite(const CmdFIFOEntry& entry) noexcept;
    CmdFIFOEntry CmdFIFORead() noexcept;
    void FinishWork(s32 cycles) noexcept;
    void VertexPipelineSubmitCmd() noexcept
    {
        // vertex commands 0x24, 0x25, 0x26, 0x27, 0x28
        if (!(VertexSlotsFree & 0x1)) NextVertexSlot();
        else                          AddCycles(1);
        NormalPipeline = 0;
    }

    void VertexPipelineCmdDelayed6() noexcept
    {
        // commands 0x20, 0x30, 0x31, 0x72 that can run 6 cycles after a vertex
        if (VertexPipeline > 2) AddCycles((VertexPipeline - 2) + 1);
        else                    AddCycles(NormalPipeline + 1);
        NormalPipeline = 0;
    }

    void VertexPipelineCmdDelayed8() noexcept
    {
        // commands 0x29, 0x2A, 0x2B, 0x33, 0x34, 0x41, 0x60, 0x71 that can run 8 cycles after a vertex
        if (VertexPipeline > 0) AddCycles(VertexPipeline + 1);
        else                    AddCycles(NormalPipeline + 1);
        NormalPipeline = 0;
    }

    void VertexPipelineCmdDelayed4() noexcept
    {
        // all other commands can run 4 cycles after a vertex
        // no need to do much here since that is the minimum
        AddCycles(NormalPipeline + 1);
        NormalPipeline = 0;
    }

    std::unique_ptr<Renderer3D> CurrentRenderer = nullptr;

    u16 RenderXPos = 0;

public:
    FIFO<CmdFIFOEntry, 256> CmdFIFO {};
    FIFO<CmdFIFOEntry, 4> CmdPIPE {};

    FIFO<CmdFIFOEntry, 64> CmdStallQueue {};

    u32 ZeroDotWLimit = 0xFFFFFF;

    u32 GXStat = 0;

    u32 ExecParams[32] {};
    u32 ExecParamCount = 0;

    s32 CycleCount = 0;
    s32 VertexPipeline = 0;
    s32 NormalPipeline = 0;
    s32 PolygonPipeline = 0;
    s32 VertexSlotCounter = 0;
    u32 VertexSlotsFree = 0;

    u32 NumPushPopCommands = 0;
    u32 NumTestCommands = 0;


    u32 MatrixMode = 0;

    s32 ProjMatrix[16] {};
    s32 PosMatrix[16] {};
    s32 VecMatrix[16] {};
    s32 TexMatrix[16] {};

    s32 ClipMatrix[16] {};
    bool ClipMatrixDirty = false;

    u32 Viewport[6] {};

    s32 ProjMatrixStack[16] {};
    s32 PosMatrixStack[32][16] {};
    s32 VecMatrixStack[32][16] {};
    s32 TexMatrixStack[16] {};
    s32 ProjMatrixStackPointer = 0;
    s32 PosMatrixStackPointer = 0;
    s32 TexMatrixStackPointer = 0;

    u32 NumCommands = 0;
    u32 CurCommand = 0;
    u32 ParamCount = 0;
    u32 TotalParams = 0;

    bool GeometryEnabled = false;
    bool RenderingEnabled = false;

    u32 DispCnt = 0;
    u8 AlphaRefVal = 0;
    u8 AlphaRef = 0;

    u16 ToonTable[32] {};
    u16 EdgeTable[8] {};

    u32 FogColor = 0;
    u32 FogOffset = 0;
    u8 FogDensityTable[32] {};

    u32 ClearAttr1 = 0;
    u32 ClearAttr2 = 0;

    u32 RenderDispCnt = 0;
    u8 RenderAlphaRef = 0;

    u16 RenderToonTable[32] {};
    u16 RenderEdgeTable[8] {};

    u32 RenderFogColor = 0;
    u32 RenderFogOffset = 0;
    u32 RenderFogShift = 0;
    u8 RenderFogDensityTable[34] {};

    u32 RenderClearAttr1 = 0;
    u32 RenderClearAttr2 = 0;

    bool RenderFrameIdentical = false; // not part of the hardware state, don't serialize

    bool AbortFrame = false;

    u64 Timestamp = 0;


    u32 PolygonMode = 0;
    s16 CurVertex[3] {};
    u8 VertexColor[3] {};
    s16 TexCoords[2] {};
    s16 RawTexCoords[2] {};
    s16 Normal[3] {};

    s16 LightDirection[4][3] {};
    s32 SpecRecip[4] {};
    u8 LightColor[4][3] {};
    u8 MatDiffuse[3] {};
    u8 MatAmbient[3] {};
    u8 MatSpecular[3] {};
    u8 MatEmission[3] {};

    bool UseShininessTable = false;
    u8 ShininessTable[128] {};

    u32 PolygonAttr = 0;
    u32 CurPolygonAttr = 0;

    u32 TexParam = 0;
    u32 TexPalette = 0;

    s32 PosTestResult[4] {};
    s16 VecTestResult[3] {};

    Vertex TempVertexBuffer[4] {};
    u32 VertexNum = 0;
    u32 VertexNumInPoly = 0;
    u32 NumConsecutivePolygons = 0;
    Polygon* LastStripPolygon = nullptr;
    u32 NumOpaquePolygons = 0;

    Vertex VertexRAM[6144 * 2] {};
    Polygon PolygonRAM[2048 * 2] {};

    Vertex* CurVertexRAM = nullptr;
    Polygon* CurPolygonRAM = nullptr;
    u32 NumVertices = 0;
    u32 NumPolygons = 0;
    u32 CurRAMBank = 0;

    std::array<Polygon*,2048> RenderPolygonRAM {};
    u32 RenderNumPolygons = 0;
    // Duotone (TextUI, a shop's talk): the game's speech-bubble tail is a 3D polygon (ID 63,
    // white: IronIsTail); while set, such polygons are left out of the frame. IronDropped = how many
    // the last frame left out (tests: control poly3d)
    bool IronDropTail = false;
    u32 IronDropped = 0;
    static bool IronIsTail(const Polygon* p) noexcept;
    // ... and where the last frame's points, DS pixels (TextUI's own box has a tail of its own there)
    struct TailTip { bool on = false; s32 x = 0, y = 0; } IronTail;
    static TailTip IronTipOf(const Polygon& tail) noexcept;
    // Duotone (tests: control poly3d / poly_stats; docs/MAP_STUDIO.md "The frame budget"): the
    // DS's per-frame limits, 2,048 polygons / 6,144 vertices in polygon RAM. A polygon that
    // doesn't fit is left out of the frame (the hardware sets DISP3DCNT bit 13): whatever the game
    // submits last is lost. Per frame (a buffer swap): polygons and vertices stored, polygons
    // rejected, and the rejected ones by polygon ID (attr bits 24-29: who lost them); the last
    // IronHistoryLength frames kept in a ring.
    struct IronFrameStats
    {
        u32 Polygons = 0, Vertices = 0, Rejected = 0;
    };
    static constexpr u32 IronHistoryLength = 1024;
    u32 IronRejected = 0;                       // this frame so far
    std::array<u32, 64> IronRejectedById {};    // this frame so far (u32: a game that keeps sending
                                                // without a swap for many VBlanks can't wrap it)
    std::array<u32, 64> IronLastRejectedById {}; // the last swapped frame
    std::array<IronFrameStats, IronHistoryLength> IronHistory {};
    u32 IronHistoryNext = 0, IronHistoryCount = 0;
    void IronResetStats() noexcept;   // (Reset: a new run's first poly_stats sees none of the last run's frames)
    IronFrameStats IronLastFrame() const noexcept
    {
        return IronHistoryCount ? IronHistory[(IronHistoryNext + IronHistoryLength - 1) % IronHistoryLength] : IronFrameStats {};
    }

    // Duotone (the world pass, GPU3D_OpenGL_World.h): the camera of the picture being drawn. The
    // game writes a SceneCamera in its memory while it draws its map (Duotone's IRONEFFX mailbox);
    // IronCameraAddr is where (0: nowhere, set by the frontend), and it is copied at each buffer
    // swap, with the projection the picture's first polygon in perspective was drawn with: so the
    // two always belong to the polygons being rendered. IronScene.Ours = the game drew its map
    // since the swap before (Count moved): a battle's, a menu's 3D is not. Not in savestates: the
    // first swap after a load, or with a new IronCameraAddr, has no count before it to have moved
    // from, so it is never Ours.
    struct SceneCamera
    {
        u32 Count;                      // moves with every map the game draws
        s32 Eye[3], Up[3], Target[3];   // fx32 (4096 a world unit; 16 units a tile)
    };
    struct Scene
    {
        bool Ours = false;
        u32 CameraAddr = 0;             // where Camera was read (IronCameraAddr then; 0: it wasn't)
        SceneCamera Camera {};
        s32 Projection[16] {};          // as ProjMatrix (row vectors)
        bool WBuffer = false;           // the depth buffer holds W, not Z
    };
    u32 IronCameraAddr = 0;
    // A battle's own camera (its eye and target, two fx32 places in a row; 0 none), while the frontend lights a scene in
    // one (MegaWorld.h): in place of IronCameraAddr, and every picture with something in perspective is Ours.
    u32 IronBattleCameraAddr = 0;
    Scene IronScene {};
    void IronLatchScene() noexcept;             // (VBlank's swap)
    s32 IronFirstProjection[16] {};             // this frame's so far
    bool IronFirstProjectionSeen = false;

    // Duotone (the sun's shadows, SunCasters.h): every polygon the game sent in perspective for the
    // picture being drawn, whole: before the DS drops what is turned away or out of view, and cuts
    // what is partly in it. The game sends the blocks of its map round the player and leaves that to
    // the DS, so these hold what stands beyond the picture's edges too. Kept only while
    // IronKeepSent (set by the frontend); as IronScene, theirs is the picture of the last swap.
    struct SentPolygon
    {
        u32 Attr, TexParam, TexPalette;
        u32 NumVertices;                // 3 or 4
        s32 Position[4][4];             // clip coordinates
        s16 TexCoords[4][2];
    };
    // Duotone (AddedPolygons.h): polygons of our own in the picture (null: none). The frontend sets
    // IronAddedNext; it is IronAdded from the next VBlank on, when no renderer's thread draws the old one's.
    std::shared_ptr<AddedPolygons> IronAdded, IronAddedNext;
    // `quad` as one of the picture's polygons, its (at most 10) vertices in `vertices`; false: out of view.
    static bool IronBuildPolygon(const AddedQuad& quad, Polygon& polygon, Vertex* vertices) noexcept;

    bool IronKeepSent = false;
    std::vector<SentPolygon> IronSent;
    std::vector<SentPolygon> IronSending;       // this frame's so far
    // The same for those sent without perspective: laid flat on the picture, where a battle has its fighters.
    std::vector<SentPolygon> IronSentFlat, IronSendingFlat;
    bool IronSendingWhole = false;              // ... kept from the frame's start: half a list is never IronSent
    void IronKeepPolygon() noexcept;            // (SubmitPolygon)

    u32 FlushRequest = 0;
    u32 FlushAttributes = 0;
    u32 ScrolledLine[256]; // not part of the hardware state, don't serialize
};

class BattleFighters;    // (BattleFighters.h)

// What a place's light does to the pictures standing in it: times Tint, and their edges toward the sun catch Rim. Beams:
// the sunlight over the whole picture (linear).
struct SpriteLight
{
    float Tint[3], Rim[3], Beams[3];
    float From[3];      // where the sun stands, from the ground
};

// Draws a place of the frontend's own with the graphics card, through the camera of the game's picture. The renderer calls
// it, on its thread and with its OpenGL context current; it may leave that context's state as it likes.
class PlacePainter
{
public:
    virtual ~PlacePainter() = default;
    // Whether there is a place to paint. While there isn't, the picture stays the DS's: the game's own place, and no stage
    // of the look over it. What the card needs for it is made here.
    virtual bool Ready() = 0;
    // The light on who fights in it (once it is Ready).
    virtual SpriteLight Light() const = 0;
    // The place onto the bound framebuffer (colour alone), width x height, the usual way up, with their shadows. False: it
    // failed, and what is there isn't shown.
    virtual bool Paint(const GPU3D::Scene& scene, const BattleFighters& sprites, int width, int height) = 0;
    // The context goes, or its pictures need the place no longer: what Ready made is freed.
    virtual void Free() = 0;
};

// Duotone: how the world pass draws the game's map (GPU3D_OpenGL_World.h): what the frontend hands the
// renderer each frame. `Values` are the shader's own numbers, in vec4s, named by the frontend's part
// of the shader (the renderer only passes them on); the rest switches the pass's stages.
struct WorldLook
{
    static constexpr int MaxValues = 30;
    static constexpr int MaxLights = 8, LightSize = 6;
    static constexpr int MaxLamps = 16, LampSize = 4;
    bool On = false;            // off: the pass does nothing at all, the picture is the DS's to the bit
    bool Glow = false;          // the glow stage (the bright parts, blurred) runs
    bool Place = false;         // what stands far back is lit by itself, before the see-through things are drawn over it
    bool Lens = false;          // ... and its far parts are out of focus (with Place)
    bool Air = false;           // the stages for light and specks in the air run (with Glow)
    float SpeckFocus = 0, SpeckBlur = 0;    // ... the distance a speck is sharp at, and how much of its size it grows a unit from there
    bool Surfaces = false;      // the polygons' surface kinds are worked out (SurfaceKinds.h)
    bool Unfogged = false;      // tests: see-through polygons lose their fog bit, On or not
    // the sun's shadows (GPU3D_OpenGL_Sun.h); needs GPU3D::IronKeepSent
    float Sun = 0;              // how far they are up, 0..1: 0 the stage doesn't run, and the game's
                                // painted shadows fade away as they come
    float SunFall[2] {};        // where a shadow falls: east and south of its caster, a unit of height
    int NumValues = 0;
    float Values[MaxValues][4] {};
    // The place's own lights (a room's windows): the frontend's part of the shader says what their numbers mean.
    int NumLights = 0;
    float Lights[MaxLights][LightSize][4] {};
    int NumLamps = 0;           // ... and what gives light in it: lamps, screens
    float Lamps[MaxLamps][LampSize][4] {};
    bool Standing = false;      // the shader is told which pixels are people's (SurfaceKinds::Standing)
    // The shadows people throw on its floor, away from its windows (GPU3D_OpenGL_People.h; none while the sun's are
    // up). Needs GPU3D::IronKeepSent.
    struct Window
    {
        float West, North, East, South;     // the wall it is in, from end to end, world units
        float Into[2];                      // the way in: a unit east and south
        float Room[4];                      // the room it lights: west, north, east, south
        float Strength = 1;                 // how bright it is, of the room's brightest
        bool Open = false;                  // a way out without a door
    };
    struct Lamp
    {
        float X, Z;                         // under it, world units
        float High;                         // how far over the floor it hangs
        float Reach;                        // how far its light goes on the floor
        float Light;                        // how bright it is there right under it (0: out)
    };
    struct RoomShadows
    {
        int NumWindows = 0, NumLamps = 0;   // both 0: the stage doesn't run
        Window Windows[MaxLights] {};
        Lamp Lamps[MaxLamps] {};            // those that burn
        float Day = 1;                      // how bright the light through the windows is, against the lamps'
        bool Any() const { return NumWindows + NumLamps > 0; }
        float Up = 1;                       // how far they have taken the place of the discs the game paints under people, 0..1
        float Tall = 1;                     // how long a shadow is, times the person's height
        float Lean = 0;                     // how far it leans towards the camera, for each unit away from the windows
        float Fades = 1;                    // how dark it is yet far from them, of what it is beside one
        // Through ways out to the east or west the light comes from the sun's side alone:
        float Sun = 0, SunUp = 0;           // where it stands, -1 in the east .. 1 in the west, and how far it is up, 0..1
        float Side = 0.5f;                  // how dark that one shadow is, of a window's
    };
    RoomShadows Shadows;
    // What lies behind a room's open ways out, each a picture with depth (the frontend's Outlook.h): the shader
    // finds a pixel's place in it with duo_view_outside.
    struct View
    {
        static constexpr int Width = 1024, Height = 768;
        // RGBA, the top row first; under it as large a one of how far away: red * 256 + green, 0..65535 = Range, blue 255
        // nothing. Their alphas are the lamps there: how much of one is seen; how much light they throw.
        std::vector<u8> Picture;
        float Eye[3] {}, Axes[3][3] {};     // the camera it was drawn with: its right, up and back
        float Scale[2] {}, Range[2] {};
        enum { Leaves, Petals, Sand, Snow };
        // What the wind has with it from there this season: red, green, blue, how much of it there is.
        float Blown[4][4] {};
        float Tints[4][3] {};               // the colours of the leaves
        float Plenty = 1;                   // how much there is in the air, times
        int Zone = 0;                       // which place it is
    };
    static constexpr int MaxViews = 2;
    std::shared_ptr<const View> Views[MaxViews];
    // Small things in a room's air and on its floor (the frontend's Drift.h).
    struct Piece
    {
        enum { Leaf, Petal, Sand, Snow, Dust };
        int Kind = Dust;
        float At[3] {};                     // where it is, world units
        float Colour[3] {};
        float Strength = 1;                 // how much of it there is to see, 0..1
        // How it lies, radians; a handful of snow: how large its flakes are, 1..3, and after the point which handful it is.
        float Turn = 0;
        bool Outside = false;               // before a way out: seen only through it, in the place behind (Views)
    };
    static constexpr int MaxPieces = 56;
    int NumPieces = 0;
    Piece Pieces[MaxPieces];
    // The wind itself: a thin pale line that waves (Drift.h too).
    struct WindLine
    {
        float Head[3] {}, Tail[3] {};       // its two ends, world units
        float Across[3] {};                 // it waves so far to this side (and back) ...
        float Phase = 0, Waves = 0;         // ... by the sine of Phase at its head, of Waves more at its tail
        float Colour[3] {1, 1, 1};
        float Strength = 1, Thick = 1;      // how much of it there is to see, 0..1; how thick, world units
        // It is outside from Door on to its tail, and from its head to End: parts of its length from the head, 0..1.
        float Door = 1, End = 0;
        bool View = false;                  // what is past End lies in a place behind too (Views); else it fades there
    };
    static constexpr int MaxLines = 12;
    int NumLines = 0;
    WindLine Lines[MaxLines];
    // A place of the frontend's own, in place of the game's (a battle's surroundings). Place's stages, if it has them
    // too, see it as if the game had drawn it.
    std::shared_ptr<PlacePainter> Painter;
    bool PainterWaits = false;  // it isn't this picture's: it only keeps what it has on the card (a scene in the battle)
};

// One of the shadows a person throws in a room (PeopleShadows.h).
struct PersonShadow
{
    float East = 0, South = 0;      // where a unit of their height falls
    float Dark = 0;                 // how dark it is, of the most a shadow can be, 0..1 (0: there is none)
    float Soft = 1;                 // how soft its edge is, times a main shadow's
};

// ... and what the renderer says back (control state, tests).
struct WorldStatus
{
    bool Drawn = false;         // the last picture went through the pass
    float GpuMs = -1;           // its GPU time, the mean of the last second's pictures (-1: not measured: not asked for, or a card without a timer)
    float CpuMs = -1;           // the processor's time for the sun's shadows and the surface kinds, as GpuMs
    float CpuMostMs = -1;       // ... and the most of any one of those pictures
    float GpuLastMs = -1, CpuLastMs = -1;     // the newest picture's alone, once it is known
    int Casters = 0;            // triangles standing in the sun (0: it isn't up)
    int People = 0;             // ... and who throws a shadow in a room (0: none are drawn)
    int Fighters = 0;           // who throws one in the frontend's own place round a battle (WorldLook::Painter)
    float PlaceKept = 1;        // ... and how much of it a move's fade leaves (PlaceFade.h)
    int Discs = 0;              // the discs the game painted under them that are left out for it
    PersonShadow Player[6];     // the shadows of the one nearest to what the camera looks at
    int Painted = 0;            // ... and polygons of the game's own painted shadows left out for them
    int Surfaces = 0;           // polygons of the picture with a surface kind (SurfaceKinds.h)
    std::string Error;          // why the shader isn't used ("" = fine)
    int Late = 0;               // stages compiled since the start only as a picture needed them, which held it up (not ahead: PrepareWorldShader)
    bool Refused = false;       // the graphics card doesn't compile a stage of the shader that was asked for
};

class SurfaceKinds;
class Renderer3D
{
public:
    virtual ~Renderer3D() = default;

    Renderer3D(const Renderer3D&) = delete;
    Renderer3D& operator=(const Renderer3D&) = delete;

    virtual void Reset(GPU& gpu) = 0;

    // This "Accelerated" flag currently communicates if the framebuffer should
    // be allocated differently and other little misc handlers. Ideally there
    // are more detailed "traits" that we can ask of the Renderer3D type
    const bool Accelerated;

    virtual void VCount144(GPU& gpu) {};
    virtual void Stop(const GPU& gpu) {}
    virtual void RenderFrame(GPU& gpu) = 0;
    // Duotone: whether it draws polygons of ours, with their pictures (AddedPolygons.h).
    virtual bool IronDrawsAdded() const { return false; }
    virtual void RestartFrame(GPU& gpu) {};
    virtual u32* GetLine(int line) = 0;
    virtual void Blit(const GPU& gpu) {};

    virtual void SetupAccelFrame() {}
    virtual void PrepareCaptureFrame() {}
    virtual void BindOutputTexture(int buffer) {}

    virtual bool NeedsShaderCompile() { return false; }
    virtual void ShaderCompileStep(int& current, int& count) {}

    // Duotone: the object hooks (GPU3D_OpenGL.h "Duotone: the object hooks"). Only the GL renderer
    // has them; the others keep the DS's own look and ignore these.
    virtual void SetObjectHooks(const std::string& glsl, u64 translucentIds) {}
    virtual void SetObjectFrame(float seconds, bool on) {}
    virtual std::string ObjectHooksError() const { return ""; }
    // Duotone: the world pass (GPU3D_OpenGL_World.h). Only the GL renderer has it.
    virtual bool HasWorldPass() const { return false; }
    virtual void SetWorldShader(const std::string& glsl) {}
    virtual void PrepareWorldShader(const std::string& glsl, const WorldLook& look) {}     // what a SetWorldShader and SetWorldLook will ask for
    virtual void SetWorldLook(const WorldLook& look) {}
    virtual void SetWorldTimed(bool on) {}      // WorldStatus: GpuMs, CpuMs
    virtual void SetWorldSurfaces(const SurfaceKinds& kinds) {}    // what the game's polygons are made of
    virtual WorldStatus GetWorldStatus() const { return {}; }

protected:
    Renderer3D(bool Accelerated);
};

}

#endif
