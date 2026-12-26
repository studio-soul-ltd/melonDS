/*
    Duotone: what the player's dressed Pokemon wear, on their sprites in battle (GPL-3.0, same as
    melonDS; Duotone's docs/DRESS_UP.md "In battle"). When the game's picture is complete, each of
    its Pokemon sprites that is one of the player's party (BattleSprites.h) gets its outfit
    (Wardrobe.h, OutfitDraw.h) as polygons in that same picture (OutfitPolygons.h). A foe's or a
    partner's Pokemon isn't in our wardrobe: it is shown undressed.

    There is one only while the ROM has outfits (RomBattleOutfits): a player build has none. Emulator
    thread.
*/
#ifndef BATTLEOUTFITS_H
#define BATTLEOUTFITS_H

#include <QJsonArray>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <utility>

#include "AddedPolygons.h"
#include "BattleSprites.h"
#include "OutfitDraw.h"
#include "OutfitPolygons.h"
#include "PokeSprite.h"

namespace melonDS { class NDS; }

class BattleOutfits : public melonDS::AddedPolygons
{
public:
    BattleOutfits(const melonDS::u8* rom, melonDS::u32 length);
    // Every frame, before the game runs. playerState: RouteDex::playerState.
    void frame(melonDS::NDS* nds, bool battleLoaded, melonDS::u32 playerState);

    void Collect(const melonDS::GPU3D& gpu3d) override;

    // For tests: the sprites dressed in the last picture and where each prop was put.
    QJsonArray state() const;

private:
    // a prop's picture in our texture memory, and its colours
    struct Kept { qint64 key = 0; std::vector<melonDS::u16> colours; melonDS::u32 used = 0; };
    // the sprite last seen in a texture slot
    struct Seen { int cellsFile = -1; PokeSprite::Which which; OutfitPolygons::Cells cells; };
    struct Shown { BattleSprites::Sprite sprite; PokeSprite::Which which; int flipFrame = 0; std::vector<OutfitDraw::Placed> placed; std::vector<melonDS::AddedQuad> quads; };
    static constexpr melonDS::u32 PictureSide = 64, PictureBytes = PictureSide * PictureSide, PaletteSize = 512;

    // A party Pokemon's species and trainer (tid | sid << 16).
    struct Member { int species = 0; melonDS::u32 trainer = 0; };

    void dress(const melonDS::GPU3D& gpu3d, const BattleSprites::Sprite& sprite);
    // What our party's Pokemon with this PID wears (none: nothing, or it isn't ours). Of several with it,
    // the one of the sprite's species.
    std::optional<DuoOutfit> outfitOf(melonDS::u32 pid, const PokeSprite::Which& which);
    int flipFrame(int slot);
    // The picture's place in texture memory (-1: too big, or no room).
    int keep(const QImage& picture);
    // A palette of `count` colours after the clear one (0: no room).
    melonDS::u32 addPalette(const melonDS::u16* colours, size_t count);

    melonDS::NDS* nds = nullptr;
    bool battle = false;
    melonDS::u32 playerState = 0, flipMailbox = 0;
    int flipScanWait = 0;
    PokeSprite sprites;
    OutfitDraw outfits;
    std::array<Kept, TextureBytes / PictureBytes> kept;
    std::array<Seen, 14> seen;
    std::map<std::pair<melonDS::u32, melonDS::u32>, Member> members;    // by PID and place in the party, this battle's
    OutfitPolygons::Ids ids;        // this picture's
    melonDS::u32 pictures = 0;      // the game's pictures so far (Kept::used)
    std::vector<Shown> shown;
};

// The shell's: the running ROM's BattleOutfits, which the 3D engine has too; none for a ROM without outfits.
class RomBattleOutfits
{
public:
    // Every frame, before the game runs: the ROM may be another one.
    void frame(melonDS::NDS* nds);
    BattleOutfits* get() const { return made.get(); }

private:
    const melonDS::u8* rom = nullptr;
    melonDS::u32 length = 0;
    std::shared_ptr<BattleOutfits> made;
};

#endif
