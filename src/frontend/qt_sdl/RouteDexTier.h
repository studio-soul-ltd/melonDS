/*
    Duotone: the party tier in the route Pokedex (GPL-3.0, same as melonDS). Duotone's
    docs/PARTY_TIER.md (branch 6) and docs/MENUS.md "The party tier on the screens".

    What MenuRouteDex.cpp shows of the party tier, apart from the page so the page's painters ask
    one place:
    - Wild / WildAsker: what the engine says of a place's wild Pokemon at the party's tier
      (duo_wild_info: its odds rows, a dungeon's strong ones, the tier-only species with their
      levels at the tier) and the level a card comes at (duo_wild_level: a dungeon's level rule;
      duo_wild_strong_level: its strong ones', from the party's strongest). Nothing is counted or
      derived here: every number is the engine's.
    - DungeonLevels: the levels a dungeon's wild Pokemon come at for this party (duo_wild_levels),
      in the words the dungeon's title card (PlaceBanner.cpp) and the page's strip show.
    - Card / CardFace: a card of the page and what it shows, worked out once (FaceOf): a tier-only
      species the tier doesn't reach yet is a "?" card named by its tier ("Gifted party", Q7),
      never counted as a kind of the place, never NEW, no caught / seen mark.

    Emulator thread for WildAsker (it calls the engine while the page builds); the rest is plain
    data, read by the painters under the battle panel's mutex as the rest of the page's model.
*/
#ifndef ROUTEDEXTIER_H
#define ROUTEDEXTIER_H

#include <map>
#include <set>
#include <utility>
#include <vector>

#include <QColor>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "PartyTierView.h"
#include "RouteDex.h"

namespace MenuStyle { struct Theme; }

namespace RouteDexTier
{
// A tier-only species of a place as the engine lists it (duo_wild_info "tier_only")
struct TierOnly
{
    int species = 0;
    int from = 0;              // the party tier it comes from (1 Trained ... 4 Legendary)
    int percent = 0;           // its share of the place's encounters once the tier reaches it
    int lo = 0, hi = 0;        // its levels, already at the tier (the engine's)
    bool reached = false;      // the party's tier reaches it
    bool partyLevel = false;   // it comes at the party's level (a route's: no levels of its own)
};

// What the engine says of a place's wild Pokemon at the party's tier (duo_wild_info)
struct Wild
{
    bool known = false, dungeon = false, cave = false;
    int zone = -1;                         // the zone that speaks for the place (a dungeon's), asked by levelAt
    int tier = 0;                          // the party tier it was asked at
    int strongest = 0;                     // the party's strongest it was asked for (RouteDex::strongest; 0 = not known)
    double odds[5] = {}, strong[5] = {};   // percent per rarity: its ordinary wild Pokemon's; a dungeon's strong ones'
    int strongTimes = 0, strongOf = 0;     // a dungeon: strong in `times` of `of` ordinary encounters (every patch)
    int strongStep = 0;                    // a dungeon: strong ones come at the party's best level + this
    std::vector<TierOnly> tierOnly;

