/*
    Duotone: the sun's shadow map (GPL-3.0, same as melonDS): how high the light is blocked over each
    spot of the map, drawn from the polygons the game sent (SunCasters.h). A stage of the world pass
    (GPU3D_OpenGL_World.h), which reads it back with `duo_sunlit`.

    The map is a sheet of ground at height 0, not a camera: a point of the world lies where its own
    shadow would fall on that sheet, x and z moved by its height times the way shadows fall. So a
    spot of the sheet is one ray of sunlight, its value is the height of the highest thing on
    that ray, and a place is in shadow when that is above it. The sheet is steady under a moving
    camera: its spots stay on the same places of the world.

    A room's windows have no one sun: the light of those in different walls falls different ways. The
    map then holds a few smaller sheets side by side, one for each way (WorldLook::Sheets), all drawn
    from the same casters, and people turn to face each light: a flat picture seen from its edge would
    throw a line.
*/
#pragma once

#ifdef OGLRENDERER_ENABLED
#include <string>

#include "GPU3D.h"
#include "OpenGLSupport.h"
#include "SunCasters.h"

// The heights in the map, -1024 to 1024 world units: this stage's GLSL and duo_sunlit's
// (GPU3D_OpenGL_World_shaders.h). Text, not a number: std::to_string writes a decimal comma under some locales.
#define DUO_SUN_HEIGHTS "1024.0"

namespace melonDS
{

class GLSunMap
{
public:
    GLSunMap() = default;
    ~GLSunMap();
    GLSunMap(const GLSunMap&) = delete;
    GLSunMap& operator=(const GLSunMap&) = delete;

    // Whether it can be drawn (built the first time, with a current context; what is bound stays
    // bound). Ask before anything counts on the map: without it the game's own shadows must stay.
    bool Ready();
    // Why it can't ("" = fine, or not asked yet).
    const std::string& Error() const { return Why; }

    // Draws the map for a picture (Ready): the sun's one sheet, under all the picture shows, or a
    // room's. The game's textures: the renderer's copies of its texture and palette memory.
    void DrawSun(const std::vector<SunCasters::Corner>& casters, const ScenePlaces& view, const float fall[2],
                 GLuint textures, GLuint palettes);
    void DrawRoom(const std::vector<SunCasters::Corner>& casters, const ScenePlaces& view,
                  const WorldLook::ShadowSheet* sheets, int count, GLuint textures, GLuint palettes);

    // What `duo_sunlit` needs: the map, and where the sun's sheet lies.
    GLuint Texture() const { return Map; }
    struct Sheet { float X = 0, Z = 0, Size = 1; };     // its north-west corner and its side, world units
    const Sheet& Where() const { return At; }

    static constexpr int MapSize = 2048;
    static constexpr int RoomCells = 2;     // a room's sheets: so many each way (DUO_ROOM_CELLS)
    static_assert(RoomCells * RoomCells >= WorldLook::MaxSheets);

private:
    void Build();
    void Start(const std::vector<SunCasters::Corner>& casters, GLuint textures, GLuint palettes);
    static Sheet Under(const ScenePlaces& view, const float fall[2]);

    bool Tried = false;
    std::string Why;
    GLuint Program = 0;
    GLint SheetAt = -1, Fall = -1, Turn = -1;
    GLuint Map = 0, Framebuffer = 0, Buffer = 0, Array = 0;
    Sheet At;
};

}
#endif
