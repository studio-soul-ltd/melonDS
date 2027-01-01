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
      1. the picture is copied (a pass can't read what it draws on); the depth is the
         renderer's copy (GLRenderer::CopyDepth), the attributes are read themselves (they aren't drawn on)
      2. the sun's shadow map, when the look asks for it (GPU3D_OpenGL_Sun.h): the shader reads it
         with duo_sunlit. The shadows the game painted are left out of the picture before it is drawn
         (Shown), as far as ours are up. In a room with windows people's shadows instead
         (GPU3D_OpenGL_People.h, duo_people_shadow)
      3. the glow, when the look asks for it: `vec3 duo_glow_source(vec2 uv)` at 256 x 192, then
         three sizes of blur (256 x 192, 128 x 96, 64 x 48: the DS's pixels, so a glow is as wide
         at any resolution)
      4. the air, when the look asks for it, at 512 x 384, read with duo_air_at: `float duo_air(vec2 uv)`, the light in it
         (a); then the look's pieces as round specks (rgb), `vec3 duo_speck(vec2 uv, float distance)` the colour of one
         there. Each is drawn as a square of its own: asking for every one at every pixel took half of the look's time
      5. `vec3 duo_world(DuoPixel p)` over every pixel, onto the picture. The speech bubble's tail
         (a polygon with ID 63 that belongs to the 2D box) is left out.

    A look may light the place by itself (WorldLook::Place), while the picture is drawn: after what is solid and before
    the see-through things near the camera, which so keep their own colours (GLRenderer::LightPlace, DrawPlace):
      a. with a lens (WorldLook::Lens): `vec4 duo_far(DuoPixel p)`, the colour of what is out of focus and how much of the
         pixel is, at 512 x 384; then a disc of blur, `float duo_lens(vec2 uv)` of the picture's height wide to each side
      b. `vec3 duo_place(DuoPixel p)`, onto the picture, where `bool duo_is_place(float depth)`; it reads a. with duo_far_at

    A look may also bring a place of its own (WorldLook::Painter), for the game's: painted beside the picture, then put
    on it at that same moment, before a. and b., except where something opaque stands that isn't the place's. What is the
    place's is what the game's lamps light (Pokemon, people and effects carry their own colours); its see-through parts
    are left out, its solid ones stay for their depth, which shadows and effects are drawn against. Who fights there
    (BattleFighters.h) is lit as the place is: tinted, darker towards the feet (TintOf, on the vertices), and bright along
    the edges that look at the sun (where the place is put on the picture); the shadow the game lays under them makes room
    for the place's own. When a move fades the game's surroundings, the place fades as they do (PlaceFade.h).

    The frontend's GLSL may use: struct DuoPixel, duo_scene_at, duo_depth_at, duo_world_at, duo_normal_at,
    duo_glow_at, duo_far_at, duo_air_at, duo_sunlit, duo_people_shadow, duo_sun, duo_sun_fall, duo_place_kept, duo_values, duo_lights, duo_light_count,
    duo_lamps, duo_lamp_count, duo_view_outside, duo_pieces, duo_piece_count, duo_lines, duo_line_count, duo_resolution,
    duo_aspect, duo_camera, duo_camera_pos, duo_camera_target, duo_project (GPU3D_OpenGL_World_shaders.h).
*/
#pragma once

#ifdef OGLRENDERER_ENABLED
#include <string>

#include "BattleFighters.h"
#include "GPU3D.h"
#include "GPU3D_OpenGL_People.h"
#include "GPU3D_OpenGL_Sun.h"
#include "OpenGLSupport.h"
#include "PeopleShadows.h"
#include "PlaceFade.h"
#include "ScenePlaces.h"
#include "SunCasters.h"
#include "SurfaceKinds.h"

namespace melonDS
{

// The DS's texture memory, as SunCasters reads it.
class GpuTextures : public TextureMemory
{
public:
    void Set(const GPU& gpu) { From = &gpu; }
    void Read(u32 at, u8* to, u32 bytes) const override;
    u16 Colour(u32 at) const override;

private:
    const GPU* From = nullptr;
};

class GLWorldPass
{
public:
    GLWorldPass() = default;
    ~GLWorldPass();
    GLWorldPass(const GLWorldPass&) = delete;
    GLWorldPass& operator=(const GLWorldPass&) = delete;

