/*
    Duotone: what the player's Pokemon wear, in the running game's save (GPL-3.0, same as melonDS;
    Duotone's docs/SAVE_BLOCK.md "Record 7"). The game makes the wardrobe, saves it and says where
    it is (IRONSAVE `wardrobe`); this reads and changes it there, so a change is kept when the player
    saves. While the game reads or writes the save's block (IRONSAVE `busy`: the last moments of a
    save, and a load) nothing is changed: an outfit written then would miss the block's checksum. The rules are the engine's (duo_outfit_find, duo_outfit_put); OutfitDraw.h draws. Emulator
    thread.
*/
#ifndef WARDROBE_H
#define WARDROBE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <optional>

#include "duo_engine.h"
#include "types.h"

namespace melonDS { class NDS; }
class OutfitDraw;

namespace Wardrobe
{
// What it wears, as it shows on the sprite it has now (`who`'s form: OutfitDraw::spriteForm). None = nothing, or no wardrobe (outfits off).
std::optional<DuoOutfit> Of(melonDS::NDS* nds, const DuoOutfitWho& who);
enum class Dressed
{
    Done,
    Busy,         // the game is at its save's block: nothing changed, ask again next frame
    Full,         // 64 are dressed already
    NoWardrobe,   // outfits off in this ROM, or no save loaded yet
    NotAnOutfit,  // a place more than 63 pixels away
};
// Dresses it in `outfit` in place of what it wore (nothing on: undressed).
[[nodiscard]] Dressed Dress(melonDS::NDS* nds, const DuoOutfitWho& who, const DuoOutfit& outfit);

// For tests: an outfit as [{slot, prop, front: [x, y, hidden], back: [...]}].
QJsonArray ToJson(const DuoOutfit& outfit);
#ifndef IRON_RELEASE
// The control port's `outfit`: {place: 0-5, worn: as ToJson, front and back may be left out}
// dresses the party's Pokemon there. "" or why not.
QString DressTest(melonDS::NDS* nds, const QJsonObject& command);
#endif
}

#endif
