/*
    Duotone: a place of our own round a battle (GPL-3.0, same as melonDS): the world pass (GPU3D_OpenGL_World.h) on the
    battle's 3D picture, seen through the battle's own camera, with a shader file of the place's own. Whoever draws a
    place there (MegaWorld.h, BattlePlace.h) opens it each frame and then hands the renderer its numbers (WorldLook).
    One of them at a time; IronWorld owns it. Emulator thread only.
*/
#ifndef BATTLEPASS_H
#define BATTLEPASS_H

#include <map>
#include <string>

#include "WatchedFiles.h"
#include "types.h"

namespace melonDS { class NDS; class Renderer3D; struct WorldLook; }

class BattlePass
{
public:
    // This frame's picture goes through `file` of the shaders' folder. Where the battle keeps its camera (its eye, then
    // the point it looks at: six numbers of 1/4096), or 0: no battle, or this renderer can't.
    melonDS::u32 open(melonDS::NDS* nds, const std::string& shaderDir, const std::string& file);
    void close(melonDS::NDS* nds);
    bool readable() const { return told && !shown->source.empty(); }    // the open file could be read
    // Compiles `file` for later, with the stages it will have, while another one may be open.
    void prepare(melonDS::Renderer3D& renderer, const std::string& shaderDir, const std::string& file, const melonDS::WorldLook& stages);

private:
    struct Text
    {
        WatchedFiles files;
        std::string source;     // its GLSL, "" it couldn't be read
        int checkIn = 0;
    };
    // Reads it (again) if it has changed: whether it has.
    static bool read(Text& text, const std::string& shaderDir, const std::string& file);

    std::map<std::string, Text> texts;
    const Text* shown = nullptr;            // the open file's
    melonDS::Renderer3D* told = nullptr;    // the renderer it was handed to
};

#endif
