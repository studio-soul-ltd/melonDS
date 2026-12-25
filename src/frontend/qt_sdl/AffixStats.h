/*
    Duotone: a Pokemon's stats with its affixes' lasting changes in (GPL-3.0, same as melonDS): the
    Swift's Speed, the Stout's defenses. The game stores a stat without them and the battle engine
    adds them, so a screen that shows a stat asks here. The rule is the engine's (duo_affix_stats).
*/
#ifndef AFFIXSTATS_H
#define AFFIXSTATS_H

#include <QJsonArray>
#include <QString>

#include <array>
#include <cstdint>
#include <vector>

#include "AffixScreens.h"
#include "duo_engine.h"

struct AffixStats
{
    // HP, Attack, Defense, Speed, Sp. Atk, Sp. Def (the game's order)
    std::array<uint16_t, 6> stored{}, shown{};   // the game's own numbers; as the battle uses them
    std::array<uint8_t, 6> by{};                 // the affix that changes each (0 none)

    // `stats`: the game's six. No affixes given (or affixes off): shown = stored.
    template <class Stat>
    static AffixStats Of(const std::vector<int>& prefixes, const std::vector<int>& suffixes, const Stat (&stats)[6])
    {
        AffixStats a;
        for (int k = 0; k < 6; k++) a.stored[k] = a.shown[k] = uint16_t(stats[k]);
        std::vector<uint8_t> ids(prefixes.begin(), prefixes.end());
        ids.insert(ids.end(), suffixes.begin(), suffixes.end());
        duo_affix_stats(ids.data(), ids.size(), a.stored.data(), a.shown.data(), a.by.data());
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
