/*
    Duotone: people's shadows on a room's floor (GPL-3.0, same as melonDS): a stage of the world pass
    (GPU3D_OpenGL_World.h), which reads them back with `duo_people_shadow`. PeopleShadows.h says which way each falls.

    A map of the floor seen from above: every person's picture laid on it from their feet on, turned to face
    the light. It is laid down many times, each a little beside the last, and the further the higher up the
    person: so a shadow is sharp at the feet and soft at the head, and reading it is one look at the map.
    The map holds how dark the shadow is and, times that, the height of the floor the person stands on: it
    lies on that floor alone, not on a table or a wall.
*/
#pragma once

#ifdef OGLRENDERER_ENABLED
#include <string>
#include <vector>

#include "GPU3D.h"
#include "OpenGLSupport.h"
#include "ScenePlaces.h"
#include "SunCasters.h"

namespace melonDS
{

class GLPeopleShadows
{
public:
    GLPeopleShadows() = default;
    ~GLPeopleShadows();
    GLPeopleShadows(const GLPeopleShadows&) = delete;
    GLPeopleShadows& operator=(const GLPeopleShadows&) = delete;

    // Whether it can be drawn (built the first time, with a current context).
    bool Ready();
    const std::string& Error() const { return Why; }    // why it can't ("" = fine, or not asked yet)

    // Draws the map round what the camera looks at. The game's textures: the renderer's copies of them.
    void Draw(const std::vector<SunCasters::Person>& people, const WorldLook::RoomShadows& room, const ScenePlaces& view,
              GLuint textures, GLuint palettes);

    GLuint Texture() const { return Map; }
    float West() const { return X; }            // the map's north-west corner, world units
    float North() const { return Z; }
    static constexpr float Size = 640;          // its side: more than a room's picture shows
    static constexpr int MapSize = 1024;

private:
    struct Corner
    {
        float X, Z;                 // on the floor
        float Soft;                 // how far beside it the others are laid, units
        float Dark, Floor;
        s16 S, T;                   // the texture's place, 1/16 texels
        u32 TexParam, TexPalette;
    };
    void Build();

    bool Tried = false;
    std::string Why;
    GLuint Program = 0;
    GLint MapAt = -1;
    GLuint Map = 0, Framebuffer = 0, Buffer = 0, Array = 0;
    float X = 0, Z = 0;
    std::vector<Corner> Corners;
};

}
#endif
