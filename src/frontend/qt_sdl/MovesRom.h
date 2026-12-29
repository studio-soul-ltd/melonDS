/*
    Duotone: what the Moves screen's parts know about a Pokemon's moves (GPL-3.0, same as melonDS).
    Duotone's docs/MOVES_SCREEN.md "The app".

    Shared by the offer's mailbox link (MoveOfferLink.h), the offer's card (MoveOfferScreen.h) and
    the anytime page (MovesPage.h): one copy of the running ROM's files and one way to read a party
    record.
      - The ROM's files, read in place from the running cart (PokeSprite::RomFile): a/0/1/6 (the
        Pokemon's data), a/0/1/8 (level-up moves), a/0/1/9 (evolutions) for "Can learn"
        (duo_learnable), a/0/2/1 (36 bytes a move: +5 its PP) for full PP.
      - A party record (220 bytes in main RAM) as a MovesMon: species, level, name, the four moves
        with their PP and max PP (PP Ups counted). The same 220 bytes serve a Pokemon stored in
        the Pocket Dimension (MovesPage reads them from the PC page's member hex).
      - newMoves: the level-up moves a Pokemon passed (above one level, up to another) and doesn't
        know, lowest first: the Pocket's "!" badge and its card's "New move" button.

    Threads: load() and readMon() on the emulator thread; the rest from any thread holding the
    shell's lock.
*/
#ifndef MOVESROM_H
#define MOVESROM_H

#include <QString>
#include <vector>

#include "duo_engine.h"
#include "types.h"

namespace melonDS { class NDS; }

// one move the Pokemon knows: id, PP now, max PP (PP Ups counted)
struct MoveKnown { int move = 0, pp = 0, maxPp = 0; };

// the Pokemon a screen is about
struct MovesMon
{
    bool valid = false;
    melonDS::u32 record = 0, pid = 0;   // its party record (main RAM), its PID (the record is still it)
    int slot = 0, species = 0, form = 0, level = 0;
    QString name;
    MoveKnown known[4];
    DuoMon whole{};                     // all of its record
    int taught = 0;                     // the move Mew taught it, known now or not (0 none)
    bool knows(int move) const { for (const MoveKnown& k : known) if (k.move == move) return true; return false; }
};

// one "Can learn" row (duo_learnable): the move, the level (0 = on evolving), the earlier evolution
// it comes from (0 its own)
struct MoveRow
{
    // levels of rows that are not in its list
    static constexpr int Asked = -1, ByMew = -2;   // asked for; "Taught by Mew" gave it
    int move = 0, level = 0, from = 0;
    QString whenWords() const;   // "Lv. 9", "Tepig Lv. 15", "On evolving", "Taught by Mew", "New"
};

class MovesRom
{
public:
    static constexpr int RecordSize = 220;   // a party record
    static bool InRAM(melonDS::u32 a) { return a >= 0x02000000 && a < 0x02400000; }
    // the party in main RAM: its first record is +8 (0 none found)
    static melonDS::u32 FindParty(melonDS::NDS* nds);
    static melonDS::u32 PartyRecord(melonDS::u32 party, int slot) { return party + 8 + melonDS::u32(RecordSize) * melonDS::u32(slot); }

    // Emulator thread, every frame: the running cart's files (looked up again only when the cart changes)
    void load(melonDS::NDS* nds);
    void cartGoes() { *this = MovesRom(); }   // ... and nothing of them is read again
    const melonDS::u8* file() const { return rom; }   // the running ROM itself (null: none), for a Pokemon's picture
    melonDS::u32 fileLen() const { return romLen; }
    // a move's PP from the ROM's move data (GameData's battle_data.tsv when unknown; 0 = unknown)
    int basePp(int move) const;
    // the record at `record` (party place `slot`); false = not a Pokemon (an egg, no record)
    bool readMon(melonDS::NDS* nds, melonDS::u32 record, int slot, MovesMon& m) const;
    // a record held outside main RAM (a stored Pokemon's 136 bytes, or a party record's 220); false
    // as readMon. Only the Pokemon's own fields are set: who holds it is the caller's.
    bool readBytes(const melonDS::u8* bytes, size_t len, MovesMon& m) const;
    // "Can learn" for `m`, newest first, at most `max` rows; before them the move asked for (`pick`,
    // 0 none), then the one Mew taught it: known or not, so it can always be put back
    std::vector<MoveRow> learnable(const MovesMon& m, int pick, int max) const;
    // The moves `m` came to by levelling from `fromLevel` up to its level and doesn't know: its
    // own level-up moves above fromLevel, lowest level first (the Pocket Dimension's "!": Q19d;
    // an earlier evolution's moves and those on evolving aren't learned by levelling). Empty
    // without the ROM's files.
    std::vector<int> newMoves(const MovesMon& m, int fromLevel) const;

private:
    const melonDS::u8* rom = nullptr; melonDS::u32 romLen = 0;
    const melonDS::u8* personal = nullptr; melonDS::u32 personalLen = 0;
    const melonDS::u8* learnsets = nullptr; melonDS::u32 learnsetsLen = 0;
    const melonDS::u8* evolutions = nullptr; melonDS::u32 evolutionsLen = 0;
    std::vector<melonDS::u8> movePp;        // a/0/2/1's PP per move
};

#endif
