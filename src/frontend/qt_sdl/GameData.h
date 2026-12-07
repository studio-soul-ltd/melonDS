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
      Name(units)      a name field (the game's text units, 0-ended) as text, with its own male /
                       female signs
*/
#ifndef GAMEDATA_H
#define GAMEDATA_H

#include <QImage>
#include <QString>
#include <string>

#include "duo_engine.h"
#include "types.h"

namespace melonDS { class NDS; }

namespace GameData
{
// The DS's main RAM as the reader's memory (0x02000000-0x023FFFFF; anything else isn't readable).
DuoGameMemory Memory(melonDS::NDS* nds);

void Open(const std::string& dir);
QString Text(int kind, int id);
inline QString SpeciesName(int id) { return Text(DUO_TEXT_SPECIES, id); }
inline QString MoveName(int id) { return Text(DUO_TEXT_MOVE, id); }
inline QString ItemName(int id) { return Text(DUO_TEXT_ITEM, id); }
inline QString AbilityName(int id) { return Text(DUO_TEXT_ABILITY, id); }
inline QString TypeName(int id) { return Text(DUO_TEXT_TYPE, id); }

QString Name(const melonDS::u16* units, int max);

// Pictures from the tables' folder (null when missing): a PC icon's first 32 x 32 frame (the
// sheet is 32 x 64), an item's bag icon, a type's icon (type_N.png).
QImage MonIcon(int species);
QImage ItemIcon(int item);
QImage TypeIcon(int type);
}

#endif
