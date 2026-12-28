// Duotone: the place banners' season card and its particles (see PlaceBanner.h).

#include "PlaceBanner.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include <QElapsedTimer>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainterPath>
#include <QRadialGradient>

#include "MenuScreens.h"
#include "PanelStyle.h"
#include "PlaceBannerParts.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
// The season card's overlay animation (the lead, 2026-11-25: "autumn = leaves blowing round,
// winter = snow, spring = petals, summer = sunbeams / heat shimmer / fireflies"). Every particle is
// a fixed seed (made once); its place at time t is worked out from the seed alone (wrapping
// round the window), so nothing is kept per frame and a paint costs a few hundred small shapes.

struct Seed { qreal r[8]; };
const std::vector<Seed>& Seeds()
{
    static std::vector<Seed> s = [] {
        std::vector<Seed> v(160);
        u32 x = 0x2F6E2B1u;   // a fixed LCG: the same picture every run
        for (Seed& sd : v)
            for (qreal& r : sd.r) { x = x * 1664525u + 1013904223u; r = (x >> 8) / qreal(1 << 24); }
        return v;
    }();
    return s;
}
// how many particles a season draws behind the card / over it
const int BackCount[4] = {30, 26, 26, 90};
const int FrontCount[4] = {9, 8, 9, 26};

// wrap v into [-m, 1 + m)
qreal Wrap(qreal v, qreal m) { const qreal span = 1 + 2 * m; return std::fmod(std::fmod(v + m, span) + span, span) - m; }

const QPainterPath& PetalPath()   // a cherry petal: a rounded drop with a notch at its wide end
{
    static QPainterPath p = [] {
        QPainterPath l;
        l.moveTo(0, 1.0);
        l.cubicTo(-0.75, 0.55, -0.70, -0.55, -0.32, -0.95);
        l.lineTo(0, -0.70);
        l.lineTo(0.32, -0.95);
        l.cubicTo(0.70, -0.55, 0.75, 0.55, 0, 1.0);
        l.closeSubpath();
        return l;
    }();
    return p;
}


// the particles' own tints (the only colours here not from Duo::)
const QColor LeafTints[4] = {QColor(222, 120, 46), QColor(196, 70, 44), QColor(232, 174, 64), QColor(158, 98, 52)};
const QColor PetalTints[4] = {QColor(255, 184, 206), QColor(246, 156, 188), QColor(255, 216, 228), QColor(255, 238, 244)};
const QColor SnowTints[2] = {QColor(236, 243, 255), QColor(192, 216, 255)};
const QColor Firefly(206, 242, 120), FireflyCore(244, 255, 200), Sunbeam(255, 214, 124);
}