    // The frontend's GLSL (compiled at the next picture that needs it) and this frame's numbers. The last three stay
    // compiled.
    void SetShader(const std::string& glsl);
    // The stages a look will need of a shader, this one or one that comes later, compiled ahead: one with each picture.
    void Prepare(const std::string& glsl, const WorldLook& look);
    void SetLook(const WorldLook& look) { Look = look; }
    bool Unfogged() const { return Look.Unfogged; }
    void SetSurfaces(const SurfaceKinds& kinds) { Kinds = kinds; }
    void SetTimed(bool on) { Asked = on; }      // (IRON_WORLD_TIMING=1: always)
    WorldStatus Status() const;

    // Whether a picture goes through the pass: the look on, the picture the game's map, the shader
    // fine. Builds the shader the first time (so only with a current context: the renderer's).
    bool Wanted(const GPU3D::Scene& scene);
    // A picture the pass wants (Wanted), before the renderer draws its polygons. When the DS shows the
    // one before again, all that was found out about it stays.
    void Begin(const GPU& gpu);
    // How much of a polygon the renderer draws: less than all for a shadow the game painted, while
    // the sun's own are up; the disc under a person, while a room's are.
    struct Share
    {
        float Shadow = 1;               // of what is see-through in it, 0..1
        bool Solid = true;              // it has solid parts too, which stay whole
    };
    Share Shown(const Polygon& p);
    // What it is made of, or that a person is on it (SurfaceKinds.h): the shader has it as DuoPixel.surface.
    u32 Surface(const Polygon& p);
    // The light on it, for its vertices' colours; null: as the game has it.
    struct Tint
    {
        float Colour[3];
        float Top, Bottom;              // where the picture on it begins and ends, the DS's rows
        float At(float row, int channel) const;
    };
    const Tint* TintOf(const Polygon& p) const;
    // No picture went through this frame.
    void Skip() { Drawn = SunUp = RoomUp = CastersKnow = false; }

    // What the renderer lends for one picture.
    struct Target
    {
        GLuint Framebuffer;             // the 3D picture: colour (BGR) and depth
        GLuint DepthCopy, Attributes;   // a copy of its depth, made for this picture; its attributes
        GLuint QuadBuffer, QuadArray;   // two triangles over the screen
        GLuint Textures, Palettes;      // copies of the DS's texture and palette memory
        int Width, Height;
    };
    void Draw(const GPU3D& gpu3d, const Target& to);
    // The place alone, on the picture as far as it is drawn, for a look with WorldLook::Place or a
    // Painter. The caller puts its OpenGL state back.
    bool LightsPlace() const { return Look.Place || Painting; }
    // ... before anything see-through at all: the shadows the game paints fall on it.
    bool PaintsPlace() const { return Painting; }
    // The look is for a place that isn't there (yet): the picture stays the DS's.
    bool PlaceMissing() const { return Look.Painter && !Look.PainterWaits && !Painting; }
    void DrawPlace(const GPU3D& gpu3d, const Target& to);

private:
    static constexpr int GlowSizes = 3;
    static constexpr int GlowW = 256, GlowH = 192;   // the largest glow, then halves
    static constexpr int SoftW = 512, SoftH = 384;   // the lens's and the air's

    struct Program
    {
        GLuint Id = 0;
        GLint Values = -1, Resolution = -1, Aspect = -1, WBuffer = -1;
        GLint Unproject = -1, Pan = -1, DepthScale = -1, Camera = -1, CameraPos = -1, CameraTarget = -1;
        GLint Sun = -1, SunSheet = -1, SunFall = -1, PlaceKept = -1;
        GLint Lights = -1, LightCount = -1, Lamps = -1, LampCount = -1, PeopleMap = -1;
        GLint Views = -1, PieceCount = -1, LineCount = -1, SpeckFocus = -1;
        GLint Step = -1;                // (the blur's)
    };

