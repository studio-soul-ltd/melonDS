/*
    Duotone: the field popups' painting (GPL-3.0, same as melonDS). See FieldPopups.h.
*/

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <QElapsedTimer>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QRadialGradient>

#include "FieldPopups.h"
#include "FieldPopupsShared.h"
#include "MenuIcons.h"
#include "MenuScreens.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace FieldPopupsShared;

namespace
{
const char* const PocketNames[5] = {"Items pocket", "Medicine pocket", "TMs & HMs", "Berries pocket", "Key Items"};

// "YES" -> "Yes" (the game's menu rows are in capitals)
QString Label(const QString& s)
{
    const QString t = s.trimmed();
    if (t.size() > 1 && t == t.toUpper() && t != t.toLower()) return t.left(1) + t.mid(1).toLower();
    return t;
}

// The canvas unit: the window is a 1024 x 576 desk canvas or a 1280 x 576 phone one (MENUS.md)
qreal Unit(QSizeF full, bool phone)
{
    return std::max<qreal>(0.1, std::min(full.width() / (phone ? 1280.0 : 1024.0), full.height() / 576.0));
}

// The menus' canvas for a popup over the map: `area` is the whole window (TextUI passes it), so it
// is also the screen, the window and the safe rect. Every field set: MenuStyle::Panel clips its
// picture to `screen` (an empty one drew no panel once the menus kept pictures, 2026-12-20: card
// 71b6kvvq, the item card's panel gone once its fade-in ended)
MenuStyle::Canvas PopupCanvas(const QRectF& area, qreal u, bool phone)
{
    MenuStyle::Canvas c;
    c.k = u;
    c.phone = phone;
    c.area = c.window = c.safe = c.screen = area;
    return c;
}

bool Phone()
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

// the free band for a popup: between the speech box at the top (if any) and the one at the bottom
void FreeBand(const QRectF& area, const std::vector<QRectF>& msgs, qreal& top, qreal& bottom, bool& msgAtTop, bool& msgAtBottom)
{
    top = area.top();
    bottom = area.bottom();
    msgAtTop = msgAtBottom = false;
    for (const QRectF& r : msgs)
    {
        if (r.center().y() < area.center().y()) { top = std::max(top, r.bottom()); msgAtTop = true; }
        else { bottom = std::min(bottom, r.top()); msgAtBottom = true; }
    }
}

void Font(QPainter& p, qreal px)
{
    QFont f = p.font();
    // (a phone: the menus' text rule, MenuStyle::FontPx: bigger, never under the minimum)
    if (Phone()) px = std::max(MenuStyle::PhoneTextMin(), px * MenuStyle::PhoneTextScale());
    PanelStyle::SetGameFont(f, std::max(1, int(px + 0.5)));
    p.setFont(f);
}

// the shadow under a popup (as MenuStyle::Panel's, all round)
void Shadow(QPainter& p, const QRectF& r, qreal rad, qreal k)
{
    for (int i = 5; i >= 1; i--)
    {
        QPainterPath sh;
        const qreal g = 5 * k * i;
        sh.addRoundedRect(r.adjusted(-g, -g * 0.4, g, g * 1.2), rad + g, rad + g);
        p.fillPath(sh, QColor(0, 0, 0, 13));
    }
}

// A key hint chip ("A", "B") at the left of a label
void KeyChip(QPainter& p, const QRectF& r, const QString& k, qreal u, const MenuStyle::Theme& t)
{
    QPainterPath path;
    path.addRoundedRect(r, 6 * u, 6 * u);
    p.fillPath(path, QColor(0, 0, 0, 90));
    Font(p, 12 * u);
    p.setPen(t.textDim);
    p.drawText(r, Qt::AlignCenter, k);
}
}

