/*
    Duotone: the store's Search, its results page and its Move-to window (GPL-3.0, same as
    melonDS): ResultsWindow, MoveToWindow (MenuPCResults.h).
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
const std::vector<int>& ResultsWindow::rows() const
{
    const QString key = filters.key();
    if (foundView != store.generation() || foundKey != key)
    {
        found = store.find([this](const Mon& m) { return !filters.any() || filters.matches(m); });
        foundView = store.generation();
        foundKey = key;
    }
    return found;
}

void ResultsWindow::paint(WinPaint& w)
{
    QPainter& p = w.p;
    const Canvas& c = w.c;
    const Theme& t = w.t;
    const QRectF& in = w.in;
    const std::vector<int>& rowsNow = rows();
    if (w.keep) shown = rowsNow;
    const int n = int(rowsNow.size());
    const QString words = filters.inWords();
    const QString toParty = game.mode == ModeBattleBox ? "To Battle Box" : "To party";
    Font(p, c, 20);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, "In the Pocket Dimension", t.title);
    Font(p, c, 13);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignRight | Qt::AlignVCenter,
         words.isEmpty() ? QString("%1 Pokemon").arg(n) : QString("%1 found · %2").arg(n).arg(words), t.textDim);
    listRect = QRectF(in.left(), in.top() + c.u(40), in.width(), in.height() - c.u(40) - w.buttonH - c.u(12));
    const QRectF& list = listRect;
    Card(p, c, list, t);
    const qreal rh = c.u(c.phone ? 62 : 52);
    const int fit = std::max(1, int((list.height() - c.u(12)) / rh));
    scroll.layout(rh, fit, n);
    scroll.step();
    const int top = scroll.top();
    p.save();
    p.setClipRect(list);
    const qreal abw = c.u(c.phone ? 108 : 92), gap = c.u(6);
    for (int k = top; k < n && k < top + scroll.drawCount(); k++)
    {
        const int key = rowsNow[k];
        const Mon* m = store.own(key);
        const QRectF r(list.left() + c.u(6), list.top() + c.u(6) + (k - top) * rh - scroll.offsetPx(), list.width() - c.u(12), rh - c.u(6));
        Tile(p, c, r, c.u(10), t, true, w.focused(idOf(k, RowTap)));
        w.tappable(idOf(k, RowTap), r.intersected(list));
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
            const int id = idOf(k, acts[a].row);
            const bool release = acts[a].row == RowRelease;
            Button(p, c, br, t, acts[a].label, acts[a].enabled, w.focused(id), false, c.phone ? 14 : 12,
                   release && acts[a].enabled ? ReleaseFill : QColor());
            if (acts[a].enabled) w.tappable(id, br.intersected(list));
        }
    }
    if (n == 0)
    {
        Font(p, c, 14);
        Text(p, list, Qt::AlignCenter, words.isEmpty() ? "No one lives here yet." : "No one matches.", t.textDim);
    }
    p.restore();
    std::vector<std::pair<int, QString>> bs;
    if (scroll.maxTop() > 0) { bs.push_back({Up, "▲"}); bs.push_back({Down, "▼"}); }
    if (filters.any()) bs.push_back({Clear, "Clear"});
    bs.push_back({Filters, "Filters"});
    bs.push_back({Done, "Done"});
    w.bottom(bs, Done);
}

void ResultsWindow::hit(int id)
{
    if (id == Up) { scroll.wheel(-1); return; }
    if (id == Down) { scroll.wheel(1); return; }
    if (id == Done) { view.closeWindow(); return; }
    if (id == Clear) { scroll.reset(); filters.clear(); return; }
    if (id == Filters) { view.openWindow(Win::Search); return; }
    const int row = rowOf(id);
    if (row < 0 || row >= int(shown.size())) return;
    act(shown[row], Row((id - RowIds) % RowStride));
}

void ResultsWindow::act(int key, Row button)
{
    view.pick(key);
    if (button == RowParty) view.toParty(key);
    else if (button == RowMove) view.openWindow(Win::MoveTo);
    else if (button == RowRelease) view.openWindow(Win::Release);
    else view.openWindow(Win::Details);
}

int ResultsWindow::keepFocus(int focus) const
{
    const int row = rowOf(focus);
    if (row < 0) return focus;
    const int count = int(rows().size());
    if (count == 0) return Filters;
    return idOf(std::min(row, count - 1), Row((focus - RowIds) % RowStride));
}

bool MoveToWindow::canTake(int key, int place) const
{
    return place >= 0 && place < store.placeCount() && place != store.placeOfKey(key) && store.placeHasRoom(place);
}

void MoveToWindow::paint(WinPaint& w)
{
    QPainter& p = w.p;
    const Canvas& c = w.c;
    const Theme& t = w.t;
    const QRectF& in = w.in;
    const int key = view.pickedKey();
    const Mon* m = store.own(key);
    if (!m) return;
    Font(p, c, 18);
    Text(p, QRectF(in.left(), in.top(), in.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, QString("Move %1 to…").arg(monName(*m)), t.title);
    const qreal pw = c.u(c.phone ? 200 : 170);
    for (int i = 0; i < store.placeCount(); i++)
    {
        const QRectF r(in.left() + (i % 4) * (pw + c.u(8)), in.top() + c.u(44) + (i / 4) * (w.buttonH + c.u(8)), pw, w.buttonH);
        const PcStore::Place& pl = store.place(i);
        w.button(r, PlaceIds + i, QString("%1  %2/%3").arg(store.placeLabel(i)).arg(pl.count).arg(pl.capacity), canTake(key, i));
    }
    Font(p, c, 12);
    Text(p, QRectF(in.left(), in.bottom() - w.buttonH - c.u(30), in.width(), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
         store.placeCount() < 2 ? QString("There's only one Place for now.") : QString("Only a Place with room takes it."), t.textDim);
    w.bottom({{Back, "Back"}}, Back);
}

void MoveToWindow::hit(int id)
{
    if (id == Back) view.closeWindow();
    else if (id >= PlaceIds && id < PlaceIds + store.placeCount()) { view.moveToPlace(view.pickedKey(), id - PlaceIds); view.closeWindow(); }
}
}  // namespace PcPage
