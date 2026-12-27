/*
    Duotone: a Pokemon's stats with its affixes' lasting changes in (GPL-3.0, same as melonDS): the
    Swift's Speed, the Stout's defenses. The game stores a stat without them and the battle engine
    adds them, so a screen that shows a stat asks here. The rule is the engine's (duo_mon_affix_stats),
    at the affixes' own grades and with the Pokemon's EVs counted: the player's own Pokemon.
*/
#ifndef AFFIXSTATS_H
#define AFFIXSTATS_H

#include <QJsonArray>
#include <QString>

#include <algorithm>
#include <array>
#include <cstdint>

#include "AffixScreens.h"
#include "duo_engine.h"

struct AffixStats
{
    // HP, Attack, Defense, Speed, Sp. Atk, Sp. Def (the game's order)
    std::array<uint16_t, 6> stored{}, shown{};   // the game's own numbers; as the battle uses them
    std::array<uint8_t, 6> by{};                 // the affix that changes each (0 none)

    // `affixesOn`: this save has affixes (the new-game setting). Off, a battle is plain, so the stored
    // numbers are the battle's. (no default: a screen that forgot it would show stats no battle has)
    static AffixStats Of(const DuoMon& mon, bool affixesOn)
    {
        AffixStats a;
        std::copy(mon.stats, mon.stats + 6, a.stored.begin());
        a.shown = a.stored;
        if (affixesOn) duo_mon_affix_stats(&mon, 1, a.shown.data(), a.by.data());
        return a;
    }

    bool changed(int stat) const { return by[stat] != 0; }

    // "▲ +4 from the Swift" (words DRAFT: Playwright's to settle); empty when nothing changes it
    QString line(int stat) const
    {
        if (!changed(stat)) return {};
        const auto affix = AffixScreens::affixOf(by[stat]);
        const int more = int(shown[stat]) - int(stored[stat]);
        return QString::fromUtf8("%1 %2%3 from %4").arg(QString::fromUtf8(more < 0 ? "▼" : "▲")).arg(more < 0 ? "" : "+").arg(more)
            .arg(affix ? affix->name : QString("an affix"));
    }

    // (tests: the six as shown, and the line under each)
    QJsonArray shownJson() const { QJsonArray a; for (int v : shown) a.append(v); return a; }
    QJsonArray linesJson() const { QJsonArray a; for (int k = 0; k < 6; k++) a.append(line(k)); return a; }
};

#endif