std::vector<QRectF> FieldPopups::paintMenu(QPainter& p, const QRectF& area, QSizeF full, const MenuView& m,
                                           const std::vector<QRectF>& msgs)
{
    std::vector<QRectF> rects;
    QElapsedTimer tm;
    tm.start();
    bool isRosa;
    { std::lock_guard<std::mutex> g(lock); isRosa = rosa; }
    const MenuStyle::Theme t = MenuStyle::ForPlayer(isRosa);
    const bool phone = Phone();
    const qreal u = Unit(full, phone);
    qreal bandTop, bandBottom;
    bool msgTop, msgBottom;
    FreeBand(area, msgs, bandTop, bandBottom, msgTop, msgBottom);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing, PanelStyle::GameFontFamily().isEmpty());

    bool ask;
    QImage bianca;
    { std::lock_guard<std::mutex> g(lock); ask = askBianca; bianca = biancaPic; }
    if (IsYesNo(m.items) && ask)
    {
        rects = paintAsk(p, area, full, m, msgs, bianca, isRosa);
        p.restore();
        menuDrawn(rects, "bianca_ask", m.cursor - m.top, false);
        return rects;
    }
    if (IsYesNo(m.items))
    {
        yesNoSideways = phone;
        QRectF yes, no;
        if (phone)
        {
            // side by side in the middle of the free band, clear of the controls (the safe area)
            const qreal w = std::min(220 * u, (area.width() - 48 * u) / 2), h = 72 * u, gap = 32 * u;
            const qreal y = std::clamp((bandTop + bandBottom - h) / 2, bandTop + 12 * u, std::max(bandTop + 12 * u, bandBottom - h - 12 * u));
            const qreal x = area.center().x() - w - gap / 2;
            yes = QRectF(x, y, w, h);
            no = QRectF(x + w + gap, y, w, h);
        }
        else
        {
            // stacked on the right, above a box at the bottom / towards the bottom under one at the top
            const qreal w = 240 * u, h = 64 * u, gap = 16 * u;
            qreal bottom = msgBottom ? bandBottom - 24 * u : area.bottom() - 100 * u;
            if (bottom - (2 * h + gap) < bandTop + 24 * u) bottom = std::min(area.bottom() - 12 * u, bandTop + 24 * u + 2 * h + gap);
            const qreal x = area.right() - 20 * u - w;
            no = QRectF(x, bottom - h, w, h);
            yes = QRectF(x, no.top() - gap - h, w, h);
        }
        const QRectF btn[2] = {yes, no};
        for (int i = 0; i < 2; i++)
        {
            const QRectF& r = btn[i];
            const bool focus = m.cursor == m.top + i;
            const qreal rad = 14 * u;
            Shadow(p, r, rad, u);
            QPainterPath edge;
            edge.addRoundedRect(r.adjusted(-3 * u, -3 * u, 3 * u, 3 * u), rad + 3 * u, rad + 3 * u);
            p.fillPath(edge, t.edge);
            QPainterPath path;
            path.addRoundedRect(r, rad, rad);
            QLinearGradient fill(r.topLeft(), r.bottomLeft());
            if (focus)
            {
                // the primary button: the player's colour (STYLE.md "GameButton", primary)
                fill.setColorAt(0, t.you);
                fill.setColorAt(1, QColor::fromRgbF(t.you.redF() * 0.6, t.you.greenF() * 0.6, t.you.blueF() * 0.6));
            }
            else { fill.setColorAt(0, t.surfaceHigh); fill.setColorAt(0.55, t.surfaceRaised); fill.setColorAt(1, t.surfaceBand); }
            p.fillPath(path, fill);
            {
                // a faint light along the top
                p.save();
                p.setClipPath(path);
                p.fillRect(QRectF(r.left(), r.top(), r.width(), r.height() * 0.22), QColor(255, 255, 255, 14));
                p.restore();
            }
            if (focus) MenuStyle::DrawSelection(p, path, std::max<qreal>(1.5, 3 * u), t, true);
            else
            {
                p.setPen(QPen(t.frame, std::max<qreal>(1, 3 * u)));
                p.setBrush(Qt::NoBrush);
                p.drawPath(path);
            }
            const QString label = Label(m.items[i]);
            Font(p, 20 * u);
            QFontMetricsF fm(p.font());
            const qreal tw = fm.horizontalAdvance(label);
            const qreal chipW = phone ? 0 : 26 * u, chipGap = phone ? 0 : 10 * u;
            const qreal x0 = r.center().x() - (tw + chipW + chipGap) / 2;
            if (!phone) KeyChip(p, QRectF(x0, r.center().y() - 11 * u, chipW, 22 * u), i == 0 ? "A" : "B", u, t);
            Font(p, 20 * u);
            PanelStyle::OutlinedText(p, QRect(int(x0 + chipW + chipGap), int(r.top()), int(tw + 4 * u), int(r.height())),
                                     Qt::AlignVCenter | Qt::AlignLeft, label, focus ? t.onAccent : t.text, QColor(24, 26, 36));
            rects.push_back(r);
        }
    }
    else
    {
        yesNoSideways = false;
        const int n = m.items.size();
        const int rows = std::clamp(m.rows, 1, std::max(1, n - m.top));
        const qreal head = 46 * u, foot = 34 * u, pad = 14 * u;
        qreal pitch = 60 * u, rowH = 52 * u;
        qreal w = phone ? std::min(360 * u, area.width() - 24 * u) : 300 * u;
        // the longest row decides a wider card
        Font(p, 18 * u);
        {
            QFontMetricsF fm(p.font());
            qreal longest = 0;
            for (const QString& s : m.items) longest = std::max(longest, fm.horizontalAdvance(Label(s)));
            w = std::clamp(longest + 2 * pad + 96 * u, w, std::max(w, area.width() * 0.6));
        }
        qreal top = msgTop ? bandTop + 20 * u : area.top() + 20 * u;
        qreal bottom = msgBottom ? bandBottom - 20 * u : area.bottom() - 20 * u;
        qreal h = head + rows * pitch + foot;
        if (h > bottom - top)
        {
            // fit: shorter rows (never under 44 units: a finger)
            pitch = std::max(46 * u, (bottom - top - head - foot) / rows);
            rowH = pitch - 6 * u;
            h = head + rows * pitch + foot;
        }
        const qreal x = phone ? area.center().x() - w / 2 : area.right() - 20 * u - w;
        if (phone) top = std::max(top, (top + bottom - h) / 2);
        const QRectF card(x, top, w, h);
        const MenuStyle::Canvas c = PopupCanvas(area, u, phone);
        MenuStyle::Panel(p, c, card, t);
        Font(p, 12 * u);
        p.setPen(t.textDim);
        p.drawText(QRectF(card.left() + 20 * u, card.top() + 14 * u, w - 40 * u, 24 * u), Qt::AlignLeft | Qt::AlignVCenter, "CHOOSE ONE");
        if (m.top > 0)
            p.drawText(QRectF(card.left() + 20 * u, card.top() + 14 * u, w - 40 * u, 24 * u), Qt::AlignRight | Qt::AlignVCenter,
                       QString::fromUtf8("▲ %1 MORE").arg(m.top));
        for (int i = 0; i < rows; i++)
        {
            const int idx = m.top + i;
            const QRectF r(card.left() + pad, card.top() + head + i * pitch, w - 2 * pad, rowH);
            const bool focus = idx == m.cursor;
            MenuStyle::Tile(p, c, r, 12 * u, t, true, focus);
            Font(p, 18 * u);
            p.setPen(t.text);
            p.drawText(r.adjusted(16 * u, 0, -64 * u, 0), Qt::AlignLeft | Qt::AlignVCenter, Label(m.items[idx]));
            Font(p, 12 * u);
            p.setPen(focus ? t.text : t.textDim);
            p.drawText(r.adjusted(0, 0, -16 * u, 0), Qt::AlignRight | Qt::AlignVCenter, QString("%1 / %2").arg(idx + 1).arg(n));
            rects.push_back(r);
        }
        const int below = n - (m.top + rows);
        if (below > 0)
        {
            Font(p, 12 * u);
            p.setPen(t.textDim);
            p.drawText(QRectF(card.left(), card.bottom() - foot, w, foot - 6 * u), Qt::AlignCenter, QString::fromUtf8("▼ %1 MORE").arg(below));
        }
    }
    p.restore();
    notePaint(IsYesNo(m.items) ? 3 : 4, tm.nsecsElapsed() / 1e6);
    menuDrawn(rects, IsYesNo(m.items) ? "yesno" : "list", m.cursor - m.top, false);
    return rects;
}

