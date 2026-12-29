/*
    Duotone: what the player's dressed Pokemon wear, on their sprites in battle (GPL-3.0, same as
    melonDS; Duotone's docs/DRESS_UP.md "In battle"). When the game's picture is complete, each of
    its Pokemon sprites that is one of the player's party (BattleSprites.h) gets its outfit
    (Wardrobe.h, OutfitDraw.h) as polygons in that same picture (OutfitPolygons.h), and so does one of
    the co-op friend's party, beside us or against us (OutfitCoop.h). Any other foe's is undressed.

    One of the things a BattlePicture (BattlePicture.h) puts into the picture; there is one only while
    the ROM has outfits: a player build has none. Emulator thread.
*/
#ifndef BATTLEOUTFITS_H
#define BATTLEOUTFITS_H

#include <QJsonArray>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "AddedPolygons.h"
#include "BattleSprites.h"
#include "OutfitDraw.h"
#include "OutfitPolygons.h"
#include "PokeSprite.h"
#include "SpriteMosaic.h"
#include "Wardrobe.h"

namespace melonDS { class NDS; }

class BattleOutfits
{
public:
    // Null: this ROM has no outfits.
    static std::unique_ptr<BattleOutfits> Of(const melonDS::u8* rom, melonDS::u32 length);
    BattleOutfits(const melonDS::u8* rom, melonDS::u32 length);
    using SharedWardrobe = std::shared_ptr<const Wardrobe::Bytes>;
    // Whose Pokemon are dressed, and what the friend's wear (null: nothing, or no friend here).
    struct Whose { bool ours = true, friends = true; SharedWardrobe theirs; };
    // The player's choice (Duotone.Outfits; Options, Game "Outfits"), in the order the page has them.
    enum class Choice { Everyones, OnlyMine, None, Count };
    static Whose Chosen(Choice choice, const SharedWardrobe& friends);

    // Every frame, before the game runs. playerState: RouteDex::playerState.
    void frame(melonDS::NDS* nds, bool battleLoaded, melonDS::u32 playerState, const Whose& whose);

    // The outfits of these sprites, into `picture` (its Quads, texture slot 3, palettes and IDs).
    void collect(const melonDS::GPU3D& gpu3d, const std::vector<BattleSprites::Sprite>& onScreen,
                 melonDS::AddedPolygons& picture, OutfitPolygons::Ids& ids);

    // The picture is drawn now: the props of a sprite the game has in blocks (SpriteMosaic.h) get them too.
    // Whether any prop's picture changed.
    bool repaint(const melonDS::GPU& gpu, melonDS::AddedPolygons& picture);

    // For tests: the sprites dressed in the last picture and where each prop was put.
    QJsonArray state() const;

private:
    // A prop's picture in our texture memory: whose it is (a sprite's slot while the sprite changes, as its
    // blocks are its own; else Anyones), its pixels as numbers of its colours (0: clear, 1: the first), and
    // the side of the blocks it is in.
    static constexpr int Anyones = -1;
    struct Kept
    {
        qint64 key = 0;
        int owner = Anyones, width = 0, height = 0, blocks = 1;
        std::vector<melonDS::u8> pixels;
        std::vector<melonDS::u16> colours;
        melonDS::u32 used = 0;
    };
    // the sprite last seen in a texture slot
    struct Seen { int cellsFile = -1; PokeSprite::Which which; OutfitPolygons::Cells cells; };
    struct Shown
    {
        BattleSprites::Sprite sprite;
        PokeSprite::Which which;
        int flipFrame = 0, owner = Anyones, blocks = 1;     // (owner: of its props' pictures, Kept)
        std::vector<SpriteMosaic::Piece> pieces;
        std::vector<OutfitDraw::Placed> placed;
        std::vector<melonDS::AddedQuad> quads;
    };
    using Slot = melonDS::AddedPolygons::TextureSlot;
    static constexpr melonDS::u32 PictureSide = 64, PictureBytes = PictureSide * PictureSide;

    // A party Pokemon's species and trainer (tid | sid << 16).
    struct Member { int species = 0; melonDS::u32 trainer = 0; };
    // Our party's Pokemon with a PID: any at all, and the one that wears (null: it can't be read this frame).
    struct Ours { bool any = false; const Member* wearer = nullptr; };

    void dress(const melonDS::GPU3D& gpu3d, const BattleSprites::Sprite& sprite, melonDS::AddedPolygons& to, OutfitPolygons::Ids& ids);
    // What the Pokemon with this PID wears: ours or the friend's (none: nothing, or it is neither's).
    std::optional<DuoOutfit> outfitOf(melonDS::u32 pid, const PokeSprite::Which& which);
    // Our party's Pokemon with this PID; of several, the one of the sprite's species.
    Ours ourMember(melonDS::u32 pid, int species);
    int flipFrame(int slot);
    // The picture's place in texture memory (-1: too big, or no room).
    int keep(const QImage& picture, int owner, Slot& to);
    // Writes the kept picture into texture memory, in blocks of this side.
    void paint(size_t at, int blocks, Slot& to);

    melonDS::NDS* nds = nullptr;
    bool battle = false;
    melonDS::u32 playerState = 0, flipMailbox = 0;
    Whose whose;
    int flipScanWait = 0;
    PokeSprite sprites;
    OutfitDraw outfits;
    std::array<Kept, melonDS::AddedPolygons::SlotBytes / PictureBytes> kept;
    std::array<Seen, 14> seen;
    std::map<std::pair<melonDS::u32, melonDS::u32>, Member> members;    // by PID and place in the party, this battle's
    melonDS::u32 pictures = 0;      // the game's pictures so far (Kept::used)
    std::vector<Shown> shown;
};

#endif
