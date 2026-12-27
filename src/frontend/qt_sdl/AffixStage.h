/*
    Duotone: which affix effect shows on which Pokemon now, and which banner is up (GPL-3.0, same as
    melonDS; Duotone's docs/BATTLE_ENGINE.md "Affix effects"). The rules, Playwright's (Kanban ch49nyxu):
      - a legendary's affix acts: its banner. The first time on a side in a battle it is the cut-in, with
        the legendary and its cry; after that a small tab. One at a time, in the order they acted.
      - a Pokemon shows one aura, its strongest affix's (the engine says the order). Ours has it from its
        entrance on; a foe's only once that affix has acted, for until then the player doesn't know it.
      - a Pokemon with a rarity makes its entrance as it comes out: of its ball, or as a wild one is named.

    Pure: what the game shows comes in each frame (Frame), told by the battle panel and BattleSprites.
    Emulator thread, but for banner() (the painting thread, under the shell's lock like frame()).
*/
#ifndef AFFIXSTAGE_H
#define AFFIXSTAGE_H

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
    // changed: how many Pokemon it changed (0: the battle names none)
    struct Act { int mon = 0, affix = 0; bool ours = false; int changed = 0; };
    struct Frame
    {
        double now = 0;             // seconds, the overlay clock's
        bool battle = false;        // a battle is loaded
        bool on = true;             // Settings, Video "Battle effects"
        bool named = false;         // the message naming a wild Pokemon is up ("... appeared!")
        bool asked = false;         // the player is asked what to do: who is on the field is out (a loaded state)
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

    int takeCry();              // the legendary affix whose cry is due now (0: none), once
    int takeEntrance();         // the tier whose entrance has just begun (0: none), once
    // For tests: `places` (who shows what now), `banner` (if one is up), and since the battle began every
    // one of `entrances` {position, mon, ours, tier} and `banners` {affix, mon, ours, first, says}.
    QJsonObject state() const;

private:
    struct Known
    {
        bool waiting = false;           // on the field, not out yet
        bool ball = false;              // ... seen white all over: in its ball's light
        double entered = -1e9;          // when it came out
        bool plain = false;             // without an entrance (it was out already when first seen)
        std::map<int, double> shown;    // the affixes that acted, each from when its aura may show
        int acted = 0;                  // the last one, and when
        double actedAt = -1e9;
    };
    void arrive(const Frame& f);
    void comesOut(const Place& place, bool entering);
    void nextBanner();
    int auraOf(int mon, const Known& k) const;
    double entranceEnd(int mon, const Known& k) const;

    Frame last;
    std::map<int, Known> known;                 // by the Pokemon's ID
    std::map<int, Place> standing;              // by position
    std::set<std::pair<bool, int>> seen;        // (ours, affix): its cut-in was shown
    struct Waiting { Act act; double at = 0; int there = 0; };     // there: the Pokemon facing it then
    std::deque<Waiting> queue;
    std::optional<Banner> up;
    double upAt = 0;
    int cry = 0, entrance = 0;
    QJsonArray entrances, banners;              // what this battle has had so far (tests)
};

#endif
