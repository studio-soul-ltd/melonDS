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
constexpr qreal CarriedIcon = 84, WayOpacity = 0.35;
// the controls over the island: their margin from the window's edges, the title's size, the
// buttons' (units)
constexpr qreal Edge = 16, TitleW = 300, TitleH = 64, ButtonW = 110, ButtonH = 44, LineH = 44;
// a poof waits this long for its Pokemon to show on the island (the store's answer, the island
// built again), then is forgotten
constexpr qint64 PoofWaitMs = 8000;
// the pad: the camera's step when nothing is that way, and the margin it keeps round the focus
// (fractions of the area's shorter side)
constexpr qreal LookStep = 0.3, FollowMargin = 0.08;
// the pad's marker: a step is half a tile on the ground (world units: a tile is 16), never under
// this many page pixels (zoomed far out); the marker starts this far above the strip's row
constexpr qreal AimStepUnits = 8, AimStepMin = 6, AimAboveStrip = 0.12;
// a put-down within this of where it stood (spot units: 1/16 tile) is no move (half a tile)
constexpr int SameSpot = 8;
// a landing shows where it was put down within this (spot units: the island may nudge it)
constexpr int LandsNear = 24;

using Ground = PocketIsland::Ground;

bool Near(const Ground& a, const Ground& b, int within)
{
    return a.on() && b.on() && a.place == b.place && std::abs(a.x - b.x) <= within && std::abs(a.z - b.z) <= within;
}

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
    asked = {};   // (a new view answers from nothing)
    PocketIsland::Start(link);
}

void PcIsland::stop()
{
    card = -1;
    carry = {};
    touch = {};
    asked = {};
    focus = {};
    aimed = {};
    landings.clear();
    settledLayout = 0;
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
    // the answer to the pick asked, if it has come (acted on after the lock: it calls the page)
    struct Answered { qint64 member; PocketIsland::Ground spot; };
    std::optional<Answered> answered;
    std::vector<PcStore::SpotOf> settle;   // automatic spots to remember (after the lock)
    const std::optional<QPointF> aim = aimPoint();
    {
        QMutexLocker g(&link->lock);
        if (!layout.isEmpty())
        {
            link->ask.layout = std::move(layout);
            link->ask.layoutNumber = ++layoutNumber;
        }
        link->ask.faded = std::move(faded);
        const PocketIsland::Answer& a = link->answer;
        // what is under the aim (the island answers each tick while asked); then the marks from it
        aimed = aim && a.aimed ? a.under : PocketIsland::Under{};
        link->ask.aiming = aim.has_value();
        if (aim) link->ask.aimAt = inPicture(*aim);
        link->ask.moving = carriedOnIsland();
        link->ask.selected = selectedIds();
        const qint64 with = swapTarget();
        link->ask.swap.clear();
        if (with >= 0)
        {
            link->ask.swap.push_back(quint32(with));
            if (carriedOnIsland() >= 0) link->ask.swap.push_back(quint32(carriedOnIsland()));
        }
        link->ask.marker = with < 0 && aim ? aimed.spot : PocketIsland::Ground{};
        // the Pokemon put down lands with a poof once the island drawn is the newest layout asked
        // and has it at its spot, there for good (not on its way); the island plays it on that
        // handle (review B1). One a tick (the Ask holds one poof).
        landings.erase(std::remove_if(landings.begin(), landings.end(),
                                      [&](const Landing& l) { return clock.elapsed() - l.since > PoofWaitMs; }),
                       landings.end());
        if (!landings.empty() && a.layoutNumber == layoutNumber)
            for (const PocketIsland::OnScreen& o : a.members)
            {
                const int key = PcStore::memberKey(o.id);
                const Mon* m = view.monAt(key);
                const auto l = std::find_if(landings.begin(), landings.end(), [&](const Landing& l) {
                    return m && m->pid == l.pid && Near(o.spot, l.spot, LandsNear);
                });
                if (l == landings.end() || onItsWay(key)) continue;
                link->ask.poof = ++poofNumber;
                link->ask.poofId = o.id;
                landings.erase(l);
                break;
            }
        // the Pokemon on automatic spots (the store had none for them), once per layout: remembered
        if (a.layoutNumber == layoutNumber && layoutNumber != settledLayout && a.status == PocketIsland::Status::Ready)
        {
            settledLayout = layoutNumber;
            for (size_t i = 0; i < a.autoIds.size() && i < a.autoSpots.size(); i++)
                settle.push_back({a.autoIds[i], a.autoSpots[i].place, {a.autoSpots[i].x, a.autoSpots[i].z}});
        }
        if (asked.number != 0 && a.pickNumber == asked.number) answered = Answered{a.picked, a.pickedSpot};
    }
    if (!settle.empty()) view.rememberSpots(settle);
    if (answered)
    {
        const PickAsked was = std::exchange(asked, PickAsked{});
        if (was.drop)
        {
            if (carry.is == Carry::Is::Dropping) dropOn(std::exchange(carry, Carry{}), answered->member, answered->spot);
        }
        else if (answered->member >= 0)
        {
            card = PcStore::memberKey(quint32(answered->member));
            view.pick(card);
        }
    }
    if (card >= 0 && !view.picked()) card = -1;   // (its Pokemon has gone: moved, released)
    if (card < 0 && focus.on == Focus::On::Button) focus = {};   // (the card closed by a touch, or its Pokemon gone)
    // the carried one gone, or another in its party row (an earlier move closed the party up)
    if (carry.is != Carry::Is::Nothing)
    {
        const Mon* m = view.monAt(carry.key);
        if (!m || m->pid != carry.pid)
        {
            if (carry.is == Carry::Is::Dragged) touch.is = Touch::Is::Dead;
            putBack();
        }
    }
    if (carry.is != Carry::Is::Held && focus.on == Focus::On::Aim) focus = {};   // (put down, or back)
}