// ---- what both looks' paints share: what is up, and the record of what was drawn

FieldPopups::Up FieldPopups::cardsUp(qint64 now)
{
    std::lock_guard<std::mutex> g(lock);
    Up up;
    up.rosa = rosa;
    up.card = card;
    // the note's time starts at its first whole paint over the map (it waits meanwhile; one
    // that waited too long, or is over, is dropped first)
    dropStaleNote(now);
    if (!noteHidden())
    {
        if (note.on && !note.startMs && !PartialPaintOn()) note.startMs = now;
        up.note = note;
    }
    const Card& c = up.card;
    const Note& n = up.note;
    up.cardUp = enabled && c.item && (c.on ? c.messageSeen : (c.endMs > c.startMs && now - c.endMs < FadeOutMs));
    up.noteUp = n.on && n.startMs;
    if (up.cardUp) up.cardAlpha = FadeAlpha(now, c.startMs, c.on ? 0 : c.endMs);
    if (up.noteUp) up.noteAlpha = std::min(FadeAlpha(now, n.startMs, 0), std::clamp<qreal>(1 - qreal(now - n.startMs - NoteTime(n.app, n.line)) / FadeOutMs, 0, 1));
    return up;
}

void FieldPopups::cardsDrawn(QPainter& p, const Up& up, const QRectF& drawn, qreal noteHigh, bool moves)
{
    std::lock_guard<std::mutex> g(lock);
    if (PartialPaintOn()) return;   // (a part of the picture: nothing to record)
    if (up.noteUp && note.startMs == up.note.startMs) note.height = noteHigh;
    const bool vis = !drawn.isEmpty();
    paintedKey = (up.cardUp ? up.card.startMs : 0) * 3 + (up.noteUp ? up.note.startMs * 7 + 1 : 0);
    const QSize sz0 = p.device() ? QSize(p.device()->width(), p.device()->height()) : QSize();
    // the last rect stays the one to clear once the cards have gone (one more paint, then
    // animating() stops); a picture of another size with nothing on it (a screenshot) leaves
    // the window's record alone
    if (!vis && sz0 != paintedDev) return;
    if (vis || paintedVisible)
    {
        QRect dev = vis ? p.worldTransform().mapRect(drawn).toAlignedRect().adjusted(-2, -2, 2, 2) : QRect();
        if (p.device()) dev &= QRect(0, 0, p.device()->width(), p.device()->height());
        const QSize sz = p.device() ? QSize(p.device()->width(), p.device()->height()) : QSize();
        paintedRect = sz == paintedDev ? (vis ? paintedRect.united(dev) : paintedRect) : dev;
        if (vis && !paintedVisible) paintedRect = dev;   // (a new card: its own rect)
        paintedDev = sz;
    }
    paintedVisible = vis;
    paintedStill = !moves && up.cardAlpha >= 1;
}

