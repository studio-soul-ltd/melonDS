/*
    Duotone: the PC page's island view (GPL-3.0, same as melonDS): MenuPCIsland.h.
*/
#include "MenuPCIsland.h"

#include <QDir>
#include <QJsonArray>
#include <QLineF>
#include <QStringList>
#include <QPaintDevice>
#include <algorithm>
#include <cmath>
#include <optional>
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
// the strip: a row's size (units; phone, else), the gap between rows and from the bottom
constexpr qreal RowPhone = 76, RowDesk = 62, RowGap = 8, StripMargin = 10;
// the carried Pokemon's icon under the finger (units); a Pokemon on its way: its opacity
constexpr qreal CarriedIcon = 64, WayOpacity = 0.35;
// the pad: the camera's step when nothing is that way, and the margin it keeps round the focus
// (fractions of the area's shorter side)
constexpr qreal LookStep = 0.3, FollowMargin = 0.08;

// The picture (`pixels`: the size it was drawn for) in `area`: scaled to cover it, centred. The
// window's own paint asks for its area's device pixels, so there it is the device pixel ratio and
// nothing is cut; a paint of another size (a screenshot, a recording) shows the window's picture
// fitted, its Pokemon and the card where the picture has them (a paint of another shape, only a
// screenshot's, cuts the picture's edges off)
QTransform Fit(const QRectF& area, QSize pixels)
{
    if (pixels.isEmpty()) return QTransform::fromTranslate(area.left(), area.top());
    const qreal k = std::max(area.width() / pixels.width(), area.height() / pixels.height());
    const QPointF at = area.center() - QPointF(pixels.width(), pixels.height()) * k / 2;
    return QTransform(k, 0, 0, k, at.x(), at.y());
}

// IRON_ISLAND_SIZE=<w>x<h>: the island always drawn at this size, whatever paints it (tests: a
// headless window paints itself at its own small size between the test's shots, as the opening's
// IRON_OPENING_SIZE); empty = the window's
QSize FixedSize()
{
    const QStringList sz = qEnvironmentVariable("IRON_ISLAND_SIZE").split('x');
    if (sz.size() == 2 && sz[0].toInt() > 0 && sz[1].toInt() > 0) return QSize(sz[0].toInt(), sz[1].toInt());
    return QSize();
}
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
    card = carried = dropKey = -1;
    carryDrag = draggingNow = false;
    focus = {};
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
    ways = view.onTheirWay();
    std::vector<quint32> faded;
    for (int key : ways) if (PcStore::isMember(key)) faded.push_back(PcStore::memberId(key));
    std::sort(faded.begin(), faded.end());
    std::optional<std::pair<qint64, int>> dropped;   // (the pick a put-down waited for: member, Place)
    {
        QMutexLocker g(&link->lock);
        if (!layout.isEmpty())
        {
            link->ask.layout = std::move(layout);
            link->ask.layoutNumber = ++layoutNumber;
        }
        link->ask.faded = std::move(faded);
        const PocketIsland::Answer& a = link->answer;
        if (a.pickNumber != pickSeen)
        {
            pickSeen = a.pickNumber;
            if (dropKey >= 0) dropped = std::make_pair(a.picked, a.pickedPlace);
            else
            {
                const int key = a.picked >= 0 ? PcStore::memberKey(quint32(a.picked)) : -1;
                card = key;
                if (key >= 0) view.pick(key);
            }
        }
    }
    if (dropped)
    {
        const int from = std::exchange(dropKey, -1);
        dropOn(from, dropped->first, dropped->second);
    }
    if (card >= 0 && !view.picked()) card = -1;   // (its Pokemon has gone: moved, released)
    if (carried >= 0 && !view.monAt(carried)) { carried = -1; carryDrag = false; }
}

PocketIsland::Answer PcIsland::answerNow() const
{
    if (!link) return {};
    QMutexLocker g(&link->lock);
    return link->answer;
}

QString PcIsland::nameOf(int key) const
{
    const Mon* m = view.monAt(key);
    return m ? monName(*m) : QString();
}

