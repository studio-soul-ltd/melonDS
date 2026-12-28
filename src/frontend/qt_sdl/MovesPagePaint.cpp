/*
    Duotone: the Moves page's drawing (GPL-3.0, same as melonDS). What it is: MovesPage.h.

    A page on the menus' 1024 x 576 canvas (MenuStyle): Party > Name > Moves. Colours: the Duo
    tokens, the type colours and the player's.
*/
#include "MovesPage.h"

#include <QDateTime>
#include <QFontMetricsF>
#include <algorithm>
#include <cmath>

#include "BattleDraw.h"
#include "GameData.h"
#include "MenuGadgets.h"
#include "MenuScreens.h"
#include "MovesDraw.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace BattleDraw;
using namespace MovesDraw;
using namespace PanelStyle;

void MovesPage::beginPaint(const AppView& v)
{
    if (v.keeps()) { hits.clear(); listRect = QRectF(); }
}

void MovesPage::paint(QPainter& p, const AppView& v)
{
    if (isOpen) paintPage(p, v);
}

// --- Party > Name > Moves ------------------------------------------------------------------------

void MovesPage::paintPage(QPainter& p, const AppView& v)
{
    using namespace MenuStyle;
    const Canvas c = MakeCanvas(v.winW, v.winH, v.phone);
    const Theme t = ForPlayer(host.game().rosa);
    const bool phone = c.phone;
    const qreal ox = c.area.center().x() - c.u(phone ? 640 : 512), oy = c.top576(), E = c.extraH();
    auto at = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(ox + c.u(x), oy + c.u(y), c.u(w), c.u(h)); };
    const qreal px0 = phone ? 64 : 18, pw = phone ? 1200 : 988;   // the panel's x and width (units)
    const QRectF panel = at(px0, phone ? 16 : 18, pw, (phone ? 544 : 540) + E);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    Dim(p, c, 0.55);
    Panel(p, c, panel, t);
    auto keep = [&](const QRectF& r, int id) { if (v.keeps()) hits.push_back(Hit{r, id}); };

    // the title: "Party › Pignite ›  Moves", the hint, Close
    const qreal L = px0 + 24;   // the left column's x (units)
    Font(p, c, 13);
    const QString crumb = QString::fromUtf8("%1 › %2 ›").arg(home.crumb(), who.name);
    const qreal cw = QFontMetricsF(p.font()).horizontalAdvance(crumb);
    Text(p, at(L, 30, 400, 40), Qt::AlignLeft | Qt::AlignVCenter, crumb, t.textDim);
    Font(p, c, 26);
    Text(p, QRectF(at(L, 30, 0, 40).x() + cw + c.u(10), at(0, 30, 0, 40).y(), c.u(300), c.u(40)), Qt::AlignLeft | Qt::AlignVCenter, "Moves", t.title);
    const QRectF closeButton = at(px0 + pw - 24 - 104, 28, 104, 44);
    Flat(p, c, closeButton, c.u(12), t);
    Font(p, c, 16);
    Text(p, closeButton, Qt::AlignCenter, "Close", t.text);
    keep(closeButton, HitClose);
    Font(p, c, 12);
    if (!phone) Text(p, at(px0 + pw - 24 - 104 - 330, 30, 318, 40), Qt::AlignRight | Qt::AlignVCenter, QString::fromUtf8("B closes"), t.textDim);

    // the left column: the Pokemon, its four moves (pick a slot), the last change
    const qreal colW = phone ? 420 : 380;
    const QRectF icon = at(L, 84, 48, 48);
    p.fillPath(RoundBox(icon, c.u(12)), t.surfaceRaised);
    const QImage ic = GameData::MonIcon(who.species);
    if (!ic.isNull())
    {
        const qreal s = std::max<qreal>(1, std::floor(icon.width() / 32.0));
        p.drawImage(QRectF(icon.center().x() - 16 * s, icon.center().y() - 16 * s, 32 * s, 32 * s), ic);
    }
    Font(p, c, 20);
    Text(p, at(L + 60, 84, colW - 60, 26), Qt::AlignLeft | Qt::AlignVCenter, QString("%1  Lv. %2").arg(who.name).arg(who.level), t.text);
    Font(p, c, 12);
    Text(p, at(L + 60, 110, colW - 60, 22), Qt::AlignLeft | Qt::AlignVCenter, home.where(), t.textDim);
    Font(p, c, 11);
    Text(p, at(L, 142, colW, 20), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("KNOWS · PICK A SLOT"), t.textDim);
    for (int i = 0; i < 4; i++)
    {
        const QRectF r = at(L, 166 + i * 66, colW, 58);
        const MoveKnown& kn = who.known[i];
        const bool picked = i == slotPick;
        Tile(p, c, r, c.u(10), t, true, picked);
        GameData::MoveInfo mi;
        const bool has = kn.move && GameData::Move(kn.move, mi);
        p.fillPath(RoundBox(QRectF(r.x() + c.u(12), r.y() + c.u(12), c.u(5), r.height() - c.u(24)), c.u(2.5)), has ? TypeColour(mi.type) : Duo::Line);
        Font(p, c, 16);
        Text(p, QRectF(r.x() + c.u(28), r.y() + c.u(7), r.width() - c.u(120), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter, kn.move ? GameData::MoveNamed(kn.move) : QString("(empty)"), kn.move ? t.text : t.textDim);
        Font(p, c, 12);
        if (kn.move)
            Text(p, QRectF(r.x() + c.u(28), r.y() + c.u(31), r.width() - c.u(40), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
                 has ? GameData::TypeName(mi.type) + QString::fromUtf8(" · ") + MoveFacts(mi, kn.pp, kn.maxPp) : QString(), t.textDim);
        if (picked)
        {
            Font(p, c, 12);
            Text(p, QRectF(r.right() - c.u(90), r.y() + c.u(7), c.u(78), c.u(24)), Qt::AlignRight | Qt::AlignVCenter, kn.move ? "Replace" : "Learn here", t.you);
        }
        if (padUsed && !asking() && zone == 0 && i == slotPick) Focus(p, c, r, c.u(10), t);
        keep(r, HitSlot + i);
    }
    const bool toastOn = toastAt >= 0 && host.clock().nowMs() - toastAt < ToastMs;
    if (asking())
    {
        Font(p, c, 14);
        Text(p, at(L, 430, colW, 44), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, askLine(), t.text);
        const qreal gap = 12, bw = (colW - gap) / 2;
        const QRectF learn = at(L, 480, bw, 46), back = at(L + bw + gap, 480, bw, 46);
        MenuGadgets::Button(p, c, learn, t, "Learn", true, padUsed && askOnLearn, true);
        MenuGadgets::Button(p, c, back, t, "Back", true, padUsed && !askOnLearn);
        keep(learn, HitLearn);
        keep(back, HitBack);
    }
    else if (toastOn && !toast.isEmpty())
    {
        Font(p, c, 13);
        Text(p, at(L, 434, colW, 60 + E), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, toast, Duo::Green);
    }

    // the right column: "Can learn", newest first
    const qreal R = L + colW + 24, rw = px0 + pw - 24 - R;
    Font(p, c, 11);
    Text(p, at(R, 84, rw, 20), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("CAN LEARN · NEWEST FIRST"), t.textDim);
    const QString into = who.known[slotPick].move ? GameData::MoveNamed(who.known[slotPick].move) + "'s slot" : QString("the empty slot");
    Font(p, c, 12);
    Text(p, at(R, 84, rw, 20), Qt::AlignRight | Qt::AlignVCenter, QString("A puts it in %1, full PP").arg(into), t.textDim);
    const QRectF area = at(R, 112, rw, 420 + E);
    if (v.keeps()) listRect = area;
    const qreal rowH = c.u(44);
    // (MenuScroll: a recording's or a screenshot's paint at another size never moves the list)
    {
        const MenuScroll::Painting painting(v.keeps());
        list.layout(rowH, std::max(1, int(area.height() / rowH)), int(rows.size()));
    }
    list.step();
    p.save();
    p.setClipRect(area.adjusted(-c.u(8), 0, c.u(8), 0));
    if (rows.empty())
    {
        Font(p, c, 14);
        Text(p, area.adjusted(0, c.u(8), 0, 0), Qt::AlignLeft | Qt::AlignTop, "Nothing to learn from its level-up moves.", t.textDim);
    }
    for (int n = 0, i = list.top(); n < list.drawCount() && i < int(rows.size()); n++, i++)
    {
        const MoveRow& row = rows[size_t(i)];
        const QRectF r(area.x(), area.y() + n * rowH - list.offsetPx(), area.width(), rowH - c.u(4));
        const bool knows = who.knows(row.move);
        GameData::MoveInfo mi;
        const bool has = GameData::Move(row.move, mi);
        if (!knows) Flat(p, c, r, c.u(9), t, i == askRow);
        const QColor txt = knows ? t.textDim : t.text;
        p.fillPath(RoundBox(QRectF(r.x() + c.u(10), r.y() + c.u(8), c.u(5), r.height() - c.u(16)), c.u(2.5)), knows || !has ? Duo::Line : TypeColour(mi.type));
        Font(p, c, 15);
        Text(p, QRectF(r.x() + c.u(26), r.y(), c.u(170), r.height()), Qt::AlignLeft | Qt::AlignVCenter, GameData::MoveNamed(row.move), txt);
        Font(p, c, 11);
        Text(p, QRectF(r.x() + c.u(200), r.y(), c.u(80), r.height()), Qt::AlignLeft | Qt::AlignVCenter, has ? GameData::TypeName(mi.type).toUpper() : QString(), txt);
        Font(p, c, 12);
        Text(p, QRectF(r.x() + c.u(282), r.y(), r.width() - c.u(282 + 130), r.height()), Qt::AlignLeft | Qt::AlignVCenter,
             knows ? QString("Knows it") : has ? MoveFacts(mi, -1, 0) : QString(), t.textDim);
        const bool byMew = row.level == MoveRow::ByMew;
        const QString when = byMew ? QString("Taught by Mew") : row.level == MoveRow::Asked ? QString("New") : row.from ? QString("%1 Lv. %2").arg(GameData::SpeciesNamed(row.from)).arg(row.level)
                           : row.level == 0 ? QString("On evolving") : QString("Lv. %1").arg(row.level);
        Text(p, QRectF(r.right() - c.u(140), r.y(), c.u(128), r.height()), Qt::AlignRight | Qt::AlignVCenter, when,
             row.from ? Duo::Pink : byMew ? Duo::Blue : row.level == MoveRow::Asked ? Duo::Amber : t.textDim);
        if (padUsed && !asking() && zone == 1 && i == rowCursor) Focus(p, c, r, c.u(9), t);
        if (!knows && r.bottom() <= area.bottom() + 1 && r.top() >= area.top() - 1) keep(r, HitRow + i);
    }
    p.restore();
    p.restore();
}
