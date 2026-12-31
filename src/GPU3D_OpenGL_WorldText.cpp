/*
    Duotone: the world pass's shaders as text (GPU3D_OpenGL_WorldText.h).
*/
#include "GPU3D_OpenGL_WorldText.h"

#include <utility>

#include "GPU3D.h"
#include "GPU3D_OpenGL_World_shaders.h"
#ifdef MELONDS_GLES
#include "OpenGLSupport.h"
#endif

namespace melonDS::WorldText
{

const char* const Vertex = kWorldVS;
const char* const Blur = kWorldBlurFS;
const char* const Paste = kWorldPasteFS;
const char* const Picture = kWorldFS;
const char* const Glow = kWorldGlowFS;
const char* const Place = kWorldPlaceFS;
const char* const Far = kWorldFarFS;
const char* const Lens = kWorldLensFS;
const char* const Air = kWorldAirFS;
const char* const Specks = kWorldSpecksFS;

// `stage` with the lengths of its lists.
static std::string WithLengths(std::string stage)
{
    std::string lengths;
    for (const auto& [name, length] : {std::pair {"VALUES", WorldLook::MaxValues}, {"LIGHTS", WorldLook::MaxLights * WorldLook::LightSize},
                                       {"LAMPS", WorldLook::MaxLamps * WorldLook::LampSize}, {"VIEWS", WorldLook::MaxViews},
                                       {"PIECES", WorldLook::MaxPieces * 2}, {"LINES", WorldLook::MaxLines * 4}})
        lengths += std::string("#define DUO_") + name + " " + std::to_string(length) + "\n";
    return stage.insert(stage.find('\n') + 1, lengths);     // (#version comes first)
}

std::string Prelude() { return WithLengths(kWorldPrelude); }
std::string SpecksVertex() { return WithLengths(kWorldSpecksVS); }

std::string Ready(const std::string& stage)
{
#ifdef MELONDS_GLES
    return OpenGL::ToGLES(stage, {{"oColor", 0}});
#else
    return stage;
#endif
}

}
