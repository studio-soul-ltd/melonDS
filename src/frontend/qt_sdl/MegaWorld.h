/*
    Duotone: the light of the place where a Pokemon Mega Evolves (GPL-3.0, same as melonDS): the world pass
    (GPU3D_OpenGL_World.h) with a shader of its own, Duotone's shaders/mega_world.glsl, on the battle's 3D picture, from
    the camera's turn until it is back. Off in every other picture. Duotone's docs/MEGA_SCENE.md.
    Emulator thread only.
*/
#ifndef MEGAWORLD_H
#define MEGAWORLD_H

#include <string>

#include "WatchedFiles.h"
#include "types.h"

namespace melonDS { class NDS; class Renderer3D; }

class MegaWorld
{
public:
    // Where the scene stands: the game's MegaPart, its frames, and the glow's clock (MegaCutIn.cpp GlowClock)
    struct Moment { int part = 0, frame = 0; float clock = 0; };
    void tell(const Moment& m) { at = m; }
    // One emulated frame. True: the pass is the scene's.
    bool frame(melonDS::NDS* nds, const std::string& shaderDir);

    int look = 0;           // 0 none; 1 dark rims; 2 and light from the scene; 3 and a lens
    bool moves = false;     // the camera pushes in, drifts and shakes

private:
    void moveCamera(melonDS::NDS* nds, melonDS::u32 camera);

    Moment at;
    WatchedFiles files;
    std::string source;
    melonDS::Renderer3D* told = nullptr;
    bool on = false;
    int frames = 0;         // since the scene's place came up
    melonDS::s32 stood[6] {}, wrote[6] {};      // the camera as the game set it, and as we left it: eye, target
};

#endif
