/*
    Duotone: Search's filters on the PC page (GPL-3.0, same as melonDS): a name or species typed,
    a rarity, a type, all together. One set for the page: the Search window sets them, the game's
    boxes dim what they don't take (and the jump tiles count it), the store's results page lists
    what they take (MenuPCResults.h).
*/
#ifndef MENUPCFILTERS_H
#define MENUPCFILTERS_H

#include <QString>
#include <QStringList>

#include "AffixScreens.h"
#include "MenuPCGame.h"

namespace PcPage
{
struct PcFilters
{
    QString text;      // part of a name or a species name (case ignored)
    int tier = -1;     // a rarity (1-4), -1 any
    int type = -1;     // a type, -1 any

    bool any() const { return !text.isEmpty() || tier >= 0 || type >= 0; }
    void clear() { text.clear(); tier = -1; type = -1; }
    bool matches(const Mon& m) const
    {
        if (!m.valid) return false;
        if (tier >= 0 && m.rarity != tier) return false;
        if (type >= 0)
        {
            if (m.egg) return false;
            const auto t = Db().typesOf(m.species);
            if (t[0] != type && t[1] != type) return false;
        }
        if (!text.isEmpty() && !monName(m).contains(text, Qt::CaseInsensitive)
            && !Db().speciesName(m.species).contains(text, Qt::CaseInsensitive))
            return false;
        return true;
    }
    // the filters in words ("Pika" · Gold · Fire), empty when none is set
    QString inWords() const
    {
        QStringList f;
        if (!text.isEmpty()) f << QString("“%1”").arg(text);
        if (tier >= 0) f << AffixScreens::TierName(tier);
        if (type >= 0) f << Db().typeNamed(type);
        return f.join(" · ");
    }
    // names the filters (what was worked out from them is kept while it is the same)
    QString key() const { return QString("%1|%2|%3").arg(text).arg(tier).arg(type); }
};
}  // namespace PcPage

#endif
