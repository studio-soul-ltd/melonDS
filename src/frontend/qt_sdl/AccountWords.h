/*
    Duotone: the words a player says yes or no to on the account pages, and their versions. GPL-3.0, like melonDS.
    The service keeps who agreed to which version (Duotone's docs/ACCOUNT_SYNC.md "Who agreed to what"). So other words
    need a new version, here and in Duotone's tools/sync/worker/src/consent.json, which has the words of every version:
    tests/AccountTests.cpp compares the two. The service must know a version before a game that shows it is out.
*/
#pragma once

#include <array>

#include <QStringList>

namespace AccountWords
{
struct Switch
{
    int version;
    const char *name, *help;   // its row
};
// (in AccountService::Switch's order)
inline constexpr std::array<Switch, 4> Switches = {{
    {1, "SYNC MY TEAM", "Lets you post your team on Discord with /team: moves, items, EVs and all. Nobody else can."},
    {1, "SHARE HOW I PLAY", "Only for balancing the game, stored without your name."},   // (and Share, below)
    {1, "NAME ON MY BUG REPORTS", "Our team sees who sent a report, so we can ask you about it."},
    {1, "DUOTONE CAN MESSAGE ME", "Stuck? We can message you, if you want."},
}};

// Asked before SHARE HOW I PLAY goes on. With the candies' line it is a version of its own.
struct Question { int version; QString title; QStringList why, what; QString candies; QStringList after; };
inline Question Share(bool candies)
{
    return {candies ? 2 : Switches[1].version, "Share how you play?",
            {"It helps us balance Pok\u00e9mon and moves and make the game better.", "We don't store your name with it. You can turn it off at any time."},
            {"We get your team when you win a badge, and otherwise once a day", "at most: the Pok\u00e9mon, their levels, moves, items, EVs, natures,", "abilities and affixes, your badges and the game's version."},
            candies ? "You get 5 Small Candies as a thank-you." : "",
            {"Teams you've already sent can't be taken back, because we don't", "know whose they are. They're deleted after 12 months."}};
}

// Before CONNECT. The yes itself is given on the service's own page, which has the version.
inline QStringList Offer(bool gifts)
{
    if (gifts) return {"If you connect, you agree that we keep your Discord number and name (to know it's you),", "your choices, which gifts you took, and your first and last day connected. Team pictures",
                       "only if you switch that on. Disconnect whenever you like and we delete it. You sign in", "on Discord's own page: we never see your password."};
    return {"If you connect, you agree that we keep your Discord number and name (to know it's you),", "your choices, and your first and last day connected. Team pictures only if you switch",
            "that on. Disconnect whenever you like and we delete it. You sign in on Discord's own", "page: we never see your password."};
}
inline QStringList Age()
{
    return {"You must be 13 or older. If your country asks for a higher age for", "online services or for Discord, you must be that old."};
}
}
