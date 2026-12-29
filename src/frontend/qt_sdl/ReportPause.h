/*
    Duotone: whether the game stands still behind the report pages (GPL-3.0, same as melonDS). ReportPage.h's
    ReportOffers asks as each page comes and after the last one; Duotone docs/CRASH_REPORTS.md "While the app runs".

    A page pauses the game, also a battle with another player: after a crash or a freeze that battle can't go on.
    Only the player's own report runs on there (the partner would wait), also when it waited behind a crash's page.
    A game that was paused before the pages came stays paused after them.
*/
#ifndef REPORTPAUSE_H
#define REPORTPAUSE_H

class ReportPause
{
public:
    enum class Do { Nothing, Pause, Unpause };

    // a page comes. runsOn: the game goes on behind this one; running: it does now
    Do next(bool runsOn, bool running)
    {
        if (runsOn) return done();
        if (paused || !running) return Do::Nothing;
        paused = true;
        return Do::Pause;
    }
    // no page is left
    Do done()
    {
        if (!paused) return Do::Nothing;
        paused = false;
        return Do::Unpause;
    }

private:
    bool paused = false;   // by the pages
};

#endif
