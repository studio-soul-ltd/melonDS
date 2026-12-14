/*
    Duotone: what putting a carried Pokemon down on the island does (GPL-3.0, same as melonDS).
    Piece 4b-4 (Duotone docs/POCKET_DIMENSION.md "Plan: piece 4b-4", ADR 0004): one rule, so what
    the player is shown while carrying (the blue pair, the ring) is always what the drop then does.
    A plain function of plain data (PlanDrop); the island page (MenuPCIsland.h) asks it for the aim
    each tick and for every drop, and carries the plan out.
*/
#ifndef MENUPCISLANDDROP_H
#define MENUPCISLANDDROP_H

#include <vector>

#include "IslandView.h"
#include "PocketSpot.h"

namespace PcPage
{
// A put-down within this of where it stood (1/16 tiles: half a tile) is no move
constexpr int SameSpot = 8;

// The carried Pokemon, as the rule needs it: from the party (or the Battle Box), or an island one
// (its store id, and where it stands)
struct Carried
{
    bool party = false;
    qint64 id = -1;
    PlaceSpot from;
};

// What a put-down does:
//   Nothing  let go on itself, within half a tile of where it stood, or off the Places
//   Swap     a party Pokemon on an island one: they swap, the newcomer standing on its spot
//   Trade    an island Pokemon on another of its own Place: they trade spots
//   AskClear an island Pokemon on what covers the land (a tree, a rock: Pocket piece 4c-1): the
//            land's card opens there and asks who clears it (nothing starts by a drop alone: a
//            Pokemon let go near a tree never leaves its job by accident). The obstacle is the
//            one the island's pick meets first along the finger's ray (a tall tree in front of the
//            ground behind it: its card); a party Pokemon there stands on the free ground nearest
//            instead: only the island's Pokemon work its land
//   Place    anywhere else: it stands at `at` (the free ground nearest the point; on an island
//            Pokemon of another Place, or one still on its way: beside it)
// Swap and Trade are the "these two swap" pair the island outlines in blue.
struct DropPlan
{
    enum class Is { Nothing, Swap, Trade, AskClear, Place } is = Is::Nothing;
    qint64 with = -1;   // Swap, Trade: the island Pokemon (its store id)
    PlaceSpot at;       // Swap, Trade: where `with` stands; Place: where the carried one goes
    QPoint tile{-1, -1};   // AskClear: the land's tile
    bool pair() const { return is == Is::Swap || is == Is::Trade; }
};

// The plan for `c` put down on what the island found there (`under`), with `shown` the island's
// Pokemon as painted and `ways` the keys on their way (PcView::onTheirWay)
DropPlan PlanDrop(const Carried& c, const PocketIsland::Under& under, const std::vector<PocketIsland::OnScreen>& shown,
                  const std::vector<int>& ways);
}  // namespace PcPage

#endif
