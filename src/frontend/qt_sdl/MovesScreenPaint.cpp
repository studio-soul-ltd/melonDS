/*
    Duotone: the Moves screen's drawing (GPL-3.0, same as melonDS). What it is: MovesScreen.h.

    The offer's panel is laid out in the battle's side-panel units (420 x 536, the Bag / Pokemon
    panels' size: BattlePanel::sideGeom), so the battle's side panel and the card away from it are
    the same drawing at another place and scale. The anytime page is a menu page on the menus'
    1024 x 576 canvas (MenuStyle). Colours: the Duo tokens, the type colours and the player's.
*/
#include "MovesScreen.h"

#include <QDateTime>
#include <algorithm>

#include "BattleDraw.h"
#include "GameData.h"
#include "IRONMOVE_reader.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace BattleDraw;
using namespace PanelStyle;

namespace
{
const qreal PanelW = 420, PanelH = 536;   // the side panel's units (BattlePanel::sideGeom)

// Where the offer's parts are, in window pixels, for the panel `panel` at scale k.
struct OfferGeom
{
    QRectF title, newCard, cells[4], say, learn, skip;
};
OfferGeom offerGeom(const QRectF& panel, qreal k)
{
    auto P = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(panel.x() + x * k, panel.y() + y * k, w * k, h * k); };
    OfferGeom g;
    g.title = P(22, 12, 376, 36);
    g.newCard = P(20, 56, 380, 130);
    for (int i = 0; i < 4; i++) g.cells[i] = P(20 + (i % 2) * 195, 198 + (i / 2) * 84, 185, 74);
    g.say = P(20, 372, 380, 66);
    g.learn = P(20, 452, 254, 58);
    g.skip = P(284, 452, 116, 58);
    return g;
}

QString MoveNamed(int move) { const QString s = GameData::MoveName(move); return s.isEmpty() ? QString("Move %1").arg(move) : s; }

// "40 power · PP 21/25" / "Status · PP 9/10" (pp < 0: the move's own PP alone)
QString MoveFacts(const GameData::MoveInfo& mi, int pp, int maxPp)
{
    QString s = mi.category == "status" || mi.power <= 0 ? QString("Status") : QString("%1 power").arg(mi.power);
    if (pp >= 0) s += QString::fromUtf8(" · PP %1/%2").arg(pp).arg(maxPp);
    else s += QString::fromUtf8(" · PP %1").arg(mi.pp);
    return s;
}

// a type's pill: the type's colour, its name in capitals
void TypePill(QPainter& p, const QRectF& r, int type, qreal k)
{
    p.fillPath(RoundBox(r, 6 * k), TypeColour(type));
    WText(p, r, Qt::AlignCenter, GameData::TypeName(type).toUpper(), 11 * k, Qt::white, false);
}
}

// --- the offer's panel ---------------------------------------------------------------------------

std::vector<std::pair<QRectF, int>> MovesScreen::sideParts(const QRectF& panel, qreal k) const
{
    const OfferGeom g = offerGeom(panel, k);
    std::vector<std::pair<QRectF, int>> out;
    for (int i = 0; i < 4; i++) if (mon.known[i].move) out.push_back({g.cells[i], PartBase + i});
    out.push_back({g.learn, PartLearn});
    out.push_back({g.skip, PartSkip});
    return out;
}

QString MovesScreen::sayLine() const
{
    const int forget = sel >= 0 && sel < 4 ? mon.known[sel].move : 0;
    if (!offer.move) return {};
    if (!forget) return QString("%1 learns %2.").arg(mon.name, MoveNamed(offer.move));
    return QString("%1 forgets %2 and learns %3.").arg(mon.name, MoveNamed(forget), MoveNamed(offer.move));
}