int PlaceBanner::paintSeasonParticles(QPainter& p, int winW, int winH, qreal k, qreal t, bool front, qreal a, const QRectF& card)
{
    // the front layer goes faint over the card's words (it drifts across them, never hides them)
    auto over = [&](qreal x, qreal y) { return front && card.contains(x, y) ? 0.45 : 1.0; };
    const int s = seasonCardSeason & 3;
    const std::vector<Seed>& seeds = Seeds();
    const int n = front ? FrontCount[s] : BackCount[s];
    const int base = front ? 100 : 0;   // (the front layer's own seeds)
    const qreal W = winW, H = winH;
    static const bool cacheOn = !getenv("IRON_NO_SEASON_CACHE");
    int drawn = 0;
    p.save();
    p.setPen(Qt::NoPen);

    if (s == 1 && !front)
    {
        // summer: a warm glow in the top-left corner (in the backdrop's picture when cached) and
        // five slow sunbeams from above it
        if (!cacheOn)
        {
            QRadialGradient sun(QPointF(W * 0.12, -H * 0.08), std::max(W, H) * 0.55);
            sun.setColorAt(0, Alpha(Sunbeam, 0.30 * a)); sun.setColorAt(0.5, Alpha(Sunbeam, 0.08 * a)); sun.setColorAt(1, Alpha(Sunbeam, 0));
            p.fillRect(QRectF(0, 0, W, H), sun);
        }
        const QPointF o(W * 0.10, -H * 0.25);
        const qreal len = std::hypot(W, H) * 1.3;
        // cached: the rays are soft light, so they're filled into a picture a quarter of the
        // window's size and drawn scaled up (filled at full size the five wedges were ~16 of the
        // summer card's ~20 ms a paint at 1920 x 1080, card xenqv9jg; gradient type didn't matter)
        QPainter rq;
        QPainter* rp = &p;
        const qreal rs = 0.25;
        if (cacheOn)
        {
            const QSize sz(std::max(1, int(std::ceil(W * rs))), std::max(1, int(std::ceil(H * rs))));
            if (sunRays.size() != sz) sunRays = QImage(sz, QImage::Format_ARGB32_Premultiplied);
            sunRays.fill(Qt::transparent);
            rq.begin(&sunRays);
            rq.setRenderHint(QPainter::Antialiasing);
            rq.scale(rs, rs);
            rq.setPen(Qt::NoPen);
            rp = &rq;
        }
        for (int i = 0; i < 5; i++)
        {
            const Seed& sd = seeds[150 + i];
            const qreal ang = (22 + i * 13 + 4 * std::sin(t * 0.35 + sd.r[0] * 6.28)) * M_PI / 180;
            const qreal half = (2.2 + 2.6 * sd.r[1]) * M_PI / 180;
            const qreal glow = (0.10 + 0.06 * std::sin(t * (0.8 + sd.r[2]) + sd.r[3] * 6.28)) * a;
            QPainterPath ray;
            ray.moveTo(o);
            ray.lineTo(o + QPointF(std::cos(ang - half) * len, std::sin(ang - half) * len));
            ray.lineTo(o + QPointF(std::cos(ang + half) * len, std::sin(ang + half) * len));
            ray.closeSubpath();
            QRadialGradient g(o, len * 0.75);
            g.setColorAt(0.15, Alpha(Sunbeam, glow)); g.setColorAt(1, Alpha(Sunbeam, 0));
            rp->fillPath(ray, g);
            drawn++;
        }
        if (cacheOn)
        {
            rq.end();
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(QRectF(0, 0, W, H), sunRays);
            p.restore();
        }
        // heat shimmer: faint wavy lines rising off the bottom
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 4; i++)
        {
            const Seed& sd = seeds[155 + i];
            const qreal rise = std::fmod(t * 0.05 + sd.r[0], 1.0);
            const qreal y = H * (0.98 - 0.22 * rise);
            QPainterPath w;
            const int steps = 24;
            for (int j = 0; j <= steps; j++)
            {
                const qreal x = W * j / steps;
                const qreal yy = y + k * 3 * std::sin(j * 0.9 + t * (2.4 + sd.r[1]) + sd.r[2] * 6.28);
                if (j == 0) w.moveTo(x, yy); else w.lineTo(x, yy);
            }
            p.setPen(QPen(Alpha(Sunbeam, 0.11 * a * std::sin(rise * M_PI)), std::max<qreal>(1, k * 1.5)));
            p.drawPath(w);
            drawn++;
        }
        p.setPen(Qt::NoPen);
    }

    for (int i = 0; i < n; i++)
    {
        const qreal* r = seeds[base + i].r;
        switch (s)
        {
        case 2:   // autumn: leaves blown round, left to right, spinning and flipping over
        case 0:   // spring: petals drifting down and to the right, fluttering
        {
            const bool leaf = s == 2;
            const qreal vx = leaf ? 0.09 + 0.09 * r[1] : 0.04 + 0.05 * r[1];   // window widths a second
            const qreal vy = leaf ? 0.05 + 0.06 * r[2] : 0.05 + 0.04 * r[2];   // heights a second
            // gusts: the whole wind swells and drops, each leaf swirls on a loop of its own
            const qreal gust = (leaf ? 0.05 : 0.025) * std::sin(t * 0.9 + r[6] * 6.28) + (leaf ? 0.035 : 0.02) * std::sin(t * (1.6 + r[3]) + r[4] * 6.28);
            const qreal x = Wrap(r[0] + vx * t + gust, 0.08);
            const qreal y = Wrap(r[5] + vy * t + (leaf ? 0.04 : 0.025) * std::cos(t * (1.3 + r[4]) + r[3] * 6.28), 0.08);
            const qreal size = k * (front ? (leaf ? 17 + 9 * r[7] : 11 + 5 * r[7]) : (leaf ? 8 + 6 * r[7] : 6 + 4 * r[7]));
            const qreal spin = (r[2] > 0.5 ? 1 : -1) * (leaf ? 70 + 110 * r[1] : 40 + 60 * r[1]);
            const qreal flip = std::cos(t * (1.6 + 2.2 * r[3]) + r[0] * 6.28);
            p.save();
            p.translate(x * W, y * H);
            p.rotate(r[4] * 360 + spin * t);
            p.scale(size * (0.25 + 0.75 * std::abs(flip)), size);
            QColor col = leaf ? LeafTints[int(r[6] * 4) & 3] : PetalTints[int(r[6] * 4) & 3];
            if (flip < 0) col = col.darker(leaf ? 125 : 108);   // its back
            const qreal op = (front ? 0.92 : 0.62) * a * over(x * W, y * H);
            p.setBrush(Alpha(col, op));
            p.drawPath(leaf ? LeafPath() : PetalPath());
            if (leaf && front)   // the midrib
            {
                p.setPen(QPen(Alpha(col.darker(150), op), 0.07));
                p.drawLine(QPointF(0, 0.62), QPointF(0, -0.75));
                p.setPen(Qt::NoPen);
            }
            p.restore();
            drawn++;
            break;
        }
        case 3:   // winter: snow falling, swaying, the big flakes over the card turning slowly
        {
            const qreal vy = front ? 0.09 + 0.07 * r[2] : 0.04 + 0.06 * r[2];
            const qreal x = Wrap(r[0] - 0.015 * t + 0.02 * std::sin(t * (0.6 + 0.8 * r[3]) + r[4] * 6.28), 0.03);
            const qreal y = Wrap(r[5] + vy * t, 0.03);
            const QColor col = SnowTints[r[6] < 0.7 ? 0 : 1];
            const QPointF at(x * W, y * H);
            if (front && i < 10)   // a crystal
            {
                const qreal size = k * (6 + 5 * r[7]);
                p.save();
                p.translate(at);
                p.rotate(r[1] * 60 + (r[2] > 0.5 ? 1 : -1) * 25 * t);
                p.setPen(QPen(Alpha(col, 0.75 * a * over(at.x(), at.y())), std::max<qreal>(1, k * 1.4), Qt::SolidLine, Qt::RoundCap));
                for (int j = 0; j < 3; j++)
                {
                    p.drawLine(QPointF(-size, 0), QPointF(size, 0));
                    p.drawLine(QPointF(size * 0.55, 0), QPointF(size * 0.8, size * 0.22));
                    p.drawLine(QPointF(size * 0.55, 0), QPointF(size * 0.8, -size * 0.22));
                    p.drawLine(QPointF(-size * 0.55, 0), QPointF(-size * 0.8, size * 0.22));
                    p.drawLine(QPointF(-size * 0.55, 0), QPointF(-size * 0.8, -size * 0.22));
                    p.rotate(60);
                }
                p.restore();
            }
            else
            {
                const qreal rad = k * (front ? 2.6 + 2.2 * r[7] : 1.0 + 1.6 * r[7]);
                p.setBrush(Alpha(col, (front ? 0.55 : 0.45 + 0.35 * r[1]) * a * over(at.x(), at.y())));
                p.drawEllipse(at, rad, rad);
            }
            drawn++;
            break;
        }
        default:  // summer: fireflies wandering in the lower part, glowing on and off
        {
            const qreal x = Wrap(r[0] + 0.012 * t * (r[1] - 0.5) + 0.05 * std::sin(t * (0.35 + 0.4 * r[1]) + r[2] * 6.28), 0.02);
            const qreal y = (front ? 0.45 : 0.30) + (front ? 0.5 : 0.65) * r[3] + 0.05 * std::sin(t * (0.45 + 0.35 * r[4]) + r[5] * 6.28)
                          - 0.02 * t * r[6];
            const qreal blink = std::pow(0.5 + 0.5 * std::sin(t * (1.4 + 1.8 * r[1]) + r[0] * 20), 2.0);
            const QPointF at(x * W, Wrap(y, 0.02) * H);
            const qreal op = (0.25 + 0.75 * blink) * a * over(at.x(), at.y());
            const qreal glow = k * (front ? 16 + 8 * r[7] : 9 + 6 * r[7]);
            if (!cacheOn)
            {
                QRadialGradient g(at, glow);
                g.setColorAt(0, Alpha(Firefly, 0.55 * op)); g.setColorAt(0.35, Alpha(Firefly, 0.18 * op)); g.setColorAt(1, Alpha(Firefly, 0));
                p.setBrush(g);
                p.drawEllipse(at, glow, glow);
            }
            else   // the same glow, drawn once as a picture (a radial gradient a firefly was the summer's cost)
            {
                if (fireflyGlow.isNull())
                {
                    fireflyGlow = QImage(96, 96, QImage::Format_ARGB32_Premultiplied);
                    fireflyGlow.fill(Qt::transparent);
                    QPainter q(&fireflyGlow);
                    q.setRenderHint(QPainter::Antialiasing);
                    QRadialGradient g(QPointF(48, 48), 48);
                    g.setColorAt(0, Alpha(Firefly, 0.55)); g.setColorAt(0.35, Alpha(Firefly, 0.18)); g.setColorAt(1, Alpha(Firefly, 0));
                    q.setPen(Qt::NoPen);
                    q.setBrush(g);
                    q.drawEllipse(QPointF(48, 48), 48, 48);
                }
                const qreal o0 = p.opacity();
                p.setOpacity(o0 * std::min<qreal>(1, op));
                p.drawImage(QRectF(at.x() - glow, at.y() - glow, glow * 2, glow * 2), fireflyGlow);
                p.setOpacity(o0);
            }
            p.setBrush(Alpha(FireflyCore, op));
            const qreal core = k * (front ? 2.4 : 1.6);
            p.drawEllipse(at, core, core);
            drawn++;
            break;
        }
        }
    }
    p.restore();
    return drawn;
}

