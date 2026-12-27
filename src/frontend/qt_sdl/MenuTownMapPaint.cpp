/*
    Duotone: the Town Map in today's look, its layout and painting (GPL-3.0, same as melonDS; the page:
    MenuTownMapPage.h).
*/
#include "MenuTownMapPage.h"

#include <algorithm>
#include <cmath>

#include <QPainterPath>

#include "MenuIcons.h"
#include "PanelStyle.h"

namespace TownMapScreen
{
using PanelStyle::Duo::Amber;
using PanelStyle::Duo::Green;
using PanelStyle::Duo::Violet;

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

// a small round "can fly there" badge: two wings
void flyBadge(QPainter& p, QPointF at, qreal r, const QColor& fill, const QColor& edge)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(edge, std::max<qreal>(1, r * 0.28)));
    p.setBrush(fill);
    p.drawEllipse(at, r, r);
    QPainterPath w;
    w.moveTo(at.x() - r * 0.62, at.y() - r * 0.18);
    w.quadTo(at.x() - r * 0.3, at.y() - r * 0.55, at.x(), at.y() + r * 0.12);
    w.quadTo(at.x() + r * 0.3, at.y() - r * 0.55, at.x() + r * 0.62, at.y() - r * 0.18);
    p.setPen(QPen(edge, std::max<qreal>(1, r * 0.32), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(w);
    p.restore();
}
}  // namespace

// ---- today's look (MenuTownMapPaint.cpp) ----------------------------------------
void MenuTownMap::paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    const Theme& t = h.theme();
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Dim(p, c);
    Hits H;
    const qreal pw = c.phone ? c.safe.width() : c.u(984), ph = c.u(536 + c.extraH());   // (a phone: the safe rect, clear of the cutout and corners)
    ex = c.extraH();   // (a taller area: the panel and its map / lists grow, the strip stays on the bottom)
    H.panel = QRectF(c.area.center().x() - pw / 2, c.area.center().y() - ph / 2, pw, ph);
    MenuStyle::Panel(p, c, H.panel, t);
    if (!built || spots.empty() || !map.ok())
    {
        Font(p, c, 16);
        Text(p, H.panel, Qt::AlignCenter, !dexData ? "No map data (battle_data.tsv)." : built ? "The map isn't in this ROM." : "Reading the map…", t.textDim);
        closeButton(p, c, t, H);
        if (keep) hits = H;
        return;
    }
    placeCursor();
    paintPage(p, c, t, h, H);
    if (keep) hits = H;
}

// ---- drawing ---------------------------------------------------------------------------------------
QRectF MenuTownMap::At(const Hits& H, const Canvas& c, qreal x, qreal y, qreal w, qreal h)
{
    return QRectF(H.panel.left() + c.u(x), H.panel.top() + c.u(y), c.u(w), c.u(h));
}

QRectF MenuTownMap::AtR(const Hits& H, const Canvas& c, qreal right, qreal y, qreal w, qreal h)
{
    return QRectF(H.panel.right() - c.u(right + w), H.panel.top() + c.u(y), c.u(w), c.u(h));
}

void MenuTownMap::closeButton(QPainter& p, const Canvas& c, const Theme& t, Hits& H)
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
    keyButton(p, c, t, H.close, "B", "Close", false);
}

// a Pokemon's small picture in a round badge ("?" when it hasn't been seen)
void MenuTownMap::monBadge(QPainter& p, const Canvas& c, const Theme& t, MenuHost& h, const QRectF& r, int sp, int status)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(0, 0, 0, 50));
    p.setPen(QPen(status ? Mix(t.frame, t.textDim, 0.25) : t.frame, std::max<qreal>(1, c.u(2)), status ? Qt::SolidLine : Qt::DotLine));
    p.drawEllipse(r);
    if (status) MenuIcons::Draw(p, r.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), Db().monIcon(h.dataDir(), sp));
    else { Font(p, c, 12); Text(p, r, Qt::AlignCenter, "?", t.textDim); }
    if (status == 2)   // caught: a small ball
    {
        const QPointF at(r.right() - c.u(4), r.bottom() - c.u(4));
        const qreal br = c.u(5);
        QPainterPath ball, top;
        ball.addEllipse(at, br, br);
        top.addRect(QRectF(at.x() - br, at.y() - br, 2 * br, br));
        p.fillPath(ball, MenuStyle::White);
        p.fillPath(ball.intersected(top), t.accent(AccentPokedex));
        p.setPen(QPen(MenuStyle::White, std::max<qreal>(1, c.u(1.4))));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(at, br, br);
    }
    p.restore();
}

