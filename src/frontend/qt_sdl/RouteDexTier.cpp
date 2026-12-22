/*
    Duotone: the party tier in the route Pokedex (GPL-3.0, same as melonDS). RouteDexTier.h.
*/
#include "RouteDexTier.h"

#include <algorithm>

#include <QJsonArray>
#include <QJsonDocument>

#include "AffixScreens.h"
#include "GameData.h"
#include "MenuScreens.h"

extern "C" {
char* duo_wild_info(int zone, int file, int tier);
int duo_wild_level(int zone, int tier, int level);
void duo_string_free(char* s);
}

namespace RouteDexTier
{
namespace
{
const char* TierKeys[5] = {"plain", "trained", "gifted", "champion", "legendary"};   // duo_wild_info's odds rows' keys

void Row(const QJsonValue& v, double* out)
{
    const QJsonObject t = v.toObject();
    for (int k = 0; k < 5; k++) out[k] = t[TierKeys[k]].toDouble();
}
QJsonArray RowJson(const double* row)
{
    QJsonArray r;
    for (int k = 0; k < 5; k++) r.append(row[k]);
    return r;
}
QString Range(int lo, int hi) { return lo == hi ? QString::number(lo) : QString("%1–%2").arg(lo).arg(hi); }
}  // namespace

QString Wild::strongWords() const
{
    return strongOf > 0 ? QString("%1 in %2 strong").arg(strongTimes).arg(strongOf) : QString("strong");
}

int Wild::levelAt(int level) const
{
    const int at = zone >= 0 ? duo_wild_level(zone, tier, level) : -1;
    return at >= 0 ? at : level;   // (-1: a level or zone the engine refuses: as written)
}

void Wild::toJson(QJsonObject& o) const
{
    if (!known) return;
    o["odds"] = RowJson(odds);
    o["tier"] = tier;
    if (dungeon)
    {
        o["strong"] = RowJson(strong);
        o["strong_chance"] = QJsonArray{strongTimes, strongOf};
        o["strong_step"] = strongStep;
    }
    QJsonArray only;
    for (const TierOnly& to : tierOnly)
        only.append(QJsonObject{{"species", to.species}, {"from", to.from}, {"percent", to.percent}, {"reached", to.reached},
                                {"party_level", to.partyLevel}, {"lo", to.lo}, {"hi", to.hi}});
    o["tier_only"] = only;
}

void WildAsker::reset(int t)
{
    tier = t;
    answers.clear();
}

Wild WildAsker::of(const std::vector<std::pair<int, int>>& asks)
{
    Wild w;
    w.tier = tier;
    std::set<int> listed;
    for (const auto& ask : asks)
    {
        auto it = answers.find(ask);
        if (it == answers.end())
        {
            QJsonObject o;
            if (char* text = duo_wild_info(ask.first, ask.second, tier))
            {
                o = QJsonDocument::fromJson(QByteArray(text)).object();
                duo_string_free(text);
            }
            it = answers.emplace(ask, o).first;
        }
        const QJsonObject& o = it->second;
        if (o.isEmpty()) continue;
        const bool dungeon = o["dungeon"].toBool();
        if (!w.known || (dungeon && !w.dungeon))   // (a dungeon's zone speaks for the place)
        {
            w.known = true;
            w.dungeon = dungeon;
            w.zone = ask.first;
            w.cave = o["habitat"].toString().contains("cave");
            Row(o["odds"], w.odds);
            if (dungeon)
            {
                Row(o["strong_odds"], w.strong);
                const QJsonArray ch = o["strong_chance"].toArray();
                w.strongTimes = ch.size() == 2 ? ch[0].toInt() : 0;
                w.strongOf = ch.size() == 2 ? ch[1].toInt() : 0;
                w.strongStep = o["strong_step"].toInt();
            }
        }
        for (const auto& v : o["tier_only"].toArray())
        {
            const QJsonObject t = v.toObject();
            TierOnly to;
            to.species = t["species"].toInt();
            if (!to.species || !listed.insert(to.species).second) continue;
            to.from = std::clamp(t["from_index"].toInt(), 0, 4);
            to.percent = t["percent"].toInt();
            to.reached = t["reached"].toBool();
            const QJsonArray lv = t["levels"].toArray();   // (already at the tier: the engine's)
            to.partyLevel = lv.size() != 2;
            if (!to.partyLevel) { to.lo = lv[0].toInt(); to.hi = lv[1].toInt(); }
            w.tierOnly.push_back(to);
        }
    }
    return w;
}

QStringList DungeonLevels::chips() const
{
    if (hi <= 0) return {};
    if (strongHi > hi) return {QString("Wild Lv %1").arg(Range(lo, hi)), QString("Strong Lv %1").arg(Range(strongLo, strongHi))};
    // (a strong one keeps its written level when the party is low: maybe under the tier's ordinary ones)
    return {QString("Wild Lv %1").arg(Range(strongHi > 0 ? std::min(lo, strongLo) : lo, hi))};
}

DungeonLevels LevelsIn(int zone, int tier, int strongest, const std::vector<RouteDex::Entry>& written)
{
    // {lowest, highest} written, as the engine takes them: the grass / cave floor (method 0) and the
    // patches (2) can be strong, every other kind can't
    uint8_t ground[2] = {100, 0}, patches[2] = {100, 0}, others[2] = {100, 0};
    for (const RouteDex::Entry& e : written)
    {
        uint8_t* range = e.method == 0 ? ground : e.method == 2 ? patches : others;
        range[0] = std::min<int>(range[0], e.minLv);
        range[1] = std::max<int>(range[1], e.maxLv);
    }
    DungeonLevels l;
    DuoWildLevels at;
    auto orNone = [](const uint8_t* range) { return range[1] ? range : nullptr; };
    if (!ground[1] || !duo_wild_levels(zone, tier, strongest, ground, orNone(patches), orNone(others), &at)) return l;
    l.lo = at.ordinary[0]; l.hi = at.ordinary[1];
    l.strongLo = at.strong[0]; l.strongHi = at.strong[1];
    return l;
}

void LevelsAtTier(std::vector<Card>& cards, const Wild& w)
{
    for (Card& cd : cards)
        if (!cd.tierFrom) { cd.lo = w.levelAt(cd.lo); cd.hi = w.levelAt(cd.hi); }
}

void AddTierOnly(std::vector<Card>& cards, int method, const Wild& w)
{
    for (const TierOnly& t : w.tierOnly)
    {
        Card cd;
        cd.species = t.species;
        cd.method = method;
        cd.lo = t.lo; cd.hi = t.hi; cd.chance = t.percent;
        cd.tierFrom = t.from;
        cd.tierLocked = !t.reached;
        cd.partyLevel = t.partyLevel;
        cards.push_back(cd);
    }
}

QString GroupSum::levels() const { return lo > hi ? QString("your party's") : Range(lo, hi); }

GroupSum Sum(const std::vector<Card>& cards)
{
    GroupSum s;
    for (const Card& cd : cards)
    {
        if (!Counts(cd)) continue;   // (not known yet)
        if (!cd.partyLevel) { s.lo = std::min(s.lo, cd.lo); s.hi = std::max(s.hi, cd.hi); }
        s.kinds.insert(cd.species);
    }
    return s;
}

CardFace FaceOf(const Card& cd, int status, bool isNew, const char* methodChip, const MenuStyle::Theme& t)
{
    CardFace f;
    f.known = Counts(cd);
    f.status = f.known ? status : 0;   // (a "?" card keeps its species to itself)
    f.isNew = f.known && isNew;
    const QString tierWord = cd.tierFrom ? AffixScreens::TierName(cd.tierFrom) : QString();
    f.name = f.known ? GameData::SpeciesNamed(cd.species) : QString("%1 party").arg(tierWord);
    f.title = f.known ? f.name : tierWord;
    f.levels = cd.partyLevel ? QString("YOUR LV") : QString("LV %1").arg(Range(cd.lo, cd.hi));
    f.levelsLine = f.known ? f.levels : QString("PARTY · %1").arg(f.levels);
    f.levelsWords = cd.partyLevel ? QString("your party's") : Range(cd.lo, cd.hi);
    if (cd.tierFrom)
    {
        f.tierColour = AffixScreens::TierColor(cd.tierFrom);
        f.onlyWith = QString("a %1 party").arg(tierWord);
    }
    if (f.known)
    {
        // a tier-only species: its tier's chip (the colour names the tier); else the method's
        f.chip = cd.tierFrom ? tierWord : QString(methodChip);
        f.chipColour = cd.tierFrom ? f.tierColour : t.textDim;
    }
    return f;
}

QJsonObject CardJson(const Card& cd, const CardFace& f)
{
    QJsonObject cj{{"species", cd.species}, {"name", f.name},     {"method", cd.method}, {"lo", cd.lo},
                   {"hi", cd.hi},           {"chance", cd.chance}, {"status", f.status},  {"new", f.isNew}};
    if (cd.tierFrom)
    {
        cj["tier_from"] = cd.tierFrom;
        cj["tier_locked"] = cd.tierLocked;
        cj["party_level"] = cd.partyLevel;
    }
    return cj;
}

QString OddsLabel(const QString& what, const PartyTierView::Now& tier)
{
    if (!tier.known || tier.tier <= 0) return QString("%1 · no party tier").arg(what);
    return QString("%1 · %2 party").arg(what, tier.word);
}
}  // namespace RouteDexTier
