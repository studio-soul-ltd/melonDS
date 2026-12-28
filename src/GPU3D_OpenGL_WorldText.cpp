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
const char* const Picture = kWorldFS;
const char* const Glow = kWorldGlowFS;

std::string Prelude()
{
    std::string all = kWorldPrelude, lengths;
    for (const auto& [name, length] : {std::pair {"VALUES", WorldLook::MaxValues}, {"LIGHTS", WorldLook::MaxLights * WorldLook::LightSize},
                                       {"LAMPS", WorldLook::MaxLamps * WorldLook::LampSize}, {"VIEWS", WorldLook::MaxViews},
                                       {"PIECES", WorldLook::MaxPieces * 2}, {"LINES", WorldLook::MaxLines * 4}})
        lengths += std::string("#define DUO_") + name + " " + std::to_string(length) + "\n";
    return all.insert(all.find('\n') + 1, lengths);     // (#version comes first)
}

std::string Ready(const std::string& stage)
{
#ifdef MELONDS_GLES
    return OpenGL::ToGLES(stage, {{"oColor", 0}});
#else
    return stage;
#endif
}

}
