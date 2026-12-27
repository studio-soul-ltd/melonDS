/*
    Duotone: what the player asked for last on the game's summary with a finger or the mouse (GPL-3.0, same as
    melonDS): another Pokemon of the party (the strip, a swipe, the signs up and down), back, or on to its Stats page
    (StatsTrip.h). AffixScreens.h's.

    The game takes no key while it loads a Pokemon or fades in, so a key is pressed until the game has done it. One
    thing is asked for at a time: a newer one takes its place, but only the Stats page takes back's, and nothing its. The game may also have
    taken a key and not show it yet, so what is asked for counts as done once it shows after the last press.
*/
#ifndef SUMMARYSTEPS_H
#define SUMMARYSTEPS_H

class SummarySteps
{
public:
    static constexpr unsigned Up = 1u << 6, Down = 1u << 7, B = 1u << 1;   // the DS buttons

    // Place `place` of the party; the one shown now is `shown`. false: it shows already, or the player goes back
    bool to(int place, int shown)
    {
        if (goes() || (want == None && place == shown && pressedAt < 0)) return false;
        ask(Place);
        wanted = place;
        return true;
    }
    void back() { if (want != Leave) ask(Back); }
    void leave() { ask(Leave); }          // as back, for as long as it takes: the trip gives up, not this
    bool leaves() const { return want == Leave; }
    // The game's own key, once: a step in a box, or past the party's ends
    void once(unsigned button)
    {
        if (want != None) return;
        ask(Once);
        wanted = int(button);
    }
    void drop() { want = None; }          // (the player's own keys, or it is done; a key that is down is let go in time)
    int target() const { return want == Place ? wanted : -1; }
    int from(int shown) const { return want == Place ? wanted : shown; }   // where the next step starts
    unsigned pressing() const { return frames > 0 ? key : 0; }             // (its sign is lit)

    // Once a frame: the buttons held now. inParty: up and down walk the party (else a box)
    unsigned held(int shown, bool inParty)
    {
        if (pressedAt >= 0 && shown != pressedAt) { pressedAt = -1; presses = 0; }   // (it took one: as many tries for the next)
        if (frames == 0) next(shown, inParty);
        return frames > 0 && frames-- > Gap ? key : 0;
    }

private:
    enum Want { None, Place, Once, Back, Leave };
    // A press: so many frames, the last ones let go (the game reads a press on its edge). Settle: a key the game
    // hasn't shown by then was dropped
    static constexpr int Frames = 6, Gap = 2, Presses = 12, Settle = 60;

    bool goes() const { return want == Back || want == Leave; }
    void ask(Want w) { want = w; presses = waited = 0; }

    void next(int shown, bool inParty)
    {
        if (want == Place && !inParty) drop();
        if (want == Place && shown == wanted)
        {
            if (pressedAt >= 0 && ++waited <= Settle) return;   // (a step pressed before may still show)
            drop();
            pressedAt = -1;
        }
        if (want == None) return;
        if (++presses > Presses && want != Leave) { drop(); return; }
        frames = Frames;
        key = goes() ? B : want == Once ? unsigned(wanted) : shown < wanted ? Down : Up;
        if (want == Place) { pressedAt = shown; waited = 0; }
        if (want == Once) drop();
    }

    Want want = None;
    int wanted = -1;                      // Place: the party's place; Once: the button
    int presses = 0, waited = 0;
    int pressedAt = -1;                   // the place shown when a step was last pressed, while it still shows
    unsigned key = 0;
    int frames = 0;                       // left of the press
};

#endif
