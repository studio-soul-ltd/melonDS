/*
    Duotone: the move offer's card: its drawing (GPL-3.0, same as melonDS). What it is:
    MoveOfferScreen.h.

    The offer's panel is laid out in the battle's side-panel units (420 x 536, the Bag / Pokemon
    panels' size: BattlePanel::sideGeom), so the battle's side panel and the card away from it are
    the same drawing at another place and scale. Colours: the Duo tokens, the type colours and the
    player's.
*/
#include "MoveOfferScreen.h"

#include <QDateTime>
#include <algorithm>

#include "BattleDraw.h"
#include "GameData.h"
#include "MenuScreens.h"
#include "MoveOfferLook.h"
#include "MovesDraw.h"
#include "PanelStyle.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace BattleDraw;
using namespace MovesDraw;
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

// a type's pill: the type's colour, its name in capitals
void TypePill(QPainter& p, const QRectF& r, int type, qreal k)
{
    p.fillPath(RoundBox(r, 6 * k), TypeColour(type));
    WText(p, r, Qt::AlignCenter, GameData::TypeName(type).toUpper(), 11 * k, Qt::white, false);
}
}

// --- the new look --------------------------------------------------------------------------------

namespace
{
// the tap ids and their targets on the new card
const std::pair<int, const char*> Targets[] = {
    {MoveOfferScreen::PartBase, MoveOfferLook::MoveTarget(0)}, {MoveOfferScreen::PartBase + 1, MoveOfferLook::MoveTarget(1)},
    {MoveOfferScreen::PartBase + 2, MoveOfferLook::MoveTarget(2)}, {MoveOfferScreen::PartBase + 3, MoveOfferLook::MoveTarget(3)},
    {MoveOfferScreen::PartLearn, MoveOfferLook::LearnTarget}, {MoveOfferScreen::PartSkip, MoveOfferLook::SkipTarget}};

// the battle screen's units (1024 x 576 at scale k) for a pixel of the new look's page
qreal GridUnit(qreal k) { return k * 1024 / PixelCanvas::Wide; }

MoveOfferLook::Move LookMove(int id, int pp, int maxPp)
{
    MoveOfferLook::Move m;
    GameData::MoveInfo info;
    if (!id) return m;
    m.name = GameData::MoveNamed(id);
    m.pp = pp;
    m.maxPp = maxPp;
    if (!GameData::Move(id, info)) return m;
    m.type = info.type;
    m.power = info.power;
    m.accuracy = info.accuracy;
    if (!maxPp) m.pp = m.maxPp = info.pp;
    m.category = info.category;
    m.typeSign = GameData::TypeIcon(info.type);
    m.categorySign = GameData::CategoryIcon(info.category);
    return m;
}
}

const RomArt* MoveOfferScreen::look() { return UiLook::For(UiLook::Screen::MoveOffer, TouchControls::PhoneLayout()); }

void MoveOfferScreen::paintNew(UiPage& page, bool rosa, QPoint at) const
{
    const MovesMon& mon = link.mon();
    const int move = link.current().move;
    MoveOfferLook::View view;
    view.offered = LookMove(move, 0, 0);
    if (GameData::MoveInfo info; GameData::Move(move, info)) view.about = QString(info.description).replace('\n', ' ');
    for (int i = 0; i < 4; i++) view.known[i] = LookMove(mon.known[i].move, mon.known[i].pp, mon.known[i].maxPp);
    view.picked = sel;
    view.cursor = padUsed || !page.onPhone();
    view.onLearn = onLearn;
    view.said = sayLine();
    MoveOfferLook::Paint(page, view, rosa, at);
}

// The same card in the middle of the map
void MoveOfferScreen::paintNewCard(QPainter& p, const AppView& v, const RomArt& art)
{
    const bool rosa = host.game().rosa;
    const qreal fade = std::clamp<qreal>((host.clock().nowMs() - openedAt) / 220.0, 0, 1);
    p.save();
    p.setOpacity(p.opacity() * (1 - (1 - fade) * (1 - fade)));
    UiTargets drawn;
    {
        UiPage page(p, v.phone ? UiRoom::Phone(TouchControls::ContentArea(v.winW, v.winH, 0)) : UiRoom(QRectF(0, 0, v.winW, v.winH)), art, rosa, drawn, true);
        page.back(UiColours::Shade);
        paintNew(page, rosa, MoveOfferLook::OnMap(v.phone));
    }
    if (v.keeps())
        for (const auto& [id, name] : Targets)
            if (const QRectF r = drawn.rect(name); !r.isEmpty()) hits.push_back(Hit{r, id});
    p.restore();
}

// --- the offer's panel ---------------------------------------------------------------------------

std::vector<std::pair<QRectF, int>> MoveOfferScreen::sideParts(const QRectF& panel, qreal k) const
{
    const MovesMon& mon = link.mon();
    std::vector<std::pair<QRectF, int>> out;
    if (look())
    {
        const bool phone = TouchControls::PhoneLayout();
        const qreal u = GridUnit(k);
        const MoveOfferLook::Places& on = MoveOfferLook::PlacesOf(phone);
        const QPointF card = MoveOfferLook::BattleRoom(panel.topLeft(), u).topLeft() + QPointF(MoveOfferLook::InBattle(phone)) * u;
        const auto put = [&](const QRect& r, int id) { out.push_back({QRectF(card + QPointF(r.topLeft()) * u, QSizeF(r.size()) * u), id}); };
        for (int i = 0; i < 4; i++) if (mon.known[i].move) put(on.moves[i], PartBase + i);
        put(on.learn, PartLearn);
        put(on.skip, PartSkip);
        return out;
    }
    const OfferGeom g = offerGeom(panel, k);
    for (int i = 0; i < 4; i++) if (mon.known[i].move) out.push_back({g.cells[i], PartBase + i});
    out.push_back({g.learn, PartLearn});
    out.push_back({g.skip, PartSkip});
    return out;
}

