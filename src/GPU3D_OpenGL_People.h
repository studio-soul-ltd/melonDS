/*
    Duotone: people's shadows on a room's floor (GPL-3.0, same as melonDS): a stage of the world pass
    (GPU3D_OpenGL_World.h), which reads them back with `duo_people_shadow`. PeopleShadows.h says which way each falls.

    A map of the floor seen from above: every person's picture laid on it from their feet on, turned to face
    the light. It is laid down many times, each a little beside the last, and the further the higher up the
    person: so a shadow is sharp at the feet and soft at the head, and reading it is one look at the map.
    The game's own disc under them isn't drawn (SunCasters::UnderPerson), so this is all that holds them to the
    floor: near the feet it is darkest, and spread to the sides and filled up, where thin legs alone would leave a gap;
    and right under them lies a small soft shade that is there whatever the hour and wherever the windows are.
    The map holds how much of a shadow lies there (more than 1 counts as 1) and, times that, how dark it is and
    the height of the floor the person stands on: it lies on that floor alone, not on a table or a wall.
*/
#pragma once

#ifdef OGLRENDERER_ENABLED
#include <string>
#include <vector>

#include "GPU3D.h"
#include "OpenGLSupport.h"
#include "PeopleShadows.h"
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
    static constexpr int MapSize = 1024;        // ... and its pixels; the texture has two side by side: each person's main shadow, and the others

private:
    struct Corner
    {
        float X, Z;                 // on the floor
        float RightX, RightZ;       // the person's right there, as long as the shadow is soft (PersonShadow)
        float Soft;                 // how far before and behind it the others are laid, units, times that
        float Up, Dark, Floor;      // how far up the person it is; how dark, and the floor's height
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
    void Touch(const SunCasters::Person& person, std::vector<Corner>& to) const;
    void Lay(const SunCasters::Person& person, const PersonShadow& shadow, std::vector<Corner>& to) const;
    std::vector<Corner> Corners[2];     // the main shadows, the others
};

}
#endif
