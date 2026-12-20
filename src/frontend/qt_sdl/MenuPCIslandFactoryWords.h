/*
    Duotone: the factory cards' words (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md
    "Plan: piece 4c-2", "Built: Build's rows a page at a time", "Built: More space in the Build menu").

    The store's facts (duo_pocket_factory's answer: a machine, an offer, a cost, the Crates) in the
    words the factory cards (MenuPCIslandFactory.h) say them: each a function of the facts alone.
*/
#ifndef MENUPCISLANDFACTORYWORDS_H
#define MENUPCISLANDFACTORYWORDS_H

#include <optional>

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

namespace PcPage::FactoryWords
{
// "2 Wood, 1 Stone" (empty: `none`)
QString Amounts(const QJsonArray& list, const QString& none = QString());

// a cost, saying when the Bag pays part of it (the rules' split, duo_pocket_factory's from_bag
// and short: the Crates first, then the Materials in the Bag): "8 Planks (3 from the Bag)", "8
// Planks (5 of 8)" when both together are short
QString CostWords(const QJsonArray& cost);

// " · needs 3 badges" (empty when none are needed)
QString Needs(int badges);

// a batch's time at `rate` (one-unit seconds a second: duo_pocket_factory's rate_alone or rate_worked)
QString BatchTime(const QJsonObject& m, int rate);

// which card a machine has (duo_pocket_factory's `card`, decided there once: review finding 6
// of the ore piece): every part of the machine card follows it (4c-3b: a crate's is the Crate
// Terminal, a plant's its fruit)
enum class CardKind { Machine, Node, NodeWithBuilding, Crate, Plant };
CardKind KindOf(const QJsonObject& m);

// a route's end in words: "the house", "the Wooden Crate", "the Sawmill"
QString EndName(const QJsonObject& info, const QJsonValue& end);

// a node's line about the building that can go over it: "Build over it: Mine · 20 Stone, 10
// Planks · needs 3 badges" (empty: none fits); no article, so any name reads right (finding 7)
QString BuildOverWords(const QJsonObject& m);

// a building's line about its next upgrade: "Upgrade 2 of 3: 10 Bricks, 10 Iron Ore · needs 4 badges"
QString UpgradeWords(const QJsonObject& m);

// an island upgrade (duo_pocket_factory's `upgrades`: More space) in words, by what it does (its
// `effect`): its Build row's name, "More space (+8 Pokemon)", and the line said once it is built,
// "The island has room for 8 more Pokemon.". None: an effect with no words here, so no row (the
// game's catalog has no other: Playwright, 2026-12-20, badge upgrades dropped except More space)
struct IslandUpgrade
{
    QString name, built;
};
std::optional<IslandUpgrade> IslandUpgradeWords(const QJsonObject& upgrade);

// the Crates' fill and contents (the Crate Terminal, duo_pocket_factory's `crates`): "Your Crates
// (the house and 2 crates): 7 of 30 kinds", then what they hold
QString CratesWords(const QJsonObject& crates);

// a plant's ripening: "3 of 6 ripe · one ripens every 15 min (+25 %: 1 helper)"
QString RipeWords(const QJsonObject& m);

// who picks a plant: "Picked by the free Pokemon of the Meadow · Grass, Bug or Flying types pick
// it faster"
QString PickedByWords(const QJsonObject& m);
}  // namespace PcPage::FactoryWords

#endif
