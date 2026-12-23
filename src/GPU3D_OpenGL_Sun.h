/*
    Duotone: the sun's shadow map (GPL-3.0, same as melonDS): how high the light is blocked over each
    spot of the map, drawn from the polygons the game sent (SunCasters.h). A stage of the world pass
    (GPU3D_OpenGL_World.h), which reads it back with `duo_sunlit`.

    The map is a sheet of ground at height 0, not a camera: a point of the world lies where its own
    shadow would fall on that sheet, x and z moved by its height times the way shadows fall. So a
    spot of the sheet is one ray of sunlight, its value is the height of the highest thing on
    that ray, and a place is in shadow when that is above it. The sheet is steady under a moving
    camera: its spots stay on the same places of the world.
*/
#pragma once

#ifdef OGLRENDERER_ENABLED
#include "GPU3D.h"
#include "OpenGLSupport.h"
#include "SunCasters.h"

namespace melonDS
{

class GLSunMap
{
public:
    GLSunMap() = default;
    ~GLSunMap();
    GLSunMap(const GLSunMap&) = delete;
    GLSunMap& operator=(const GLSunMap&) = delete;

    // Draws the map for a picture. The game's textures: the renderer's copies of its texture and
    // palette memory. False: the shader doesn't build.
    bool Draw(const std::vector<SunCasters::Corner>& casters, const ScenePlaces& view, const float fall[2],
              GLuint textures, GLuint palettes);

    // What `duo_sunlit` needs: the map, and where it lies.
    GLuint Texture() const { return Map; }
    struct Sheet { float X = 0, Z = 0, Size = 1; };     // its north-west corner and its side, world units
    const Sheet& Where() const { return At; }

    static constexpr int MapSize = 2048;
    static constexpr float HeightRange = 1024;          // heights in it: -1024 to 1024 world units

private:
    bool Build();
    static Sheet Under(const ScenePlaces& view, const float fall[2]);

    bool Tried = false;
    GLuint Program = 0;
    GLint SheetAt = -1, Fall = -1;
    GLuint Map = 0, Framebuffer = 0, Buffer = 0, Array = 0;
    Sheet At;
};

}
#endif
