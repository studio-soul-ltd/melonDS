/*
    Duotone: which affix effect shows on which Pokemon now (GPL-3.0, same as melonDS). AffixStage.h.
*/
#include "AffixStage.h"
#include "AffixLooks.h"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <utility>

namespace
{
const int White = 16;                   // BattleSprites: all white
const int HoOh = 15;                    // (src/affixes.json)
const double FadeIn = 0.6;              // an aura that was known already, after the entrance; and one that goes out
const double BurstIn = 0.12;            // ... one that comes on
const double TabWait = 3;               // a small tab that couldn't show for this long is old news
const double FrameTime = 1.0 / 60;
const double PaceOver = 0.25;           // seconds: how far back the pace looks
}

void AffixStage::frame(const Frame& f)
{
    if (!f.battle)
    {
        if (last.battle) *this = AffixStage();
        return;
    }
    tick(f);
    last = f;
    if (!f.scene) arrive(f);
    if (!f.scene) goesOut(f);
    for (const Act& a : f.acts)
        queue.push_back({a, clock, int(std::count_if(f.places.begin(), f.places.end(), [&](const Place& p) { return p.ours != a.ours; }))});
    if (up && f.fast && !up->first && up->since >= TabRead && (f.asked || !queue.empty())) up->since = std::max(up->since, BannerTime - TabAway);
    if (up && up->since >= BannerTime) up.reset();
    nextBanner();
}

// The battle's clock and the banner's, one frame on.
void AffixStage::tick(const Frame& f)
{
    if (f.scene) return;
    const double real = last.battle ? std::max(0.0, f.now - last.now) : 0, game = f.fast ? FrameTime : real;
    clock += game;
    if (up) up->since += up->first ? game : std::min(game, TabPace * real);
    if (!f.fast || !last.fast)
    {
        pace = 1;
        gameTime = realTime = PaceOver;
        return;
    }
    const double keep = std::exp(-real / PaceOver);
    gameTime = gameTime * keep + game;
    realTime = realTime * keep + real;
    pace = gameTime / realTime;
}

void AffixStage::arrive(const Frame& f)
{
    std::map<int, Place> now;
    for (const Place& p : f.places)
    {
        now[p.position] = p;
        const auto was = standing.find(p.position);
        if (was != standing.end() && was->second.mon == p.mon) continue;
        // (it only changed places: Ally Switch, a triple's shift)
        if (std::any_of(standing.begin(), standing.end(), [&p](const auto& s) { return s.second.mon == p.mon; })) continue;
        Known& k = known[p.mon];
        k.waiting = true;
        k.ball = k.plain = false;
    }
    standing = std::move(now);
    for (const auto& [position, place] : standing)
    {
        Known& k = known[place.mon];
        if (!k.waiting) continue;
        const auto sprite = std::find_if(f.sprites.begin(), f.sprites.end(), [p = position](const Sprite& s) { return s.position == p; });
        if (sprite == f.sprites.end()) { k.ball = false; continue; }
        if (sprite->white >= White) { k.ball = true; continue; }
        const bool out = k.ball || (f.named && !place.ours);
        if (!out && !f.asked) continue;
        comesOut(place, out);
    }
}

// The auras of what is used up, and those lent.
void AffixStage::goesOut(const Frame& f)
{
    const auto over = [this](const Shown& s) { return clock >= s.until + FadeIn; };
    for (auto& [mon, k] : known)
    {
        if (k.lent && over(k.lent->second)) { k.lent.reset(); k.turned = clock; }
        for (auto it = k.shown.begin(); it != k.shown.end();)
        {
            Shown& s = it->second;
            if (s.spent && f.asked && s.until == Shown::Always && clock >= s.at) s.until = std::max(clock, s.at + AffixGlow::WakeTime);
            if (!over(s)) { ++it; continue; }
            it = k.shown.erase(it);
            k.turned = clock;
        }
    }
}

void AffixStage::comesOut(const Place& place, bool entering)
{
    Known& k = known[place.mon];
    k.waiting = false;
    k.entered = clock;
    k.plain = !entering;
    const auto mon = last.mons.find(place.mon);
    if (!entering || !last.on || mon == last.mons.end()) return;
    entrance = std::max(entrance, mon->second.tier);
    entrances.append(QJsonObject{{"position", place.position}, {"mon", place.mon}, {"ours", place.ours}, {"tier", mon->second.tier}});
}

