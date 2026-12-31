/*
    Duotone: the world pass's shaders as text (GPU3D_OpenGL_World_shaders.h), for the pass itself and for a
    frontend that draws the same effects on a picture of its own, with its own OpenGL. No OpenGL in here:
    it may be included next to Qt's.
*/
#pragma once

#include <string>

namespace melonDS::WorldText
{

// The vertex stage of all of them but the specks: two triangles over the picture, in `vPosition` (-1..1)
extern const char* const Vertex;
// The whole second stage of the blur, one direction at a time (`duo_step`)
extern const char* const Blur;
// ... and of a painted place put on the picture (WorldLook::Painter)
extern const char* const Paste;
// A second stage is Prelude() + the frontend's part (duo_world, duo_glow_source) + one of these, its `main`:
// the DS's picture, and the bright parts that glow
extern const char* const Picture;
extern const char* const Glow;
// ... and those a look asks for by itself (WorldLook::Place, Lens, Air), each with hooks of its own
// (GPU3D_OpenGL_World.h)
extern const char* const Place;
extern const char* const Far;
extern const char* const Lens;
extern const char* const Air;
extern const char* const Specks;
// What the frontend's part is given, with the lengths of its lists, which are WorldLook's
std::string Prelude();
// The specks' own vertex stage: `vPosition` is a corner of a speck's square, one speck an instance
std::string SpecksVertex();
// A stage as this build's OpenGL reads it: on Android as OpenGL ES's (the compiler functions of
// OpenGLSupport.h do that themselves)
std::string Ready(const std::string& stage);

}
