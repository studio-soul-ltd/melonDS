/*
    Duotone: the party tier as the screens show it (GPL-3.0, same as melonDS). Duotone's
    docs/PARTY_TIER.md (branch 6) and docs/MENUS.md "The party tier on the screens".

    The tier is the engine's rule, never counted here: the party's records (220 bytes each, as in
    RAM), the co-op partner's tier (story variable PartnerTier, the one the game's PartyTier reads:
    duo_partner_tier_var) and the new-game setting "Affixes off" go to duo_party_tier_json, which
    answers the tier, the tier above it and how many of the party reach that one already
    (duo_engine::party_tier::progress). The party screen shows it in its header; the route Pokedex
    asks duo_wild_info for that tier's odds and tier-only species.

    Emulator thread only (it reads RAM); a screen keeps a copy for its paint.
*/
#ifndef PARTYTIERVIEW_H
#define PARTYTIERVIEW_H

#include <QJsonObject>
#include <QString>
#include <vector>

#include "types.h"

namespace melonDS { class NDS; }

class PartyTierView
{
public:
    // Where the party stands (duo_party_tier_json's answer)
    struct Now
    {
        bool known = false;        // read from a party (false: no game data yet; show nothing)
        bool affixesOff = false;   // the new-game setting: no tier at all, nothing shown
        int tier = 0;              // 0 none ... 4 Legendary: the tier that counts (own or the partner's)
        int own = 0, partner = 0;  // the party's own, the partner's (0 with none)
        int next = -1;             // the tier above (-1: Legendary, or affixes off)
        int reach = 0, minCount = 0;   // how many of the party reach `next`, how many must (the engine's min_count; 0 = not known)
        QString word, nextWord;    // "Gifted" ("none"), "Champion"
        bool operator==(const Now& o) const
        {
            return known == o.known && affixesOff == o.affixesOff && tier == o.tier && own == o.own && partner == o.partner && next == o.next
                   && reach == o.reach && minCount == o.minCount;
        }
        bool operator!=(const Now& o) const { return !(*this == o); }
        QJsonObject json() const;   // the control port's `party_tier`
    };

    // Reads the party of the field's player state `playerState` (DsRam.h GameRam: 0 = none yet)
    // and asks the engine when anything it depends on changed. true = `now()` changed.
    bool update(melonDS::NDS* nds, melonDS::u32 playerState);
    const Now& now() const { return current; }

private:
    std::vector<melonDS::u8> asked;   // the records + partner + setting last sent to the engine
    Now current;
};

#endif