void AffixStage::nextBanner()
{
    while (!up && !last.scene && !queue.empty())
    {
        const Waiting next = queue.front();
        queue.pop_front();
        const bool first = readable() && !seen.count({next.act.ours, next.act.affix});
        const double wake = clock + (first && last.on ? CutInAway : 0);
        Known& k = known[next.act.mon];
        if (next.act.affix == HoOh)
            for (const auto& [position, place] : standing)
            {
                if (place.mon != next.act.mon && next.act.changed >> place.mon & 1) known[place.mon].lent = {HoOh, {wake, wake + LentTime}};
            }
        else k.shown.emplace(next.act.affix, Shown{wake}).first->second.spent |= next.act.spent;
        if (!first && clock - next.at > TabWait) continue;
        k.acted = next.act.affix;
        k.actedAt = wake;
        if (first) seen.insert({next.act.ours, next.act.affix});
        if (!last.on) continue;
        const auto mon = last.mons.find(next.act.mon);
        const AffixLook* look = AffixLook::Of(next.act.affix);
        up = Banner{next.act.affix, next.act.ours, first, mon == last.mons.end() ? QString() : mon->second.name,
                    look ? QString(look->says(int(std::bitset<32>(next.act.changed).count()), next.there)) : QString(), 0};
        cry = first ? next.act.affix : 0;
        banners.append(QJsonObject{{"affix", up->affix}, {"mon", next.act.mon}, {"ours", up->ours}, {"first", first}, {"says", up->says}});
    }
}

std::optional<std::pair<int, AffixStage::Shown>> AffixStage::auraOf(int mon, const Known& k) const
{
    if (k.lent && k.lent->second.at <= clock) return k.lent;
    const auto it = last.mons.find(mon);
    if (it == last.mons.end()) return std::nullopt;
    for (int affix : it->second.auras)
    {
        const auto shown = k.shown.find(affix);
        if (shown != k.shown.end() && shown->second.at <= clock) return *shown;
    }
    return std::nullopt;
}

double AffixStage::entranceEnd(int mon, const Known& k) const
{
    const auto it = last.mons.find(mon);
    return k.plain ? k.entered : k.entered + AffixGlow::EntranceTime(it == last.mons.end() ? 0 : it->second.tier);
}

AffixGlow::Moment AffixStage::at(int position) const
{
    AffixGlow::Moment m;
    m.now = last.now;
    const auto place = standing.find(position);
    if (!last.battle || !last.on || last.scene || place == standing.end()) return m;
    const auto k = known.find(place->second.mon);
    const auto mon = last.mons.find(place->second.mon);
    if (k == known.end() || k->second.waiting) return m;
    if (mon != last.mons.end() && !k->second.plain)
    {
        m.tier = mon->second.tier;
        m.entered = clock - k->second.entered;
    }
    const auto aura = auraOf(place->second.mon, k->second);
    if (!aura) return m;
    m.affix = aura->first;
    const Shown& shown = aura->second;
    const bool wakes = shown.at >= std::max(k->second.entered, k->second.turned);
    const double from = std::max({shown.at, entranceEnd(place->second.mon, k->second), k->second.turned});
    m.strength = std::clamp((clock - from) / (wakes ? BurstIn : FadeIn), 0.0, 1.0) * std::clamp(1 - (clock - shown.until) / FadeIn, 0.0, 1.0);
    if (wakes && clock >= from) m.woke = clock - from;
    if (m.affix == k->second.acted && clock >= std::max(from, k->second.actedAt)) m.acted = clock - std::max(from, k->second.actedAt);
    return m;
}

std::optional<AffixStage::Banner> AffixStage::banner(double now) const
{
    if (!up || last.scene) return std::nullopt;
    Banner b = *up;
    b.since += std::max(0.0, now - last.now);
    if (b.since >= BannerTime) return std::nullopt;
    return b;
}

// Too fast to read is too fast to hear: our sounds play at normal speed, and would pile up.
int AffixStage::takeCry()
{
    if (!up || last.scene || up->since < CryAt) return 0;
    const int due = std::exchange(cry, 0);
    return readable() ? due : 0;
}

int AffixStage::takeEntrance()
{
    const int due = std::exchange(entrance, 0);
    return readable() ? due : 0;
}

QJsonObject AffixStage::state() const
{
    QJsonArray places;
    for (const auto& [position, place] : standing)
    {
        const AffixGlow::Moment m = at(position);
        places.append(QJsonObject{{"position", position}, {"mon", place.mon}, {"ours", place.ours}, {"aura", m.affix}, {"strength", m.strength},
                                  {"woke", m.woke}, {"acted", m.acted}, {"tier", m.tier}, {"entered", m.entered}});
    }
    QJsonObject o{{"pace", pace}, {"places", places}, {"entrances", entrances}, {"banners", banners}, {"waiting", int(queue.size())}};
    if (up) o["banner"] = QJsonObject{{"affix", up->affix}, {"ours", up->ours}, {"first", up->first}, {"who", up->who}};
    return o;
}
