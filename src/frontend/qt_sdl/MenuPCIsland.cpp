/*
    Duotone: the PC page's island view (GPL-3.0, same as melonDS): MenuPCIsland.h.
*/
#include "MenuPCIsland.h"

#include <QDir>
#include <QJsonArray>
#include <QLineF>
#include <QPaintDevice>
#include <algorithm>
#include <cmath>
#include <utility>

#include "MenuGadgets.h"
#include "MenuPCDraw.h"
#include "MenuPCStore.h"
#include "PanelStyle.h"

using namespace MenuStyle;
using namespace MenuGadgets;

namespace PcPage
{
namespace
{
// a wheel notch's zoom (nearer: > 1)
constexpr float NotchZoom = 1.15f;
// the card: its size (units) and its gap from the Pokemon
constexpr qreal CardW = 300, CardH = 236, CardGap = 12;
}

void PcIsland::show(MenuHost& host)
{
    if (link) return;
    link = std::make_shared<PocketIsland::Link>(host.cartLease(), QDir::cleanPath(QString::fromStdString(host.dataDir()) + "/../shaders"));
    revision = -1;
    shownLayout.clear();
    card = -1;
    PocketIsland::Start(link);
}

void PcIsland::stop()
{
    card = -1;
    draggingNow = false;
    if (!link) return;
    {
        QMutexLocker g(&link->lock);
        link->ask.stop = true;
    }
    link.reset();   // (the view frees itself; it holds its own share of the link)
}

void PcIsland::tick(MenuHost& host, int storeRevision)
{
    if (!link) return;
    QByteArray layout;
    if (storeRevision != revision)
    {
        revision = storeRevision;
        layout = host.storeIsland();
        // (a change the island doesn't show, a name or an item: nothing to build)
        if (layout == shownLayout) layout.clear();
        else shownLayout = layout;
    }
    QMutexLocker g(&link->lock);
    if (!layout.isEmpty())
    {
        link->ask.layout = std::move(layout);
        link->ask.layoutNumber = ++layoutNumber;
    }
    const PocketIsland::Answer& a = link->answer;
    if (a.pickNumber != pickSeen)
    {
        pickSeen = a.pickNumber;
        const int key = a.picked >= 0 ? PcStore::memberKey(quint32(a.picked)) : -1;
        card = key;
        if (key >= 0) view.pick(key);
    }
    if (card >= 0 && !view.picked()) card = -1;   // (its Pokemon has gone: moved, released)
}

PocketIsland::Answer PcIsland::answerNow() const
{
    if (!link) return {};
    QMutexLocker g(&link->lock);
    return link->answer;
}

void PcIsland::paint(QPainter& p, const Canvas& c, const Theme& t, const QRectF& area, bool keep, bool padShown, int focus, WinRects& rects)
{
    const PocketIsland::Answer a = answerNow();
    if (keep)
    {
        shownArea = area;
        ratio = p.device() ? p.device()->devicePixelRatioF() : 1.0;
        if (link)
        {
            QMutexLocker g(&link->lock);
            link->ask.pixels = (area.size() * ratio).toSize();
        }
    }
    auto tappable = [&](int id, const QRectF& r) { if (keep) rects.push_back({id, r}); };
    auto focused = [&](int id) { return padShown && focus == id; };

    p.save();
    p.setClipRect(area);
    if (!a.image.isNull()) p.drawImage(area, a.image);
    else
    {
        Card(p, c, area, t);
        Font(p, c, 16);
        const QString words = a.status == PocketIsland::Status::Failed ? QString("The island can't be shown: %1").arg(a.error)
                                                                       : QString("Taking you to the island… %1%").arg(a.progress);
        Text(p, area, Qt::AlignCenter | Qt::TextWordWrap, words, t.textDim);
    }
    p.restore();

    // the Pokemon on screen, to tap (the picture's own pick decides who is under a tap), numbered
    // by their place in the answer's list (4b-2's pad focus walks them)
    for (size_t i = 0; i < a.members.size(); i++)
        tappable(MemberIds + int(i), a.members[i].rect.translated(area.topLeft()) & area);

    // List: the store's page
    const qreal listW = c.u(c.phone ? 130 : 110);
    const QRectF list(area.right() - listW - c.u(12), area.top() + c.u(12), listW, c.u(c.phone ? 50 : 40));
    Button(p, c, list, t, "List", true, focused(List), false, c.phone ? 16 : 14);
    tappable(List, list);

    // the card, beside its Pokemon (decision 2)
    const Mon* m = card >= 0 ? view.picked() : nullptr;
    if (!m) return;
    QRectF at;
    for (const PocketIsland::OnScreen& o : a.members)
        if (PcStore::memberKey(o.id) == card) at = o.rect.translated(area.topLeft());
    if (at.isEmpty()) at = QRectF(area.center(), QSizeF(1, 1));   // (off screen: in the middle)
    const QSizeF size(c.u(CardW), c.u(CardH));
    const qreal x = at.right() + c.u(CardGap) + size.width() <= area.right() ? at.right() + c.u(CardGap) : at.left() - c.u(CardGap) - size.width();
    const QRectF r(std::clamp(x, area.left(), area.right() - size.width()), std::clamp(at.center().y() - size.height() / 2, area.top(), area.bottom() - size.height()),
                   size.width(), size.height());
    Panel(p, c, r, t);
    const QRectF in = r.adjusted(c.u(14), c.u(12), -c.u(14), -c.u(12));
    const qreal bh = c.u(c.phone ? 44 : 36);
    PaintMonShort(p, c, t, QRectF(in.left(), in.top(), in.width(), in.height() - 2 * bh - c.u(16)), *m);
    const qreal bw = (in.width() - c.u(8)) / 2;
    const struct { int id; QString label; bool enabled; } buttons[4] = {
        {CardDetails, "Details", true},
        {CardParty, view.toPartyLabel(), true},
        {CardMove, "Move", true},
        {CardRelease, "Release", view.canOpen(Win::Release)}};
    for (int i = 0; i < 4; i++)
    {
        const QRectF b(in.left() + (i % 2) * (bw + c.u(8)), in.bottom() - (2 - i / 2) * bh - (1 - i / 2) * c.u(8), bw, bh);
        const bool release = buttons[i].id == CardRelease;
        Button(p, c, b, t, buttons[i].label, buttons[i].enabled, focused(buttons[i].id), false, c.phone ? 15 : 13,
               release && buttons[i].enabled ? ReleaseFill : QColor());
        if (buttons[i].enabled) tappable(buttons[i].id, b);
    }
}

void PcIsland::press(QPointF at)
{
    lastAt = at;
    draggingNow = false;
}

bool PcIsland::drag(QPointF from, QPointF to, qreal slop)
{
    if (QLineF(from, to).length() > slop) draggingNow = true;
    if (!draggingNow) return false;
    pan(to - lastAt);
    lastAt = to;
    return true;
}

void PcIsland::pan(QPointF by)
{
    if (!link) return;
    QMutexLocker g(&link->lock);
    link->ask.pan += by * ratio;
}

PcIsland::Asked PcIsland::lift(int id, QPointF at)
{
    if (draggingNow) { draggingNow = false; return Asked::Nothing; }   // (a look around: no tap)
    if (id == List) return Asked::List;
    if (id >= CardDetails && id <= CardRelease) { cardAct(id); return Asked::Nothing; }
    pick(at);   // (anywhere else, a Pokemon or the ground: the picture says who is under the tap)
    return Asked::Nothing;
}

void PcIsland::pick(QPointF at)
{
    card = -1;
    if (!link) return;
    QMutexLocker g(&link->lock);
    link->ask.pick = true;
    link->ask.pickAt = inPicture(at);
}

PcIsland::Asked PcIsland::pad(const MenuPad& pd)
{
    if (pd.y) return Asked::List;
    if (pd.b) return back();
    return Asked::Nothing;
}

PcIsland::Asked PcIsland::back()
{
    if (card < 0) return Asked::Close;
    card = -1;
    return Asked::Nothing;
}

void PcIsland::cardAct(int id)
{
    const Mon* m = view.picked();
    if (!m) { card = -1; return; }
    if (id == CardDetails) view.openWindow(Win::Details);
    else if (id == CardMove) view.openWindow(Win::MoveTo);
    else if (id == CardRelease) view.openWindow(Win::Release);   // (refused on an Egg: canOpen)
    else if (id == CardParty) { view.toParty(card); card = -1; }
}

void PcIsland::wheel(int notches)
{
    if (!link || notches == 0) return;
    QMutexLocker g(&link->lock);
    link->ask.zooms.push_back({float(std::pow(NotchZoom, notches)), inPicture(shownArea.center())});
}

QJsonObject PcIsland::state() const
{
    const PocketIsland::Answer a = answerNow();
    QJsonArray members;
    for (const PocketIsland::OnScreen& m : a.members)
        members.append(QJsonObject{{"id", double(m.id)}, {"key", PcStore::memberKey(m.id)}, {"rect", RectJson(m.rect.translated(shownArea.topLeft()))}});
    return {{"status", PocketIsland::Name(a.status)}, {"progress", a.progress}, {"error", a.error}, {"layout", a.layoutNumber},
            {"frames", a.frames}, {"members", members}, {"card", card}, {"zoom", a.zoom}, {"zoom_min", a.zoomMin}, {"zoom_max", a.zoomMax}};
}
}  // namespace PcPage
