/*
    Duotone: what the X menu's button to the account pages shows (GPL-3.0, same as melonDS). Duotone docs/ACCOUNT_CLIENT.md
    "The way in". AccountPage says it, AppShellHost passes it on.
*/
#ifndef ACCOUNTDOOR_H
#define ACCOUNTDOOR_H

#include <QString>

struct AccountDoor
{
    bool there = false;       // the pages can be opened in this build and look; without it there is no button
    bool connected = false;   // the light on it
    QString says, name;       // the line under ACCOUNT SYNC, and the player's name at Discord behind it (none: not known yet)

    bool operator==(const AccountDoor& o) const { return there == o.there && connected == o.connected && says == o.says && name == o.name; }
};

#endif
