/*
    Duotone: which affix effect shows on which Pokemon now, and which banner is up (GPL-3.0, same as
    melonDS; Duotone's docs/BATTLE_ENGINE.md "Affix effects"). The rules, Playwright's (Kanban ch49nyxu):
      - a legendary's affix acts: its banner. The first time on a side in a battle it is the cut-in, with
        the legendary and its cry; after that a small tab. One at a time, in the order they acted.
      - an aura is hidden until its affix acts, on both sides: it comes on with a burst, flares when the
        affix acts again, and stays: back from the bench it fades in, for the player knows it. One a
        Pokemon: of those that acted, its strongest affix's (the engine says the order). An affix that is
        used up for the battle goes out when the player is asked what to do next, for good.
      - Ho-Oh's acts as its Pokemon faints: its aura comes on those it heals, for a moment (LentTime).
      - a Pokemon with a rarity makes its entrance as it comes out: of its ball, or as a wild one is named.
      - in fast forward they keep to the battle: they run by the game's own frames, so a cut-in is over
        when it would be at normal speed. Where that is too short to read (Readable), the small tab comes
        instead, without a cry, for long enough to read; the cut-in is kept for the next time.

    Pure: what the game shows comes in each frame (Frame), told by the battle panel and BattleSprites.
    Emulator thread, but for banner() (the painting thread, under the shell's lock like frame()).
*/
#ifndef AFFIXSTAGE_H
#define AFFIXSTAGE_H

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include "AffixGlow.h"

class AffixStage
{
public:
    // A Pokemon of the battle: its tier, its legendaries' affixes (the one whose aura shows first) and
    // the name the player knows it by.
    struct Mon { int tier = 0; std::vector<int> auras; QString name; };
    // Who stands where. position: BattleSprites::Sprite::position; mon: its ID in the battle.
    struct Place { int position = 0, mon = 0; bool ours = false; };
    // A sprite on the screen. white: 0-16, how far it is on its way to white (the ball's light).
    struct Sprite { int position = 0, white = 0; };
    // changed: the Pokemon it changed, a bit for each ID (0: the battle names none); spent: its last time
    struct Act { int mon = 0, affix = 0; bool ours = false; uint32_t changed = 0; bool spent = false; };
    struct Frame
    {
        double now = 0;             // seconds, the overlay clock's
        bool fast = false;          // fast forward is on: this frame is 1/60 s of the battle, however short it was
        bool battle = false;        // a battle is loaded
        bool on = true;             // Settings, Video "Battle effects"
        bool named = false;         // the message naming a wild Pokemon is up ("... appeared!")
        bool asked = false;         // the player is asked what to do: who is on the field is out (a loaded state)
        bool scene = false;         // another scene has the picture: nothing shows, and it all goes on afterwards
        std::map<int, Mon> mons;    // by ID; only those with a rarity
        std::vector<Place> places;
        std::vector<Sprite> sprites;
        std::vector<Act> acts;      // since the last frame
    };
    void frame(const Frame& f);

    // What the Pokemon whose sprite is at this place shows now.
    AffixGlow::Moment at(int position) const;

    struct Banner { int affix = 0; bool ours = false, first = false; QString who, says; double since = 0; };
    std::optional<Banner> banner(double now) const;
    static constexpr double BannerTime = 1.7;
    static constexpr double CryAt = 0.25;           // when the legendary cries
    static constexpr double CutInAway = 1.45;       // when the cut-in leaves, and the Pokemon itself lights up
    static constexpr double LentTime = 3;           // Ho-Oh's rainbow on the Pokemon it healed
    static constexpr double Readable = 2.4;         // times normal speed: any faster and nobody can read a cut-in
    static constexpr double TabPace = 2;            // a tab never runs faster than this: 0.85 s to read it
    static constexpr double TabRead = 0.8;          // ... and may leave from here on (0.4 s) when it is in the way
    static constexpr double TabAway = 0.2;          // how long it takes to leave

    int takeCry();              // the legendary affix whose cry is due now (0: none), once
    int takeEntrance();         // the tier whose entrance has just begun (0: none), once
    // For tests: `pace`, `places` (who shows what now), `banner` (if one is up), and since the battle began every
    // one of `entrances` {position, mon, ours, tier} and `banners` {affix, mon, ours, first, says}.
    QJsonObject state() const;

private:
    struct Shown
    {
        double at = 0;                              // when its aura came on, or may
        double until = Always;                      // ... and when it goes out
        bool spent = false;                         // it goes out at the next question
        static constexpr double Always = 1e12;
    };
    struct Known
    {
        bool waiting = false;           // on the field, not out yet
        bool ball = false;              // ... seen white all over: in its ball's light
        double entered = -1e9;          // when it came out
        bool plain = false;             // without an entrance (it was out already when first seen)
        std::map<int, Shown> shown;     // the affixes that acted
        std::optional<std::pair<int, Shown>> lent;      // another's aura (Ho-Oh's, that healed it)
        double turned = -1e9;           // when the last aura of its had gone out
        int acted = 0;                  // the last one, and when
        double actedAt = -1e9;
    };
    void tick(const Frame& f);
    bool readable() const { return pace <= Readable; }
    void arrive(const Frame& f);
    void comesOut(const Place& place, bool entering);
    void nextBanner();
    void goesOut(const Frame& f);
    std::optional<std::pair<int, Shown>> auraOf(int mon, const Known& k) const;
    double entranceEnd(int mon, const Known& k) const;

    Frame last;
    double clock = 0;                           // seconds of the battle so far: every time below is on it
    double pace = 1;                            // how many times normal speed the battle runs, about now
    double gameTime = 0, realTime = 0;          // ... worked out from these: both sides of the last moments
    std::map<int, Known> known;                 // by the Pokemon's ID
    std::map<int, Place> standing;              // by position
    std::set<std::pair<bool, int>> seen;        // (ours, affix): its cut-in was shown
    struct Waiting { Act act; double at = 0; int there = 0; };     // there: the Pokemon facing it then
    std::deque<Waiting> queue;
    std::optional<Banner> up;
    int cry = 0, entrance = 0;
    QJsonArray entrances, banners;              // what this battle has had so far (tests)
};

#endif