void MovesScreen::paintSide(QPainter& p, const QRectF& panel, qreal k, const QColor& acc, const QColor& light, bool rosa)
{
    const OfferGeom g = offerGeom(panel, k);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    // the title: "Moves · New move", the player's name
    const qreal tw = WTextWidth(p, "Moves", 28 * k);
    WText(p, g.title, Qt::AlignLeft | Qt::AlignVCenter, "Moves", 28 * k, acc);
    WText(p, g.title.adjusted(tw + 12 * k, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("· New move"), 18 * k, Duo::Text);
    WText(p, g.title, Qt::AlignRight | Qt::AlignVCenter, rosa ? "Rosa" : "Nate", 13 * k, Duo::Dim);

    // the new move's card: name, type, power / accuracy / PP, its description (battle_data.tsv's
    // M line: the ROM's own text, system text 402)
    GameData::MoveInfo nm;
    const bool known = GameData::Move(offer.move, nm);
    const QRectF nc = g.newCard;
    WShape(p, RoundBox(nc, 16 * k), Duo::Card, Duo::Line, 1.5 * k, 0);
    const QString name = MoveNamed(offer.move);
    const qreal nw = std::min(WTextWidth(p, name, 21 * k), nc.width() - 120 * k);
    WText(p, QRectF(nc.x() + 16 * k, nc.y() + 10 * k, nw + 2, 28 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 21 * k, Duo::Text);
    if (known)
    {
        const qreal pw = WTextWidth(p, GameData::TypeName(nm.type).toUpper(), 11 * k) + 16 * k;
        TypePill(p, QRectF(nc.x() + 26 * k + nw, nc.y() + 15 * k, pw, 19 * k), nm.type, k);
        const QString acc100 = nm.accuracy > 100 ? QString::fromUtf8("—") : QString::number(nm.accuracy);
        const QString facts = QString::fromUtf8("Power %1 · Acc. %2 · PP %3 · %4")
                                  .arg(nm.power > 0 ? QString::number(nm.power) : QString::fromUtf8("—"), acc100)
                                  .arg(nm.pp)
                                  .arg(nm.category.isEmpty() ? QString() : nm.category.left(1).toUpper() + nm.category.mid(1));
        WText(p, QRectF(nc.x() + 16 * k, nc.y() + 42 * k, nc.width() - 32 * k, 18 * k), Qt::AlignLeft | Qt::AlignVCenter, facts, 12.5 * k, Duo::Dim);
        WText(p, QRectF(nc.x() + 16 * k, nc.y() + 64 * k, nc.width() - 32 * k, nc.height() - 70 * k), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
              QString(nm.description).replace('\n', ' '), 13.5 * k, QColor(201, 207, 219));
    }

    // the four known moves, 2 x 2: the type's colour, name, power and PP; the selected one glows
    for (int i = 0; i < 4; i++)
    {
        const QRectF r = g.cells[i];
        const QPainterPath box = RoundBox(r, 16 * k);
        const Known& kn = mon.known[i];
        if (!kn.move)
        {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Duo::Line, 2 * k, Qt::DashLine));
            p.drawPath(box);
            continue;
        }
        GameData::MoveInfo mi;
        const bool has = GameData::Move(kn.move, mi);
        const bool on = i == sel;
        if (on)
        {
            WGlow(p, box, QColor(acc.red(), acc.green(), acc.blue(), 150), 10 * k);
            WShape(p, box, Mix(Duo::Card, acc, 0.16), acc, 3 * k, 0);
        }
        else WShape(p, box, Duo::Card, Duo::Line, 1.5 * k, 0);
        const QColor tc = has ? TypeColour(mi.type) : Duo::Dim;
        p.setPen(Qt::NoPen);
        p.setBrush(tc);
        p.drawEllipse(QPointF(r.x() + 19 * k, r.y() + 22 * k), 5 * k, 5 * k);
        WText(p, QRectF(r.x() + 32 * k, r.y() + 10 * k, r.width() - (on ? 98 : 42) * k, 24 * k), Qt::AlignLeft | Qt::AlignVCenter, MoveNamed(kn.move), 17 * k, Duo::Text);
        if (on)
        {
            const QRectF tag(r.right() - 66 * k, r.y() + 13 * k, 54 * k, 18 * k);
            p.fillPath(RoundBox(tag, 6 * k), Mix(Duo::Card, acc, 0.45));
            WText(p, tag, Qt::AlignCenter, "FORGET", 10.5 * k, light, false);
        }
        const QString info = has ? GameData::TypeName(mi.type) + QString::fromUtf8(" · ") + MoveFacts(mi, kn.pp, kn.maxPp) : QString("PP %1/%2").arg(kn.pp).arg(kn.maxPp);
        WText(p, QRectF(r.x() + 16 * k, r.y() + 42 * k, r.width() - 26 * k, 20 * k), Qt::AlignLeft | Qt::AlignVCenter, info, 11.5 * k, Duo::Dim);
    }

    // "X forgets Y and learns Z."
    WShape(p, RoundBox(g.say, 16 * k), Duo::Card, Duo::Line, 1.5 * k, 0);
    WText(p, g.say.adjusted(18 * k, 4 * k, -18 * k, -4 * k), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, sayLine(), 15.5 * k, Duo::Text);

    // Learn (the main button: the player's colour) and Skip
    {
        const QPainterPath b = RoundBox(g.learn, 16 * k);
        QLinearGradient gr(g.learn.topLeft(), g.learn.bottomRight());
        gr.setColorAt(0, light);
        gr.setColorAt(1, acc.darker(140));
        p.fillPath(b.translated(0, 3 * k), WRing);
        WShape(p, b, gr, acc, 2.5 * k, 0);
        WText(p, g.learn, Qt::AlignCenter, "Learn", 21 * k, Qt::white);
        WShape(p, RoundBox(g.skip, 16 * k), Duo::Card, Duo::Line, 1.5 * k, 0);
        WText(p, g.skip, Qt::AlignCenter, "Skip", 19 * k, Duo::Text);
    }
    // the controller's place (its highlight, DuoHighlight in the player's colours) once it moved
    if (padUsed && sel >= 0 && sel < 4 && mon.known[sel].move)
        DuoHighlight(p, g.cells[sel].adjusted(-5 * k, -5 * k, 5 * k, 5 * k), 19 * k, 3 * k);
    p.restore();
}

