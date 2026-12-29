/*
    Duotone: the light of the place where a Pokemon Mega Evolves (GPL-3.0, same as melonDS): the world pass
    (GPU3D_OpenGL_World.h) with a shader of its own, Duotone's shaders/mega_world.glsl, on the battle's 3D picture, from
    the camera's turn until it is back. Off in every other picture. Duotone's docs/MEGA_SCENE.md.
    Emulator thread only.
*/
#ifndef MEGAWORLD_H
#define MEGAWORLD_H

#include <string>

#include "MegaSceneLevel.h"
#include "WatchedFiles.h"
#include "types.h"

namespace melonDS { class NDS; class Renderer3D; struct WorldLook; }

class MegaWorld
{
public:
    // Where the scene stands: the game's MegaPart, its frames, the glow's clock (MegaCutIn.cpp GlowClock; NoGlow once the
    // sign is out), the player's choice, and the IRONMEGA mailbox
    struct Moment { int part = 0, frame = 0; float clock = 0; MegaSceneLevel::Level level = MegaSceneLevel::Off; melonDS::u32 box = 0; };
    void tell(const Moment& m) { at = m; }
    // One emulated frame. True: the pass is the scene's.
    bool frame(melonDS::NDS* nds, const std::string& shaderDir);

    // mega_world.glsl's look
    enum Look { None, DarkRims, Lit, Lens };
    int asked = -1;             // a look for tests, whatever the settings say; -1 theirs
    int look() const { return on ? shown : None; }

private:
    int wantedLook() const;
    void moveCamera(melonDS::NDS* nds, melonDS::u32 camera, bool moves);
    void addDust(melonDS::WorldLook& light, const float* stands, float lamp) const;

    Moment at;
    WatchedFiles files;
    std::string source;
    melonDS::Renderer3D* told = nullptr;
    bool on = false;
    int shown = None;
    float clock = 0;        // the scene's own: the light stays while the camera goes back
    int frames = 0;         // since the scene's place came up
    melonDS::s32 stood[6] {}, wrote[6] {};      // the camera as the game set it, and as we left it: eye, target
};

#endif
