/*
    Duotone: the island's Pokemon card (GPL-3.0, same as melonDS): MenuPCIslandMember.h.
*/
#include "MenuPCIslandMember.h"

#include <QJsonArray>
#include <algorithm>
#include <utility>

#include "MenuGadgets.h"
#include "MenuPCDraw.h"
#include "MenuPCStore.h"
#include "MenuPCWindow.h"

using namespace MenuStyle;
using namespace MenuGadgets;

namespace PcPage
{
namespace
{
// the card: its size (units) and its gap from the Pokemon
constexpr qreal CardW = 300, CardH = 236, CardGap = 12;
}  // namespace

void MemberCard::openFor(int key, PcView& view)
{
    card = key;
    view.pick(card);
    // (levelled up from work with no new move: nothing more to show, its level-ups are seen)
    if (view.newMoves(card).empty()) view.levelUpsSeen(card);
}

namespace
{
// the new-move button's words: "New move: Smog", "New moves: Smog +2"
QString NewMovesLabel(const std::vector<int>& moves)
{
    const QString first = PcDb::named(GameData::MoveName(moves.front()), QString("Move %1").arg(moves.front()));
    return moves.size() == 1 ? QString("New move: %1").arg(first) : QString("New moves: %1 +%2").arg(first).arg(moves.size() - 1);
}
}  // namespace

bool MemberCard::openOn(const PocketIsland::Under& under, QPointF, PcView& view)
{
    if (under.member < 0) return false;
    openFor(PcStore::memberKey(quint32(under.member)), view);
    return true;
}

void MemberCard::tick(const Tick& k)
{
    // (closed by itself, a touch, or its Pokemon gone: moved, released)
    if (card >= 0 && !k.view.picked()) card = -1;
}

void MemberCard::paint(const Paint& k)
{
    QPainter& p = k.p;
    const Canvas& c = k.c;
    const Theme& t = k.t;
    const Mon* m = card >= 0 ? k.view.picked() : nullptr;
    if (k.keep) shownRect = QRectF();
    if (!m) return;
    QRectF at;
    for (const PocketIsland::OnScreen& o : k.members)
        if (PcStore::memberKey(o.id) == card) at = k.toPage.mapRect(o.rect);
    if (at.isEmpty()) at = QRectF(k.clear.center(), QSizeF(1, 1));   // (off screen: in the middle)
    const std::vector<int>& learned = k.view.newMoves(card);
    const qreal bh = c.u(c.phone ? 44 : 36);
    const qreal extra = learned.empty() ? 0 : bh + c.u(8);   // (the new-move button's row)
    const QSizeF size(c.u(CardW), c.u(CardH) + extra);
    const qreal x = at.right() + c.u(CardGap) + size.width() <= k.safe.right() ? at.right() + c.u(CardGap) : at.left() - c.u(CardGap) - size.width();
    const QRectF r(std::clamp(x, k.safe.left(), k.safe.right() - size.width()),
                   std::clamp(at.center().y() - size.height() / 2, k.clear.top(), std::max(k.clear.top(), k.strip.top() - size.height())),
                   size.width(), size.height());
    if (k.keep) shownRect = r;
    MenuStyle::Panel(p, c, r, t);
    k.tappable(Panel, r);
    const QRectF in = r.adjusted(c.u(14), c.u(12), -c.u(14), -c.u(12));
    PaintMonShort(p, c, t, QRectF(in.left(), in.top(), in.width(), in.height() - 2 * bh - c.u(16) - extra), *m);
    if (!learned.empty())
    {
        const QRectF b(in.left(), in.bottom() - 3 * bh - 2 * c.u(8), in.width(), bh);
        Button(p, c, b, t, NewMovesLabel(learned), true, k.focusedId == NewMoves, true, c.phone ? 15 : 13);
        k.tappable(NewMoves, b);
    }
    const qreal bw = (in.width() - c.u(8)) / 2;
    const struct { int id; QString label; bool enabled; } buttons[4] = {
        {Details, "Details", true},
        {Party, k.view.toPartyLabel(), true},
        {Move, "Move", true},
        {Release, "Release", k.view.canOpen(Win::Release)}};
    for (int i = 0; i < 4; i++)
    {
        const QRectF b(in.left() + (i % 2) * (bw + c.u(8)), in.bottom() - (2 - i / 2) * bh - (1 - i / 2) * c.u(8), bw, bh);
        const bool release = buttons[i].id == Release;
        Button(p, c, b, t, buttons[i].label, buttons[i].enabled, k.focusedId == buttons[i].id, false, c.phone ? 15 : 13,
               release && buttons[i].enabled ? ReleaseFill : QColor());
        if (buttons[i].enabled) k.tappable(buttons[i].id, b);
    }
}

IslandCard::Then MemberCard::act(int id, bool byPad, PcView& view)
{
    if (id == Panel || card < 0) return {};   // (its panel's gaps; no card shown: its buttons do nothing)
    Then then;
    then.focusLetGo = byPad;
    if (!view.picked()) { card = -1; return then; }
    if (id == Details) view.openWindow(Win::Details);
    else if (id == Move)
    {
        // picked up on the island (put down by a tap, a drag or the pad's marker: 4b-4); moving
        // to a Place by name stays on the List page
        then.is = Then::Is::Carry;
        then.key = card;
    }
    else if (id == Release) view.openWindow(Win::Release);   // (refused on an Egg: canOpen)
    else if (id == NewMoves)
    {
        const std::vector<int>& learned = view.newMoves(card);
        if (!learned.empty()) view.openNewMoves(card, learned.front());
    }
    else if (id == Party) { const int key = std::exchange(card, -1); view.toParty(key); }
    return then;
}

IslandCard::Went MemberCard::back()
{
    if (card < 0) return {};
    const qint64 member = qint64(PcStore::memberId(card));
    card = -1;
    return {Went::Is::ClosedToMember, member};
}

void MemberCard::stateInto(QJsonObject& into, const PcView& view) const
{
    into["card"] = card;
    into["card_rect"] = RectJson(shownRect);
    QJsonArray learned;
    for (int mv : card >= 0 ? view.newMoves(card) : std::vector<int>{}) learned.append(mv);
    into["card_new_moves"] = learned;   // (the new-move button's moves; empty: no button)
}
}  // namespace PcPage