void PlaceBanner::paintSeason(QPainter& p, int winW, int winH)
{
    // the canvas: the menu screens' area, but the card's own scale (a 680 x 576 design: it keeps the
    // card big on a sideways phone and fits an upright one's width)
    MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone);
    c.k = std::max<qreal>(0.1, std::min(c.area.width() / 680.0, c.area.height() / 576.0));
    const MenuStyle::Theme th = MenuStyle::ForPlayer(rosa);
    const qreal e = seasonClock.elapsed() / 1000.0;
    const qreal a = EaseOut(e / SeasonIn) * (1 - Clamp01((e - seasonOutAt) / SeasonOut));
    if (a <= 0) { seasonParticles = 0; return; }
    const int s = seasonCardSeason & 3;
    const QColor sc = SeasonColour(s);
    static const bool cacheOn = !getenv("IRON_NO_SEASON_CACHE");
    QElapsedTimer part;
    part.start();
    double partMs[4] = {0, 0, 0, 0};
    auto lap = [&](int i) { partMs[i] = part.nsecsElapsed() / 1e6; part.restart(); };
    p.save();
    // the backdrop: the page colour with a breath of the season's colour round the middle (summer:
    // + the sun's glow in the top-left corner); cached as one picture per window size and season
    auto paintBackdrop = [&](QPainter& q, qreal alpha) {
        QRadialGradient g(QPointF(winW / 2.0, winH * 0.42), std::max(winW, winH) * 0.75);
        g.setColorAt(0, Mix(sc, QColor(29, 36, 54), 0.16)); g.setColorAt(0.65, Duo::Bg); g.setColorAt(1, Duo::Bg);
        q.fillRect(QRectF(0, 0, winW, winH), g);
        if (s == 1 && alpha > 0)
        {
            QRadialGradient sun(QPointF(winW * 0.12, -winH * 0.08), std::max(winW, winH) * 0.55);
            sun.setColorAt(0, Alpha(Sunbeam, 0.30 * alpha)); sun.setColorAt(0.5, Alpha(Sunbeam, 0.08 * alpha)); sun.setColorAt(1, Alpha(Sunbeam, 0));
            q.fillRect(QRectF(0, 0, winW, winH), sun);
        }
    };
    if (!cacheOn)
    {
        p.setOpacity(a);
        paintBackdrop(p, 0);
        p.setOpacity(1);
    }
    else
    {
        const qreal dpr = std::max<qreal>(1, p.transform().m11());
        const QString key = QString("%1x%2|%3|%4").arg(winW).arg(winH).arg(s).arg(dpr, 0, 'f', 3);
        if (key != seasonBackKey)
        {
            seasonBackKey = key;
            seasonBack = QImage(std::max(1, int(std::ceil(winW * dpr))), std::max(1, int(std::ceil(winH * dpr))), QImage::Format_ARGB32_Premultiplied);
            seasonBack.setDevicePixelRatio(dpr);
            seasonBack.fill(Duo::Bg);
            QPainter q(&seasonBack);
            q.scale(dpr, dpr);
            paintBackdrop(q, 1);
        }
        p.setOpacity(a);
        p.drawImage(QRectF(0, 0, winW, winH), seasonBack);
        p.setOpacity(1);
    }
    lap(0);
    
    // the card: rises 18 units and settles in as it fades in
    const qreal rise = 1 - EaseOut(e / 0.6);
    const qreal cw = 560, ch = 330;
    const QPointF mid = c.area.center();
    const QRectF card(mid.x() - c.u(cw) / 2, mid.y() - c.u(ch) / 2 + c.u(18) * rise, c.u(cw), c.u(ch));
    int drawn = paintSeasonParticles(p, winW, winH, c.k, e, false, a, card);
    lap(1);
    p.setOpacity(a);
    MenuStyle::Panel(p, c, card, th);
    // a soft glow of the season's colour at the card's top, under the emblem
    {
        QRadialGradient g(QPointF(card.center().x(), card.top() + c.u(10)), c.u(220));
        g.setColorAt(0, Alpha(sc, 0.16)); g.setColorAt(1, Alpha(sc, 0));
        QPainterPath clip;
        clip.addRoundedRect(card.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), c.u(18), c.u(18));
        p.save();
        p.setClipPath(clip);
        p.fillRect(card, g);
        p.restore();
    }
    const qreal cx = card.center().x(), top = card.top();
    // the emblem: a round badge in the season's colour, its icon breathing gently
    {
        const qreal pop = EaseOut((e - 0.15) / 0.5);
        const qreal r = c.u(30) * (0.85 + 0.15 * pop);
        const QPointF ec(cx, top + c.u(60));
        p.setPen(QPen(sc, std::max<qreal>(1, c.u(2))));
        p.setBrush(Mix(sc, Duo::Card, 0.18));
        p.drawEllipse(ec, r, r);
        p.save();
        p.translate(ec);
        const qreal sway = s == 1 ? e * 12 : (s == 3 ? e * 8 : 6 * std::sin(e * 2.2));   // the sun / flake turn, leaf / blossom rock
        p.rotate(sway);
        const qreal ik = c.u(1.55) * (1 + 0.04 * std::sin(e * 3));
        p.scale(ik, ik);
        p.translate(-12, -12);
        p.setPen(QPen(Duo::Pastel, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(s == 1 ? Alpha(sc, 0.6) : QBrush(Qt::NoBrush));
        p.drawPath(SeasonIcon(s));
        p.restore();
    }
    // "THE SEASON HAS CHANGED", then the word: letters closing in from 18 to 8, a glow in the colour
    SetFont(p, c, 12, 2);
    p.setPen(Duo::Dim);
    p.drawText(QRectF(card.left(), top + c.u(102), card.width(), c.u(20)), Qt::AlignCenter, "THE SEASON HAS CHANGED");
    const qreal track = EaseOut(e / 1.0);
    SetFont(p, c, 56, 18 - 10 * track);
    const QString word = QString(SeasonWords[s]).toUpper();
    const QRectF wr(card.left() - c.u(40), top + c.u(124), card.width() + c.u(80), c.u(64));
    auto paintWord = [&](QPainter& q, const QRectF& r) {
        for (int i = 0; i < 8; i++)
        {
            const qreal ang = i * M_PI / 4, rad = c.u(3.5);
            q.setPen(Alpha(sc, 0.22));
            q.drawText(r.translated(std::cos(ang) * rad, std::sin(ang) * rad), Qt::AlignCenter, word);
        }
        q.setPen(QColor(0, 0, 0, 150));
        q.drawText(r.translated(c.u(2), c.u(3)), Qt::AlignCenter, word);
        q.setPen(Duo::Pastel);
        q.drawText(r, Qt::AlignCenter, word);
    };
    if (!cacheOn || track < 1)   // (the letters still close in: drawn as they are)
        paintWord(p, wr);
    else   // settled: one picture of the word and its glow, drawn at the card's place
    {
        const qreal dpr = std::max<qreal>(1, p.transform().m11());
        const QString key = word + "|" + sc.name() + "|" + QString::number(c.k, 'f', 4) + "|" + QString::number(dpr, 'f', 3) + "|" + p.font().family();
        const qreal m = c.u(8);
        if (key != seasonWordKey)
        {
            seasonWordKey = key;
            seasonWord = QImage(std::max(1, int(std::ceil((wr.width() + 2 * m) * dpr))), std::max(1, int(std::ceil((wr.height() + 2 * m) * dpr))),
                                QImage::Format_ARGB32_Premultiplied);
            seasonWord.setDevicePixelRatio(dpr);
            seasonWord.fill(Qt::transparent);
            QPainter q(&seasonWord);
            q.setRenderHints(p.renderHints());
            q.scale(dpr, dpr);
            q.setFont(p.font());
            paintWord(q, QRectF(m, m, wr.width(), wr.height()));
        }
        p.drawImage(QPointF(wr.left() - m, wr.top() - m), seasonWord);
    }
    // the rule (Duotone's blue to pink) growing from the middle
    {
        const qreal grow = EaseOut((e - 0.2) / 0.8), rw = c.u(380) * grow;
        QLinearGradient lg(cx - rw / 2, 0, cx + rw / 2, 0);
        lg.setColorAt(0, Alpha(Duo::Blue, 0)); lg.setColorAt(0.35, Duo::Blue); lg.setColorAt(0.65, Duo::Pink); lg.setColorAt(1, Alpha(Duo::Pink, 0));
        p.fillRect(QRectF(cx - rw / 2, top + c.u(200), rw, c.u(3)), lg);
    }
    SetFont(p, c, 16);
    p.setPen(Duo::Text);
    p.drawText(QRectF(card.left(), top + c.u(218), card.width(), c.u(24)), Qt::AlignCenter, "Some wild Pokémon change with the season");
    p.setPen(Duo::Dim);
    p.drawText(QRectF(card.left(), top + c.u(242), card.width(), c.u(24)), Qt::AlignCenter,
               phone ? "The Route Pokédex shows what lives where now" : "The Route Pokédex (P) shows what lives where now");
    // the key hint, centred at the card's foot
    {
        SetFont(p, c, 12);
        const QString hint = phone ? "Continue (or tap)" : "Continue";
        const qreal hw = QFontMetricsF(p.font()).horizontalAdvance(hint);
        const qreal total = c.u(22 + 8) + hw;
        const QRectF kb(cx - total / 2, card.bottom() - c.u(44), c.u(22), c.u(20));
        p.setPen(QPen(Duo::Line, std::max<qreal>(1, c.u(1))));
        p.setBrush(Duo::Card2);
        p.drawRoundedRect(kb, c.u(6), c.u(6));
        p.setPen(Duo::Text);
        p.drawText(kb, Qt::AlignCenter, "A");
        p.setPen(Duo::Dim);
        p.drawText(QRectF(kb.right() + c.u(8), kb.top(), hw + c.u(4), kb.height()), Qt::AlignLeft | Qt::AlignVCenter, hint);
    }
    p.setOpacity(1);
    lap(2);
    drawn += paintSeasonParticles(p, winW, winH, c.k, e, true, a, card);
    lap(3);
    seasonParticles = drawn;
    for (int i = 0; i < 4; i++) seasonPartSum[s][i] += partMs[i];
    seasonPartN[s]++;
    p.restore();
}
