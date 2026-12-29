/*
    Duotone: what we add to the game's 3D picture of a battle (GPL-3.0, same as melonDS): the clothes of
    the dressed Pokemon (BattleOutfits.h) and the affixes' effects (BattleAffixes.h). The 3D engine has
    one place for polygons of ours (AddedPolygons.h): this is what stands in it, and shares its room
    between the two. Emulator thread.
*/
#ifndef BATTLEPICTURE_H
#define BATTLEPICTURE_H

#include <memory>

#include "AddedPolygons.h"
#include "BattleAffixes.h"
#include "BattleOutfits.h"

namespace melonDS { class NDS; }

class BattlePicture : public melonDS::AddedPolygons, public std::enable_shared_from_this<BattlePicture>
{
public:
    explicit BattlePicture(const AffixStage& stage) : affixes(stage) {}
    // Every frame, before the game runs: the ROM may be another one, and so may the NDS. playerState: RouteDex::playerState.
    void frame(melonDS::NDS* nds, bool battleLoaded, melonDS::u32 playerState, const BattleOutfits::Whose& whose);
    // This ROM has outfits (from its first frame here).
    bool hasOutfits() const { return outfits != nullptr; }
    void Collect(const melonDS::GPU3D& gpu3d) override;
    bool Repaint(const melonDS::GPU& gpu) override;

    // For tests: the sprites dressed in the last picture, and those with an effect.
    QJsonArray outfitsState() const { return outfits ? outfits->state() : QJsonArray(); }
    QJsonArray affixesState() const { return affixes.state(); }

private:
    melonDS::NDS* nds = nullptr;
    const melonDS::u8* rom = nullptr;
    melonDS::u32 length = 0;
    bool battle = false;
    std::unique_ptr<BattleOutfits> outfits;     // none for a ROM without any
    BattleAffixes affixes;
};

#endif
