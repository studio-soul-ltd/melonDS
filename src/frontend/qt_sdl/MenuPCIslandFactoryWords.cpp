/*
    Duotone: the factory cards' words (GPL-3.0, same as melonDS): MenuPCIslandFactoryWords.h.
*/
#include "MenuPCIslandFactoryWords.h"

#include <algorithm>

#include <QStringList>

#include "MenuPCIslandFit.h"
#include "MenuPCIslandLand.h"
#include "MenuPCStore.h"

namespace PcPage::FactoryWords
{
QString Amounts(const QJsonArray& list, const QString& none)
{
    QStringList parts;
    for (const auto& v : list)
    {
        const QJsonObject a = v.toObject();
        parts << QString("%1 %2").arg(a["count"].toInt()).arg(ThingName(a));
    }
    return parts.isEmpty() ? none : parts.join(", ");
}

QString CostWords(const QJsonArray& cost)
{
    QStringList parts;
    for (const auto& v : cost)
    {
        const QJsonObject a = v.toObject();
        const int count = a["count"].toInt(), bag = a["from_bag"].toInt(), shortBy = a["short"].toInt();
        QString part = QString("%1 %2").arg(count).arg(ThingName(a));
        if (shortBy > 0) part += QString(" (%1 of %2)").arg(count - shortBy).arg(count);
        else if (bag > 0) part += QString(" (%1 from the Bag)").arg(bag);
        parts << part;
    }
    return parts.isEmpty() ? QString("free") : parts.join(", ");
}

QString Needs(int badges)
{
    return badges > 0 ? QString(" · needs %1 badge%2").arg(badges).arg(badges == 1 ? "" : "s") : QString();
}

QString BatchTime(const QJsonObject& m, int rate)
{
    return Duration((m["seconds"].toInt() + std::max(rate, 1) - 1) / std::max(rate, 1));
}

CardKind KindOf(const QJsonObject& m)
{
    const QString card = m["card"].toString();
    if (card == "node") return CardKind::Node;
    if (card == "node_with_building") return CardKind::NodeWithBuilding;
    if (card == "crate") return CardKind::Crate;
    if (card == "plant") return CardKind::Plant;
    return CardKind::Machine;
}

QString EndName(const QJsonObject& info, const QJsonValue& end)
{
    if (end.isString()) return "the house";
    const QJsonValue id = end.isObject() ? end.toObject()["crate"] : end;
    for (const auto& v : info["machines"].toArray())
        if (v.toObject()["id"] == id) return QString("the %1").arg(v.toObject()["name"].toString());
    return "?";
}

QString BuildOverWords(const QJsonObject& m)
{
    const QJsonArray offers = m["can_build"].toArray();
    if (offers.isEmpty()) return {};
    const QJsonObject o = offers[0].toObject();
    return QString("Build over it: %1 · %2%3").arg(o["name"].toString(), CostWords(o["cost"].toArray()), Needs(o["badges"].toInt()));
}

QString UpgradeWords(const QJsonObject& m)
{
    const QJsonObject b = m["building"].toObject();
    const QJsonObject next = b["next"].toObject();
    if (next.isEmpty()) return QString("Fully upgraded (%1 of %1).").arg(b["steps"].toInt());
    return QString("Upgrade %1 of %2: %3%4")
        .arg(b["step"].toInt() + 1)
        .arg(b["steps"].toInt())
        .arg(CostWords(next["cost"].toArray()), Needs(next["badges"].toInt()));
}

std::optional<IslandUpgrade> IslandUpgradeWords(const QJsonObject& upgrade)
{
    // (the effect as duo_pocket_stations' EffectView writes it: {"space": N})
    const QJsonValue space = upgrade["effect"].toObject()["space"];
    if (!space.isDouble()) return std::nullopt;
    const int by = space.toInt();
    return IslandUpgrade{QString("More space (+%1 Pokemon)").arg(by), QString("The island has room for %1 more Pokemon.").arg(by)};
}

QString CratesWords(const QJsonObject& crates)
{
    const int others = std::max(0, int(crates["holders"].toArray().size()) - 1);
    const QString where = others == 0 ? QString("the house") : QString("the house and %1 crate%2").arg(others).arg(others == 1 ? "" : "s");
    return QString("Your Crates (%1): %2 of %3 kinds").arg(where).arg(crates["used"].toInt()).arg(crates["kinds"].toInt());
}

QString RipeWords(const QJsonObject& m)
{
    const QJsonObject plant = m["plant"].toObject();
    int ripe = 0;
    for (const auto& v : m["output"].toArray()) ripe += v.toObject()["count"].toInt();
    const int alone = plant["seconds"].toInt(), now = std::max(1, plant["seconds_now"].toInt()), helpers = plant["helpers"].toInt();
    QString words = QString("%1 of %2 ripe · one ripens every %3").arg(ripe).arg(plant["holds"].toInt()).arg(Duration(now));
    if (helpers > 0)
        words += QString(" (+%1 %: %2 helper%3)").arg(qRound((double(alone) / now - 1) * 100)).arg(helpers).arg(helpers == 1 ? "" : "s");
    return words;
}

QString PickedByWords(const QJsonObject& m)
{
    const QJsonObject plant = m["plant"].toObject();
    const QJsonValue place = plant["place"];
    const QString by = place.isString() ? QString("Picked by the free Pokemon of the %1").arg(PcStore::placeName(place.toString()))
                                        : QString("Picked by the free Pokemon of the nearest Place");
    const QJsonArray types = plant["pickers"].toArray();
    return types.isEmpty() ? by : QString("%1 · %2 types pick it faster").arg(by, TypesOr(types));
}
}  // namespace PcPage::FactoryWords
