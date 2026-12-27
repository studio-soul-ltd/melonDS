/*
    Duotone: which affix effect shows on which Pokemon now (GPL-3.0, same as melonDS). AffixStage.h.
*/
#include "AffixStage.h"
#include "AffixLooks.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
const int White = 16;                   // BattleSprites: all white
const double WakeTime = 0.6;            // an aura fading in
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
    arrive(f);
    for (const Act& a : f.acts)
        queue.push_back({a, clock, int(std::count_if(f.places.begin(), f.places.end(), [&](const Place& p) { return p.ours != a.ours; }))});
    if (up && f.fast && !up->first && up->since >= TabRead && (f.asked || !queue.empty())) up->since = std::max(up->since, BannerTime - TabAway);
    if (up && up->since >= BannerTime) up.reset();
    nextBanner();
}

// The battle's clock and the banner's, one frame on.
void AffixStage::tick(const Frame& f)
{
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
    while (!up && !queue.empty())
    {
        const Waiting next = queue.front();
        queue.pop_front();
        const bool first = readable() && !seen.count({next.act.ours, next.act.affix});
        const double wake = clock + (first && last.on ? CutInAway : 0);
        Known& k = known[next.act.mon];
        k.shown.emplace(next.act.affix, wake);
        if (!first && clock - next.at > TabWait) continue;
        k.acted = next.act.affix;
        k.actedAt = wake;
        if (first) seen.insert({next.act.ours, next.act.affix});
        if (!last.on) continue;
        const auto mon = last.mons.find(next.act.mon);
        const AffixLook* look = AffixLook::Of(next.act.affix);
        up = Banner{next.act.affix, next.act.ours, first, mon == last.mons.end() ? QString() : mon->second.name,
                    look ? QString(look->says(next.act.changed, next.there)) : QString(), 0};
        cry = first ? next.act.affix : 0;
        banners.append(QJsonObject{{"affix", up->affix}, {"mon", next.act.mon}, {"ours", up->ours}, {"first", first}, {"says", up->says}});
    }
}

int AffixStage::auraOf(int mon, const Known& k) const
{
    const auto it = last.mons.find(mon);
    if (it == last.mons.end()) return 0;
    const bool ours = std::any_of(standing.begin(), standing.end(), [&](const auto& p) { return p.second.mon == mon && p.second.ours; });
    for (int affix : it->second.auras)
    {
        const auto shown = k.shown.find(affix);
        if (ours || (shown != k.shown.end() && shown->second <= clock)) return affix;
    }
    return 0;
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
    if (!last.battle || !last.on || place == standing.end()) return m;
    const auto k = known.find(place->second.mon);
    const auto mon = last.mons.find(place->second.mon);
    if (k == known.end() || mon == last.mons.end() || k->second.waiting) return m;
    if (!k->second.plain)
    {
        m.tier = mon->second.tier;
        m.entered = clock - k->second.entered;
    }
    m.affix = auraOf(place->second.mon, k->second);
    double from = entranceEnd(place->second.mon, k->second);
    if (const auto shown = k->second.shown.find(m.affix); !place->second.ours && shown != k->second.shown.end()) from = std::max(from, shown->second);
    m.strength = std::clamp((clock - from) / WakeTime, 0.0, 1.0);
    if (m.affix && m.affix == k->second.acted && clock >= k->second.actedAt) m.acted = clock - k->second.actedAt;
    return m;
}

std::optional<AffixStage::Banner> AffixStage::banner(double now) const
{
    if (!up) return std::nullopt;
    Banner b = *up;
    b.since += std::max(0.0, now - last.now);
    if (b.since >= BannerTime) return std::nullopt;
    return b;
}

// Too fast to read is too fast to hear: our sounds play at normal speed, and would pile up.
int AffixStage::takeCry()
{
    if (!up || up->since < CryAt) return 0;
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
                                  {"acted", m.acted}, {"tier", m.tier}, {"entered", m.entered}});
    }
    QJsonObject o{{"pace", pace}, {"places", places}, {"entrances", entrances}, {"banners", banners}, {"waiting", int(queue.size())}};
    if (up) o["banner"] = QJsonObject{{"affix", up->affix}, {"ours", up->ours}, {"first", up->first}, {"who", up->who}};
    return o;
}
