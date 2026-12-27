/*
    Duotone: the game's Bag and items as our screens read them (GPL-3.0, same as melonDS): the
    Bag's layout in the save, each item's facts from the ROM, and the rules built on them that
    more than one screen needs (our Bag, MenuBag.cpp; the party, MenuParty.cpp; the PC's Crate
    Terminal, MenuPC.cpp).

    The Bag (ARM9 0x20080FC): pockets of {u16 item, u16 count}: 0 Items +0x000 x310, 1 Medicine
    +0x7D8 x48, 2 TMs & HMs +0x624 x109, 3 Berries +0x898 x64, 4 Key Items +0x4D8 x83; an item
    whose bit is set at +0x998 (u32[20]) shows in the Free Space instead of its pocket.

    An item's data (the ROM's a/0/2/4, 36 bytes each): +0 u16 price / 10, +8 u16 flags (bit 5
    important, bit 6 can be registered, bits 7-10 pocket), +10 field use, +12 == 1 and +17 bit 3:
    an evolution item, +15 the sort rank. The same facts the game's Bag reads (overlay 142
    0x219BF58) and the game's Item_GetParam answers (params 3 important, 5 pocket).
*/
#ifndef GAMEBAG_H
#define GAMEBAG_H

#include <vector>

#include <QString>

#include "types.h"

namespace GameBag
{
using melonDS::u8;
using melonDS::u32;

// the pockets, by the game's number
enum Pocket { PocketItems = 0, PocketMedicine = 1, PocketTMs = 2, PocketBerries = 3, PocketKey = 4, Pockets = 5 };
// the save's pockets (bag + offset, slots), by pocket number
constexpr u32 PocketOffset[Pockets] = {0x000, 0x7D8, 0x624, 0x898, 0x4D8};
constexpr int PocketSlots[Pockets] = {310, 48, 109, 64, 83};
// the Free Space bits (u32[20]) and the Bag's whole size
constexpr u32 FreeBits = 0x998, BagBytes = 0x998 + 80;

// the 12 Mail items (the game's Item_IsMail, ARM9 0x2026BA1: its table at 0x2090A30)
constexpr int MailFirst = 137, MailLast = 148;
inline bool IsMail(int item) { return item >= MailFirst && item <= MailLast; }
// the balls nothing can hold (the game's Item_CanBeHeld, ARM9 0x2026C15: 0 for these)
constexpr int NoHoldFirst = 492, NoHoldLast = 500;
inline bool CanBeHeld(int item) { return !(item >= NoHoldFirst && item <= NoHoldLast); }

// One item's facts (above)
struct ItemFacts
{
    int price = 0, pocket = 0, fieldUse = 0, sortRank = 0;
    bool important = false, registrable = false, evolves = false;
};

// Every item's facts, read once per ROM (the ROM in memory; empty: not our ROM's layout, or not
// read yet). One table for every screen: Items().
class ItemTable
{
public:
    void loadRom(const u8* rom, u32 len);
    bool empty() const { return facts.empty(); }
    // the ROM has data for this item
    bool has(int item) const { return item > 0 && item < int(facts.size()); }
    // an item past the table (or 0): all facts 0 / false
    const ItemFacts& fact(int item) const;

private:
    const u8* rom = nullptr;
    std::vector<ItemFacts> facts;
};
ItemTable& Items();

// A Pokemon can be given this item to hold, from any of our screens: not an important one (key items,
// TMs, the currency items), not Mail (the game's own screens give it), not a ball nothing can hold.
// The game's side refuses the same ones.
inline bool CanGive(int item) { return !Items().fact(item).important && !IsMail(item) && CanBeHeld(item); }

// The island's Crates take this item (Pocket 4c-3b, Answer 10): an item of the Items, Medicine or
// Berries pocket, not important, not Mail. Line for line the game's rule (Duotone
// src/code/menu/pc_screen.h crateItem), which is the one that holds: the page offers only these.
// False for an item the table hasn't (or while it isn't read).
inline bool CratesTake(int item)
{
    if (!Items().has(item) || IsMail(item) || Items().fact(item).important) return false;
    const int pocket = Items().fact(item).pocket;
    return pocket == PocketItems || pocket == PocketMedicine || pocket == PocketBerries;
}

// The game's table of the moves its machines teach (ARM9): u16 each for TM01-92, HM01-06, TM93-95. TmIndex: an
// item's place in it; -1: no TM and no HM
constexpr u32 TmTable = 0x2090C84;
constexpr int TmCount = 101;
int TmIndex(int item);

// "Great Ball" -> "Great Balls" (the game's own plural names aren't in battle_data.tsv)
QString Plural(const QString& name, int count);
}  // namespace GameBag

#endif
