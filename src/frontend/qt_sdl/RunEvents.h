/*
    Duotone: the run loot's events, waiting until the player can read them (GPL-3.0, same as melonDS).
    RunLink adds what happened to the loot; the run card (RunCard::noteEvents) takes them all at once, when
    the player stands free on the map, for its toast. Nothing here knows the game or a window: tests/RunEventsTests.cpp.
*/
#ifndef RUNEVENTS_H
#define RUNEVENTS_H

#include <algorithm>
#include <vector>

#include "types.h"

// One thing that happened to the run loot, and how much of it.
struct RunEvent
{
    enum class Kind
    {
        Held,          // a find held for the run
        Money,         // prize money held for the run (`amount`: how much)
        Gained,        // a find that is the player's at once: into the Bag
        MoneyPaid,     // prize money that is the player's at once
        ToMaterials,   // owed loot the store took later: into the Materials
        ToCrates,      // ... into the Crates
    };
    Kind kind = Kind::Held;
    melonDS::u16 id = 0;        // the item's or the Material's number (Money, MoneyPaid: 0)
    melonDS::u8 lootKind = 0;   // IRONRUNS LootKind (LootItem, LootMaterial, LootProp)
    melonDS::u32 amount = 0;
    // of the run itself: lost or paid with it. (All the rest is the player's already)
    bool ofTheRun() const { return kind == Kind::Held || kind == Kind::Money; }
};

class RunEvents
{
public:
    // The same thing again (two turns' drops of an item, two prizes) adds to the one waiting.
    void add(const RunEvent& e)
    {
        const auto same = std::find_if(waiting.begin(), waiting.end(), [&](const RunEvent& w) {
            return w.kind == e.kind && w.id == e.id && w.lootKind == e.lootKind;
        });
        if (same == waiting.end()) waiting.push_back(e);
        else same->amount += e.amount;
    }
    // The run ended before they were said: what it held went with it, or is on the payout card.
    void runOver()
    {
        waiting.erase(std::remove_if(waiting.begin(), waiting.end(), [](const RunEvent& e) { return e.ofTheRun(); }), waiting.end());
    }
    // Another game is in memory: none of them happened there.
    void clear() { waiting.clear(); }
    // All of them, in the order each first came.
    std::vector<RunEvent> take()
    {
        std::vector<RunEvent> all;
        all.swap(waiting);
        return all;
    }

private:
    std::vector<RunEvent> waiting;
};

#endif
