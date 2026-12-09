/*
    Duotone: the app's side of the game data reader (GPL-3.0, same as melonDS). Duotone's
    docs/GAME_DATA_READER.md; the reader itself is Rust (Duotone's engine/reader, C interface
    engine/capi/include/duo_engine.h: duo_reader_*, duo_data_*).

    Every screen reads the game's Pokemon and battle_data.tsv's names through this; none keeps a
    decoder, a parser or a copy of the names of its own.

      Memory(nds)      the reader's "read the game's memory" over the DS's main RAM (emulator
                       thread only: the menu-screen rule; memory is read only during a call)
      Open(dir)        the tables of a folder (build/: battle_data.tsv, icons/, item_icons/,
                       type_icons/), loaded once for every screen; the reader re-reads a changed
                       battle_data.tsv in the background and swaps it in only if it reads whole
      Text(kind, id)   a name or text (DUO_TEXT_*); SpeciesName / MoveName / ... for the common ones
      MonIcon / ItemIcon / TypeIcon   the one icon cache for every screen: emptied when the reader
                       says the tables or an icon folder changed (duo_data_generation)
      Name(units)      a name field (the game's text units, 0-ended) as text: every name a screen
                       shows (a Pokemon's, a trainer's, a box's) goes through it
      Glyph(code)      one game text unit as we draw it: the game's own symbols (♂ ♀ … PK MN and
                       the name keyboard's 22 pictures ★ ♪ ☀ …) as Unicode look-alikes, control
                       units as nothing; every decoder of the game's text uses it (card dcf0nusz:
                       the units are also Unicode's circled numbers, ⑳ for ★, so a plain QChar
                       showed a circled number or a box)
      GlyphCode(c)     the other way: a look-alike (or a PC keyboard's character) -> the game's unit
*/
#ifndef GAMEDATA_H
#define GAMEDATA_H

#include <QImage>
#include <QString>
#include <string>
#include <vector>

#include "duo_engine.h"
#include "types.h"

namespace melonDS { class NDS; }
class PokeSprite;

namespace GameData
{
// The DS's main RAM as the reader's memory (0x02000000-0x023FFFFF; anything else isn't readable).
DuoGameMemory Memory(melonDS::NDS* nds);

void Open(const std::string& dir);
QString Text(int kind, int id);
inline QString SpeciesName(int id) { return Text(DUO_TEXT_SPECIES, id); }
// a species' name, else its number ("#650": no name in the data)
inline QString SpeciesNamed(int id)
{
    const QString name = SpeciesName(id);
    return name.isEmpty() ? QString("#%1").arg(id) : name;
}
inline QString MoveName(int id) { return Text(DUO_TEXT_MOVE, id); }
inline QString ItemName(int id) { return Text(DUO_TEXT_ITEM, id); }
inline QString AbilityName(int id) { return Text(DUO_TEXT_ABILITY, id); }
inline QString TypeName(int id) { return Text(DUO_TEXT_TYPE, id); }

QString Name(const melonDS::u16* units, int max);
QString Glyph(char16_t code);
char16_t GlyphCode(char32_t c);   // 0 = no game unit for it

// One Pokemon record copied out of memory (220 bytes, or a box's 136) decoded by the reader;
// false = an empty slot or not a record (doesn't decrypt).
bool Decode(const melonDS::u8* bytes, DuoMon& out, size_t len = 220);
// The record at `addr` in main RAM decoded: the party's 220 bytes, or a box's 136 (partyForm
// false: level and stats worked out from the tables); false = not readable or not a Pokemon.
// Emulator thread.
bool Record(melonDS::NDS* nds, melonDS::u32 addr, DuoMon& out, bool partyForm = true);
// A signed byte of the C interface (DuoMon::veteran_type, DuoMoveFacts::priority) as a number.
inline int Signed(int8_t v) { return v < 0 ? -int(uint8_t(-v)) : int(uint8_t(v)); }
// Its nickname as the game's units (up to 10, 0-ended in out[11]); false = not nicknamed.
bool Nickname(const DuoMon& m, melonDS::u16 out[11]);
// The party at `addr` in main RAM (u32 capacity 6, u32 count, 220-byte records) decoded: a slot
// that doesn't decode is an empty DuoMon (species 0); empty = not a party. Emulator thread.
std::vector<DuoMon> Party(melonDS::NDS* nds, melonDS::u32 addr);
// Every copy of the player's party in main RAM, as offsets into it (u32 capacity 6, u32 count
// 1-6, then records that all decode): the battle's, the field's, the save's.
std::vector<melonDS::u32> FindParties(const melonDS::NDS* nds);

// A move's facts with its words (M lines); false when the tables don't have it.
struct MoveInfo
{
    QString name, category, target, description;   // category "status" / "physical" / "special"
    int type = 0, power = 0, accuracy = 0, pp = 0, priority = 0;   // accuracy 101 = never misses
};
bool Move(int id, MoveInfo& out);

// A list's numbers (DUO_LIST_*: duo_data_list), e.g. a zone's trainer ids.
std::vector<int32_t> List(int list, int key = 0);
// The forms' and the Egg's battle sprite entries (X lines: DUO_LIST_SPRITES) into a PokeSprite.
void SpriteForms(PokeSprite& sprites);

// Pictures from the tables' folder (null when missing): a PC icon's first 32 x 32 frame (the
// sheet is 32 x 64), an item's bag icon, a type's icon (type_N.png).
QImage MonIcon(int species);
QImage ItemIcon(int item);
QImage TypeIcon(int type);
QImage MonIconSheet(int species);                // both frames of the PC icon (32 x 64: the game's animation)
QImage CategoryIcon(const QString& category);   // "status" / "physical" / "special" (type_icons/category_*.png)
}

#endif
