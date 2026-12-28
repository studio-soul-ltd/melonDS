/*
    Duotone: the player's team as the account's errands use it (Duotone docs/ACCOUNT_CLIENT.md "Errands"). GPL-3.0, like
    melonDS. Eggs are left out from the start: neither the play data nor the pictures show them.
*/
#ifndef ACCOUNTTEAM_H
#define ACCOUNTTEAM_H

#include <optional>
#include <vector>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include "duo_engine.h"

struct AccountTeam
{
    std::vector<DuoMon> mons;        // 1 to 6
    int badges = 0;
    bool affixes = true;             // this save plays with them
    bool rosa = false;
    unsigned save = 0;               // the player's trainer ID: is it still the same save? Never sent
    QString trainer;                 // the save's player
    QString game;                    // the game's file: the Pokemon's pictures come from it

    // Out of the party's records (PartyInPlay::read), one after another. {}: nobody but Eggs, or it doesn't read
    static std::optional<AccountTeam> From(const std::vector<unsigned char>& records);

    // POST /v1/telemetry's body: only numbers, nothing a player wrote. {}: the version isn't one
    QJsonObject playData(const QString& version) const;
    // The same for two teams whose pictures are the same. player: the name on them
    QByteArray pictureKey(const QString& player) const;
    // A Pokemon's affixes as this save has them, prefixes first
    std::vector<int> affixesOf(const DuoMon& mon) const;

private:
    QJsonArray gradesOf(const DuoMon& mon) const;
};

#endif