void FieldPopups::menuDrawn(const std::vector<QRectF>& rects, const char* kind, int cursor, bool inWindow)
{
    std::lock_guard<std::mutex> g(lock);
    lastRects = rects;
    lastCursor = cursor;
    lastPaintMs = RealMs();
    rectsFresh = !inWindow;
    lastInLook = inWindow;   // (only the new look draws in the window's own coordinates)
    lastKind = kind;
}

QRectF FieldPopups::paintCards(QPainter& p, const QRectF& area, QSizeF full, const std::vector<QRectF>& msgs,
                               const std::function<QImage(int)>& icon, const std::function<QString(int)>& name)
{
    QRectF cardRect;
    const qint64 now = clock.nowMs();
    const Up up = cardsUp(now);
    const Card& cd = up.card;
    const Note& nt = up.note;
    const bool phone = Phone();
    const qreal u = Unit(full, phone);
    const MenuStyle::Theme t = MenuStyle::ForPlayer(up.rosa);
    const MenuStyle::Canvas c = PopupCanvas(area, u, phone);
    qreal bandTop, bandBottom;
    bool msgTop, msgBottom;
    FreeBand(area, msgs, bandTop, bandBottom, msgTop, msgBottom);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing, PanelStyle::GameFontFamily().isEmpty());
    QRectF drawn;   // what this paint covers (logical): animRect()

    // ---- the item card: shown once its message is up, out when the message closes
    if (up.cardUp)
    {
        const qreal w = std::min((phone ? 520 : 460) * u, area.width() - 24 * u), h = (phone ? 140 : 132) * u;
        qreal y = msgTop ? bandTop + 40 * u : area.top() + 140 * u;
        if (msgBottom && y + h > bandBottom - 24 * u) y = std::max(area.top() + 12 * u, bandBottom - 24 * u - h);
        const QRectF r(area.center().x() - w / 2, y, w, h);
        cardRect = r;
        p.save();
        p.setOpacity(up.cardAlpha);
        QElapsedTimer tm;
        tm.start();
        // the glow's rays, turning slowly. They fade out at 0.62 of the old 280-unit radius, so
        // they're drawn only that far (the same picture). Filling the 20 wedges with the radial
        // gradient took ~64 ms a paint in a 3456 x 2234 window (card fqe2x193), so they're drawn
        // once into a half-resolution picture (soft and faint: no visible loss) that is turned
        // and drawn scaled each frame. IRON_NO_RAYS_CACHE=1 = the wedges filled every paint.
        {
            const QPointF ctr(r.center().x(), r.center().y() + 66 * u);
            const qreal R = 280 * u * 0.62;
            drawn |= QRectF(ctr.x() - R, ctr.y() - R, 2 * R, 2 * R);
            const qreal turn = std::fmod((now - cd.startMs) / 1000.0 * 8.0, 18.0);
            auto wedges = [](QPainter& q, QPointF c, qreal rad, qreal deg) {
                QRadialGradient rg(c, rad);
                rg.setColorAt(0, QColor(255, 198, 110, 46));
                rg.setColorAt(0.35 / 0.62, QColor(255, 198, 110, 30));
                rg.setColorAt(1, QColor(255, 198, 110, 0));
                QPainterPath rays;
                for (int k = 0; k < 20; k++)
                {
                    const qreal a0 = (k * 18 + deg) * M_PI / 180, a1 = a0 + 6 * M_PI / 180;
                    rays.moveTo(c);
                    rays.lineTo(c + QPointF(std::cos(a0), std::sin(a0)) * rad);
                    rays.lineTo(c + QPointF(std::cos(a1), std::sin(a1)) * rad);
                    rays.closeSubpath();
                }
                q.fillPath(rays, rg);
            };
            static const bool noCache = getenv("IRON_NO_RAYS_CACHE") != nullptr;
            if (noCache) wedges(p, ctr, R, turn);
            else
            {
                const qreal dv = PanelStyle::DeviceScale(p);
                const qreal down = 2;                      // the picture's pixel = 2 device pixels
                const qreal k = dv / down;                 // picture pixels per painter unit
                QImage pic;
                {
                    std::lock_guard<std::mutex> g(raysLock);
                    if (raysPic.isNull() || std::abs(raysKey - R * k) > 0.01)
                    {
                        const int side = int(std::ceil(2 * R * k)) + 2;
                        QImage img(side, side, QImage::Format_ARGB32_Premultiplied);
                        img.fill(Qt::transparent);
                        QPainter q(&img);
                        q.setRenderHint(QPainter::Antialiasing);
                        wedges(q, QPointF(side / 2.0, side / 2.0), R * k, 0);
                        q.end();
                        raysPic = img;
                        raysKey = R * k;
                    }
                    pic = raysPic;
                }
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.translate(ctr);
                p.rotate(turn);
                p.scale(1 / k, 1 / k);
                p.drawImage(QPointF(-pic.width() / 2.0, -pic.height() / 2.0), pic);
                p.restore();
            }
        }
        notePaint(0, tm.nsecsElapsed() / 1e6);
        tm.start();
        drawn |= r.adjusted(-40 * u, -30 * u, 40 * u, 50 * u);   // (+ the panel's shadow)
        MenuStyle::Panel(p, c, r, t);
        // the item's picture in a soft amber ring
        const QRectF ring(r.left() + 22 * u, r.center().y() - 42 * u, 84 * u, 84 * u);
        QRadialGradient glow(ring.center(), ring.width() / 2);
        glow.setColorAt(0, QColor(255, 198, 110, 90));
        glow.setColorAt(1, QColor(255, 198, 110, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(ring);
        p.setBrush(Qt::NoBrush);
        const QImage& img = icon(cd.item);
        if (!img.isNull())
        {
            // as big as fits the ring by its drawing (an item sits small in its 32 x 32), whole pixels
            const QRect vis = MenuIcons::Visible(img);
            const qreal dv = PanelStyle::DeviceScale(p);
            const int sc = std::max(1, int(std::floor(52 * u * dv / std::max(1, std::max(vis.width(), vis.height())))));
            MenuIcons::DrawCentred(p, ring.center(), sc, img);
        }
        notePaint(1, tm.nsecsElapsed() / 1e6);
        tm.start();
        const qreal tx = r.left() + 124 * u, tw = r.right() - 20 * u - tx;
        Font(p, 12 * u);
        p.setPen(PanelStyle::Duo::Amber);
        p.drawText(QRectF(tx, r.top() + 22 * u, tw, 20 * u), Qt::AlignLeft | Qt::AlignVCenter,
                   cd.kind == 0 ? "YOU FOUND" : cd.kind == 1 ? "YOU RECEIVED" : "YOU GOT");
        Font(p, 26 * u);
        const QString nm = name(cd.item);
        QFontMetricsF fm(p.font());
        const qreal nw = std::min(tw, fm.horizontalAdvance(nm));
        p.setPen(PanelStyle::Duo::Pastel);
        p.drawText(QRectF(tx, r.top() + 42 * u, nw + 2, 34 * u), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(nm, Qt::ElideRight, tw));
        Font(p, 20 * u);
        p.setPen(t.textDim);
        p.drawText(QRectF(tx + nw + 8 * u, r.top() + 46 * u, 80 * u, 30 * u), Qt::AlignLeft | Qt::AlignVCenter,
                   QString::fromUtf8("×%1").arg(cd.count));
        // the pocket chip, and how many there are now
        qreal cx = tx;
        if (cd.pocket >= 0)
        {
            Font(p, 12 * u);
            QFontMetricsF cm(p.font());
            const QString pk = QString(PocketNames[cd.pocket]).toUpper();
            const QRectF chip(tx, r.top() + 88 * u, cm.horizontalAdvance(pk) + 20 * u, 22 * u);
            QPainterPath cp;
            cp.addRoundedRect(chip, 8 * u, 8 * u);
            QColor bg = PanelStyle::Duo::Amber;
            bg.setAlpha(46);
            p.fillPath(cp, t.surfaceBand);
            p.fillPath(cp, bg);
            p.setPen(PanelStyle::Duo::Amber);
            p.drawText(chip, Qt::AlignCenter, pk);
            cx = chip.right() + 10 * u;
        }
        if (cd.total > cd.count)
        {
            Font(p, 12 * u);
            p.setPen(t.textDim);
            p.drawText(QRectF(cx, r.top() + 88 * u, 120 * u, 22 * u), Qt::AlignLeft | Qt::AlignVCenter,
                       QString::fromUtf8("now ×%1").arg(cd.total));
        }
        if (cd.on && cd.standsIn && cd.waiting)
        {
            // it stands in for the game's message, which waits for A: say so (the game's red
            // arrow's job): "A  OK" on a desk, "TAP" on a phone
            Font(p, 12 * u);
            QFontMetricsF km(p.font());
            const QString label = phone ? "TAP" : "OK";
            const qreal lw = km.horizontalAdvance(label);
            const qreal chipW = phone ? 0 : 22 * u, gap = phone ? 0 : 8 * u;
            const qreal x1 = r.right() - 18 * u, y0 = r.bottom() - 32 * u;
            if (!phone) KeyChip(p, QRectF(x1 - lw - gap - chipW, y0, chipW, 20 * u), "A", u, t);
            Font(p, 12 * u);
            p.setPen(t.text);
            p.drawText(QRectF(x1 - lw - 2, y0, lw + 4, 20 * u), Qt::AlignRight | Qt::AlignVCenter, label);
        }
        notePaint(2, tm.nsecsElapsed() / 1e6);
        p.restore();
    }

    // ---- the Pocket Dimension's note: a Pokemon went to the PC instead (PocketWarnings.h)
    qreal noteHeight = 0;
    if (up.noteUp)
    {
        const qreal w = std::min((phone ? 560 : 480) * u, area.width() - 24 * u), pad = 20 * u;
        Font(p, 15 * u);
        const qreal lineH = p.fontMetrics().boundingRect(QRectF(0, 0, w - 2 * pad, 1e5).toRect(), Qt::TextWordWrap, nt.line).height();
        const qreal titleH = nt.title.isEmpty() ? 0 : 28 * u;
        const qreal h = pad + titleH + lineH + pad;
        noteHeight = h / u;
        const qreal y = msgTop ? bandTop + 16 * u : area.top() + 24 * u;
        const QRectF r(area.center().x() - w / 2, y, w, h);
        drawn |= r.adjusted(-30 * u, -20 * u, 30 * u, 40 * u);
        p.save();
        p.setOpacity(up.noteAlpha);
        MenuStyle::Panel(p, c, r, t);
        Font(p, 12 * u);
        p.setPen(PanelStyle::Duo::Amber);
        p.drawText(QRectF(r.left() + pad, r.top() + pad, w - 2 * pad, 20 * u), Qt::AlignLeft | Qt::AlignVCenter, nt.title);
        Font(p, 15 * u);
        p.setPen(t.text);
        p.drawText(QRectF(r.left() + pad, r.top() + pad + titleH, w - 2 * pad, lineH + 2), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, nt.line);
        p.restore();
    }
    p.restore();
    cardsDrawn(p, up, drawn, noteHeight, true);
    return cardRect;
}

// Bianca's question before her lesson (mock-up build/mockups/bianca/png/B-ask-pc.png, the lead's
// pick, 2026-12-03): two tall cards under her speech box, Yes = "Watch Bianca" (her standing
// battle front, whole pixels), No = "I know how" (a Poke Ball). Side by side on a desk and a phone
// (Left / Right walk the game's cursor: yesNoSideways); the picked one in the player's colour with
// the moving selection rim, the other a dark Duo card. The map behind is dimmed a little.
std::vector<QRectF> FieldPopups::paintAsk(QPainter& p, const QRectF& area, QSizeF full, const MenuView& m,
                                          const std::vector<QRectF>& msgs, const QImage& bianca, bool rosa)
{
    std::vector<QRectF> rects;
    const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
    const bool phone = Phone();
    const qreal u = Unit(full, phone);
    yesNoSideways = true;
    qreal bandTop, bandBottom;
    bool msgTop, msgBottom;
    FreeBand(area, msgs, bandTop, bandBottom, msgTop, msgBottom);
    {
        // the map dimmed round the cards (the speech box stays bright: drawn before this, so
        // its rect is left out of the dim)
        QPainterPath dim;
        dim.addRect(area);
        for (const QRectF& r : msgs) { QPainterPath h; h.addRoundedRect(r, 8 * u, 8 * u); dim = dim.subtracted(h); }
        p.fillPath(dim, QColor(10, 12, 18, 110));
    }
    const qreal hint = phone ? 0 : 26 * u;
    const qreal top = (msgTop ? bandTop : area.top()) + 22 * u;
    const qreal bottom = (msgBottom ? bandBottom : area.bottom()) - 18 * u - hint;
    const qreal h = std::clamp(bottom - top, 160 * u, 320 * u);
    const qreal w = std::min(phone ? 280 * u : 250 * u, (area.width() - 80 * u) / 2);
    const qreal gap = phone ? 48 * u : 40 * u;
    const qreal y = top + std::max<qreal>(0, (bottom - top - h) / 2);
    const QRectF card[2] = {QRectF(area.center().x() - gap / 2 - w, y, w, h), QRectF(area.center().x() + gap / 2, y, w, h)};
    static const char* const Title[2] = {"Watch Bianca", "I know how"};
    static const char* const Sub[2] = {"She catches one and shows you how.", "Skip her catch: just the tips."};
    const qreal rad = 20 * u;
    for (int i = 0; i < 2; i++)
    {
        const QRectF& r = card[i];
        const bool focus = m.cursor == m.top + i;
        Shadow(p, r, rad, u);
        QPainterPath edge;
        edge.addRoundedRect(r.adjusted(-3 * u, -3 * u, 3 * u, 3 * u), rad + 3 * u, rad + 3 * u);
        p.fillPath(edge, t.edge);
        QPainterPath path;
        path.addRoundedRect(r, rad, rad);
        QLinearGradient fill(r.topLeft(), r.bottomLeft());
        if (focus)
        {
            const QColor you = t.you;
            fill.setColorAt(0, QColor::fromRgbF(you.redF() * 0.42, you.greenF() * 0.42, you.blueF() * 0.42));
            fill.setColorAt(1, QColor::fromRgbF(you.redF() * 0.22, you.greenF() * 0.22, you.blueF() * 0.24));
        }
        else { fill.setColorAt(0, t.surfaceHigh); fill.setColorAt(0.5, t.surfaceRaised); fill.setColorAt(1, t.surfaceBand); }
        p.fillPath(path, fill);
        p.save();
        p.setClipPath(path);
        p.fillRect(QRectF(r.left(), r.top(), r.width(), r.height() * 0.18), QColor(255, 255, 255, focus ? 18 : 10));
        p.restore();
        if (focus) MenuStyle::DrawSelection(p, path, std::max<qreal>(1.5, 3.5 * u), t, true);
        else
        {
            p.setPen(QPen(t.frame, std::max<qreal>(1, 3 * u)));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        // the picture: the upper part of the card
        const qreal textH = 74 * u;
        const QRectF pic(r.left() + 16 * u, r.top() + 18 * u, r.width() - 32 * u, r.height() - textH - 26 * u);
        p.setOpacity(focus ? 1.0 : 0.72);
        if (i == 0 && !bianca.isNull())
        {
            // whole pixels, as large as fits (the DS sprite is ~80 px tall)
            const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1;
            const qreal fit = std::min(pic.width() * dpr / bianca.width(), pic.height() * dpr / bianca.height());
            const qreal sc = (fit >= 1 ? std::floor(fit) : fit) / dpr;
            const QSizeF sz(bianca.width() * sc, bianca.height() * sc);
            const QRectF dst(std::round((pic.center().x() - sz.width() / 2) * dpr) / dpr, std::round((pic.bottom() - sz.height()) * dpr) / dpr,
                             sz.width(), sz.height());
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform, fit < 1);
            p.drawImage(dst, bianca);
            p.restore();
        }
        else if (i == 1)
        {
            // a Poke Ball: red top, white bottom, the black band and button
            const qreal d = std::min(pic.width(), pic.height()) * 0.62;
            const QRectF b(pic.center().x() - d / 2, pic.center().y() - d / 2, d, d);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(20, 20, 26));
            p.drawEllipse(b.adjusted(-d * 0.05, -d * 0.05, d * 0.05, d * 0.05));
            QPainterPath topHalf;
            topHalf.moveTo(b.center());
            topHalf.arcTo(b, 0, 180);
            topHalf.closeSubpath();
            p.setBrush(QColor(226, 66, 62));
            p.drawPath(topHalf);
            QPainterPath botHalf;
            botHalf.moveTo(b.center());
            botHalf.arcTo(b, 180, 180);
            botHalf.closeSubpath();
            p.setBrush(QColor(246, 246, 248));
            p.drawPath(botHalf);
            p.setBrush(QColor(20, 20, 26));
            p.drawRect(QRectF(b.left(), b.center().y() - d * 0.05, b.width(), d * 0.1));
            const qreal br = d * 0.17;
            p.drawEllipse(b.center(), br, br);
            p.setBrush(QColor(246, 246, 248));
            p.drawEllipse(b.center(), br * 0.58, br * 0.58);
            p.setBrush(QColor(255, 255, 255, 70));   // a shine on the red
            p.drawEllipse(QRectF(b.left() + d * 0.2, b.top() + d * 0.12, d * 0.22, d * 0.12));
        }
        p.setOpacity(1);
        const QRectF tr(r.left() + 10 * u, r.bottom() - textH - 6 * u, r.width() - 20 * u, 30 * u);
        Font(p, 22 * u);
        PanelStyle::OutlinedText(p, tr.toRect(), Qt::AlignCenter, Title[i], focus ? t.onAccent : t.text, QColor(24, 26, 36));
        Font(p, 13 * u);
        p.setPen(focus ? t.text : t.textDim);
        p.drawText(QRectF(r.left() + 12 * u, tr.bottom() + 2 * u, r.width() - 24 * u, 36 * u), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, Sub[i]);
        rects.push_back(r);
    }
    if (!phone)
    {
        Font(p, 12 * u);
        p.setPen(t.textDim);
        p.drawText(QRectF(area.left(), card[0].bottom() + 8 * u, area.width(), 20 * u), Qt::AlignCenter,
                   QString::fromUtf8("◀ ▶ choose · A pick"));
    }
    return rects;
}
