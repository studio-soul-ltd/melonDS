/*
    Duotone: from the summary straight to the Stats page and back (GPL-3.0, same as melonDS): the summary's CHANGE.
    Duotone docs/MENUS.md "The Stats page".

    The summary is the game's own, opened from our party screen, and the Stats page is a page of that screen. So
    CHANGE goes the way the player would: the summary is left (the game's B), the game asks for our party screen
    again, and that one opens with the Stats page up. Back is the same the other way round. The page the player
    comes from keeps standing until the other one can be drawn, so nothing of the way there shows.

        Leaving     the summary's last picture stands (AffixScreens), its B is pressed (SummarySteps)
        There       the Stats page is up (MenuParty); back leads to the summary
        Returning   the Stats page stands, the game opens the summary for the same Pokemon

    While one stands no key, tap or stick is anybody's (ButtonHold::nobodys, and each page's own input). A way that
    takes longer than Most frames is given up: what the game shows is there, with its controls. AppShell owns the
    one there is; its lock keeps the threads apart.
*/
#ifndef STATSTRIP_H
#define STATSTRIP_H

class StatsTrip
{
public:
    static constexpr int Most = 300;   // frames

    // Our party screen waits for this summary to end, and lets EVs be changed where the player is
    struct Door
    {
        bool open = false, mayChange = false;
    };
    void setDoor(Door d) { way = d; }
    const Door& door() const { return way; }

    bool leaving() const { return phase == Leaving; }
    bool there() const { return phase == There; }
    bool returning() const { return phase == Returning; }
    bool moves() const { return leaving() || returning(); }   // a page stands still
    int slot() const { return place; }                        // the Pokemon's place in the party

    void go(int slot)
    {
        if (phase != None || !way.open) return;
        place = slot;
        start(Leaving);
        went = back = {};
    }
    void arrived() { if (leaving()) phase = There; }
    void goBack() { if (there()) start(Returning); }
    void refused() { if (returning()) phase = There; }        // (the game doesn't open the summary now)
    void end() { phase = None; }

    // Once a frame, before either page is read. true: it took too long and is over
    bool step()
    {
        if (!moves() || ++waited <= Most) return false;
        givenUp++;
        end();
        return true;
    }

    // Once a frame, after both: whether one of them shows. A way counts from its first frame to the new page's
    struct Way { int frames = 0, bare = 0; };
    void saw(bool page)
    {
        const bool now = moves();
        if (now || counting)
        {
            Way& w = now ? (leaving() ? went : back) : *counting;
            w.frames++;
            w.bare += !page;
        }
        counting = leaving() ? &went : returning() ? &back : nullptr;
    }
    const Way& wayThere() const { return went; }
    const Way& wayBack() const { return back; }
    int timeouts() const { return givenUp; }
    const char* name() const { return leaving() ? "leaving" : there() ? "there" : returning() ? "returning" : ""; }

private:
    enum Phase { None, Leaving, There, Returning };
    void start(Phase p) { phase = p; waited = 0; }

    Door way;
    Phase phase = None;
    int place = 0, waited = 0, givenUp = 0;
    Way went, back;            // the last trip's
    Way* counting = nullptr;
};

// ... as the party screen's mailbox says it (MenuParty.cpp)
StatsTrip::Door SummaryDoor(const unsigned char* mailbox);

#endif
