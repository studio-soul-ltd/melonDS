/*
    Duotone: what putting a carried Pokemon down on the island does (GPL-3.0, same as melonDS):
    MenuPCIslandDrop.h's rule, and the island page's carrying (MenuPCIsland.h "the aim", "the
    pad"): where it is aimed, the pad's marker, and carrying a plan out.
*/
#include "MenuPCIslandDrop.h"

#include <QLineF>
#include <algorithm>
#include <cmath>

#include "MenuPCIsland.h"
#include "MenuPCStore.h"

namespace PcPage
{
namespace
{
// the pad's marker: a step is half a tile on the ground (world units: a tile is 16), never under
// this many page pixels (zoomed far out); it starts this far above the strip's row (a fraction of
// the area's shorter side)
constexpr qreal AimStepUnits = 8, AimStepMin = 6, AimAboveStrip = 0.12;
}  // namespace

DropPlan PlanDrop(const Carried& c, const PocketIsland::Under& under, const std::vector<PocketIsland::OnScreen>& shown,
                  const std::vector<int>& ways)
{
    if (under.own) return {};   // (let go on itself: the ground under it is behind its feet)
    if (under.member >= 0 && under.member != c.id)
    {
        const auto o = std::find_if(shown.begin(), shown.end(), [&](const PocketIsland::OnScreen& s) { return s.id == quint32(under.member); });
        const bool away = std::find(ways.begin(), ways.end(), PcStore::memberKey(quint32(under.member))) != ways.end();
        if (o != shown.end() && o->spot.on() && !away)
        {
            if (c.party) return {DropPlan::Is::Swap, under.member, o->spot};
            if (o->spot.place == c.from.place) return {DropPlan::Is::Trade, under.member, o->spot};
        }
        // (one of another Place, or on its way: it stands beside it, on the free ground found)
    }
    if (under.onObstacle() && !c.party)
    {
        DropPlan plan{DropPlan::Is::AskClear};
        plan.tile = under.obstacle;
        return plan;
    }
    if (!under.spot.on() || under.spot.near(c.from, SameSpot)) return {};
    return {DropPlan::Is::Place, -1, under.spot};
}

Carried PcIsland::carried() const
{
    if (carry.is == Carry::Is::Nothing) return {};
    if (!PcStore::isMember(carry.key)) return {true, -1, {}};
    return {false, qint64(PcStore::memberId(carry.key)), carry.from};
}

std::optional<QPointF> PcIsland::aimPoint() const
{
    if (carry.is == Carry::Is::Dragged) return carry.at;
    if ((carry.is == Carry::Is::Held || factory.placing()) && focus.on == Focus::On::Aim) return aimPad;
    return std::nullopt;
}

PlaceSpot PcIsland::markerFor(const DropPlan& plan) const
{
    if (plan.is == DropPlan::Is::Place) return plan.at;
    // (nothing would move: an island one stays where it stands, the ring says so; a party one
    // off the Places shows none)
    if (plan.is == DropPlan::Is::Nothing && aimPoint()) return carried().from;
    return {};
}

void PcIsland::carryOut(const Carry& c, const DropPlan& plan, QPointF at)
{
    if (!view.monAt(c.key)) return;
    const int with = plan.with >= 0 ? PcStore::memberKey(quint32(plan.with)) : -1;
    switch (plan.is)
    {
    case DropPlan::Is::Nothing: return;
    case DropPlan::Is::Swap:
        // (the store keeps the spot for the newcomer: Pocket::swap)
        poofWhenThere(c.key, plan.at);
        view.moveTo(c.key, with);
        return;
    case DropPlan::Is::Trade:
        poofWhenThere(c.key, plan.at);
        poofWhenThere(with, c.from);
        view.tradeSpots(c.key, c.from, with, plan.at);
        return;
    case DropPlan::Is::AskClear:
        // asked first (review S1): the land card beside it, the carried one back where it was;
        // "Clear with" is the confirmation, and the card says who can
        land.openAt(plan.tile, at);
        view.say("Who should clear it?");
        return;
    case DropPlan::Is::Place:
        poofWhenThere(c.key, plan.at);
        view.placeAt(c.key, plan.at);
        return;
    }
}

void PcIsland::poofWhenThere(int key, PlaceSpot spot)
{
    const Mon* m = view.monAt(key);
    if (m) landings.push_back({m->pid, spot, clock.elapsed()});
}

QPointF PcIsland::aimStart(const QRectF& row) const
{
    // above the row, then onto the nearest Place's ground (above the strip may be the sea: no
    // ring would show there)
    const qreal x = row.isEmpty() ? clearArea.center().x() : row.center().x();
    const QPointF at(x, clearArea.bottom() - std::min(clearArea.width(), clearArea.height()) * AimAboveStrip);
    qreal best = -1;
    QPointF onPlace = at;
    const PocketIsland::Answer now = answerNow();
    for (const PocketIsland::PlaceShown& pl : now.places)
    {
        const QRectF r = toPage.mapRect(pl.rect) & clearArea;
        if (r.isEmpty()) continue;
        const QPointF edge(std::clamp(at.x(), r.left(), r.right()), std::clamp(at.y(), r.top(), r.bottom()));
        const QPointF in = edge + (r.center() - edge) * 0.25;   // (a little in from its edge)
        const qreal d = QLineF(in, at).length();
        if (best < 0 || d < best) { best = d; onPlace = in; }
    }
    return onPlace;
}

void PcIsland::aimAt(QPointF at)
{
    focus = {Focus::On::Aim, 0};
    aimPad = at;
    moveAim(0, 0);   // (kept inside the island's clear part)
}

void PcIsland::moveAim(int dx, int dy)
{
    // a half-tile step on the ground, as the camera shows it now (its zoom: half the view's
    // height, world units), never too small to see move
    const PocketIsland::Answer a = answerNow();
    qreal step = AimStepMin;
    if (a.zoom > 0 && a.pixels.height() > 0)
        step = std::max(AimStepMin, AimStepUnits * a.pixels.height() / 2 / a.zoom * toPage.m11());
    const QPointF at = aimPad + QPointF(dx * step, dy * step);
    // down past the island's bottom: the strip's row under it (a carried Pokemon's: a machine
    // being placed stays on the island)
    if (dy > 0 && at.y() > clearArea.bottom() && carry.is == Carry::Is::Held)
    {
        int best = -1;
        for (int i = 0; i < 6; i++)
            if (!stripShown[size_t(i)].isEmpty()
                && (best < 0 || std::abs(stripShown[size_t(i)].center().x() - at.x()) < std::abs(stripShown[size_t(best)].center().x() - at.x())))
                best = i;
        if (best >= 0) { focus = {Focus::On::Strip, best}; return; }
    }
    // near an edge the camera follows (the ground moves under the marker, which stays inside)
    aimPad = at + follow(QRectF(at, QSizeF()));
}
}  // namespace PcPage
