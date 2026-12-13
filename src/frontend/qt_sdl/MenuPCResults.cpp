/*
    Duotone: the store's Search, its results page and its Move-to window (GPL-3.0, same as
    melonDS): PcResults (MenuPCResults.h).
*/
#include "MenuPCResults.h"

#include "AffixScreens.h"
#include "MenuGadgets.h"
#include "MenuPCDraw.h"
#include "MenuPCGrid.h"

using namespace MenuStyle;
using namespace MenuGadgets;

namespace PcPage
{
const std::vector<int>& PcResults::rows(const Match& match, const QString& key) const
{
    if (foundView != store.generation() || foundKey != key)
    {
        found = store.find(match);
        foundView = store.generation();
        foundKey = key;
    }
    return found;
}

void PcResults::paintList(Paint& w, const std::vector<int>& rowsNow, const QString& filters, const QString& toParty)
{
    QPainter& p = w.p;
    const Canvas& c = w.c;
    const Theme& t = w.t;
    const QRectF& in = w.in;
    if (w.keep) shown = rowsNow;
    const int n = int(rowsNow.size());
    Font(p, c, 20);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, "In the Pocket Dimension", t.title);
    Font(p, c, 13);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignRight | Qt::AlignVCenter,
         filters.isEmpty() ? QString("%1 Pokemon").arg(n) : QString("%1 found · %2").arg(n).arg(filters), t.textDim);
    list = QRectF(in.left(), in.top() + c.u(40), in.width(), in.height() - c.u(40) - w.buttonH - c.u(12));
    Card(p, c, list, t);
    const qreal rh = c.u(c.phone ? 62 : 52);
    const int fit = std::max(1, int((list.height() - c.u(12)) / rh));
    scroll_.layout(rh, fit, n);
    scroll_.step();
    const int top = scroll_.top();
    p.save();
    p.setClipRect(list);
    const qreal abw = c.u(c.phone ? 108 : 92), gap = c.u(6);
    for (int k = top; k < n && k < top + scroll_.drawCount(); k++)
    {
        const int key = rowsNow[k];
        const Mon* m = store.own(key);
        const QRectF r(list.left() + c.u(6), list.top() + c.u(6) + (k - top) * rh - scroll_.offsetPx(), list.width() - c.u(12), rh - c.u(6));
        const int base = RowIds + k * RowStride;
        Tile(p, c, r, c.u(10), t, true, w.focused(base + RowTap));
        if (w.keep) w.hit(base + RowTap, r.intersected(list));
        if (!m) continue;
        const qreal isz = r.height() - c.u(6);
        DrawMonIcon(p, QRectF(r.left() + c.u(4), r.top() + c.u(3), isz, isz), *m);
        const qreal tx = r.left() + c.u(4) + isz + c.u(8), tw = r.right() - 3 * (abw + gap) - tx;
        Font(p, c, c.phone ? 15 : 14);
        Text(p, QRectF(tx, r.top() + c.u(4), tw, r.height() / 2 - c.u(4)), Qt::AlignLeft | Qt::AlignVCenter, monName(*m),
             m->rarity > 0 ? AffixScreens::TierColor(m->rarity) : t.text);
        Font(p, c, 11);
        Text(p, QRectF(tx, r.center().y(), tw, r.height() / 2 - c.u(4)), Qt::AlignLeft | Qt::AlignVCenter,
             QString("%1%2").arg(m->egg ? QString() : QString("Lv. %1 · ").arg(m->level)).arg(store.placeLabel(store.placeOfKey(key))), t.textDim);
        // the row's actions, left to right; Release can't be used on an Egg (the game refuses it)
        const struct { Row row; QString label; bool enabled; } acts[3] = {
            {RowParty, toParty, true}, {RowMove, "Move", true}, {RowRelease, "Release", !m->egg}};
        for (int a = 0; a < 3; a++)
        {
            const QRectF br(r.right() - (3 - a) * (abw + gap), r.top() + c.u(6), abw, r.height() - c.u(12));
            const int id = base + acts[a].row;
            const bool release = acts[a].row == RowRelease;
            Button(p, c, br, t, acts[a].label, acts[a].enabled, w.focused(id), false, c.phone ? 14 : 12,
                   release && acts[a].enabled ? ReleaseFill : QColor());
            if (w.keep && acts[a].enabled) w.hit(id, br.intersected(list));
        }
    }
    if (n == 0)
    {
        Font(p, c, 14);
        Text(p, list, Qt::AlignCenter, filters.isEmpty() ? "No one lives here yet." : "No one matches.", t.textDim);
    }
    p.restore();
}