// --- the screen away from the battle's side panel ------------------------------------------------

void MovesScreen::beginPaint(const AppView& v)
{
    if (v.asWindow()) upright = v.upright;
    if (v.keeps()) { hits.clear(); listRect = QRectF(); }
}

void MovesScreen::paint(QPainter& p, const AppView& v)
{
    if (mode == Mode::Anytime) paintAnytime(p, v);
    else if (cardUp()) paintCard(p, v);
    paintHint(p, v);
}

// An offer on the field (Rare Candy, a TM, an evolution, a tutor) or in an upright battle window:
// the battle's panel as a card in the middle of the window over the dimmed game, in the menus' look.
void MovesScreen::paintCard(QPainter& p, const AppView& v)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(v.winW, v.winH, v.phone);
    const MenuStyle::Theme t = MenuStyle::ForPlayer(host.game().rosa);
    const qreal fade = std::clamp<qreal>((QDateTime::currentMSecsSinceEpoch() - openedAt) / 220.0, 0, 1);
    p.save();
    p.setOpacity(p.opacity() * (1 - (1 - fade) * (1 - fade)));
    MenuStyle::Dim(p, c, 0.55);
    // the panel's 420 x 536 units, as large as the safe area allows (a desk window: the canvas's
    // units; an upright window: its width, the canvas's units being too small there)
    const qreal cap = v.winH > v.winW ? 1e9 : c.k * (v.phone ? 1.0 : MenuStyle::MenuSize() + 0.1);
    const qreal k = std::min({cap, c.safe.width() * 0.96 / PanelW, c.safe.height() * 0.96 / PanelH});
    const QRectF panel(c.safe.center().x() - PanelW * k / 2, c.safe.center().y() - PanelH * k / 2, PanelW * k, PanelH * k);
    MenuStyle::Panel(p, c, panel, t);
    paintSide(p, panel, k, t.you, t.youLight, t.rosa);
    if (v.keeps())
        for (const auto& [r, id] : sideParts(panel, k)) hits.push_back(Hit{r, id});
    p.restore();
}

// --- anytime: Party > Name > Moves ----------------------------------------------------------------

