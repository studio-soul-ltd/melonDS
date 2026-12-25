/*
    Duotone: whether this game tells its co-op partner that it is free for a battle together (Duotone
    docs/COOP.md "The party a battle together uses"; IronCoop.cpp CoopSession::frame asks once a
    frame; unit tests: tests/CoopFreeTests.cpp). GPL-3.0, like melonDS.
*/
#ifndef COOP_FREE_H
#define COOP_FREE_H

// Nobody hears "free" before they have the party that goes with it. A party that can't be read on one
// frame (a Pokemon of it is half open, or it has just changed) changes nothing we said; one that stays
// so makes us busy.
class CoopFree
{
public:
    static constexpr int Patience = 60;   // frames
    static constexpr int Again = 120;     // frames until the same is told again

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

    // Whether what busy() just said goes out on this frame: when it changed, and again now and then, but
    // no "free" again while a changed party is still on its way to them.
    bool tell(bool shared)
    {
        if (said == told && (++age < Again || (!said && !shared))) return false;
        told = said;
        age = 0;
        return true;
    }
    bool lastTold() const { return told; }   // busy, as they last heard it
    void tellAgain() { age = Again; }        // somebody new: at once

private:
    bool said = false;   // busy, as last said
    int unshared = 0;    // frames in a row we were free and they hadn't our party
    bool told = false;   // busy, as last sent
    int age = 0;         // frames since then
};

#endif
