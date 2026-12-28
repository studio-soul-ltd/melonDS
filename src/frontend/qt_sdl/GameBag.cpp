/*
    Duotone: the game's Bag and items as our screens read them (GPL-3.0, same as melonDS):
    GameBag.h.
*/
#include "GameBag.h"

#include "PokeSprite.h"

namespace GameBag
{
void ItemTable::loadRom(const u8* r, u32 len)
{
    if (r == rom) return;
    rom = r;
    facts.clear();
    if (!r) return;
    PokeSprite ps;
    ps.setRom(r, len);
    u32 n = 0;
    // the items' data: a NARC of 36-byte files, read in place
    if (const u8* narc = ps.romFile("a/0/2/4", n))
        PokeSprite::EachNarcMember(narc, n, [&](int, const u8* d, u32 size) {
            ItemFacts f;
            if (size >= 18)
            {
                const unsigned flags = d[8] | d[9] << 8;
                f.price = (d[0] | d[1] << 8) * 10;
                f.important = flags & 0x20;
                f.registrable = flags & 0x40;
                f.pocket = (flags >> 7) & 0xF;
                f.fieldUse = d[10];
                f.sortRank = d[15];
                f.evolves = d[12] == 1 && (d[17] & 0x08);
            }
            facts.push_back(f);
        });
}

const ItemFacts& ItemTable::fact(int item) const
{
    static const ItemFacts none;
    return item >= 0 && item < int(facts.size()) ? facts[item] : none;
}

ItemTable& Items()
{
    static ItemTable table;
    return table;
}

int TmIndex(int item)
{
    // the game's own numbering (ARM9 0x2026B40): TM01-92 = items 328-419, TM93-95 = 618-620,
    // HM01-06 = 420-425; the move table has the HMs before TM93
    if (item >= 328 && item <= 419) return item - 328;
    if (item >= 420 && item <= 425) return 92 + item - 420;
    if (item >= 618 && item <= 620) return 98 + item - 618;
    return -1;
}

QString Plural(const QString& name, int count)
{
    if (count == 1 || name.endsWith('s') || name.endsWith("MCHN")) return name;
    if (name.endsWith("Berry")) return name.left(name.size() - 1) + "ies";
    if (name.endsWith('x') || name.endsWith("ch") || name.endsWith("sh")) return name + "es";
    return name + "s";
}
}  // namespace GameBag
