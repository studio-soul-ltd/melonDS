/*
    Duotone: what the player's Pokemon wear and the props the player owns, in the running game's save
    (GPL-3.0, same as melonDS; Duotone's docs/SAVE_BLOCK.md "Record 7"). The game makes the wardrobe,
    saves it and says where it is (IRONSAVE `wardrobe`); this reads and changes it there, so a change is
    kept when the player saves. While the game reads or writes the save's block (IRONSAVE `busy`: the
    last moments of a save, and a load) nothing is changed: an outfit written then would miss the
    block's checksum. The rules are the engine's (duo_outfit_*, duo_dressing_*); DressingRoom.h is for
    the player, OutfitDraw.h draws. Emulator thread.
*/
#ifndef WARDROBE_H
#define WARDROBE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <array>
#include <functional>
#include <optional>
#include <set>
#include <vector>

#include "IRONSAVE_reader.h"
#include "duo_engine.h"
#include "types.h"

namespace melonDS { class NDS; }
class OutfitDraw;

namespace Wardrobe
{
// The record's bytes, what the engine's functions take.
using Bytes = std::array<melonDS::u8, IronMailbox::Save::WardrobeRecord::Size>;
// As they are now. None = no wardrobe: outfits off in this ROM, an older one's record, or no save loaded yet.
std::optional<Bytes> Read(melonDS::NDS* nds);
// The game is at its save's block: nothing can be changed now, ask again next frame.
bool Busy(melonDS::NDS* nds);
// The kept looks of these Pokemon (by PID), one OutfitEntry after another, as they are kept.
std::vector<melonDS::u8> EntriesOf(const Bytes& wardrobe, const std::set<melonDS::u32>& pids);
// `change` made to them, in the game's memory. False = nothing written: Busy, or no wardrobe.
[[nodiscard]] bool Edit(melonDS::NDS* nds, const std::function<void(Bytes&)>& change);
// A Pokemon as the wardrobe knows it, on the sprite it has now (`form`: OutfitDraw::spriteForm).
DuoOutfitWho Who(const DuoMon& mon, int form);

// What it wears, as it shows on the sprite it has now (`who`'s form: OutfitDraw::spriteForm). None = nothing, or no wardrobe (outfits off).
std::optional<DuoOutfit> Of(melonDS::NDS* nds, const DuoOutfitWho& who);
// The same in another wardrobe, a friend's (OutfitCoop.h), of the Pokemon with this PID, whoever its trainer is.
std::optional<DuoOutfit> OfFriend(const Bytes& wardrobe, melonDS::u32 pid, int species, int form);
enum class Dressed
{
    Done,
    Busy,         // the game is at its save's block: nothing changed, ask again next frame
    Full,         // 64 looks are kept already
    NoWardrobe,   // outfits off in this ROM, or no save loaded yet
    NotAnOutfit,  // a place more than 31 pixels away, or more than 3 steps of tilt
};
// Its everyday look becomes `outfit` (nothing on: undressed), whatever the player owns: for tests, and
// for an outfit that comes from elsewhere. The player's changes go through DressingRoom.
[[nodiscard]] Dressed Dress(melonDS::NDS* nds, const DuoOutfitWho& who, const DuoOutfit& outfit);

// For tests: an outfit as [{slot, prop, front: [x, y, hidden, tilt], back: [...]}].
QJsonArray ToJson(const DuoOutfit& outfit);
#ifndef IRON_RELEASE
// The control port's `outfit`: {place: 0-5, worn: as ToJson, front and back may be left out}
// dresses the party's Pokemon there, and gives the player the props that takes. "" or why not.
QString DressTest(melonDS::NDS* nds, const QJsonObject& command);
// The control port's `props_give`: {prop, count}. "" or why not.
QString GiveTest(melonDS::NDS* nds, const QJsonObject& command);
#endif
}

#endif
