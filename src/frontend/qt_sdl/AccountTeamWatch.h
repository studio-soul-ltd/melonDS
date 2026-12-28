/*
    Duotone: the player's team, looked at about once a second on a map for the account's errands (GPL-3.0, same as melonDS).
    Duotone docs/ACCOUNT_CLIENT.md "Errands".

    Only for somebody who answered the account's questions (AccountPage::wantsTeam): for everybody else no byte of the
    game's memory is read. It only reads. Emulator thread, under the shell's mutex.
*/
#ifndef ACCOUNTTEAMWATCH_H
#define ACCOUNTTEAMWATCH_H

#include <QString>

#include "PartyInPlay.h"

class AccountPage;
struct GameFacts;

class AccountTeamWatch
{
public:
    void step(melonDS::NDS* nds, const PartyInPlay& party, const GameFacts& facts, const QString& game, AccountPage& page);   // game: its file

private:
    static constexpr int Every = 60;   // frames
    int frames = 0;
};

#endif
