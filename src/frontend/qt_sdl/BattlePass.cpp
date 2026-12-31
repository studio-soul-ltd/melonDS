/*
    Duotone: a place of our own round a battle (BattlePass.h).
*/
#include "BattlePass.h"

#include "DsRam.h"
#include "GPU.h"
#include "NDS.h"

using namespace melonDS;

namespace
{
constexpr u32 BattleView = 0x021F4240, ViewCamera = 0x19C, CameraPlaces = 0x18;     // Duotone's src/code/mega/scene.cpp
constexpr int CheckEvery = 30;      // frames between two looks at the files
}

bool BattlePass::read(Text& text, const std::string& shaderDir, const std::string& file)
{
    const std::string helpers = shaderDir + "/include/duo.glsl", own = shaderDir + "/" + file;
    if (!text.files.changed({helpers, own})) return false;
    std::string first, second;
    text.source.clear();
    if (WatchedFiles::Read(helpers, first) && WatchedFiles::Read(own, second)) text.source = first + "\n#line 1 1\n" + second + "\n";
    else text.files.refused();
    return true;
}

u32 BattlePass::open(NDS* nds, const std::string& shaderDir, const std::string& file)
{
    Renderer3D& renderer = nds->GPU.GetRenderer3D();
    const u32 view = renderer.HasWorldPass() && !shaderDir.empty() ? Rd32(nds, BattleView) : 0;
    const u32 camera = InMainRam(view) ? Rd32(nds, view + ViewCamera) : 0;
    if (!InMainRam(camera))
    {
        close(nds);
        return 0;
    }
    Text& text = texts[file];
    if (&text != shown) told = nullptr;
    shown = &text;
    if (!told || text.checkIn-- <= 0)
    {
        text.checkIn = CheckEvery;
        if (read(text, shaderDir, file)) told = nullptr;
    }
    if (&renderer != told)
    {
        renderer.SetWorldShader(text.source);
        told = &renderer;
    }
    return nds->GPU.GPU3D.IronBattleCameraAddr = camera + CameraPlaces;
}

void BattlePass::close(NDS* nds)
{
    if (!told) return;
    nds->GPU.GPU3D.IronBattleCameraAddr = 0;
    told = nullptr;
}

void BattlePass::prepare(Renderer3D& renderer, const std::string& shaderDir, const std::string& file, const WorldLook& stages)
{
    Text& text = texts[file];
    if (read(text, shaderDir, file) && &text == shown) told = nullptr;
    renderer.PrepareWorldShader(text.source, stages);
}