QString MoveOfferScreen::sayLine() const
{
    const MovesMon& mon = link.mon();
    const MoveOfferLink::Offer& offer = link.current();
    const int forget = sel >= 0 && sel < 4 ? mon.known[sel].move : 0;
    if (!offer.move) return {};
    if (sel < 0) return QString("%1 wants to learn %2. Pick a move to forget.").arg(mon.name, GameData::MoveNamed(offer.move));
    if (!forget) return QString("%1 learns %2.").arg(mon.name, GameData::MoveNamed(offer.move));
    return QString("%1 forgets %2 and learns %3.").arg(mon.name, GameData::MoveNamed(forget), GameData::MoveNamed(offer.move));
}

void MoveOfferScreen::paintSide(QPainter& p, const QRectF& panel, qreal k, const QColor& acc, const QColor& light, bool rosa)
{
    if (const RomArt* art = look())
    {
        const bool phone = TouchControls::PhoneLayout();
        const QRectF room = MoveOfferLook::BattleRoom(panel.topLeft(), GridUnit(k));
        UiTargets drawn;   // (what is tapped here is the battle panel's: sideParts)
        UiPage page(p, phone ? UiRoom::Phone(room) : UiRoom(room), *art, rosa, drawn, true);
        paintNew(page, rosa, MoveOfferLook::InBattle(phone));
        return;
    }
    const MovesMon& mon = link.mon();
    const MoveOfferLink::Offer& offer = link.current();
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
    const QString name = GameData::MoveNamed(offer.move);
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
              QString(nm.description).replace('\n', ' '), 13.5 * k, Duo::Text);
    }

    // the four known moves, 2 x 2: the type's colour, name, power and PP; the selected one glows
    for (int i = 0; i < 4; i++)
    {
        const QRectF r = g.cells[i];
        const QPainterPath box = RoundBox(r, 16 * k);
        const MoveKnown& kn = mon.known[i];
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
        WText(p, QRectF(r.x() + 32 * k, r.y() + 10 * k, r.width() - (on ? 98 : 42) * k, 24 * k), Qt::AlignLeft | Qt::AlignVCenter, GameData::MoveNamed(kn.move), 17 * k, Duo::Text);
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
        if (sel >= 0)
        {
            QLinearGradient gr(g.learn.topLeft(), g.learn.bottomRight());
            gr.setColorAt(0, light);
            gr.setColorAt(1, acc.darker(140));
            p.fillPath(b.translated(0, 3 * k), WRing);
            WShape(p, b, gr, acc, 2.5 * k, 0);
        }
        else WShape(p, b, Duo::Card, Duo::Line, 1.5 * k, 0);   // (nothing picked: it does nothing yet)
        WText(p, g.learn, Qt::AlignCenter, "Learn", 21 * k, sel >= 0 ? QColor(Qt::white) : Duo::Dim);
        WShape(p, RoundBox(g.skip, 16 * k), Duo::Card, Duo::Line, 1.5 * k, 0);
        WText(p, g.skip, Qt::AlignCenter, "Skip", 19 * k, Duo::Text);
    }
    // the controller's place (its highlight, DuoHighlight in the player's colours) once it moved
    if (padUsed && onLearn) DuoHighlight(p, g.learn.adjusted(-5 * k, -5 * k, 5 * k, 5 * k), 19 * k, 3 * k);
    else if (padUsed && sel >= 0 && sel < 4 && mon.known[sel].move)
        DuoHighlight(p, g.cells[sel].adjusted(-5 * k, -5 * k, 5 * k, 5 * k), 19 * k, 3 * k);
    p.restore();
}

// --- the card away from the battle's side panel --------------------------------------------------

void MoveOfferScreen::beginPaint(const AppView& v)
{
    if (v.keeps()) hits.clear();
}

void MoveOfferScreen::paint(QPainter& p, const AppView& v)
{
    if (cardUp()) paintCard(p, v);
    paintHint(p, v);
}

// An offer on the field (Rare Candy, a TM, an evolution, a tutor) or in an upright battle window:
// the battle's panel as a card in the middle of the window over the dimmed game, in the menus' look.
void MoveOfferScreen::paintCard(QPainter& p, const AppView& v)
{
    if (const RomArt* art = v.upright ? nullptr : look()) { paintNewCard(p, v, *art); return; }
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(v.winW, v.winH, v.phone);
    const MenuStyle::Theme t = MenuStyle::ForPlayer(host.game().rosa);
    const qreal fade = std::clamp<qreal>((host.clock().nowMs() - openedAt) / 220.0, 0, 1);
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

// The first Skip's line: a small card at the top (in a battle: clear of the message box) or at the
// bottom of the field; fades in and out by itself.
void MoveOfferScreen::paintHint(QPainter& p, const AppView& v)
{
    const qint64 ms = hintAt >= 0 ? host.clock().nowMs() - hintAt : -1;
    if (ms < 0 || ms >= HintMs || hintText.isEmpty()) return;
    const qreal a = std::clamp<qreal>(std::min(ms / 200.0, (HintMs - ms) / 400.0), 0, 1);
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
