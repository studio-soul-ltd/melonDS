/*
    Duotone: whether this game tells its co-op partner that it is free for a battle together (Duotone
    docs/COOP.md "The party a battle together uses"; IronCoop.cpp CoopSession::frame asks once a
    frame; unit tests: tests/CoopFreeTests.cpp). GPL-3.0, like melonDS.
*/
#ifndef COOP_FREE_H
#define COOP_FREE_H

// Nobody hears "free" before they have the party that goes with it. A party that can't be read on one
// frame (the game is just writing a Pokemon) changes nothing we said; one that stays so makes us busy.
class CoopFree
{
public:
    static constexpr int Patience = 60;   // frames

    // free: the game could join now. shared: the partner has our party as it is. everShared: they
    // have had one from us since they arrived.
    bool busy(bool free, bool shared, bool everShared)
    {
        unshared = shared || !free ? 0 : unshared + 1;
        said = !free || (!shared && (said || !everShared || unshared > Patience));
        return said;
    }
    // true on the one frame the patience ends (for the recorder)
    bool gaveUp() const { return unshared == Patience + 1; }

private:
    bool said = false;   // busy, as last said
    int unshared = 0;    // frames in a row we were free and they hadn't our party
};

#endif
