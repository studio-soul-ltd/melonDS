/*
    Duotone: the route Pokedex in today's look, its layout and painting (GPL-3.0, same as melonDS; the page:
    MenuRouteDexPage.h).
*/
#include "MenuRouteDexPage.h"

#include <algorithm>
#include <cmath>
#include <set>

#include <QDateTime>
#include <QPainterPath>

#include "AffixScreens.h"
#include "GameData.h"
#include "MenuIcons.h"
#include "PanelStyle.h"

namespace RouteDexScreen
{
using PanelStyle::Duo::Amber;
using PanelStyle::Duo::Blue;
using PanelStyle::Duo::Green;

namespace
{
QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t, a.blueF() + (b.blueF() - a.blueF()) * t);
}
// The legend's dungeon: a diamond in the dungeons' colours (Woods Green / Grotto Pink) in a thin ring
void DungeonKey(QPainter& p, QPointF at, qreal r, const QColor& edge)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(Green, std::max<qreal>(1, r * 0.22)));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(at, r * 1.05, r * 1.05);
    QPainterPath d;
    const qreal k = r * 0.62;
    d.moveTo(at.x(), at.y() - k); d.lineTo(at.x() + k, at.y()); d.lineTo(at.x(), at.y() + k); d.lineTo(at.x() - k, at.y());
    d.closeSubpath();
    p.setPen(QPen(edge, std::max<qreal>(1, r * 0.15)));
    p.setBrush(Green);
    p.drawPath(d);
    p.restore();
}

void card(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal radius = 14, bool sunken = false)
{
    QPainterPath path;
    path.addRoundedRect(r, c.u(radius), c.u(radius));
    p.fillPath(path, sunken ? t.surfaceBand : t.surfaceRaised);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

qreal chip(QPainter& p, const Canvas& c, const Theme& t, QPointF at, const QString& label, const QColor& colour)
{
    Font(p, c, 12);
    QFont f = p.font();
    f.setLetterSpacing(QFont::AbsoluteSpacing, c.u(1));
    p.setFont(f);
    const qreal w = p.fontMetrics().horizontalAdvance(label.toUpper()) + c.u(16);
    const QRectF r(at.x(), at.y(), w, c.u(20));
    QPainterPath path;
    path.addRoundedRect(r, c.u(8), c.u(8));
    p.fillPath(path, Mix(t.surfaceRaised, colour, 0.22));
    Text(p, r, Qt::AlignCenter, label.toUpper(), colour);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 0);
    p.setFont(f);
    return w;
}

void bar(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal part, const QColor& colour)
{
    QPainterPath trough;
    trough.addRoundedRect(r, r.height() / 2, r.height() / 2);
    p.fillPath(trough, t.edge);
    if (part <= 0) return;
    QPainterPath fill;
    fill.addRoundedRect(QRectF(r.left(), r.top(), std::max(r.height(), r.width() * std::min<qreal>(1, part)), r.height()), r.height() / 2, r.height() / 2);
    p.fillPath(fill, colour);
    (void)c;
}

// caught (a ball in the Pokedex's colour), seen (an eye), not seen ("?")
void mark(QPainter& p, const Canvas& c, const Theme& t, QPointF centre, int status, qreal size = 14)
{
    const qreal r = c.u(size / 2);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (status == 2)
    {
        QPainterPath ball, top;
        ball.addEllipse(centre, r, r);
        top.addRect(QRectF(centre.x() - r, centre.y() - r, 2 * r, r));
        p.fillPath(ball, MenuStyle::White);
        p.fillPath(ball.intersected(top), t.accent(AccentPokedex));
        p.setPen(QPen(MenuStyle::White, std::max<qreal>(1, c.u(1.6))));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(centre, r, r);
    }
    else if (status == 1)
    {
        p.setPen(QPen(t.textDim, std::max<qreal>(1, c.u(2))));
        p.setBrush(t.surfaceRaised);
        p.drawEllipse(centre, r * 1.15, r * 0.72);
        p.setPen(Qt::NoPen);
        p.setBrush(t.textDim);
        p.drawEllipse(centre, r * 0.3, r * 0.3);
    }
    else
    {
        Font(p, c, 12);
        Text(p, QRectF(centre.x() - r * 2, centre.y() - r * 2, r * 4, r * 4), Qt::AlignCenter, "?", t.textDim);
    }
    p.restore();
}

void keyButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& key, const QString& label, bool primary)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath edge, path;
    edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), c.u(17), c.u(17));
    path.addRoundedRect(r, c.u(14), c.u(14));
    p.fillPath(edge, t.edge);
    if (primary)
    {
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, t.primary);
        g.setColorAt(1, Mix(t.primary, Qt::black, 0.35));
        p.fillPath(path, g);
        p.setPen(QPen(Mix(t.primary, Qt::white, 0.3), std::max<qreal>(1, c.u(3))));
    }
    else
    {
        p.fillPath(path, t.surfaceHigh);
        p.setPen(QPen(Mix(t.frame, t.textDim, 0.25), std::max<qreal>(1, c.u(3))));
    }
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    Font(p, c, 20);
    const qreal lw = p.fontMetrics().horizontalAdvance(label), kw = key.isEmpty() ? 0 : c.u(30);
    qreal x = r.center().x() - (lw + kw) / 2;
    if (!key.isEmpty())
    {
        const QRectF k(x, r.center().y() - c.u(10), c.u(22), c.u(20));
        QPainterPath kp;
        kp.addRoundedRect(k, c.u(6), c.u(6));
        p.fillPath(kp, QColor(0, 0, 0, 90));
        Font(p, c, 12);
        Text(p, k, Qt::AlignCenter, key, primary ? t.onAccent : t.textDim);
        Font(p, c, 20);
        x += kw;
    }
    Text(p, QRectF(x, r.top(), lw + c.u(4), r.height()), Qt::AlignLeft | Qt::AlignVCenter, label, primary ? t.onAccent : t.text);
    p.restore();
}
}  // namespace