void PcIsland::paint(QPainter& p, const Canvas& c, const Theme& t, const QRectF& area, bool keep, bool padShown, WinRects& rects)
{
    const PocketIsland::Answer a = answerNow();
    const QTransform fit = Fit(area, a.pixels);
    if (keep)
    {
        shownArea = area;
        toPage = fit;
        targets.clear();
        static const QSize fixed = FixedSize();
        const qreal ratio = p.device() ? p.device()->devicePixelRatioF() : 1.0;
        if (link)
        {
            QMutexLocker g(&link->lock);
            link->ask.pixels = fixed.isEmpty() ? (area.size() * ratio).toSize() : fixed;
        }
    }
    auto tappable = [&](int id, const QRectF& r) { if (keep) rects.push_back({id, r}); };
    auto target = [&](Focus f, const QRectF& r) { if (keep && !r.isEmpty()) targets.push_back({f, r}); };
    auto focused = [&](const Focus& f) { return padShown && focus == f; };
    auto onItsWay = [&](int key) { return std::find(ways.begin(), ways.end(), key) != ways.end(); };

    p.save();
    p.setClipRect(area);
    if (!a.image.isNull()) p.drawImage(fit.mapRect(QRectF(QPointF(), QSizeF(a.pixels))), a.image);
    else
    {
        Card(p, c, area, t);
        Font(p, c, 16);
        const QString words = a.status == PocketIsland::Status::Failed ? QString("The island can't be shown: %1").arg(a.error)
                                                                       : QString("Taking you to the island… %1%").arg(a.progress);
        Text(p, area, Qt::AlignCenter | Qt::TextWordWrap, words, t.textDim);
    }
    p.restore();

    // the strip's place (the Pokemon behind it aren't tapped through it)
    const qreal row = c.u(c.phone ? RowPhone : RowDesk), gap = c.u(RowGap);
    const QSizeF stripSize(6 * row + 7 * gap, row + 2 * gap);
    const QRectF strip(area.center().x() - stripSize.width() / 2, area.bottom() - c.u(StripMargin) - stripSize.height(), stripSize.width(),
                       stripSize.height());
    const QRectF clear(area.left(), area.top(), area.width(), strip.top() - area.top());   // (this paint's)
    if (keep) clearArea = clear;

    // the Pokemon on screen, to tap (the picture's own pick decides who is under a tap) and walk,
    // numbered by their place in the answer's list; the carried one outlined where it was
    for (size_t i = 0; i < a.members.size(); i++)
    {
        const PocketIsland::OnScreen& o = a.members[i];
        const QRectF r = fit.mapRect(o.rect) & area;
        tappable(MemberIds + int(i), r);
        const Focus f{Focus::On::Member, qint64(o.id)};
        if (!(r & clear).isEmpty()) target(f, r);
        if (focused(f) || (carried >= 0 && carried == PcStore::memberKey(o.id) && !carryDrag))
            DrawSelection(p, RoundPath(r.adjusted(-c.u(4), -c.u(4), c.u(4), c.u(4)), c.u(12)), c.u(3), t);
    }
    // the Places, for the pad while one is carried (a party Pokemon put on a Place's ground)
    if (carried >= 0 && !carryDrag)
        for (const PocketIsland::PlaceShown& pl : a.places)
        {
            const QRectF r = fit.mapRect(pl.rect) & clear;
            const Focus f{Focus::On::Place, pl.place};
            target(f, r);
            if (focused(f)) DrawSelection(p, RoundPath(r.adjusted(c.u(6), c.u(6), -c.u(6), -c.u(6)), c.u(18)), c.u(3), t);
        }

    // List: the store's page
    const qreal listW = c.u(c.phone ? 130 : 110);
    const QRectF list(area.right() - listW - c.u(12), area.top() + c.u(12), listW, c.u(c.phone ? 50 : 40));
    Button(p, c, list, t, "List", true, false, false, c.phone ? 16 : 14);
    tappable(List, list);

    // the strip (decision 3): the party, or the Battle Box's team, on screen whatever the camera
    Card(p, c, strip, t);
    for (int i = 0; i < 6; i++)
    {
        const int key = int(PcStore::PlaceParty) + i;
        const QRectF r(strip.left() + gap + i * (row + gap), strip.top() + gap, row, row);
        if (keep) stripShown[size_t(i)] = r;
        const Mon* m = view.monAt(key);
        const Focus f{Focus::On::Strip, i};
        const bool lifted = carried == key && !carryDrag;
        MenuStyle::Tile(p, c, r, c.u(10), t, m != nullptr, false);
        if (m)
        {
            p.save();
            if (onItsWay(key) || (carried == key && carryDrag)) p.setOpacity(WayOpacity);
            DrawMonIcon(p, r.adjusted(c.u(4), c.u(4), -c.u(4), -c.u(4)), *m);
            p.restore();
        }
        if (focused(f) || lifted) DrawSelection(p, RoundPath(r, c.u(10)), c.u(3), t);
        tappable(StripIds + i, r);
        target(f, r);
    }

    // the card, beside its Pokemon (decision 2)
    const Mon* m = card >= 0 ? view.picked() : nullptr;
    if (keep) cardShown = QRectF();
    if (m)
    {
        QRectF at;
        for (const PocketIsland::OnScreen& o : a.members)
            if (PcStore::memberKey(o.id) == card) at = fit.mapRect(o.rect);
        if (at.isEmpty()) at = QRectF(clear.center(), QSizeF(1, 1));   // (off screen: in the middle)
        const QSizeF size(c.u(CardW), c.u(CardH));
        const qreal x = at.right() + c.u(CardGap) + size.width() <= area.right() ? at.right() + c.u(CardGap) : at.left() - c.u(CardGap) - size.width();
        const QRectF r(std::clamp(x, area.left(), area.right() - size.width()),
                       std::clamp(at.center().y() - size.height() / 2, area.top(), std::max(area.top(), strip.top() - size.height())),
                       size.width(), size.height());
        if (keep) cardShown = r;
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
            const Focus f{Focus::On::Button, buttons[i].id};
            Button(p, c, b, t, buttons[i].label, buttons[i].enabled, focused(f), false, c.phone ? 15 : 13,
                   release && buttons[i].enabled ? ReleaseFill : QColor());
            if (buttons[i].enabled) { tappable(buttons[i].id, b); target(f, b); }
        }
    }

    // the carried one, under the finger
    if (carried >= 0 && carryDrag)
        if (const Mon* cm = view.monAt(carried))
        {
            const qreal s = c.u(CarriedIcon);
            DrawMonIcon(p, QRectF(carryAt.x() - s / 2, carryAt.y() - s * 0.8, s, s), *cm);
        }
}

