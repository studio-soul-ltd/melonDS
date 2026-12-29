/*
    Duotone: what we add to the game's 3D picture of a battle (GPL-3.0, same as melonDS). BattlePicture.h.
*/
#include "BattlePicture.h"

#include "NDS.h"
#include "NDSCart.h"

using namespace melonDS;

void BattlePicture::frame(NDS* running, bool battleLoaded, u32 playerState, const BattleOutfits::Whose& whose)
{
    nds = running;
    if (nds->GPU.GPU3D.IronAddedNext.get() != this) nds->GPU.GPU3D.IronAddedNext = shared_from_this();
    auto* cart = nds->NDSCartSlot.GetCart();
    const u8* now = cart ? cart->GetROM() : nullptr;
    const u32 nowLength = cart ? cart->GetROMLength() : 0;
    if (now != rom || nowLength != length)
    {
        rom = now;
        length = nowLength;
        outfits = BattleOutfits::Of(rom, length);
    }
    if (battle && !battleLoaded) affixes.clear();
    battle = battleLoaded;
    if (outfits) outfits->frame(nds, battleLoaded, playerState, whose);
}

void BattlePicture::Collect(const GPU3D& gpu3d)
{
    Quads.clear();
    for (TextureSlot& slot : Textures) slot.Used = 0;
    PaletteUsed = 0;
    if (!battle) return;
    const std::vector<BattleSprites::Sprite> onScreen = BattleSprites::Read(nds);
    SpritePolygons::Ids ids;
    if (outfits) outfits->collect(gpu3d, onScreen, *this, ids);
    affixes.collect(nds->GPU, onScreen, *this, ids);
}

bool BattlePicture::Repaint(const GPU& gpu)
{
    return InPicture() && outfits && outfits->repaint(gpu, *this);
}