// ---- today's look (MenuRouteDexPaint.cpp) ----------------------------------------
void MenuRouteDex::paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    const Theme& t = h.theme();
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Dim(p, c);
    Hits H;
    // the page: one panel inset 20 (desk: 984 x 536 units, centred; a phone: the area's width)
    const qreal pw = c.phone ? c.safe.width() : c.u(984), ph = c.u(536 + c.extraH());   // (a phone: the safe rect, clear of the cutout and corners)
    ex = c.extraH();   // (a taller area: the panel and its map / lists grow, the strip stays on the bottom)
    H.panel = QRectF(c.area.center().x() - pw / 2, c.area.center().y() - ph / 2, pw, ph);
    MenuStyle::Panel(p, c, H.panel, t);
    if (!built || spots.empty())
    {
        Font(p, c, 16);
        Text(p, H.panel, Qt::AlignCenter, dexData ? "Reading the map…" : "No route data (battle_data.tsv).", t.textDim);
        closeButton(p, c, t, H);
        if (keep) hits = H;
        return;
    }
    placeCursor();
    if (level == LvMap) paintMap(p, c, t, H);
    else paintArea(p, c, t, H);
    if (keep) hits = H;
}

// ---- drawing: shared bits ------------------------------------------------------------------------
QRectF MenuRouteDex::At(const Hits& H, const Canvas& c, qreal x, qreal y, qreal w, qreal h)
{
    return QRectF(H.panel.left() + c.u(x), H.panel.top() + c.u(y), c.u(w), c.u(h));
}

// from the panel's right edge
QRectF MenuRouteDex::AtR(const Hits& H, const Canvas& c, qreal right, qreal y, qreal w, qreal h)
{
    return QRectF(H.panel.right() - c.u(right + w), H.panel.top() + c.u(y), c.u(w), c.u(h));
}

// a Pokemon's small picture in a round badge ("?" when it hasn't been seen)
void MenuRouteDex::monBadge(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int sp, int status)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(0, 0, 0, 50));
    p.setPen(QPen(status ? Mix(t.frame, t.textDim, 0.25) : t.frame, std::max<qreal>(1, c.u(2)), status ? Qt::SolidLine : Qt::DotLine));
    p.drawEllipse(r);
    if (status) MenuIcons::Draw(p, r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), GameData::MonIcon(sp));
    else { Font(p, c, 12); Text(p, r, Qt::AlignCenter, "?", t.textDim); }
    p.restore();
}

void MenuRouteDex::closeButton(QPainter& p, const Canvas& c, const Theme& t, Hits& H)
{
    if (c.phone)
    {
        H.close = AtR(H, c, 20, 16, 56, 56);
        MenuStyle::Flat(p, c, H.close, c.u(14), t);
        p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
        const QRectF x = H.close.adjusted(H.close.width() * 0.34, H.close.height() * 0.34, -H.close.width() * 0.34, -H.close.height() * 0.34);
        p.drawLine(x.topLeft(), x.bottomRight());
        p.drawLine(x.topRight(), x.bottomLeft());
        return;
    }
    H.close = AtR(H, c, 24, 468 + ex, 120, 48);
    keyButton(p, c, t, H.close, "B", level == LvArea ? "Map" : "Close", false);
}

void MenuRouteDex::header(QPainter& p, const Canvas& c, const Theme& t, const Hits& H, const QString& title, const QString& right)
{
    const qreal top = c.phone ? 28 : 24, left = c.phone ? 28 : 24;
    Font(p, c, 26);
    const QRectF tr = At(H, c, left, top, 600, 30);
    Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, title, MenuStyle::OwnPalette() != 0 ? t.title : t.accent(AccentPokedex));   // (a colour direction: its row's)
    const qreal tw = p.fontMetrics().horizontalAdvance(title);
    chip(p, c, t, QPointF(tr.left() + tw + c.u(12), tr.center().y() - c.u(9)), SeasonNames[seasonNow & 3], Blue);
    Font(p, c, 16);
    Text(p, AtR(H, c, c.phone ? 100 : 24, top, 520, 30), Qt::AlignRight | Qt::AlignVCenter, right, t.textDim);
}

void MenuRouteDex::kv(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& k, const QString& v, const QColor& vc)
{
    Font(p, c, 16);
    Text(p, r, Qt::AlignLeft | Qt::AlignVCenter, k, t.textDim);
    Text(p, r, Qt::AlignRight | Qt::AlignVCenter, p.fontMetrics().elidedText(v, Qt::ElideRight, int(r.width() * 0.72)), vc.isValid() ? vc : t.text);
}

// the trainers' dots (at most 12 drawn) + "n / m trainers", right-aligned in r
// (`room`: more trainers than this = the count alone, where the row is short)
void MenuRouteDex::pips(QPainter& p, const Canvas& c, const QRectF& r, int beaten, int total, bool centre, int room)
{
    Font(p, c, 16);
    const QString label = QString("%1 / %2 trainers").arg(beaten).arg(total);
    const int dots = total > room ? 0 : std::min(total, 12);
    const qreal d = c.u(12), gap = c.u(5), lw = p.fontMetrics().horizontalAdvance(label), w = dots * (d + gap) + c.u(4) + lw;
    qreal x = centre ? r.center().x() - w / 2 : r.right() - w;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < dots; i++)
    {
        const bool done = i < (total > 12 ? beaten * 12 / std::max(1, total) : beaten);
        p.setPen(QPen(Amber, std::max<qreal>(1, c.u(2))));
        p.setBrush(done ? QBrush(Amber) : QBrush(Qt::NoBrush));
        p.drawEllipse(QRectF(x, r.center().y() - d / 2, d, d));
        x += d + gap;
    }
    p.restore();
    Text(p, QRectF(x + c.u(4), r.top(), lw + c.u(4), r.height()), Qt::AlignLeft | Qt::AlignVCenter, label, Amber);
}