QString PcIsland::hint() const
{
    if (carried >= 0)
        return QString("Moving %1. %2 where it goes.").arg(nameOf(carried)).arg(carryDrag ? "Let go" : "Pick");
    return "Tap a Pokemon to see it.";
}

void PcIsland::press(QPointF at, int id)
{
    lastAt = at;
    pressId = id;
    draggingNow = false;
}

bool PcIsland::drag(QPointF from, QPointF to, qreal slop)
{
    if (!draggingNow && QLineF(from, to).length() > slop)
    {
        draggingNow = true;
        // a drag that begins on a Pokemon carries it (the island's, or the strip's)
        int key = -1;
        if (pressId >= StripIds && pressId < StripIds + 6) key = int(PcStore::PlaceParty) + pressId - StripIds;
        else if (pressId >= MemberIds)
        {
            const PocketIsland::Answer a = answerNow();
            const size_t i = size_t(pressId - MemberIds);
            if (i < a.members.size()) key = PcStore::memberKey(a.members[i].id);
        }
        if (carried < 0 && key >= 0 && view.monAt(key)) { carried = key; carryDrag = true; card = -1; }
    }
    if (!draggingNow) return false;
    if (carryDrag) { carryAt = to; return true; }
    pan(to - lastAt);
    lastAt = to;
    return true;
}