std::vector<std::pair<int, QString>> PcResults::buttons(bool filtersSet) const
{
    std::vector<std::pair<int, QString>> bs;
    if (scroll_.maxTop() > 0) { bs.push_back({Up, "▲"}); bs.push_back({Down, "▼"}); }
    if (filtersSet) bs.push_back({Clear, "Clear"});
    bs.push_back({Filters, "Filters"});
    bs.push_back({Done, "Done"});
    return bs;
}

void PcResults::paintMoveTo(Paint& w, int key)
{
    QPainter& p = w.p;
    const Canvas& c = w.c;
    const Theme& t = w.t;
    const QRectF& in = w.in;
    const Mon* m = store.own(key);
    if (!m) return;
    Font(p, c, 18);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, QString("Move %1 to…").arg(monName(*m)), t.title);
    const qreal pw = c.u(c.phone ? 200 : 170);
    for (int i = 0; i < store.placeCount(); i++)
    {
        const QRectF r(in.left() + (i % 4) * (pw + c.u(8)), in.top() + c.u(44) + (i / 4) * (w.buttonH + c.u(8)), pw, w.buttonH);
        const bool can = canTake(key, i);
        const PcStore::Place& pl = store.place(i);
        const int id = PlaceIds + i;
        Button(p, c, r, t, QString("%1  %2/%3").arg(store.placeLabel(i)).arg(pl.count).arg(pl.capacity), can, w.focused(id), false, c.phone ? 16 : 14);
        if (w.keep && can) w.hit(id, r);
    }
    Font(p, c, 12);
    Text(p, QRectF(in.left(), in.bottom() - w.buttonH - c.u(30), in.width(), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
         store.placeCount() < 2 ? QString("There's only one Place for now.") : QString("Only a Place with room takes it."), t.textDim);
}

PcResults::Ask PcResults::hitList(int id)
{
    using K = Ask::Kind;
    if (id == Up) { scroll_.wheel(-1); return {}; }
    if (id == Down) { scroll_.wheel(1); return {}; }
    if (id == Done) return {K::Done};
    if (id == Clear) { scroll_.reset(); return {K::Clear}; }
    if (id == Filters) return {K::Filters};
    const int row = rowOf(id);
    if (row < 0 || row >= int(shown.size())) return {};
    const int key = shown[row];
    switch ((id - RowIds) % RowStride)
    {
    case RowParty: return {K::Party, key};
    case RowMove: return {K::Move, key};
    case RowRelease: return {K::Release, key};
    default: return {K::Details, key};
    }
}

PcResults::Ask PcResults::hitMoveTo(int id) const
{
    if (id == Done) return {Ask::Kind::Done};
    if (id >= PlaceIds && id < PlaceIds + store.placeCount()) return {Ask::Kind::MoveTo, -1, id - PlaceIds};
    return {};
}

bool PcResults::canTake(int key, int place) const
{
    return place >= 0 && place < store.placeCount() && place != store.placeOfKey(key) && store.placeHasRoom(place);
}

int PcResults::focusBack(int focus, int count) const
{
    const int row = rowOf(focus);
    if (row < 0) return focus;
    if (count == 0) return Filters;
    return RowIds + std::min(row, count - 1) * RowStride + (focus - RowIds) % RowStride;
}
}  // namespace PcPage