// odds: four chips in the rarities' colours (plain = the rest, not shown); `compact` = the
// percent alone (the colour names the rarity: the map's side panel)
qreal MenuRouteDex::rarityChips(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const double* odds, bool compact)
{
    qreal x = r.left(), y = r.top();
    for (int k = 1; k < 5; k++)
    {
        if (odds[k] <= 0) continue;
        const QString label = compact ? QString("%1 %").arg(odds[k], 0, 'g', 3) : QString("%1 %2 %").arg(AffixScreens::TierName(k)).arg(odds[k], 0, 'g', 3);
        Font(p, c, 12);
        const qreal w = p.fontMetrics().horizontalAdvance(label.toUpper()) + c.u(16 + 12);
        if (x + w > r.right() + 1 && x > r.left()) { x = r.left(); y += c.u(24); }
        x += chip(p, c, t, QPointF(x, y), label, AffixScreens::TierColor(k)) + c.u(6);
    }
    return y + c.u(20) - r.top();   // (the height used)
}

// a label over a row of odds chips (rarityChips; the height used)
qreal MenuRouteDex::oddsRow(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, const double* odds, bool compact)
{
    Font(p, c, 12);
    Text(p, QRectF(r.left(), r.top(), r.width(), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter, label.toUpper(), t.textDim);
    return c.u(18) + rarityChips(p, c, t, QRectF(r.left(), r.top() + c.u(18), r.width(), c.u(44)), odds, compact) + c.u(6);
}

// ---- drawing: the map ------------------------------------------------------------------------------
void MenuRouteDex::paintMap(QPainter& p, const Canvas& c, const Theme& t, Hits& H)
{
    int visited = 0, kinds = 0, caught = 0;
    std::set<int> all;
    for (const Spot& s : spots)
    {
        if (s.name.empty() || !s.visited) continue;
        visited++;
        if (s.hasWild) for (int sp : s.area.kinds) all.insert(sp);
    }
    for (int sp : all) { kinds++; if (statusOf(sp) == 2) caught++; }
    header(p, c, t, H, "Route Pokédex", QString("%1 place%2 seen · Caught %3 / %4").arg(visited).arg(visited == 1 ? "" : "s").arg(caught).arg(kinds));

    const qreal sideW = c.phone ? 430 : 372;
    const QRectF box = c.phone ? QRectF(H.panel.left() + c.u(24), H.panel.top() + c.u(88), H.panel.width() - c.u(24 + 16 + sideW + 22), c.u(428 + ex))
                               : At(H, c, 24, 68, 548, 388 + ex);
    const QRectF side = c.phone ? AtR(H, c, 22, 88, sideW, 428 + ex) : AtR(H, c, 24, 68, sideW, 388 + ex);
    card(p, c, t, box, 14, true);
    H.map = box.adjusted(c.u(6), c.u(6), -c.u(6), -c.u(6));
    H.reach = c.u(c.phone ? 26 : 14);
    if (!map.ok())
    {
        Font(p, c, 16);
        Text(p, box, Qt::AlignCenter, "The map isn't in this ROM.", t.textDim);
    }
    else
    {
        UnovaMap::Colours col;
        col.sea = t.edge;
        col.land = t.surfaceRaised;
        col.coast = t.frame;
        col.dim = Mix(t.frame, t.surfaceHigh, 0.35);
        col.dimEdge = Mix(t.frame, t.textDim, 0.35);
        col.lit = MenuStyle::White;
        col.litEdge = t.edge;
        col.dungeon = Green;
        col.you = t.you; col.youLight = t.youLight; col.youDark = t.youDark;
        // the fog over what hasn't been reached: the land kept as dim terrain, the coast faint
        col.fog = Mix(col.land, col.sea, 0.62);
        col.fogCoast = Mix(col.coast, col.sea, 0.6);
        col.fogSea = Mix(col.sea, QColor(0, 0, 0), 0.3);
        UnovaMap::View view;
        view.closeUp = zoom;
        view.focus = viewFocus;
        view.area = map.reachedArea(marks());   // (starts zoomed on the places reached)
        view.fog = true;
        view.texture = mapTexture;
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(H.map, c.u(9), c.u(9));
        p.setClipPath(clip);
        map.paint(p, H.map, view, marks(), col);
        // the cursor: the travelling ring round the place (and its name beside it on a phone)
        const QPointF at = map.placePoint(cursor);
        const qreal r = std::max<qreal>(c.u(c.phone ? 20 : 15), map.scale() * 7.5);
        QPainterPath ring;
        ring.addRoundedRect(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r), r * 0.45, r * 0.45);
        MenuStyle::DrawSelection(p, ring, std::max<qreal>(1.5, c.u(4)), t, true);
        p.restore();
    }
    // the map's own buttons: whole region / close-up, back to where you are
    H.zoom = QRectF(box.right() - c.u(c.phone ? 62 : 46), box.top() + c.u(10), c.u(c.phone ? 52 : 36), c.u(c.phone ? 52 : 36));
    MenuStyle::Flat(p, c, H.zoom, c.u(10), t);
    Font(p, c, c.phone ? 26 : 20);
    Text(p, H.zoom, Qt::AlignCenter, zoom ? "−" : "+", t.text);
    // the legend
    if (!c.phone)
    {
        Font(p, c, 12);
        qreal x = box.left() + c.u(14);
        const qreal y = box.bottom() - c.u(24);
        auto item = [&](const QColor& col, int shape, const QString& label) {
            const QRectF d(x, y + c.u(3), c.u(10), c.u(10));
            if (shape == 2) DungeonKey(p, d.center(), c.u(5), t.edge);
            else
            {
                p.setPen(Qt::NoPen);
                p.setBrush(col);
                if (shape == 1) p.drawEllipse(d); else p.drawRect(d);
            }
            const qreal w = p.fontMetrics().horizontalAdvance(label);
            Text(p, QRectF(x + c.u(15), y, w + c.u(4), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter, label, t.textDim);
            x += c.u(15) + w + c.u(14);
        };
        QPainterPath back;
        back.addRoundedRect(QRectF(box.left() + c.u(8), y - c.u(4), c.u(376), c.u(24)), c.u(8), c.u(8));
        p.fillPath(back, QColor(0, 0, 0, 110));
        item(t.you, 1, "You are here");
        item(MenuStyle::White, 0, "Seen");
        item(Green, 2, "Dungeon");
        item(t.you, 1, "New Pokémon");
    }

    // the place under the cursor
    card(p, c, t, side);
    const Spot* s = spot();
    const qreal pad = c.u(16);
    const QRectF in = side.adjusted(pad, pad, -pad, -pad);
    qreal y = in.top();
    if (s)
    {
        const UnovaMap::Place& pl = map.places()[cursor];
        Font(p, c, 20);
        Text(p, QRectF(in.left(), y, in.width(), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, QString::fromStdString(s->name), MenuStyle::White);
        y += c.u(32);
        qreal x = in.left();
        x += chip(p, c, t, QPointF(x, y), kindName(*s, pl), t.textDim) + c.u(6);
        if (s->here) x += chip(p, c, t, QPointF(x, y), "You are here", t.youText) + c.u(6);
        else if (s->visited) x += chip(p, c, t, QPointF(x, y), "Seen", Green) + c.u(6);
        else x += chip(p, c, t, QPointF(x, y), "Not yet", t.textDim) + c.u(6);
        if (s->visited && s->hasWild && s->area.fresh > 0) chip(p, c, t, QPointF(x, y), QString("%1 new").arg(s->area.fresh), t.youText);
        y += c.u(34);
        const qreal rowH = c.u(c.phone ? 30 : 26);
        if (!s->visited)
        {
            Font(p, c, 16);
            Text(p, QRectF(in.left(), y, in.width(), c.u(60)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                 "You haven't been there yet. Its Pokémon show once you have.", t.textDim);
        }
        else if (!s->hasWild)
        {
            Font(p, c, 16);
            Text(p, QRectF(in.left(), y, in.width(), c.u(40)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, "No wild Pokémon live here.", t.textDim);
        }
        else
        {
            const Area& a = s->area;
            kv(p, c, t, QRectF(in.left(), y, in.width(), rowH), "Caught", QString("%1 / %2").arg(a.caught).arg(a.kinds.size()));
            y += rowH;
            bar(p, c, t, QRectF(in.left(), y, in.width(), c.u(6)), a.kinds.empty() ? 0 : qreal(a.caught) / a.kinds.size(), t.you);
            y += c.u(16);
            for (int g = 0; g < GroupCount; g++)
            {
                if (a.groups[g].empty()) continue;
                const QRectF row(in.left(), y, in.width(), rowH);
                if (shownLockedGroup(a, g))
                {
                    Font(p, c, 16);
                    Text(p, row, Qt::AlignLeft | Qt::AlignVCenter, groupName(*s, g), t.textDim);
                    pips(p, c, row, a.beaten, a.trainers, false, 6);
                }
                else
                {
                    const RouteDexTier::GroupSum sum = RouteDexTier::Sum(a.groups[g]);
                    kv(p, c, t, row, groupName(*s, g), QString("%1 kind%2 · Lv %3").arg(sum.kinds.size()).arg(sum.kinds.size() == 1 ? "" : "s").arg(sum.levels()));
                }
                y += rowH;
            }
            if (s->wild.known)
            {
                // the odds at the party's tier; a dungeon also its strong ones' (1 in 3 of its
                // encounters and every shaking grass / dust cloud)
                y += c.u(4);
                y += oddsRow(p, c, t, QRectF(in.left(), y, in.width(), 0), RouteDexTier::OddsLabel("Odds", tierNow), s->wild.odds, true);
                if (s->dungeon)
                    y += oddsRow(p, c, t, QRectF(in.left(), y, in.width(), 0),
                                 QString("Strong ones · %1 · all %2").arg(s->wild.strongOf > 0 ? QString("%1 in %2").arg(s->wild.strongTimes).arg(s->wild.strongOf) : QString("some"),
                                                                           s->cave ? "dust clouds" : "shaking grass"), s->wild.strong, true);
            }
            // its Pokemon as small pictures with their marks (as many rows as fit)
            y += c.u(8);
            const qreal cell = c.u(c.phone ? 44 : 40), gap = c.u(8), bottom = in.bottom() - c.u(c.phone ? 64 : 56);
            const int cols = std::max(1, int((in.width() + gap) / (cell + gap)));
            const int rows = std::max(0, int((bottom - y + gap) / (cell + gap)));
            const int room = cols * rows, n = int(a.kinds.size());
            for (int i = 0; i < n && i < room; i++)
            {
                const QRectF r(in.left() + (i % cols) * (cell + gap), y + (i / cols) * (cell + gap), cell, cell);
                if (i == room - 1 && n > room)
                {
                    Font(p, c, 16);
                    Text(p, r, Qt::AlignCenter, QString("+%1").arg(n - room + 1), t.textDim);
                    break;
                }
                const int st = statusOf(a.kinds[i]);
                monBadge(p, c, t, r, a.kinds[i], st);
                if (st) mark(p, c, t, QPointF(r.right() - c.u(4), r.bottom() - c.u(4)), st, 12);
            }
        }
        // the way in
        if (s->visited && s->hasWild)
        {
            H.open = QRectF(in.left(), in.bottom() - c.u(c.phone ? 52 : 44), in.width(), c.u(c.phone ? 52 : 44));
            keyButton(p, c, t, H.open, c.phone ? "" : "A", "See its Pokémon", true);
        }
    }
    if (!c.phone)
    {
        QString text = message;
        if (text.isEmpty())
        {
            const QString hereName = here >= 0 ? QString::fromStdString(spots[here].name) : QString();
            text = hereName.isEmpty() ? "Pick a place to see what lives there."
                                      : QString("You are %1 %2. Pick a place to see what lives there.").arg(hereName.startsWith("Route") ? "on" : "in", hereName);
        }
        p.save();
        p.setOpacity(0.92);
        MenuStyle::Strip(p, c, At(H, c, 24, 468 + ex, 548, 48), t, text);
        p.restore();
        Font(p, c, 12);
        Text(p, AtR(H, c, 160, 468 + ex, 260, 48), Qt::AlignRight | Qt::AlignVCenter, "A open · L/R zoom · Y you · B close", t.textDim);
    }
    else if (!message.isEmpty())
    {
        Font(p, c, 12);
        Text(p, QRectF(box.left() + c.u(14), box.bottom() - c.u(26), box.width() - c.u(28), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, message, t.textDim);
    }
    closeButton(p, c, t, H);
}

// ---- drawing: an area's panel ------------------------------------------------------------------------
void MenuRouteDex::paintArea(QPainter& p, const Canvas& c, const Theme& t, Hits& H)
{
    const Spot* s = spot();
    if (!s || !s->hasWild) { level = LvMap; paintMap(p, c, t, H); return; }
    const Area& a = s->area;
    if (a.groups[group].empty()) { const std::vector<int> lit = litGroups(a); group = lit.empty() ? 0 : lit[0]; }
    header(p, c, t, H, QString::fromStdString(s->name),
           c.phone ? QString("Caught %1 / %2").arg(a.caught).arg(a.kinds.size())
                   : QString("Caught %1 / %2 · Seen %3 / %2").arg(a.caught).arg(a.kinds.size()).arg(a.seen));

    // the way back to the map, and what kind of place this is
    const qreal rowTop = c.phone ? 88 : 68, rowH = c.phone ? 52 : 40;
    H.back = At(H, c, 24, rowTop, c.phone ? 120 : 104, rowH);
    MenuStyle::Flat(p, c, H.back, c.u(10), t);
    Font(p, c, 16);
    Text(p, H.back, Qt::AlignCenter, "◀ Map", t.text);
    if (!c.phone)
    {
        qreal x = H.back.right() + c.u(14);
        const qreal y = H.back.center().y() - c.u(10);
        x += chip(p, c, t, QPointF(x, y), kindName(*s, map.places()[cursor]), t.textDim) + c.u(6);
        if (s->here) x += chip(p, c, t, QPointF(x, y), "You are here", t.youText) + c.u(6);
        if (a.fresh > 0) x += chip(p, c, t, QPointF(x, y), QString("%1 new").arg(a.fresh), t.youText) + c.u(6);
        if (s->wild.known)
        {
            // "Odds · Gifted party" and the group's row (a dungeon's patches: the strong row)
            Font(p, c, 12);
            const QString label = RouteDexTier::OddsLabel("Odds", tierNow);
            const qreal lw = p.fontMetrics().horizontalAdvance(label) + c.u(10);
            Text(p, QRectF(x + c.u(8), y, lw, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, label, t.textDim);
            rarityChips(p, c, t, QRectF(x + c.u(8) + lw, y, H.panel.right() - x - lw - c.u(36), c.u(20)), s->wild.oddsFor(group == GShaking));
        }
    }

    // the methods: a rail down the left (a phone: pills in the back button's row)
    for (int g = 0; g < GroupCount; g++)
    {
        static const qreal pillX[GroupCount] = {160, 322, 534, 676}, pillW[GroupCount] = {150, 200, 130, 130};
        const QRectF r = c.phone ? At(H, c, pillX[g], rowTop, pillW[g], 52) : At(H, c, 24, 128 + 64 * g, 180, 52);
        const bool lit = !a.groups[g].empty(), sel = g == group;
        if (lit) H.rail.push_back({g, r});
        QPainterPath path;
        path.addRoundedRect(r, c.u(14), c.u(14));
        if (sel)
        {
            p.fillPath(path, MenuStyle::SelectionFill(r, t));
            MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
        }
        else card(p, c, t, r);
        Font(p, c, c.phone ? 16 : 16);
        Text(p, r.adjusted(c.u(14), 0, -c.u(30), 0), Qt::AlignLeft | Qt::AlignVCenter, groupName(*s, g), lit ? t.text : t.textDim);
        Font(p, c, 12);
        Text(p, r.adjusted(0, 0, -c.u(14), 0), Qt::AlignRight | Qt::AlignVCenter,
             !lit ? QString("–") : shownLockedGroup(a, g) ? QString("?") : QString::number(a.groups[g].size()), sel ? t.text : t.textDim);
        if (sel && railFocus && showFocus && !c.phone) MenuStyle::Focus(p, c, r, c.u(14), t);
    }

    const std::vector<Card>& cards = a.groups[group];
    const bool locked = shownLocked(a);
    QString strip;
    if (locked)
    {
        // the shaking grass / dust clouds before the place's trainers are beaten
        const QRectF r = c.phone ? QRectF(H.panel.left() + c.u(24), H.panel.top() + c.u(156), H.panel.width() - c.u(48), c.u(360 + ex)) : At(H, c, 222, 128, 738, 330 + ex);
        p.save();
        QPainterPath path;
        path.addRoundedRect(r, c.u(14), c.u(14));
        p.fillPath(path, t.surfaceBand);
        p.setClipPath(path);
        p.setPen(QPen(QColor(255, 255, 255, 7), c.u(7)));
        for (qreal x = r.left() - r.height(); x < r.right(); x += c.u(20)) p.drawLine(QPointF(x, r.bottom()), QPointF(x + r.height(), r.top()));
        p.setClipping(false);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2)), Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.restore();
        qreal y = r.top() + c.u(78);
        Font(p, c, 32);
        Text(p, QRectF(r.left(), y, r.width(), c.u(40)), Qt::AlignCenter, "? ? ?", MenuStyle::White);
        y += c.u(58);
        Font(p, c, 16);
        Text(p, QRectF(r.left(), y, r.width(), c.u(22)), Qt::AlignCenter, s->cave ? "Something stirs in the dust here." : "Something rustles in the grass here.", t.text);
        y += c.u(30);
        const QString nm = QString::fromStdString(s->name);
        Text(p, QRectF(r.left(), y, r.width(), c.u(22)), Qt::AlignCenter,
             QString("Beat every trainer %1 %2 to see what it is.").arg(nm.startsWith("Route") ? "on" : "in", nm), t.textDim);
        y += c.u(42);
        pips(p, c, QRectF(r.left(), y, r.width(), c.u(22)), a.beaten, a.trainers, true);
        if (s->dungeon)
        {
            y += c.u(40);
            Font(p, c, 12);
            Text(p, QRectF(r.left(), y, r.width(), c.u(18)), Qt::AlignCenter, "Whatever it is, it is never ordinary here:", t.textDim);
            // (centred: the chips' width is measured first)
            y += c.u(22);
            rarityChips(p, c, t, QRectF(r.center().x() - c.u(190), y, c.u(400), c.u(20)), s->wild.strong);
        }
        strip = s->cave ? "Dust clouds puff up as you walk through the cave." : "Shaking grass shows up as you walk through tall grass.";
        H.list = QRectF();
        spriteShown = false;
    }
    else
    {
        // the cards (desk: a grid of 3; a phone: rows) and the card in focus at the right
        const QRectF list = c.phone ? QRectF(H.panel.left() + c.u(20), H.panel.top() + c.u(156), c.u(700), c.u(364 + ex)) : At(H, c, 222, 124, 514, 338 + ex);
        const int cols = c.phone ? 1 : 3;
        const qreal cw = c.phone ? c.u(692) : c.u(156), chh = c.phone ? c.u(64) : c.u(100), gx = c.u(c.phone ? 0 : 21), gy = c.u(c.phone ? 8 : 15),
                    inset = c.u(4);
        lastCols = cols;
        H.list = list;
        H.rowStep = chh + gy;
        const int rowsN = (int(cards.size()) + cols - 1) / cols;
        sc.layout(H.rowStep, std::max(1, int((list.height() - 2 * inset + gy) / H.rowStep)), rowsN);
        sc.step();
        H.maxScroll = sc.maxTop() * H.rowStep;
        const qreal scrollPx = sc.top() * H.rowStep + sc.offsetPx();
        cardFocus = std::clamp(cardFocus, 0, std::max(0, int(cards.size()) - 1));
        int maxChance = 1;
        for (const Card& cd : cards) maxChance = std::max(maxChance, cd.chance);
        p.save();
        p.setClipRect(list.adjusted(-c.u(10), 0, c.u(10), 0));
        for (int i = 0; i < int(cards.size()); i++)
        {
            const QRectF r(list.left() + inset + (i % cols) * (cw + gx), list.top() + inset + (i / cols) * H.rowStep - scrollPx, cw, chh);
            if (r.bottom() < list.top() - c.u(12) || r.top() > list.bottom() + c.u(12)) continue;
            H.cards.push_back({i, r.intersected(list)});
            paintCard(p, c, t, r, cards[i], *s, i == cardFocus, maxChance);
        }
        p.restore();
        if (H.maxScroll > 0)   // more above / below
        {
            const QRectF track(list.right() + c.u(c.phone ? 4 : 2), list.top() + inset, c.u(4), list.height() - 2 * inset);
            H.bar = track.adjusted(-c.u(10), 0, c.u(10), 0);   // (grab it: wider than it's drawn)
            QPainterPath tp, th;
            tp.addRoundedRect(track, c.u(2), c.u(2));
            th.addRoundedRect(sc.thumb(track, c.u(14)), c.u(2), c.u(2));
            p.fillPath(tp, t.edge);
            p.fillPath(th, t.frame);
        }
        const QRectF detail = c.phone ? QRectF(H.panel.left() + c.u(740), H.panel.top() + c.u(160), H.panel.right() - c.u(22) - (H.panel.left() + c.u(740)), c.u(356 + ex))
                                      : At(H, c, 748, 128, 212, 330 + ex);
        paintDetail(p, c, t, detail, cards.empty() ? nullptr : &cards[cardFocus], *s);
        const RouteDexTier::GroupSum sum = RouteDexTier::Sum(cards);
        int missing = 0;
        for (int sp : sum.kinds) if (statusOf(sp) != 2) missing++;
        static const char* where[GroupCount] = {"in the grass", "in the shaking grass", "on the water", "on the line"};
        strip = QString("%1 kind%2 %3 · Lv %4 · %5").arg(sum.kinds.size()).arg(sum.kinds.size() == 1 ? "" : "s")
                    .arg(s->cave && group == GGrass ? "on the cave floor" : s->cave && group == GShaking ? "in the dust clouds" : where[group])
                    .arg(sum.levels())
                    .arg(missing ? QString("%1 not caught yet").arg(missing) : QString("all caught"));
        // a dungeon's strong ones (the levels the cards can't show: the party's strongest + the step)
        if (s->dungeon && group != GShaking && s->wild.strongOf > 0)
            strip += QString(" · %1: your best Lv + %2").arg(s->wild.strongWords()).arg(s->wild.strongStep);
    }
    if (!c.phone)
    {
        p.save();
        MenuStyle::Strip(p, c, At(H, c, 24, 468 + ex, 560, 48), t, strip);
        p.restore();
        Font(p, c, 12);
        Text(p, AtR(H, c, 160, 468 + ex, 240, 48), Qt::AlignRight | Qt::AlignVCenter, "L/R method · B map", t.textDim);
    }
    closeButton(p, c, t, H);
}

void MenuRouteDex::paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Card& cd, const Spot& s, bool focus, int maxChance)
{
    const RouteDexTier::CardFace f = faceOf(cd, s, t);
    QPainterPath path;
    path.addRoundedRect(r, c.u(14), c.u(14));
    if (focus && !railFocus)
    {
        p.fillPath(path, MenuStyle::SelectionFill(r, t));
        MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
    }
    else card(p, c, t, r);
    const QColor nameColour = f.nameColour(t.text, t.textDim);
    if (c.phone)
    {
        monBadge(p, c, t, QRectF(r.left() + c.u(10), r.top() + c.u(10), c.u(44), c.u(44)), cd.species, f.status);
        Font(p, c, 20);
        Text(p, QRectF(r.left() + c.u(68), r.top() + c.u(8), c.u(240), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, f.name, nameColour);
        Font(p, c, 12);
        Text(p, QRectF(r.left() + c.u(68), r.top() + c.u(36), c.u(120), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, f.levels, t.textDim);
        qreal x = r.left() + c.u(150);
        if (!f.chip.isEmpty()) x += chip(p, c, t, QPointF(x, r.top() + c.u(36)), f.chip, f.chipColour) + c.u(6);
        if (f.isNew) chip(p, c, t, QPointF(x, r.top() + c.u(36)), "New", t.youText);
        if (f.known) mark(p, c, t, QPointF(r.left() + c.u(346), r.center().y()), f.status, 16);
        Font(p, c, 16);
        Text(p, QRectF(r.right() - c.u(216), r.top() + c.u(8), c.u(200), c.u(24)), Qt::AlignRight | Qt::AlignVCenter, QString("%1 %").arg(cd.chance), t.text);
        bar(p, c, t, QRectF(r.right() - c.u(216), r.top() + c.u(40), c.u(200), c.u(6)), qreal(cd.chance) / maxChance, Green);
        return;
    }
    monBadge(p, c, t, QRectF(r.left() + c.u(10), r.top() + c.u(9), c.u(44), c.u(44)), cd.species, f.status);
    Font(p, c, 16);
    Text(p, QRectF(r.left() + c.u(62), r.top() + c.u(10), r.width() - c.u(68), c.u(22)), Qt::AlignLeft | Qt::AlignVCenter,
         p.fontMetrics().elidedText(f.title, Qt::ElideRight, int(r.width() - c.u(68))), nameColour);
    Font(p, c, 12);
    Text(p, QRectF(r.left() + c.u(62), r.top() + c.u(33), r.width() - c.u(68), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter, f.levelsLine, t.textDim);
    if (f.known) mark(p, c, t, QPointF(r.left() + c.u(20), r.bottom() - c.u(30)), f.status);
    if (!f.chip.isEmpty()) chip(p, c, t, QPointF(r.left() + c.u(34), r.bottom() - c.u(40)), f.chip, f.chipColour);
    Font(p, c, 12);
    Text(p, QRectF(r.right() - c.u(72), r.bottom() - c.u(40), c.u(60), c.u(18)), Qt::AlignRight | Qt::AlignVCenter, QString("%1 %").arg(cd.chance), t.text);
    bar(p, c, t, QRectF(r.left() + c.u(12), r.bottom() - c.u(17), r.width() - c.u(24), c.u(6)), qreal(cd.chance) / maxChance, Green);
    if (f.isNew)
    {
        // the NEW tag on the card's top edge, in the player's colour
        Font(p, c, 12);
        const QRectF tag(r.right() - c.u(46), r.top() - c.u(8), c.u(38), c.u(18));
        QPainterPath tp;
        tp.addRoundedRect(tag, c.u(8), c.u(8));
        p.fillPath(tp, t.you);
        Text(p, tag, Qt::AlignCenter, "NEW", t.edge);
    }
}

void MenuRouteDex::paintDetail(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Card* cd, const Spot& s)
{
    card(p, c, t, r);
    spriteShown = false;
    if (!cd) return;
    const RouteDexTier::CardFace f = faceOf(*cd, s, t);
    const int st = f.status;
    const qreal pad = c.u(c.phone ? 18 : 14);
    const qreal art = c.u(c.phone ? 96 : 88);
    const QRectF pic = c.phone ? QRectF(r.left() + pad, r.top() + pad, art, art) : QRectF(r.center().x() - art / 2, r.top() + pad, art, art);
    p.save();
    p.setBrush(QColor(0, 0, 0, 50));
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2)), st ? Qt::SolidLine : Qt::DotLine));
    p.drawEllipse(pic);
    p.restore();
    if (st) paintSprite(p, pic.adjusted(-c.u(2), -c.u(6), c.u(2), c.u(2)), cd->species);
    else { Font(p, c, 26); Text(p, pic, Qt::AlignCenter, "?", t.textDim); }
    // name and types (a Pokemon not seen yet keeps its types to itself)
    const QRectF nameBox = c.phone ? QRectF(pic.right() + c.u(20), r.top() + c.u(26), r.right() - pic.right() - c.u(30), c.u(32))
                                   : QRectF(r.left() + pad, pic.bottom() + c.u(6), r.width() - 2 * pad, c.u(26));
    Font(p, c, c.phone ? 26 : 20);
    Text(p, nameBox, (c.phone ? Qt::AlignLeft : Qt::AlignHCenter) | Qt::AlignVCenter, f.name, f.nameColour(MenuStyle::White, t.textDim));
    const QRectF typeBox = c.phone ? QRectF(nameBox.left(), nameBox.bottom() + c.u(6), nameBox.width(), c.u(32))
                                   : QRectF(r.left() + pad, nameBox.bottom() + c.u(2), r.width() - 2 * pad, c.u(32));
    DuoSpeciesFacts ty;
    if (st && duo_data_species(u16(cd->species), &ty))
    {
        const bool two = ty.types[0] != ty.types[1];
        const qreal iw = c.u(66), gap = c.u(6), total = two ? 2 * iw + gap : iw;   // (the game's 32 x 16 icons, twice their size at k = 1)
        qreal x = c.phone ? typeBox.left() : typeBox.center().x() - total / 2;
        MenuIcons::Draw(p, QRectF(x, typeBox.top(), iw, typeBox.height()), GameData::TypeIcon(ty.types[0]));
        if (two) MenuIcons::Draw(p, QRectF(x + iw + gap, typeBox.top(), iw, typeBox.height()), GameData::TypeIcon(ty.types[1]));
    }
    else { Font(p, c, 12); Text(p, typeBox, (c.phone ? Qt::AlignLeft : Qt::AlignHCenter) | Qt::AlignVCenter, "? ? ?", t.textDim); }

    qreal y = c.phone ? pic.bottom() + c.u(22) : typeBox.bottom() + c.u(6);
    const qreal rowH = c.u(c.phone ? 34 : 24);
    const QRectF in(r.left() + pad, y, r.width() - 2 * pad, rowH);
    QString method = groupName(s, GroupOf[cd->method]);
    if (*MethodChip[cd->method]) method = QString(MethodChip[cd->method]).left(1).toUpper() + QString(MethodChip[cd->method]).mid(1);
    kv(p, c, t, in.translated(0, 0), "Here", QString("%1 %2 %").arg(method).arg(cd->chance));
    kv(p, c, t, in.translated(0, rowH), "Levels", f.levelsWords);
    if (!f.known)
    {
        // a tier-only species the party's tier doesn't reach yet (Q7): what it waits for
        kv(p, c, t, in.translated(0, 2 * rowH), "Comes with", f.onlyWith, f.tierColour);
        kv(p, c, t, in.translated(0, 3 * rowH), "Your party", tierNow.tier > 0 ? tierNow.word : QString("no tier yet"), tierNow.tier > 0 ? AffixScreens::TierColor(tierNow.tier) : t.textDim);
    }
    else
    {
        kv(p, c, t, in.translated(0, 2 * rowH), "You", st == 2 ? "Caught" : st == 1 ? "Seen" : "Not seen", st == 2 ? QColor(MenuStyle::White) : t.textDim);
        if (st == 2) mark(p, c, t, QPointF(in.right() - p.fontMetrics().horizontalAdvance("Caught") - c.u(12), in.center().y() + 2 * rowH), 2, 12);
        if (!f.onlyWith.isEmpty())   // (only here, and only from its tier on)
            kv(p, c, t, in.translated(0, 3 * rowH), "Only with", f.onlyWith, f.tierColour);
        else
        {
            QStringList also;
            auto ip = inPlaces.find(cd->species);
            if (ip != inPlaces.end()) for (const std::string& n : ip->second) if (n != s.name) also << QString::fromStdString(n);
            QString alsoText = also.isEmpty() ? QString("nowhere else yet") : also.size() <= 2 ? also.join(", ") : QString("%1 +%2").arg(also[0]).arg(also.size() - 1);
            kv(p, c, t, in.translated(0, 3 * rowH), "Also in", alsoText, also.isEmpty() ? t.textDim : QColor());
        }
    }
    // the odds what turns up rolls its rarity with, at the party's tier (a dungeon's shaking
    // grass / dust clouds: the strong row)
    if (s.wild.known)
    {
        const bool rust = s.dungeon && GroupOf[cd->method] == GShaking;
        y += 4 * rowH + c.u(4);
        const double* odds = s.wild.oddsFor(GroupOf[cd->method] == GShaking);
        if (c.phone)
            oddsRow(p, c, t, QRectF(in.left(), y, in.width(), 0),
                    rust ? (s.cave ? "Odds in a dust cloud" : "Odds in the shaking grass") : RouteDexTier::OddsLabel("Odds", tierNow), odds, false);
        else rarityChips(p, c, t, QRectF(in.left(), y, in.width(), c.u(44)), odds, true);   // (the percents alone: one row in the narrow column)
    }
}

// the Pokemon's battle sprite, its idle loop (from the ROM, as the summary card's)
const QImage* MenuRouteDex::spriteNow(int species, QRect& from)
{
    if (rom && (species != spriteSpecies || rom != spriteRom))
    {
        spriteSpecies = species;
        spriteRom = rom;
        sprites.setRom(rom, romLen);
        PokeSprite::Anim back;
        spriteOk = sprites.render(species, 0, false, false, false, spriteFront, back);
    }
    if (!rom || !spriteOk || spriteFront.frames.empty()) return nullptr;
    spriteShown = true;
    const int frame = spriteFront.frameAt(QDateTime::currentMSecsSinceEpoch() * 60 / 1000);
    const QImage& img = spriteFront.frames[std::clamp(frame, 0, int(spriteFront.frames.size()) - 1)];
    from = spriteFront.box.translated(PokeSprite::OriginX, PokeSprite::OriginY).intersected(img.rect());
    if (from.isEmpty()) from = img.rect();
    return &img;
}

void MenuRouteDex::paintSprite(QPainter& p, const QRectF& box, int species)
{
    QRect src;
    const QImage* img = spriteNow(species, src);
    if (!img)
    {
        MenuIcons::Draw(p, box, GameData::MonIcon(species));
        return;
    }
    // the loop's own box (DS pixels from the origin), at the largest whole scale that fits
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1;
    const qreal fit = std::min(box.width() * dpr / src.width(), box.height() * dpr / src.height());
    const qreal sc = (fit >= 1 ? std::floor(fit) : fit) / dpr;
    const QRectF dst(std::round((box.center().x() - src.width() * sc / 2) * dpr) / dpr, std::round((box.bottom() - src.height() * sc) * dpr) / dpr,
                     src.width() * sc, src.height() * sc);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, fit < 1);
    p.drawImage(dst, *img, src);
    p.restore();
}
}  // namespace RouteDexScreen