void MenuTownMap::paintPage(QPainter& p, const Canvas& c, const Theme& t, MenuHost& h, Hits& H)
{
    const bool flying = mode == TownMap::Fly;
    // the header: the title in the screen's colour, where the player is
    {
        const qreal top = c.phone ? 28 : 24, left = c.phone ? 28 : 24;
        Font(p, c, 26);
        const QString title = flying ? "Fly" : "Town Map";
        const QRectF tr = At(H, c, left, top, 400, 30);
        Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, title, Green);
        const qreal tw = p.fontMetrics().horizontalAdvance(title);
        const QString hereName = here >= 0 ? QString::fromStdString(spots[here].name) : QString();
        QString sub = flying ? "Fly to where?" : "Unova";
        if (!hereName.isEmpty()) sub += QString(" · you're %1 %2").arg(hereName.startsWith("Route") ? "on" : "in", hereName);
        Font(p, c, 16);
        Text(p, QRectF(tr.left() + tw + c.u(14), tr.top() + c.u(3), c.u(520), tr.height()), Qt::AlignLeft | Qt::AlignVCenter, sub, t.textDim);
        int been = 0;   // (no total: the places not reached stay unknown)
        for (const Spot& s : spots) if (!s.name.empty() && s.visited) been++;
        Text(p, AtR(H, c, c.phone ? 100 : 24, top, 300, 30), Qt::AlignRight | Qt::AlignVCenter, QString("Been to %1 place%2").arg(been).arg(been == 1 ? "" : "s"), t.textDim);
    }

    const qreal sideW = c.phone ? 430 : 372;
    const QRectF box = c.phone ? QRectF(H.panel.left() + c.u(24), H.panel.top() + c.u(88), H.panel.width() - c.u(24 + 16 + sideW + 22), c.u(428 + ex))
                               : At(H, c, 24, 68, 548, 388 + ex);
    const QRectF side = c.phone ? AtR(H, c, 22, 88, sideW, 428 + ex) : AtR(H, c, 24, 68, sideW, 388 + ex);
    card(p, c, t, box, 14, true);
    H.map = box.adjusted(c.u(6), c.u(6), -c.u(6), -c.u(6));
    H.reach = c.u(c.phone ? 26 : 14);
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
        // the places the player can fly to: a small winged badge at the node's corner
        const qreal sc = map.scale();
        for (size_t i = 0; i < spots.size(); i++)
        {
            if (spots[i].name.empty() || !spots[i].canFly) continue;
            const qreal off = sc * (spots[i].kind == UnovaMap::Route ? 2.4 : 4.6);
            flyBadge(p, map.placePoint(int(i)) + QPointF(off, off), std::max<qreal>(c.u(4.5), sc * 2.3), Green, t.edge);
        }
        // the cursor: the travelling ring round the place, its name under it
        const QPointF at = map.placePoint(cursor);
        const qreal r = std::max<qreal>(c.u(c.phone ? 20 : 15), sc * 7.5);
        QPainterPath ring;
        ring.addRoundedRect(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r), r * 0.45, r * 0.45);
        MenuStyle::DrawSelection(p, ring, std::max<qreal>(1.5, c.u(4)), t, true);
        if (const Spot* s = spot())
        {
            Font(p, c, 12);
            const QString n = QString::fromStdString(s->name);
            const qreal w = p.fontMetrics().horizontalAdvance(n) + c.u(14), hgt = c.u(18);
            qreal x = std::clamp(at.x() - w / 2, H.map.left() + c.u(4), std::max(H.map.left() + c.u(4), H.map.right() - w - c.u(4)));
            qreal y = at.y() + r + c.u(5);
            if (y + hgt > H.map.bottom() - c.u(30)) y = at.y() - r - c.u(5) - hgt;
            QPainterPath tag;
            tag.addRoundedRect(QRectF(x, y, w, hgt), c.u(7), c.u(7));
            p.fillPath(tag, QColor(0, 0, 0, 170));
            Text(p, QRectF(x, y, w, hgt), Qt::AlignCenter, n, MenuStyle::White);
        }
        p.restore();
    }
    // whole region / close-up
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
        QPainterPath back;
        const bool rift = std::any_of(spots.begin(), spots.end(), [](const Spot& s) { return s.rift && s.visited; });
        const QString riftLabel = "Today's Rift";
        const qreal riftWide = rift ? c.u(29) + p.fontMetrics().horizontalAdvance(riftLabel) : 0;
        back.addRoundedRect(QRectF(box.left() + c.u(8), y - c.u(4), c.u(398) + riftWide, c.u(24)), c.u(8), c.u(8));
        p.fillPath(back, QColor(0, 0, 0, 110));
        auto item = [&](const QColor& col, int shape, const QString& label) {
            const QRectF d(x, y + c.u(3), c.u(10), c.u(10));
            if (shape == 2) flyBadge(p, d.center(), c.u(5.5), col, t.edge);
            else if (shape == 3) DungeonKey(p, d.center(), c.u(5), t.edge);
            else if (shape == 4) UnovaMap::PaintTear(p, d.center(), c.u(13), col, t.edge);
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
        item(t.you, 1, "You are here");
        item(MenuStyle::White, 0, "Been there");
        item(Green, 2, "Can fly there");
        item(Green, 3, "Dungeon");
        if (rift) item(Violet, 4, riftLabel);
    }

    // the place under the cursor
    card(p, c, t, side);
    const Spot* s = spot();
    const qreal pad = c.u(16);
    const QRectF in = side.adjusted(pad, pad, -pad, -pad);
    const qreal btnH = c.u(c.phone ? 52 : 44);
    const qreal bottom = in.bottom() - btnH - c.u(10);   // (the button's row stays clear)
    qreal y = in.top();
    if (s)
    {
        Font(p, c, 20);
        Text(p, QRectF(in.left(), y, in.width(), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, QString::fromStdString(s->name), MenuStyle::White);
        y += c.u(32);
        qreal x = in.left();
        x += chip(p, c, t, QPointF(x, y), kindName(*s), t.textDim) + c.u(6);
        if (s->here) x += chip(p, c, t, QPointF(x, y), "You are here", t.youText) + c.u(6);
        else if (s->visited) x += chip(p, c, t, QPointF(x, y), "Been there", MenuStyle::White) + c.u(6);
        else x += chip(p, c, t, QPointF(x, y), "Not yet", t.textDim) + c.u(6);
        if (s->canFly) x += chip(p, c, t, QPointF(x, y), "Can fly there", Green) + c.u(6);
        if (s->rift) chip(p, c, t, QPointF(x, y), "Today's Rift", Violet);
        y += c.u(32);
        // the game's own words for the place
        if (!s->desc.isEmpty())
        {
            Font(p, c, 16);
            const QRectF dr(in.left(), y, in.width(), c.u(64));
            const QRectF used = p.boundingRect(dr, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, s->desc);
            Text(p, dr, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, s->desc, t.text);
            y += std::min(dr.height(), used.height()) + c.u(10);
        }
        // what is there (the game's list), two to a row
        if (!s->there.empty())
        {
            Font(p, c, 16);
            const qreal rowH = c.u(c.phone ? 24 : 22), colW = in.width() / 2;
            for (size_t i = 0; i < s->there.size(); i++)
            {
                const QRectF cell(in.left() + (i % 2) * colW, y + int(i / 2) * rowH, colW - c.u(6), rowH);
                p.setPen(Qt::NoPen);
                p.setBrush(Green);
                p.drawEllipse(QPointF(cell.left() + c.u(4), cell.center().y()), c.u(2.5), c.u(2.5));
                const QRectF tr = cell.adjusted(c.u(13), 0, 0, 0);
                Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(s->there[i], Qt::ElideRight, int(tr.width())), t.textDim);
            }
            y += ((s->there.size() + 1) / 2) * rowH + c.u(10);
        }
        // its wild Pokemon
        if (y + c.u(24) <= bottom)
        {
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(1))));
            p.drawLine(QPointF(in.left(), y), QPointF(in.right(), y));
            y += c.u(8);
            Font(p, c, 12);
            QFont f = p.font();
            f.setLetterSpacing(QFont::AbsoluteSpacing, c.u(1));
            p.setFont(f);
            Text(p, QRectF(in.left(), y, in.width(), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, "WILD POKÉMON", t.textDim);
            f.setLetterSpacing(QFont::AbsoluteSpacing, 0);
            p.setFont(f);
            if (s->visited && s->hasWild)
            {
                Font(p, c, 16);
                Text(p, QRectF(in.left(), y, in.width(), c.u(18)), Qt::AlignRight | Qt::AlignVCenter,
                     QString("Caught %1 / %2").arg(s->caught).arg(s->kinds.size()), t.text);
            }
            y += c.u(24);
            Font(p, c, 16);
            if (!s->visited)
                Text(p, QRectF(in.left(), y, in.width(), c.u(44)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                     "You haven't been there yet. Its Pokémon show once you have.", t.textDim);
            else if (!s->hasWild)
                Text(p, QRectF(in.left(), y, in.width(), c.u(22)), Qt::AlignLeft | Qt::AlignTop, "No wild Pokémon live here.", t.textDim);
            else
            {
                const qreal cell = c.u(c.phone ? 44 : 40), gap = c.u(8);
                const qreal lineH = s->locked ? c.u(22) : 0;
                const int cols = std::max(1, int((in.width() + gap) / (cell + gap)));
                const int rows = std::max(0, int((bottom - lineH - y + gap) / (cell + gap)));
                const int room = cols * std::min(rows, 2), n = int(s->kinds.size());
                for (int i = 0; i < n && i < room; i++)
                {
                    const QRectF r(in.left() + (i % cols) * (cell + gap), y + (i / cols) * (cell + gap), cell, cell);
                    if (i == room - 1 && n > room)
                    {
                        Font(p, c, 16);
                        Text(p, r, Qt::AlignCenter, QString("+%1").arg(n - room + 1), t.textDim);
                        break;
                    }
                    monBadge(p, c, t, h, r, s->kinds[i], statusOf(s->kinds[i]));
                }
                y += ((std::min(n, room) + cols - 1) / std::max(1, cols)) * (cell + gap);
                if (s->locked && y + c.u(18) <= bottom + c.u(4))
                {
                    Font(p, c, 12);
                    Text(p, QRectF(in.left(), y, in.width(), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
                         QString("Trainers left: %1 · shaking grass ? ? ?").arg(s->trainersLeft), Amber);
                }
            }
        }
        // the way on
        const QRectF btn(in.left(), in.bottom() - btnH, in.width(), btnH);
        if (flying)
        {
            if (s->canFly) { H.fly = btn; keyButton(p, c, t, btn, c.phone ? "" : "A", "Fly here", true); }
        }
        else if (s->visited && s->hasWild)
        {
            H.wild = btn;
            keyButton(p, c, t, btn, c.phone ? "" : "A", "Wild Pokémon here", true);
        }
    }
    if (!c.phone)
    {
        QString text = message;
        if (text.isEmpty() && s)
            text = flying ? QString("Fly to where? %1").arg(s->canFly ? QString::fromStdString(s->name) + "." : QString())
                          : QString("%1: move to another place to read about it.").arg(QString::fromStdString(s->name));
        p.save();
        p.setOpacity(0.92);
        MenuStyle::Strip(p, c, At(H, c, 24, 468 + ex, 548, 48), t, text);
        p.restore();
        Font(p, c, 12);
        Text(p, AtR(H, c, 160, 468 + ex, 260, 48), Qt::AlignRight | Qt::AlignVCenter,
             flying ? "A fly · L/R zoom · B cancel" : "A wild Pokémon · L/R zoom · Y you · B close", t.textDim);
    }
    else if (!message.isEmpty())
    {
        Font(p, c, 12);
        Text(p, QRectF(box.left() + c.u(14), box.bottom() - c.u(26), box.width() - c.u(28), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, message, t.textDim);
    }
    closeButton(p, c, t, H);
}
}  // namespace TownMapScreen