std::optional<QPointF> PcIsland::aimPoint() const
{
    if (carry.is == Carry::Is::Dragged) return carry.at;
    if (carry.is == Carry::Is::Held && focus.on == Focus::On::Aim) return aimPad;
    return std::nullopt;
}

qint64 PcIsland::carriedOnIsland() const
{
    return carry.is != Carry::Is::Nothing && PcStore::isMember(carry.key) ? qint64(PcStore::memberId(carry.key)) : -1;
}

qint64 PcIsland::swapTarget() const
{
    if (carry.is == Carry::Is::Nothing || aimed.member < 0) return -1;
    const int to = PcStore::memberKey(quint32(aimed.member));
    if (to == carry.key || onItsWay(to)) return -1;
    if (PcStore::isParty(carry.key)) return aimed.member;   // (a party one swaps with it)
    // an island one trades spots with one of its own Place (one of another: beside it, no swap)
    for (const PocketIsland::OnScreen& o : membersShown)
        if (o.id == quint32(aimed.member)) return o.spot.place == carry.from.place ? aimed.member : -1;
    return -1;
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

void PcIsland::paint(QPainter& p, const Canvas& c, const Theme& t, const Chrome& chrome, bool keep, bool padShown, WinRects& rects)
{
    const QRectF area = c.screen;   // the picture: the whole window
    const QRectF safe = c.phone ? c.safe : c.window;   // the controls: to the window's edges (a phone: clear of its cutout)
    const PocketIsland::Answer a = answerNow();
    const QTransform fit = Fit(area, a.pixels);
    if (keep)
    {
        shownArea = area;
        toPage = fit;
        targets.clear();
        membersShown.clear();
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
    const bool held = carry.is == Carry::Is::Held;

    p.save();
    p.setClipRect(area);
    p.fillRect(area, t.surfaceBand);   // (till its first picture)
    if (!a.image.isNull()) p.drawImage(fit.mapRect(QRectF(QPointF(), QSizeF(a.pixels))), a.image);
    else
    {
        Font(p, c, 16);
        const QString words = a.status == PocketIsland::Status::Failed ? QString("The island can't be shown: %1").arg(a.error)
                                                                       : QString("Taking you to the island… %1%").arg(a.progress);
        Text(p, area, Qt::AlignCenter | Qt::TextWordWrap, words, t.textDim);
    }
    p.restore();

    // the strip's place (this paint's: a screenshot paints at another size than the window)
    const qreal row = c.u(c.phone ? RowPhone : RowDesk), gap = c.u(RowGap);
    const QSizeF stripSize(6 * row + 7 * gap, row + 2 * gap);
    const QRectF strip(safe.center().x() - stripSize.width() / 2, safe.bottom() - c.u(StripMargin) - stripSize.height(), stripSize.width(),
                       stripSize.height());
    // the title, List and Leave across the top; the message line and the hint along the bottom,
    // either side of the strip
    const QRectF title(safe.left() + c.u(Edge), safe.top() + c.u(Edge), c.u(TitleW), c.u(TitleH));
    const qreal bw = c.u(c.phone ? ButtonW + 20 : ButtonW), bh = c.u(c.phone ? ButtonH + 6 : ButtonH);
    const QRectF leave(safe.right() - c.u(Edge) - bw, safe.top() + c.u(Edge), bw, bh);
    const QRectF list(leave.left() - c.u(10) - bw, leave.top(), bw, bh);
    const QRectF line(safe.left() + c.u(Edge), strip.center().y() - c.u(LineH) / 2,
                      std::max(c.u(120), strip.left() - c.u(Edge) - c.u(Edge) - safe.left()), c.u(LineH));
    const QRectF hintAt(strip.right() + c.u(Edge), line.top(), safe.right() - c.u(Edge) - strip.right() - c.u(Edge), line.height());
    // the picture between the top's controls and the strip (the camera keeps the focus in it)
    const qreal clearTop = std::max(title.bottom(), leave.bottom()) + c.u(8);
    const QRectF clear(area.left(), clearTop, area.width(), strip.top() - clearTop);
    if (keep) clearArea = clear;

    // the Pokemon on screen, to tap (the picture's own pick decides who is under a tap) and walk,
    // their hit ids their place in this list (kept: a touch's Pokemon is the one it began on);
    // the carried one outlined where it is
    for (const PocketIsland::OnScreen& o : a.members)
    {
        const QRectF r = fit.mapRect(o.rect) & clear;
        if (keep) membersShown.push_back({o.id, o.place, r, o.spot});
        tappable(MemberIds + int(&o - a.members.data()), r);
        const Focus f{Focus::On::Member, qint64(o.id)};
        target(f, r);   // (its selection is the island's own outline: selectedIds())
    }
    // (while one is carried, the island marks where it would go: the blue pair, or the ring on
    // the ground, duo_island_swap / duo_island_marker from tick(); nothing is boxed)
    const bool blue = swapTarget() >= 0;

    // the title (its line under it), List (the store's page) and Leave
    Card(p, c, title, t);
    Font(p, c, c.phone ? 26 : 24);
    Text(p, title.adjusted(c.u(16), c.u(6), -c.u(12), -title.height() / 2 + c.u(4)), Qt::AlignLeft | Qt::AlignBottom, chrome.title, t.title);
    Font(p, c, c.phone ? 15 : 14);
    Text(p, title.adjusted(c.u(16), title.height() / 2 + c.u(2), -c.u(12), -c.u(6)), Qt::AlignLeft | Qt::AlignTop, chrome.sub, t.textDim);
    if (chrome.list)
    {
        Button(p, c, list, t, "List", true, focused({Focus::On::Control, List}), false, c.phone ? 16 : 14);
        tappable(List, list);
        target({Focus::On::Control, List}, list);
    }
    Button(p, c, leave, t, chrome.leave, true, focused({Focus::On::Control, Leave}), false, c.phone ? 16 : 14);
    tappable(Leave, leave);
    target({Focus::On::Control, Leave}, leave);
    // the message line and the hint
    if (!chrome.line.isEmpty())
    {
        Card(p, c, line, t);
        Font(p, c, c.phone ? 15 : 13);
        Text(p, line.adjusted(c.u(14), 0, -c.u(10), 0), Qt::AlignLeft | Qt::AlignVCenter, chrome.line, t.text);
    }
    if (!chrome.hint.isEmpty() && hintAt.width() > c.u(120))
    {
        Font(p, c, 11);
        Text(p, hintAt, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, chrome.hint, t.textDim);
    }

    // the strip (decision 3): the party, or the Battle Box's team, on screen whatever the camera
    Card(p, c, strip, t);
    tappable(StripPanel, strip);
    for (int i = 0; i < 6; i++)
    {
        const int key = int(PcStore::PlaceParty) + i;
        const QRectF r(strip.left() + gap + i * (row + gap), strip.top() + gap, row, row);
        const Mon* m = view.monAt(key);
        const Focus f{Focus::On::Strip, i};
        const bool away = rowFaded(i, ways);
        if (keep) stripShown[size_t(i)] = r;
        MenuStyle::Tile(p, c, r, c.u(10), t, m != nullptr, false);
        if (m)
        {
            p.save();
            if (away) p.setOpacity(WayOpacity);
            const QRectF ib = r.adjusted(c.u(4), c.u(4), -c.u(4), -c.u(4));
            const bool carried = held && carry.key == key;
            if (carried && blue) DrawMonIconSelected(p, ib, *m, clock.elapsed(), PanelStyle::Duo::Blue);
            else if (focused(f) || carried) DrawMonIconSelected(p, ib, *m, clock.elapsed());
            else DrawMonIcon(p, ib, *m);
            p.restore();
        }
        else if (focused(f)) DrawSelection(p, RoundPath(r, c.u(10)), c.u(3), t);   // (an empty row: its tile)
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
        const qreal x = at.right() + c.u(CardGap) + size.width() <= safe.right() ? at.right() + c.u(CardGap) : at.left() - c.u(CardGap) - size.width();
        const QRectF r(std::clamp(x, safe.left(), safe.right() - size.width()),
                       std::clamp(at.center().y() - size.height() / 2, clear.top(), std::max(clear.top(), strip.top() - size.height())),
                       size.width(), size.height());
        if (keep) cardShown = r;
        Panel(p, c, r, t);
        tappable(CardPanel, r);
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

    // the dragged one, under the finger
    if (carry.is == Carry::Is::Dragged)
        if (const Mon* cm = view.monAt(carry.key))
        {
            const qreal s = c.u(CarriedIcon);
            DrawMonIconSelected(p, QRectF(carry.at.x() - s / 2, carry.at.y() - s * 0.8, s, s), *cm, clock.elapsed(),
                                blue ? PanelStyle::Duo::Blue : QColor(Qt::white));
        }
}

bool PcIsland::rowFaded(int row, const std::vector<int>& on) const
{
    const int key = int(PcStore::PlaceParty) + row;
    if (!view.monAt(key)) return false;
    return std::find(on.begin(), on.end(), key) != on.end() || (carry.is == Carry::Is::Dragged && carry.key == key);
}

QString PcIsland::hint() const
{
    if (carry.is == Carry::Is::Held && focus.on == Focus::On::Aim)
        return QString("Moving %1. Move the ring, A puts it down.").arg(nameOf(carry.key));
    if (carry.is == Carry::Is::Held || carry.is == Carry::Is::Dragged)
        return QString("Moving %1. %2 where it goes.").arg(nameOf(carry.key)).arg(carry.is == Carry::Is::Dragged ? "Let go" : "Pick");
    return "Tap a Pokemon to see it.";
}

void PcIsland::press(QPointF at, int id)
{
    touch = {};
    touch.last = at;
    // the Pokemon it begins on, as painted (the island's, or the strip's)
    if (isStrip(id)) touch.key = int(PcStore::PlaceParty) + id - StripIds;
    else if (id >= MemberIds && size_t(id - MemberIds) < membersShown.size()) touch.key = PcStore::memberKey(membersShown[size_t(id - MemberIds)].id);
}

bool PcIsland::drag(QPointF from, QPointF to, qreal slop)
{
    if (touch.is == Touch::Is::Tap)
    {
        if (QLineF(from, to).length() <= slop) return false;
        // past the slop: a drag that begins on a Pokemon carries it (one at a time), else looks around
        const bool carries = carry.is == Carry::Is::Nothing && touch.key >= 0 && view.monAt(touch.key);
        touch.is = !carries ? Touch::Is::Look : takeUp(touch.key, Carry::Is::Dragged) ? Touch::Is::Carry : Touch::Is::Dead;
    }
    if (touch.is == Touch::Is::Dead) return false;
    if (touch.is == Touch::Is::Carry) { carry.at = to; return true; }
    pan(to - touch.last);
    touch.last = to;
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
    const Touch::Is was = std::exchange(touch, Touch{}).is;
    if (was == Touch::Is::Carry) { if (carry.is == Carry::Is::Dragged) putDown(id, at); return Asked::Nothing; }
    if (was != Touch::Is::Tap) return Asked::Nothing;   // (a look around, or a carry whose Pokemon went: no tap)
    if (id == List) return Asked::List;   // (the list stops the island: the carry goes back)
    if (id == Leave) return Asked::Leave;
    if (id >= CardDetails && id <= CardRelease) { cardAct(id); return Asked::Nothing; }
    if (isStrip(id)) { tapStrip(id - StripIds); return Asked::Nothing; }
    if (id == CardPanel || id == StripPanel) return Asked::Nothing;   // (their gaps: nothing behind is tapped)
    if (carry.is == Carry::Is::Held) { putDown(id, at); return Asked::Nothing; }
    card = -1;
    pick(at, false);   // (anywhere else, a Pokemon or the ground: the picture says who is under the tap)
    return Asked::Nothing;
}

bool PcIsland::pick(QPointF at, bool drop)
{
    if (!link) return false;
    QMutexLocker g(&link->lock);
    if (link->answer.image.isNull()) return false;
    if (carry.is == Carry::Is::Dropping) putBack();   // (its pick is replaced: it stays where it was)
    asked = {++pickNumber, drop};
    link->ask.pick = asked.number;
    link->ask.pickAt = inPicture(at);
    return true;
}

bool PcIsland::takeUp(int key, Carry::Is how)
{
    const Mon* m = view.monAt(key);
    if (!m) return false;
    if (onItsWay(key)) { view.say(QString("%1 is still on its way.").arg(monName(*m))); return false; }
    carry = {how, key, m->pid, {}, {}};
    for (const PocketIsland::OnScreen& o : membersShown)
        if (PcStore::memberKey(o.id) == key) carry.from = o.spot;
    card = -1;
    forgetCardPick();   // (a tap's card answering late would open mid-carry)
    return true;
}

void PcIsland::hold(int key)
{
    takeUp(key, Carry::Is::Held);
}

void PcIsland::tapStrip(int row)
{
    const int key = int(PcStore::PlaceParty) + row;
    card = -1;
    if (carry.is != Carry::Is::Held) { takeUp(key, Carry::Is::Held); return; }
    const int from = std::exchange(carry, Carry{}).key;
    if (from == key) return;   // (the same row again: put back)
    // an island Pokemon onto a party one: they swap, and the party one lands where it stood
    for (const PocketIsland::OnScreen& o : membersShown)
        if (PcStore::memberKey(o.id) == from && view.monAt(key)) poofWhenThere(key, o.spot);
    view.moveTo(from, key);
}

void PcIsland::putDown(int id, QPointF at)
{
    if (isStrip(id)) { carry.is = Carry::Is::Held; tapStrip(id - StripIds); return; }
    // on a button, a panel, the card, or outside the picture above the strip: back where it was
    const bool ground = (id < 0 || id >= MemberIds) && clearArea.contains(at) && !cardShown.contains(at);
    if (!ground || !pick(at, true)) { putBack(); return; }
    carry.is = Carry::Is::Dropping;   // (after the pick: a pick puts back a put-down it replaces)
}

void PcIsland::dropOn(const Carry& c, qint64 member, Ground spot)
{
    const int from = c.key;
    if (!view.monAt(from)) return;
    if (member >= 0)
    {
        const int to = PcStore::memberKey(quint32(member));
        if (to == from) return;   // (let go on itself: no move; the ground under it is behind its feet)
        Ground at;
        for (const PocketIsland::OnScreen& o : membersShown)
            if (o.id == quint32(member)) at = o.spot;
        if (at.on())
        {
            // a party Pokemon swaps with it, and the newcomer takes its spot (the store keeps it)
            if (PcStore::isParty(from)) { poofWhenThere(from, at); view.moveTo(from, to); return; }
            // an island one of the same Place: the two trade spots
            if (at.place == c.from.place)
            {
                poofWhenThere(from, at);
                poofWhenThere(to, c.from);
                view.placeAt(from, at.place, {at.x, at.z});
                view.placeAt(to, c.from.place, {c.from.x, c.from.z});
                return;
            }
        }
        // (one of another Place: it stands beside it, on the free ground the island found)
    }
    if (!spot.on()) return;
    if (Near(spot, c.from, SameSpot)) return;   // (where it stood: no move, no poof)
    poofWhenThere(from, spot);
    view.placeAt(from, spot.place, {spot.x, spot.z});
}
void PcIsland::poofWhenThere(int key, Ground spot)
{
    const Mon* m = view.monAt(key);
    if (m) landings.push_back({m->pid, spot, clock.elapsed()});
}

std::vector<quint32> PcIsland::selectedIds() const
{
    std::vector<quint32> ids;
    auto add = [&](int key) { if (PcStore::isMember(key)) ids.push_back(PcStore::memberId(key)); };
    if (card >= 0) add(card);
    if (carry.is != Carry::Is::Nothing) add(carry.key);
    if (focus.on == Focus::On::Member) ids.push_back(quint32(focus.n));
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

QRectF PcIsland::focusRect() const
{
    for (const Target& tg : targets)
        if (tg.focus == focus) return tg.rect;
    return {};
}

void PcIsland::walk(int dx, int dy)
{
    // the card's buttons while it is open, else the Pokemon, the strip (and the Places)
    // (while one is held: the strip and List / Leave; the island's ground is the marker's)
    const bool onCard = card >= 0 && carry.is == Carry::Is::Nothing;
    const bool held = carry.is == Carry::Is::Held;
    if (held && (focus.on == Focus::On::Strip || focus.on == Focus::On::Nothing) && dy < 0)
    {
        // the marker starts on the ground of the Place nearest the point above the row (above the
        // strip may be the sea: no ring would show)
        const QRectF from = focus.on == Focus::On::Strip ? focusRect() : QRectF();
        const qreal x = from.isEmpty() ? clearArea.center().x() : from.center().x();
        QPointF at(x, clearArea.bottom() - std::min(clearArea.width(), clearArea.height()) * AimAboveStrip);
        qreal best = -1;
        QPointF onPlace = at;
        const PocketIsland::Answer now = answerNow();   // (kept: the loop reads its places)
        for (const PocketIsland::PlaceShown& pl : now.places)
        {
            const QRectF r = toPage.mapRect(pl.rect) & clearArea;
            if (r.isEmpty()) continue;
            const QPointF c(std::clamp(at.x(), r.left(), r.right()), std::clamp(at.y(), r.top(), r.bottom()));
            const QPointF in = c + (r.center() - c) * 0.25;   // (a little in from its edge)
            const qreal d = QLineF(in, at).length();
            if (best < 0 || d < best) { best = d; onPlace = in; }
        }
        aimAt(onPlace);
        return;
    }
    std::vector<QRectF> rects;
    std::vector<Focus> foci;
    for (const Target& tg : targets)
    {
        const bool walked = held ? tg.focus.on == Focus::On::Strip || tg.focus.on == Focus::On::Control
                                 : (tg.focus.on == Focus::On::Button) == onCard;
        if (walked) { rects.push_back(tg.rect); foci.push_back(tg.focus); }
    }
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
    if (dx == 0 && dy == 0) return;
    const int from = int(it - foci.begin());
    const int to = Navigate(rects, from, dx, dy);
    if (to == from)
    {
        // nothing that way on screen: the camera looks that way
        if (!onCard && !held && focus.on != Focus::On::Strip && focus.on != Focus::On::Control)
        {
            const qreal step = std::min(clearArea.width(), clearArea.height()) * LookStep;
            pan(QPointF(-dx * step, -dy * step));
        }
        return;
    }
    focus = foci[size_t(to)];
    if (focus.on == Focus::On::Member) follow(rects[size_t(to)]);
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
    QPointF at = aimPad + QPointF(dx * step, dy * step);
    // down past the island's bottom: the strip's row under it
    if (dy > 0 && at.y() > clearArea.bottom())
    {
        int best = -1;
        for (int i = 0; i < 6; i++)
            if (!stripShown[size_t(i)].isEmpty()
                && (best < 0 || std::abs(stripShown[size_t(i)].center().x() - at.x()) < std::abs(stripShown[size_t(best)].center().x() - at.x())))
                best = i;
        if (best >= 0) { focus = {Focus::On::Strip, best}; return; }
    }
    // near an edge the camera follows (the ground moves under the marker, which stays inside)
    const qreal m = std::min(clearArea.width(), clearArea.height()) * FollowMargin;
    const QRectF keep = clearArea.adjusted(m, m, -m, -m);
    const QPointF inside(std::clamp(at.x(), keep.left(), keep.right()), std::clamp(at.y(), keep.top(), keep.bottom()));
    if (inside != at) pan(inside - at);
    aimPad = inside;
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
    if (pd.y) return Asked::List;
    if (pd.b) return back();
    if (pd.l || pd.r)
    {
        // about the focused Pokemon, else the middle
        const QRectF r = focus.on == Focus::On::Member ? focusRect()
                         : focus.on == Focus::On::Aim  ? QRectF(aimPad, QSizeF(1, 1))
                                                       : QRectF();
        const int notches = pd.r ? 1 : -1;
        if (!link) return Asked::Nothing;
        QMutexLocker g(&link->lock);
        link->ask.zooms.push_back({float(std::pow(NotchZoom, notches)), inPicture(r.isEmpty() ? shownArea.center() : r.center())});
        return Asked::Nothing;
    }
    if (!pd.dx && !pd.dy && !pd.a) return Asked::Nothing;
    // the first press only shows the focus (on the nearest target if it has none)
    if (first && focus.on != Focus::On::Aim) { walk(0, 0); return Asked::Nothing; }
    if (focus.on == Focus::On::Aim)
    {
        if (pd.dx || pd.dy) { moveAim(pd.dx, pd.dy); return Asked::Nothing; }
        if (carry.is != Carry::Is::Held) return Asked::Nothing;
        // put down where the marker shows: on the one outlined in blue, else at the ring
        const qint64 with = swapTarget();
        const Ground spot = aimed.spot;
        focus = {};
        dropOn(std::exchange(carry, Carry{}), with, with >= 0 ? Ground{} : spot);
        return Asked::Nothing;
    }
    if (pd.dx || pd.dy) { walk(pd.dx, pd.dy); return Asked::Nothing; }
    if (focus == Focus{Focus::On::Control, List}) return Asked::List;
    if (focus == Focus{Focus::On::Control, Leave}) return Asked::Leave;
    if (focus.on == Focus::On::Button) { if (card >= 0) { const int id = int(focus.n); focus = {}; cardAct(id, true); } return Asked::Nothing; }
    if (focus.on == Focus::On::Strip) { tapStrip(int(focus.n)); return Asked::Nothing; }
    if (carry.is == Carry::Is::Held) return Asked::Nothing;   // (A on nothing: it stays held)
    if (focus.on == Focus::On::Member)
    {
        forgetCardPick();   // (a tap's card answering late would replace this one)
        card = PcStore::memberKey(quint32(focus.n));
        view.pick(card);
        focus = {Focus::On::Button, CardDetails};   // (the card's buttons walked as usual)
    }
    return Asked::Nothing;
}

PcIsland::Asked PcIsland::back()
{
    if (carry.is != Carry::Is::Nothing) { putBack(); return Asked::Nothing; }
    if (card >= 0)
    {
        if (focus.on == Focus::On::Button) focus = {Focus::On::Member, qint64(PcStore::memberId(card))};
        card = -1;
        return Asked::Nothing;
    }
    return Asked::Leave;
}

void PcIsland::cardAct(int id, bool byPad)
{
    if (card < 0) return;   // (no card shown: its buttons do nothing)
    const Mon* m = view.picked();
    if (!m) { card = -1; return; }
    if (id == CardDetails) view.openWindow(Win::Details);
    else if (id == CardMove)
    {
        // picked up on the island (put down by a tap, a drag or the pad's marker: 4b-4); moving
        // to a Place by name stays on the List page
        const int key = card;
        QRectF at;
        for (const PocketIsland::OnScreen& o : membersShown)
            if (PcStore::memberKey(o.id) == key) at = o.rect;
        if (takeUp(key, Carry::Is::Held) && byPad) aimAt(at.isEmpty() ? clearArea.center() : at.center());
    }
    else if (id == CardRelease) view.openWindow(Win::Release);   // (refused on an Egg: canOpen)
    else if (id == CardParty) { const int key = std::exchange(card, -1); view.toParty(key); }
}

void PcIsland::wheel(int notches)
{
    if (!link || notches == 0) return;
    QMutexLocker g(&link->lock);
    link->ask.zooms.push_back({float(std::pow(NotchZoom, notches)), inPicture(shownArea.center())});
}

QJsonObject PcIsland::state() const
{
    auto ids = [](const std::vector<quint32>& v) { QJsonArray j; for (quint32 id : v) j.append(double(id)); return j; };
    const PocketIsland::Answer a = answerNow();
    const std::vector<int> waysNow = view.onTheirWay();   // (now: a move just asked is already on its way)
    QJsonArray members, places, strip, faded, drawn;
    const std::optional<QPointF> aim = aimPoint();
    for (const PocketIsland::OnScreen& m : membersShown)
        members.append(QJsonObject{{"id", double(m.id)}, {"key", PcStore::memberKey(m.id)}, {"place", m.place}, {"rect", RectJson(m.rect)},
                                   {"spot", QJsonArray{m.spot.x, m.spot.z}}});
    for (const PocketIsland::PlaceShown& pl : a.places)
        places.append(QJsonObject{{"place", pl.place}, {"rect", RectJson(toPage.mapRect(pl.rect))}});
    for (int i = 0; i < 6; i++)
    {
        const int key = int(PcStore::PlaceParty) + i;
        strip.append(QJsonObject{{"row", i}, {"key", view.monAt(key) ? key : -1}, {"rect", RectJson(stripShown[size_t(i)])}, {"faded", rowFaded(i, waysNow)}});
    }
    for (int key : waysNow) if (PcStore::isMember(key)) faded.append(double(PcStore::memberId(key)));
    for (quint32 id : a.faded) drawn.append(double(id));
    static const char* const ons[] = {"nothing", "member", "strip", "aim", "button", "control"};
    static const char* const carries[] = {"nothing", "held", "dragged", "dropping"};
    return {{"area", RectJson(shownArea)}, {"status", PocketIsland::Name(a.status)}, {"progress", a.progress}, {"error", a.error}, {"layout", a.layoutNumber},
            {"frames", a.frames}, {"members", members}, {"places", places}, {"strip", strip}, {"faded", faded}, {"faded_drawn", drawn},
            {"carried", carry.is == Carry::Is::Nothing ? -1 : carry.key}, {"carry", carries[int(carry.is)]},
            {"focus", QJsonObject{{"on", ons[int(focus.on)]}, {"n", double(focus.n)}}}, {"clear_rect", RectJson(clearArea)},
            {"card", card}, {"card_rect", RectJson(cardShown)}, {"selected", ids(selectedIds())}, {"selected_drawn", ids(a.selected)},
            {"poof_waiting", !landings.empty()}, {"landings", int(landings.size())},
            {"aim", aim ? QJsonArray{aim->x(), aim->y()} : QJsonValue()},
            {"aimed", QJsonObject{{"member", double(aimed.member)}, {"place", aimed.spot.place}, {"x", aimed.spot.x}, {"z", aimed.spot.z}}},
            {"swap_with", double(swapTarget())}, {"swap_drawn", ids(a.swap)}, {"marker_drawn", a.marker.on() ? QJsonValue(QJsonObject{{"place", a.marker.place}, {"x", a.marker.x}, {"z", a.marker.z}}) : QJsonValue()}, {"poofs", ids(a.poofs)}, {"zoom", a.zoom}, {"zoom_min", a.zoomMin}, {"zoom_max", a.zoomMax}};
}
}  // namespace PcPage
