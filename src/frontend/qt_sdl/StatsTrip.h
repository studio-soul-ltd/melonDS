/*
    Duotone: from the summary straight to the Stats page and back (GPL-3.0, same as melonDS): the summary's CHANGE.
    Duotone docs/MENUS.md "The Stats page".

    The summary is the game's own, opened from our party screen, and the Stats page is a page of that screen. The
    game asks for it over the summary, which runs on below (CmdPartyStats, IRONMENU.json): a few frames each way.
    A ROM from before that command has no such question, so there CHANGE goes the way the player would: the summary
    is left (the game's B), the game asks for our party screen again, and that one opens with the Stats page up;
    back is the same the other way round. The page the player comes from keeps standing until the other one can be
    drawn, so nothing of the way there shows.

        Leaving     the summary stands (AffixScreens). Over it: the game is asked (MenuScreens); else its B is
                    pressed (SummarySteps)
        There       the Stats page is up (MenuParty); back leads to the summary
        Returning   the Stats page stands: until the game took the answer, or opened the summary again
        Closing     over the summary only, the menu closed on the Stats page: it stands while the summary below is
                    left (its B, AffixScreens) and the menu closes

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
        bool over = false;   // the game asks for the Stats page over the summary
    };
    void setDoor(Door d) { way = d; }
    const Door& door() const { return way; }

    bool leaving() const { return phase == Leaving; }
    bool there() const { return phase == There; }
    bool returning() const { return phase == Returning; }
    bool closing() const { return phase == Closing; }
    bool moves() const { return leaving() || returning() || closing(); }   // a page stands still
    bool over() const { return above; }                       // this trip's way: over the summary
    int slot() const { return place; }                        // the Pokemon's place in the party

    void go(int slot)
    {
        if (phase != None || !way.open) return;
        place = slot;
        above = way.over;
        answered = false;
        start(Leaving);
        went = back = {};
    }
    void arrived() { if (leaving()) phase = There; }
    void goBack() { if (there()) start(Returning); }
    void taken() { answered = true; }                         // the game took the answer that leads back
    bool backAt(bool summary) const { return summary && returning() && (!above || answered); }
    void close() { if (there() && above) start(Closing); else end(); }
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
    struct Way
    {
        int frames = 0, bare = 0;
        int unread = 0;   // over the summary: the frames the game left the question lying (it is still loading)
    };
    void unread() { if (leaving() && above) went.unread++; }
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
    const char* name() const { return leaving() ? "leaving" : there() ? "there" : returning() ? "returning" : closing() ? "closing" : ""; }

private:
    enum Phase { None, Leaving, There, Returning, Closing };
    void start(Phase p) { phase = p; waited = 0; }

    Door way;
    Phase phase = None;
    bool above = false, answered = false;
    int place = 0, waited = 0, givenUp = 0;
    Way went, back;            // the last trip's
    Way* counting = nullptr;
};

// ... as the party screen's mailbox says it (MenuParty.cpp)
StatsTrip::Door SummaryDoor(const unsigned char* mailbox);

#endif