    enum Stage { Picture, Glow, Blur, Place, Far, Lens, Air, Specks, Stages };
    struct Shader
    {
        std::string Source, Error;
        bool Dirty = false;             // Source is new: Programs and Error are the last one's
        Program Programs[Stages];
        unsigned Tried = 0;             // the stages built, or that didn't compile (bits)
        u32 Used = 0;                   // when it was last asked for (Uses); 0: never
        unsigned Ahead = 0;             // Prepare: the stages to build before a picture asks for them (bits)
        void Take(const std::string& glsl);
        void Freshen();                 // (the renderer's context)
        bool Build(int stage);          // false: it doesn't compile
        bool BuildAhead();              // one stage; false: there was none to build
        void Delete();
    };
    // One for each that has a shader of its own: the map, a battle's place and the Mega scene. (With one fewer, the place
    // took the room of the Mega scene's, which was compiled again in the scene.)
    static constexpr int Kept = 3;
    Shader Shaders[Kept];
    int Up = 0;                         // the one pictures go through; the others wait
    u32 Uses = 0;                       // SetShader and Prepare, counted
    int SlotFor(const std::string& glsl);   // where it is, or may go: never in the place of the one that is Up
    int Late = 0;                       // WorldStatus::Late
    static unsigned StagesOf(const WorldLook& look);
    static bool Compile(Program& p, const char* name, const std::string& vertex, const std::string& fragment);
    void Resize(int width, int height);
    void MakeGlowTargets();
    void MakeSoftTarget(GLuint& fb, GLuint& tex);
    void CopyPicture(const Target& to);
    static void BeginStages(const Target& to);
    void DrawPlaceStages(const GPU3D::Scene& scene, const Target& to);
    void DrawStage(Stage stage, GLuint fb, int width, int height, const GPU3D::Scene& scene, const Target& to, int times = 1) const;
    void DrawAir(const GPU3D::Scene& scene, const Target& to);
    void OntoPicture(const Target& to) const;
    static void ReturnState();
    void HoldViews();
    void Use(const Program& p, const GPU3D::Scene& scene, int width, int height) const;
    void UsePieces(const Program& p, const ScenePlaces& view) const;
    void DrawGlow(const GPU3D::Scene& scene, const Target& to);
    void HoldPainter();
    void PaintPlace(const GPU3D::Scene& scene, const Target& to);
    void FindSprites(const GPU3D& gpu3d);

    WorldLook Look;
    bool Drawn = false;

    GpuTextures Textures;
    SunCasters Casters;
    GLSunMap SunMap;
    GLPeopleShadows PeopleMap;
    bool SunUp = false;             // this picture has the sun's shadows
    bool RoomUp = false;            // ... or people's, away from a room's windows
    bool CastersKnow = false;       // Casters knows it
    int PaintedCount = 0, CasterCount = 0, PeopleCount = 0, DiscCount = 0;
    const GPU3D* Sent = nullptr;        // whose picture it is (Begin)
    PersonShadows PlayerShadows;
    SurfaceKinds Kinds;
    int SurfaceCount = 0;

    std::shared_ptr<PlacePainter> Painter;      // the look's, who may have things on the card
    bool Painting = false;                      // this picture's place is theirs
    Program Paste;                              // puts it on the picture
    GLint PasteTexels = -1, PasteRim = -1, PasteFade = -1;
    bool PasteTried = false;
    BattleFighters Sprites;                      // who fights in it
    Tint Tints[BattleFighters::Most] {};
    SpriteLight PlaceLight {};
    PlaceFade Fade;                             // ... and what the game's moves do to its light
    GLuint PaintedTex = 0, PaintedFB = 0;
    int PaintedW = 0, PaintedH = 0;

    GLuint SceneTex = 0, SceneFB = 0;
    int SceneW = 0, SceneH = 0;
    GLuint PiecesUBO = 0;           // the pieces in the air (uPieces)
    GLuint ViewsTex = 0;            // the places behind a room's ways out, side by side
    std::shared_ptr<const WorldLook::View> Held[WorldLook::MaxViews];   // ... what is in it
    GLuint GlowTex[GlowSizes][2] {}, GlowFB[GlowSizes][2] {};   // each size: the result and the blur's half way

    GLuint FarTex = 0, FarFB = 0, LensTex = 0, LensFB = 0, AirTex = 0, AirFB = 0;

    // The GPU's time (none on OpenGL ES, which has no timer, nor on a card without one), of a picture's two parts: the
    // place, when it is lit by itself, and the rest. A query is read when the card has it ready, never waited for; a
    // picture that finds all of them busy isn't timed.
    static constexpr int Queries = 4;
    enum { PlacePart, PicturePart, Parts };
    bool Asked = false, Timing = false, TimerChecked = false, HasTimer = false;
    GLuint Query[Queries][Parts] {};
    bool Waiting[Queries][Parts] {};    // drawn with, not read yet
    bool Timed = false;                 // this picture is
    int NextQuery = 0;
    void CheckTimer();
    void ReadTimes();
    void StartTimer(int part);
    void StopTimer(int part);
    double SumMs = 0;
    int SumFrames = 0;
    float MeanMs = -1, LastMs = -1;

    // The processor's, for the sun's shadows: every stretch of a picture's work that a CpuClock saw.
    struct CpuTime
    {
        double Picture = 0, Sum = 0, Highest = 0;   // ms: this picture's so far; of the pictures since the last mean
        int Pictures = 0;
        float Mean = -1, Most = -1;                 // of the last 60 pictures
        float Last = -1;                            // of the last one
        void EndPicture();
    } Cpu;
    class CpuClock;
};

}
#endif