    // The odds a group rolls its rarities with: a dungeon's patches (shaking grass / dust clouds)
    // are all strong (its strong row); everything else the place's ordinary row
    const double* oddsFor(bool patches) const { return dungeon && patches ? strong : odds; }
    // "1 in 3 strong" (a dungeon's ordinary encounters)
    QString strongWords() const;
    // The level a wild Pokemon written at `level` in the place's encounter file comes at
    // (duo_wild_level: a dungeon's level rule at the tier; elsewhere as written)
    int levelAt(int level) const;
    // ... and a strong one's (duo_wild_strong_level: the party's strongest + the tier's step, never
    // below `level`); as written where none is strong or the strongest isn't known
    int strongAt(int level) const;
    // The control port's keys (tools/debug/menu_routedex.py): odds, tier, strong, strong_chance,
    // strong_step, tier_only
    void toJson(QJsonObject& o) const;
};

// The engine's answers for the page, one per (zone, encounter file) at one party tier
class WildAsker
{
public:
    // Forget the answers (asked again: the tier, the party, the season or the ROM may have changed)
    void reset(int tier, int strongest);
    // A place's Wild over `asks` (zone, encounter file; -1 = not known), the map place's own zone
    // first: a dungeon's zone speaks for the place, the tier-only lists of every zone are joined
    Wild of(const std::vector<std::pair<int, int>>& asks);

private:
    int tier = 0, strongest = 0;
    std::map<std::pair<int, int>, QJsonObject> answers;   // duo_wild_info's, by (zone, file)
};

// The levels a dungeon's wild Pokemon come at for this party (duo_wild_levels)
struct DungeonLevels
{
    int lo = 0, hi = 0;               // its ordinary ones (hi 0 = not a dungeon, or no wild Pokemon)
    int strongLo = 0, strongHi = 0;   // its strong ones (0 = the party's strongest isn't known)
    // The title card's chips: "Wild Lv 15–18" while the strong ones come no higher than the
    // ordinary ones (one range holds both), else "Wild Lv 15–18" and "Strong Lv 25"
    QStringList chips() const;
    // "16–18" / "25": the strong ones alone ("" not known)
    QString strongLevels() const;
};
// ... from what its encounter file writes this season (RouteDex::wildIn)
DungeonLevels LevelsIn(const Wild& w, const std::vector<RouteDex::Entry>& written);

// A card of the page: one species of one method in a place
struct Card
{
    int species = 0, method = 0, lo = 0, hi = 0, chance = 0;
    int tierFrom = 0;          // a tier-only species: the party tier it comes from (1 Trained ... 4); 0 = the place's own
    bool tierLocked = false;   // ... and the party's tier doesn't reach it yet: a "?" card
    bool partyLevel = false;   // ... and it comes at the party's level (a route's)
};

// A place's own cards at the place's level rule: its ordinary ones (Wild::levelAt), or its patches
// (a dungeon's shaking grass / dust clouds are all strong: Wild::strongAt)
void LevelsAtTier(std::vector<Card>& cards, const Wild& w, bool patches);
// The place's tier-only species, after its own cards of a group (`method`: the group's plain one)
void AddTierOnly(std::vector<Card>& cards, int method, const Wild& w);

// Whether a card's species is known to the player (a kind of the place, NEW, its mark): every card
// but a tier-only species the party's tier doesn't reach yet
inline bool Counts(const Card& cd) { return !cd.tierLocked; }

// A group's kinds and levels over the cards that count (the map's side panel, the strip)
struct GroupSum
{
    int lo = 100, hi = 0;   // (lo > hi: no levels of their own, a route's tier-only species alone)
    std::set<int> kinds;
    QString levels() const;   // "16" / "16–19"
};
GroupSum Sum(const std::vector<Card>& cards);

// What a card shows, worked out once for the painters and the control port
struct CardFace
{
    bool known = true;   // Counts(): its species, mark, status and NEW are shown
    int status = 0;      // 2 caught, 1 seen, 0 not seen (0 for a card not known)
    bool isNew = false;  // in no other seen place and not caught yet
    QString name;        // the species, or "Gifted party"
    QString title;       // the desk card's name line (a "?" card: the tier's word alone, the card is narrow)
    QString levels;      // "LV 16–17" / "YOUR LV"
    QString levelsLine;  // the desk card's levels line ("PARTY · LV 16–17" on a "?" card)
    QString levelsWords; // the details' "16–17" / "your party's"
    QString chip;        // its chip (a tier-only species: its tier; else the method's, "" none); "" on a "?" card
    QColor chipColour;
    QString onlyWith;    // a tier-only species: "a Gifted party" (else "")
    QColor tierColour;   // a tier-only species: its tier's colour
    // The name's colour: a "?" card its tier's, else `seen` / `unseen` by its status
    QColor nameColour(const QColor& seen, const QColor& unseen) const { return !known ? tierColour : status ? seen : unseen; }
};
// `status` / `isNew`: the page's (the Pokedex in RAM, the places seen); `methodChip`: the method's
// chip text ("dark grass", "ripples", "")
CardFace FaceOf(const Card& cd, int status, bool isNew, const char* methodChip, const MenuStyle::Theme& t);
// A card as the control port shows it
QJsonObject CardJson(const Card& cd, const CardFace& f);

// "Odds · Gifted party" ("Odds · no party tier"): the odds' label, the party's tier named
QString OddsLabel(const QString& what, const PartyTierView::Now& tier);
}  // namespace RouteDexTier

#endif
