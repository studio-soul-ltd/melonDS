/*
    Duotone: the player's team as the account's errands use it (see AccountTeam.h). GPL-3.0, like melonDS.
*/
#include "AccountTeam.h"

#include <algorithm>

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include "DsRam.h"

namespace
{
template <class Numbers>
QJsonArray ListOf(const Numbers& numbers, bool zeros)
{
    QJsonArray all;
    for (int n : numbers)
        if (n || zeros) all.append(n);
    return all;
}

// What the player called it; without a name of its own the species says it
QString OwnName(const DuoMon& mon)
{
    QString name;
    for (int i = 0; mon.nicknamed && i < 10 && mon.nickname[i] && mon.nickname[i] != 0xFFFF; i++) name += QChar(mon.nickname[i]);
    return name;
}
}

std::optional<AccountTeam> AccountTeam::From(const std::vector<unsigned char>& records)
{
    AccountTeam team;
    for (size_t at = 0; at + GameRam::RecordBytes <= records.size() && team.mons.size() < 6; at += GameRam::RecordBytes)
    {
        DuoMon mon;
        const int is = duo_reader_decode(records.data() + at, GameRam::RecordBytes, &mon);   // 1 a Pokemon, 0 an empty place, -1 no record
        if (is < 0) return {};
        if (is == 1 && !mon.egg) team.mons.push_back(mon);
    }
    if (team.mons.empty()) return {};
    return team;
}

std::vector<int> AccountTeam::affixesOf(const DuoMon& mon) const
{
    std::vector<int> all;
    if (!affixes) return all;
    all.insert(all.end(), mon.prefixes, mon.prefixes + std::min<int>(mon.prefix_count, 4));
    all.insert(all.end(), mon.suffixes, mon.suffixes + std::min<int>(mon.suffix_count, 4));
    return all;
}

QJsonObject AccountTeam::playData(const QString& version) const
{
    static const QRegularExpression numbers("\\A\\d{1,3}(\\.\\d{1,3}){2}");   // (a developer's build has more behind it)
    const QString plain = numbers.match(version).captured();
    if (plain.isEmpty()) return {};
    QJsonArray all;
    for (const DuoMon& mon : mons)
        all.append(QJsonObject{{"species", mon.species}, {"form", mon.form}, {"level", mon.level}, {"ability", mon.ability}, {"nature", mon.nature}, {"item", mon.item},
                               {"moves", ListOf(mon.moves, false)}, {"evs", ListOf(mon.evs, true)}, {"affixes", ListOf(affixesOf(mon), false)}});
    return {{"version", plain}, {"badges", badges}, {"team", all}};
}

// What else an affix's words on the card come from: each one's grade, and the type of the Veteran's
QJsonArray AccountTeam::gradesOf(const DuoMon& mon) const
{
    if (!affixes) return {};
    return {ListOf(mon.prefix_grades, true), ListOf(mon.suffix_grades, true), mon.veteran_type};
}

QByteArray AccountTeam::pictureKey(const QString& player) const
{
    QJsonArray all{player, trainer, rosa};
    for (const DuoMon& mon : mons)
        all.append(QJsonArray{mon.species, mon.form, mon.gender, mon.level, mon.shiny, affixes ? mon.rarity : 0, OwnName(mon),
                              ListOf(affixesOf(mon), false), gradesOf(mon), mon.ball, mon.ability, mon.nature, mon.item, ListOf(mon.moves, false), ListOf(mon.evs, true),
                              ListOf(mon.stats, true)});
    return QCryptographicHash::hash(QJsonDocument(all).toJson(QJsonDocument::Compact), QCryptographicHash::Sha1).toHex();
}
