/*
    Duotone: the affixes' auras and entrances in the game's 3D picture (GPL-3.0, same as melonDS;
    Duotone's docs/BATTLE_ENGINE.md "Affix effects"). Each battle sprite that shows something now
    (AffixStage.h) gets a picture behind it, what goes on round it, and one in front of it, what
    changes its own pixels (AffixGlow.h), as polygons of that same picture: so the field, the other
    Pokemon and the camera treat them as they do the sprite. Emulator thread.
*/
#ifndef BATTLEAFFIXES_H
#define BATTLEAFFIXES_H

#include <deque>
#include <map>
#include <vector>

#include <QJsonArray>

#include "AffixGlow.h"
#include "AffixStage.h"
#include "BattleSprites.h"
#include "PictureSheet.h"
#include "SpriteShape.h"

namespace melonDS { class GPU; }

class BattleAffixes
{
public:
    explicit BattleAffixes(const AffixStage& s) : stage(s) {}
    // Into `picture`: its Quads, texture slot 2, palettes and IDs.
    void collect(const melonDS::GPU& gpu, const std::vector<BattleSprites::Sprite>& onScreen, melonDS::AddedPolygons& picture, SpritePolygons::Ids& ids);
    void clear() { trails.clear(); }
    // For tests: what the last picture has.
    QJsonArray state() const;

private:
    struct Shown { int position = 0, species = 0, affix = 0, tier = 0, around = 0, on = 0, leftOut = 0; double ms = 0; };
    // A picture to send: its polygon, all but where on the texture it stands.
    struct Piece { const AffixGlow::Picture* picture; melonDS::AddedQuad quad; size_t shown; int Shown::*size; };
    void send(melonDS::AddedPolygons& picture);

    const AffixStage& stage;
    std::map<int, AffixGlow::Trail> trails;     // by position
    SpriteShape shape;
    std::deque<AffixGlow::Picture> pictures;    // (kept from frame to frame: each is large)
    std::vector<Piece> pieces;
    std::vector<Shown> shown;
};

#endif
