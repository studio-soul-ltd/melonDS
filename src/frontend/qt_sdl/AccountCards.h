/*
    Duotone: the team's pictures for /team, from the team and the player's own game (GPL-3.0, same as melonDS). What they
    look like: AccountCardLook.h. Duotone docs/ACCOUNT_CLIENT.md "The team's pictures".
*/
#ifndef ACCOUNTCARDS_H
#define ACCOUNTCARDS_H

#include <QString>

#include "AccountTeamPictures.h"

namespace AccountCards
{
// The whole team's, then one of each Pokemon, as the service takes them (AccountPng.h). player: the name at Discord.
// {}: not now (the new look isn't on, or the game's file can't be read). Empty: one of them is too large for the service.
// Any thread; it takes a while
AccountTeamPictures::Drawn Draw(const AccountTeam& team, const QString& player);
}

#endif
