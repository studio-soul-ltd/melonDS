/*
    Duotone: the affixes' auras and entrances in the game's 3D picture (GPL-3.0, same as melonDS;
    Duotone's docs/BATTLE_ENGINE.md "Affix effects"). Each battle sprite that shows something now
    (AffixStage.h) gets a picture behind it, what goes on round it, and one in front of it, what
    changes its own pixels (AffixGlow.h), as polygons of that same picture: so the field, the other
    Pokemon and the camera treat them as they do the sprite. Emulator thread.
*/
#ifndef BATTLEAFFIXES_H
#define BATTLEAFFIXES_H

#include <map>
#include <vector>

#include <QJsonArray>

#include "AffixGlow.h"
#include "AffixStage.h"
#include "BattleSprites.h"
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
    // The slot is one picture of these many pixels; the effects' pictures stand on it in rows.
    static constexpr int SheetWide = 512, SheetHigh = 256;
    struct Rows { int x = 0, y = 0, high = 0, leftOut = 0; };    // leftOut: pictures it had no room for
    bool put(const AffixGlow::Picture& picture, const SpriteShape::Box& pixels, melonDS::AddedPolygons::TextureSlot& to, Rows& rows, int at[2]) const;

    struct Shown { int position = 0, species = 0, affix = 0, tier = 0, around = 0, on = 0, leftOut = 0; double ms = 0; };
    const AffixStage& stage;
    std::map<int, AffixGlow::Trail> trails;     // by position
    SpriteShape shape;
    AffixGlow::Picture around, on;
    std::vector<Shown> shown;
};

#endif