void PcIsland::pan(QPointF by)
{
    if (!link) return;
    QMutexLocker g(&link->lock);
    link->ask.pan += by / toPage.m11();   // (page pixels to the picture's)
}

PcIsland::Asked PcIsland::lift(int id, QPointF at)
{
    if (carryDrag) { carryDrag = draggingNow = false; drop(id, at); return Asked::Nothing; }
    if (draggingNow) { draggingNow = false; return Asked::Nothing; }   // (a look around: no tap)
    if (id == List) { carried = -1; return Asked::List; }
    if (id >= CardDetails && id <= CardRelease) { cardAct(id); return Asked::Nothing; }
    if (id >= StripIds && id < StripIds + 6) { tapStrip(id - StripIds); return Asked::Nothing; }
    if (carried >= 0) { drop(id, at); return Asked::Nothing; }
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

void PcIsland::hold(int key)
{
    if (!view.monAt(key)) return;
    carried = key;
    carryDrag = false;
    card = -1;
}

void PcIsland::tapStrip(int row)
{
    const int key = int(PcStore::PlaceParty) + row;
    card = -1;
    if (carried < 0) { hold(key); return; }
    const int from = std::exchange(carried, -1);
    if (from != key) view.moveTo(from, key);   // (the same row again: put back)
}

void PcIsland::drop(int id, QPointF at)
{
    if (id >= StripIds && id < StripIds + 6) { tapStrip(id - StripIds); return; }
    dropKey = std::exchange(carried, -1);
    pick(at);
}

void PcIsland::dropOn(int from, qint64 member, int place)
{
    if (!view.monAt(from)) return;
    if (member >= 0)
    {
        const int to = PcStore::memberKey(quint32(member));
        if (to == from) return;
        // a party Pokemon swaps with it; an island one goes to its Place
        if (PcStore::isParty(from)) { view.moveTo(from, to); return; }
        const PocketIsland::Answer a = answerNow();
        for (const PocketIsland::OnScreen& o : a.members)
            if (o.id == quint32(member)) place = o.place;
    }
    if (place >= 0) view.moveToPlace(from, place);   // (its own Place again: the store refuses, nothing moves)
}

void PcIsland::walk(int dx, int dy)
{
    // the card's buttons while it is open, else the Pokemon, the strip (and the Places)
    const bool onCard = card >= 0 && carried < 0;
    std::vector<QRectF> rects;
    std::vector<Focus> foci;
    for (const Target& tg : targets)
        if ((tg.focus.on == Focus::On::Button) == onCard) { rects.push_back(tg.rect); foci.push_back(tg.focus); }
    if (rects.empty()) return;
    const auto it = std::find(foci.begin(), foci.end(), focus);
    if (it == foci.end())
    {
        // no focus yet (or it has gone): the target nearest the middle
        const QPointF mid = clearArea.center();
        size_t best = 0;
        for (size_t i = 1; i < rects.size(); i++)
            if (QLineF(rects[i].center(), mid).length() < QLineF(rects[best].center(), mid).length()) best = i;
        focus = foci[best];
        return;
    }
    const int from = int(it - foci.begin());
    const int to = Navigate(rects, from, dx, dy);
    if (to == from)
    {
        // nothing that way on screen: the camera looks that way
        if (!onCard && focus.on != Focus::On::Strip)
        {
            const qreal step = std::min(clearArea.width(), clearArea.height()) * LookStep;
            pan(QPointF(-dx * step, -dy * step));
        }
        return;
    }
    focus = foci[size_t(to)];
    if (focus.on == Focus::On::Member) follow(rects[size_t(to)]);
}

void PcIsland::follow(const QRectF& r)
{
    const qreal m = std::min(clearArea.width(), clearArea.height()) * FollowMargin;
    const QRectF keep = clearArea.adjusted(m, m, -m, -m);
    QPointF by;
    if (r.left() < keep.left()) by.rx() = keep.left() - r.left();
    else if (r.right() > keep.right()) by.rx() = keep.right() - r.right();
    if (r.top() < keep.top()) by.ry() = keep.top() - r.top();
    else if (r.bottom() > keep.bottom()) by.ry() = keep.bottom() - r.bottom();
    if (!by.isNull()) pan(by);
}

PcIsland::Asked PcIsland::pad(const MenuPad& pd, bool first)
{
    if (pd.y) { carried = -1; return Asked::List; }
    if (pd.b) return back();
    if (pd.l || pd.r) { wheel(pd.r ? 1 : -1); return Asked::Nothing; }
    if (pd.dx || pd.dy)
    {
        // (the first press only shows the focus: on the nearest target if it has none)
        if (first && std::any_of(targets.begin(), targets.end(), [&](const Target& tg) { return tg.focus == focus; })) return Asked::Nothing;
        walk(pd.dx, pd.dy);
        return Asked::Nothing;
    }
    if (!pd.a) return Asked::Nothing;
    if (focus.on == Focus::On::Button) { cardAct(int(focus.n)); focus = {}; return Asked::Nothing; }
    if (focus.on == Focus::On::Strip) { tapStrip(int(focus.n)); return Asked::Nothing; }
    if (carried >= 0)
    {
        const int from = std::exchange(carried, -1);
        if (focus.on == Focus::On::Member) dropOn(from, focus.n, -1);
        else if (focus.on == Focus::On::Place) dropOn(from, -1, int(focus.n));
        if (focus.on == Focus::On::Place) focus = {};
        return Asked::Nothing;
    }
    if (focus.on == Focus::On::Member)
    {
        card = PcStore::memberKey(quint32(focus.n));
        view.pick(card);
        focus = {Focus::On::Button, CardDetails};   // (the card's buttons walked as usual)
    }
    return Asked::Nothing;
}

PcIsland::Asked PcIsland::back()
{
    if (carried >= 0) { carried = -1; carryDrag = false; return Asked::Nothing; }
    if (card >= 0)
    {
        if (focus.on == Focus::On::Button) focus = {Focus::On::Member, qint64(PcStore::memberId(card))};
        card = -1;
        return Asked::Nothing;
    }
    return Asked::Close;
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
    const std::vector<int> waysNow = view.onTheirWay();   // (now: a move just asked is already on its way)
    QJsonArray members, places, strip, faded;
    for (const PocketIsland::OnScreen& m : a.members)
        members.append(QJsonObject{{"id", double(m.id)}, {"key", PcStore::memberKey(m.id)}, {"place", m.place}, {"rect", RectJson(toPage.mapRect(m.rect))}});
    for (const PocketIsland::PlaceShown& pl : a.places)
        places.append(QJsonObject{{"place", pl.place}, {"rect", RectJson(toPage.mapRect(pl.rect) & shownArea)}});
    for (int i = 0; i < 6; i++)
    {
        const int key = int(PcStore::PlaceParty) + i;
        const bool way = std::find(waysNow.begin(), waysNow.end(), key) != waysNow.end();
        strip.append(QJsonObject{{"row", i}, {"key", view.monAt(key) ? key : -1}, {"rect", RectJson(stripShown[size_t(i)])}, {"faded", way}});
    }
    for (int key : waysNow) if (PcStore::isMember(key)) faded.append(double(PcStore::memberId(key)));
    static const char* const ons[] = {"nothing", "member", "strip", "place", "button"};
    return {{"status", PocketIsland::Name(a.status)}, {"progress", a.progress}, {"error", a.error}, {"layout", a.layoutNumber},
            {"frames", a.frames}, {"members", members}, {"places", places}, {"strip", strip}, {"faded", faded},
            {"carried", carried}, {"carry_drag", carryDrag}, {"focus", QJsonObject{{"on", ons[int(focus.on)]}, {"n", double(focus.n)}}},
            {"card", card}, {"card_rect", RectJson(cardShown)}, {"zoom", a.zoom}, {"zoom_min", a.zoomMin}, {"zoom_max", a.zoomMax}};
}
}  // namespace PcPage