void MovesScreen::paintAnytime(QPainter& p, const AppView& v)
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
    const QString crumb = QString::fromUtf8("Party › %1 ›").arg(mon.name);
    const qreal cw = QFontMetricsF(p.font()).horizontalAdvance(crumb);
    Text(p, at(L, 30, 400, 40), Qt::AlignLeft | Qt::AlignVCenter, crumb, t.textDim);
    Font(p, c, 26);
    Text(p, QRectF(at(L, 30, 0, 40).x() + cw + c.u(10), at(0, 30, 0, 40).y(), c.u(300), c.u(40)), Qt::AlignLeft | Qt::AlignVCenter, "Moves", t.title);
    const QRectF close = at(px0 + pw - 24 - 104, 28, 104, 44);
    Flat(p, c, close, c.u(12), t);
    Font(p, c, 16);
    Text(p, close, Qt::AlignCenter, "Close", t.text);
    keep(close, 900);
    Font(p, c, 12);
    if (!phone) Text(p, at(px0 + pw - 24 - 104 - 330, 30, 318, 40), Qt::AlignRight | Qt::AlignVCenter, QString::fromUtf8("Changes apply at once · B closes"), t.textDim);

    // the left column: the Pokemon, its four moves (pick a slot), the last change
    const qreal colW = phone ? 420 : 380;
    const QRectF icon = at(L, 84, 48, 48);
    p.fillPath(RoundBox(icon, c.u(12)), t.surfaceRaised);
    const QImage ic = GameData::MonIcon(mon.species);
    if (!ic.isNull())
    {
        const qreal s = std::max<qreal>(1, std::floor(icon.width() / 32.0));
        p.drawImage(QRectF(icon.center().x() - 16 * s, icon.center().y() - 16 * s, 32 * s, 32 * s), ic);
    }
    Font(p, c, 20);
    Text(p, at(L + 60, 84, colW - 60, 26), Qt::AlignLeft | Qt::AlignVCenter, QString("%1  Lv. %2").arg(mon.name).arg(mon.level), t.text);
    Font(p, c, 12);
    Text(p, at(L + 60, 110, colW - 60, 22), Qt::AlignLeft | Qt::AlignVCenter, QString("Slot %1 of your party").arg(mon.slot + 1), t.textDim);
    Font(p, c, 11);
    Text(p, at(L, 142, colW, 20), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("KNOWS · PICK A SLOT"), t.textDim);
    for (int i = 0; i < 4; i++)
    {
        const QRectF r = at(L, 166 + i * 66, colW, 58);
        const Known& kn = mon.known[i];
        const bool picked = i == slotPick;
        Tile(p, c, r, c.u(10), t, true, picked);
        GameData::MoveInfo mi;
        const bool has = kn.move && GameData::Move(kn.move, mi);
        p.fillPath(RoundBox(QRectF(r.x() + c.u(12), r.y() + c.u(12), c.u(5), r.height() - c.u(24)), c.u(2.5)), has ? TypeColour(mi.type) : Duo::Line);
        Font(p, c, 16);
        Text(p, QRectF(r.x() + c.u(28), r.y() + c.u(7), r.width() - c.u(120), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter, kn.move ? MoveNamed(kn.move) : QString("(empty)"), kn.move ? t.text : t.textDim);
        Font(p, c, 12);
        if (kn.move)
            Text(p, QRectF(r.x() + c.u(28), r.y() + c.u(31), r.width() - c.u(40), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
                 has ? GameData::TypeName(mi.type) + QString::fromUtf8(" · ") + MoveFacts(mi, kn.pp, kn.maxPp) : QString(), t.textDim);
        if (picked)
        {
            Font(p, c, 12);
            Text(p, QRectF(r.right() - c.u(90), r.y() + c.u(7), c.u(78), c.u(24)), Qt::AlignRight | Qt::AlignVCenter, "Replace", t.you);
        }
        if (padUsed && zone == 0 && i == slotPick) Focus(p, c, r, c.u(10), t);
        keep(r, 700 + i);
    }
    const bool toastOn = toastAt >= 0 && QDateTime::currentMSecsSinceEpoch() - toastAt < 2500 + 4000;
    if (toastOn && !toast.isEmpty())
    {
        Font(p, c, 13);
        Text(p, at(L, 434, colW, 60 + E), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, toast, Duo::Green);
    }

    // the right column: "Can learn", newest first
    const qreal R = L + colW + 24, rw = px0 + pw - 24 - R;
    Font(p, c, 11);
    Text(p, at(R, 84, rw, 20), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("CAN LEARN · NEWEST FIRST"), t.textDim);
    const QString into = mon.known[slotPick].move ? MoveNamed(mon.known[slotPick].move) : QString("the empty");
    Font(p, c, 12);
    Text(p, at(R, 84, rw, 20), Qt::AlignRight | Qt::AlignVCenter, QString("A puts it in %1's slot, full PP").arg(into), t.textDim);
    const QRectF list = at(R, 112, rw, 420 + E);
    if (v.keeps()) listRect = list;
    rowH = c.u(44);
    const qreal shown = list.height() / rowH;
    scroll = std::clamp<qreal>(scroll, 0, std::max<qreal>(0, rows.size() - shown));
    p.save();
    p.setClipRect(list.adjusted(-c.u(8), 0, c.u(8), 0));
    if (rows.empty())
    {
        Font(p, c, 14);
        Text(p, list.adjusted(0, c.u(8), 0, 0), Qt::AlignLeft | Qt::AlignTop, "Nothing to learn from its level-up moves.", t.textDim);
    }
    for (int i = std::max(0, int(scroll)); i < int(rows.size()) && i < scroll + shown + 1; i++)
    {
        const Row& row = rows[i];
        const QRectF r(list.x(), list.y() + (i - scroll) * rowH, list.width(), rowH - c.u(4));
        bool knows = false;
        for (const Known& k : mon.known) knows = knows || k.move == row.move;
        GameData::MoveInfo mi;
        const bool has = GameData::Move(row.move, mi);
        if (!knows) Flat(p, c, r, c.u(9), t);
        const QColor txt = knows ? t.textDim : t.text;
        p.fillPath(RoundBox(QRectF(r.x() + c.u(10), r.y() + c.u(8), c.u(5), r.height() - c.u(16)), c.u(2.5)), knows || !has ? Duo::Line : TypeColour(mi.type));
        Font(p, c, 15);
        Text(p, QRectF(r.x() + c.u(26), r.y(), c.u(170), r.height()), Qt::AlignLeft | Qt::AlignVCenter, MoveNamed(row.move), txt);
        Font(p, c, 11);
        Text(p, QRectF(r.x() + c.u(200), r.y(), c.u(80), r.height()), Qt::AlignLeft | Qt::AlignVCenter, has ? GameData::TypeName(mi.type).toUpper() : QString(), txt);
        Font(p, c, 12);
        Text(p, QRectF(r.x() + c.u(282), r.y(), r.width() - c.u(282 + 130), r.height()), Qt::AlignLeft | Qt::AlignVCenter,
             knows ? QString("Knows it") : has ? MoveFacts(mi, -1, 0) : QString(), t.textDim);
        const QString when = row.level < 0 ? QString("New") : row.from ? QString("%1 Lv. %2").arg(GameData::SpeciesNamed(row.from)).arg(row.level)
                           : row.level == 0 ? QString("On evolving") : QString("Lv. %1").arg(row.level);
        Text(p, QRectF(r.right() - c.u(140), r.y(), c.u(128), r.height()), Qt::AlignRight | Qt::AlignVCenter, when,
             row.from ? Duo::Pink : row.level < 0 ? Duo::Amber : t.textDim);
        if (padUsed && zone == 1 && i == rowCursor) Focus(p, c, r, c.u(9), t);
        if (!knows && r.bottom() <= list.bottom() + 1 && r.top() >= list.top() - 1) keep(r, 800 + i);
    }
    p.restore();
    p.restore();
}

// The first Skip's line: a small card at the top (in a battle: clear of the message box) or at the
// bottom of the field; fades in and out by itself.
void MovesScreen::paintHint(QPainter& p, const AppView& v)
{
    const qint64 ms = hintAt >= 0 ? QDateTime::currentMSecsSinceEpoch() - hintAt : -1;
    if (ms < 0 || ms >= 4500 || hintText.isEmpty()) return;
    const qreal a = std::clamp<qreal>(std::min(ms / 200.0, (4500 - ms) / 400.0), 0, 1);
    const qreal k = std::min(v.winW / 1024.0, v.winH / 576.0) * (v.phone ? 1.15 : 1.0);
    const qreal w = std::min<qreal>(v.winW * 0.9, 600 * k), h = 64 * k;
    const bool top = v.game.inBattle || v.game.battleLoaded;
    const QRectF r((v.winW - w) / 2, top ? 24 * k : v.winH - h - 28 * k, w, h);
    p.save();
    p.setOpacity(p.opacity() * a);
    p.setRenderHint(QPainter::Antialiasing);
    DuoCard(p, r, 14 * k);
    WText(p, r.adjusted(18 * k, 6 * k, -18 * k, -6 * k), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, hintText, 16 * k, Duo::Text);
    p.restore();
}
