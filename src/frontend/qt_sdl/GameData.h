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
      Name(raw)        the same for a name already turned into a QString unit for unit (the
                       engine's JSON: its nicknames are the raw units)
      Glyph(code)      one game text unit as we draw it: the game's own symbols (♂ ♀ … PK MN and
                       the name keyboard's 22 pictures ★ ♪ ☀ …) as Unicode look-alikes, control
                       units as nothing (card dcf0nusz: the units are also Unicode's circled
                       numbers, ⑳ for ★, so a plain QChar showed a circled number or a box). The
                       names and the text decoders that are drawn use it; text only matched
                       against words (the battle's message for "sent out", the engine's nicknames)
                       stays raw on both sides
      GlyphCode(c)     the other way: a look-alike (or a PC keyboard's character) -> the game's unit
      Plain(units)     a game text (a battle message, a STRBUF, a line of a text file) as plain text:
                       the one decoder of the game's text (newlines, control codes, Glyph)
      TextFile(narc, file)  a ROM text file's lines (a/0/0/2 system text, a/0/0/3 story text),
                       decrypted, as units: each screen turns them into text with Plain
*/
#ifndef GAMEDATA_H
#define GAMEDATA_H

#include <QImage>
#include <QString>
#include <functional>
#include <optional>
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
// The Gym badges of the save in play (playerState: PartyInPlay's, RouteDex::playerState); none: no save there
std::optional<int> Badges(melonDS::NDS* nds, melonDS::u32 playerState);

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
// a move's name, else "Move 488" (no name in the data)
inline QString MoveNamed(int id)
{
    const QString name = MoveName(id);
    return name.isEmpty() ? QString("Move %1").arg(id) : name;
}
inline QString ItemName(int id) { return Text(DUO_TEXT_ITEM, id); }
inline QString AbilityName(int id) { return Text(DUO_TEXT_ABILITY, id); }
inline QString TypeName(int id) { return Text(DUO_TEXT_TYPE, id); }

// The level cap now, for every screen that shows it (Duotone card zds40j8i): the game's
// IronLevelCap() once published (`gameCap` > 0: GameFacts::levelCap; 100 = none, the new-game
// setting off or the Champion beaten), else the L line for `badges` badges (battle_data.tsv through
// the game data reader; 0 = unknown). `leader`: the trainer that L line names (0 = none).
inline int LevelCapNow(int gameCap, int badges, uint32_t* leader = nullptr)
{
    if (leader) *leader = 0;
    const int line = badges < 0 || badges > 255 ? 0 : duo_data_level_cap(melonDS::u8(badges), leader);
    return gameCap > 0 ? gameCap : line;
}

// The game's limits (battle_data.tsv's H line, Duotone's src/species.json `count` and the last
// move data entry, a/0/2/1), with the counts before the H line when the tables don't say them.
inline int SpeciesCount()
{
    const uint32_t n = duo_data_species_count();
    return n ? int(n) : 721;
}
inline int LastMove()
{
    const uint32_t n = duo_data_last_move();
    return n ? int(n) : 621;
}

QString Name(const melonDS::u16* units, int max);
QString Name(const QString& raw);

// A game text's units as plain text. 0xFFFF ends it; 0xFFFE = `newline`; 0xF000 tag count
// params... = a control code: `code(tag, params, count)`'s text (none given: dropped); one whose
// tag or count is cut off at `len` is dropped whole (the game still writing it), one whose params
// are cut off still reaches `code`, its count clamped to the units left; the same with its 0xF000
// lost (tags 0xBD00-0xBEFF / 0xFF00 then a count <= 8: "But it failed!" = F000 BE09 0001 003C ...)
// dropped too; every other unit through Glyph. `shown`: the units printed so far (the text
// speed; -1 all).
using TextCode = std::function<QString(melonDS::u16 tag, const melonDS::u16* params, int count)>;
QString Plain(const melonDS::u16* units, int len, QChar newline = '\n', int shown = -1, const TextCode& code = {});
inline QString Plain(const std::vector<melonDS::u16>& units, QChar newline = '\n', const TextCode& code = {})
{
    return Plain(units.data(), int(units.size()), newline, -1, code);
}
// A ROM text file's lines (member `file` of the text NARC at `narc`, `narcLen` bytes), decrypted
// (Duotone's tools/data/text.py: per line an XOR key, 0x7C89 + line * 0x2983, turned left by 3
// after each unit), each up to its 0xFFFF; empty if the file isn't one
std::vector<std::vector<melonDS::u16>> TextFile(const melonDS::u8* narc, melonDS::u32 narcLen, int file);
// ... each line through Plain (codes dropped, 0xFFFE = `newline`)
std::vector<QString> TextLines(const melonDS::u8* narc, melonDS::u32 narcLen, int file, QChar newline = '\n');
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
// A change to a Pokemon's record written wherever the game keeps it: the record's first
// BoxRecordSize bytes (PID, flags, checksum, the blocks) read at `at` (main RAM), refused unless
// its PID is still `pid` (the game moved on to another Pokemon); `change(old, neu)` changes `neu`, a
// copy of `old` (duo_record_*: decrypt, change, encrypt again; false = nothing to write); then every
// 4-aligned copy of the old bytes in main RAM (the party, the battle's, the save data's buffer) is
// replaced. Returns the copies written (0 = none). Emulator thread. (The summary card's swaps and
// markings, AffixScreens; the Moves page's swaps, MovesPage.)
constexpr melonDS::u32 BoxRecordSize = 136;
int RewriteRecord(melonDS::NDS* nds, melonDS::u32 at, melonDS::u32 pid,
                  const std::function<bool(const melonDS::u8* old, melonDS::u8* neu)>& change);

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
// One of the game's system text files (a/0/0/2) from the ROM that `sprites` reads, its lines trimmed; what each
// ability does, a line each
std::vector<QString> SystemText(const PokeSprite& sprites, int file);
std::vector<QString> AbilityWords(const PokeSprite& sprites);

// Pictures from the tables' folder (null when missing): a PC icon's first 32 x 32 frame (the
// sheet is 32 x 64), an item's bag icon, a type's icon (type_N.png).
QImage MonIcon(int species);
QImage ItemIcon(int item);
QImage BallIcon(int ball);                       // ... of the ball a Pokemon is in (its record's number for it)
QImage TypeIcon(int type);
QImage MonIconSheet(int species);                // both frames of the PC icon (32 x 64: the game's animation)
int EggIcon(int species);                       // the number of an Egg's own PC icon for the two above (Manaphy's has one of its own); 0 = not known
QImage CategoryIcon(const QString& category);   // "status" / "physical" / "special" (type_icons/category_*.png)
}

#endif
