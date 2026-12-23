/*
    Duotone: the clouds of a day (CloudDays.h).
*/
#include "CloudDays.h"

#include <cmath>
#include <cstdint>

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace WorldLooks
{
namespace
{
const char* const SeasonNames[Seasons] = {"spring", "summer", "autumn", "winter"};
enum Draw : std::uint64_t { IsClear, Size, Cover, Soft, Wind };     // a day's draws

// 0 ..< 1 from a day and one of its draws, the same on every machine (splitmix64).
double Chance(long long day, Draw draw)
{
    std::uint64_t x = (std::uint64_t(day) * 8 + draw) + 0x9E3779B97F4A7C15ull;
    x = (x ^ x >> 30) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ x >> 27) * 0x94D049BB133111EBull;
    return double((x ^ x >> 31) >> 11) / double(1ull << 53);
}

// ... for a number of the clouds: evenly spread over the days, and never near the day before's. A
// golden step a day is always 0.38 or more away; the day's own chance moves it by up to a tenth.
double Spread(long long day, Draw draw)
{
    const double at = double(day) * 0.6180339887498949 + draw * 0.29 + 0.1 * Chance(day, draw);
    return at - std::floor(at);
}
}

const char* Name(Season s) { return SeasonNames[s]; }

std::string CloudDays::load(const QJsonValue& given)
{
    if (given.isUndefined()) { seasons.reset(); return ""; }
    if (!given.isObject()) return "skies: not a set of seasons";
    const QJsonObject skies = given.toObject();
    std::array<Days, Seasons> next;
    for (const QString& key : skies.keys())
    {
        bool known = key.startsWith('_');   // (a note)
        for (const char* name : SeasonNames) known |= key == QLatin1String(name);
        if (!known) return "skies." + key.toStdString() + ": no such season";
    }
    for (int s = 0; s < Seasons; s++)
    {
        const std::string where = std::string("skies.") + SeasonNames[s];
        const QJsonObject season = skies[SeasonNames[s]].toObject();
        next[s].clear = float(season["clear"].toDouble(-1));
        if (!(next[s].clear >= 0 && next[s].clear <= 1)) return where + ".clear: a share of its days, 0 to 1";
        constexpr double Any = 1e6;
        const struct { const char* name; Range& range; double most; } numbers[] = {
            {"size", next[s].size, Any}, {"cover", next[s].cover, 1}, {"soft", next[s].soft, 0.5}, {"wind", next[s].wind, Any}};
        for (const auto& [name, range, most] : numbers)
        {
            const QJsonArray a = season[name].toArray();
            if (a.size() != 2 || !a[0].isDouble() || !a[1].isDouble() || !(a[0].toDouble() > 0 && a[0].toDouble() <= a[1].toDouble() && a[1].toDouble() <= most))
                return where + "." + name + ": [least, most], above 0" + (most < Any ? " and at most " + QString::number(most).toStdString() : "");
            range = {float(a[0].toDouble()), float(a[1].toDouble())};
        }
    }
    seasons = next;
    return "";
}

std::optional<DayClouds> CloudDays::at(Season season, long long day) const
{
    if (!seasons) return std::nullopt;
    const Days& days = (*seasons)[season];
    const auto in = [&](const Range& r, Draw draw) { return r[0] + (r[1] - r[0]) * float(Spread(day, draw)); };
    return DayClouds {Chance(day, IsClear) < days.clear, in(days.size, Size), in(days.cover, Cover), in(days.soft, Soft), in(days.wind, Wind)};
}
}
