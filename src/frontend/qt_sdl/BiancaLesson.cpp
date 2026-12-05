/*
    Duotone: Bianca's lesson, the Champion Purrloin of her demo (GPL-3.0, same as melonDS). See
    BiancaLesson.h.
*/
#include "BiancaLesson.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <QJsonArray>
#include <QLinearGradient>
#include <QPainterPath>
#include <QRadialGradient>

#include "NDS.h"
#include "PanelStyle.h"
#include "StatTraining.h"

using namespace melonDS;
namespace Duo = PanelStyle::Duo;

namespace
{
// the game's facts (CaughtScreen.cpp: the battle's BtlSetup = the heap block "btl_setup.c")
const char SetupName[] = "btl_setup.c";
const u32 HeapNameToData[2] = {0x18, 0x1C}, HeapNameFromHeader = 0x14;
const u16 HeapUsed = 0x5544;
const u32 SetupType = 0x0, SetupFoeParty = 0x28;
const u32 TypeCaptureDemo = 4;   // BtlSetup +0: 4 = the catching demo (src/code/engine/relay.cpp)
const int Purrloin = 509;

// the show's timeline (seconds from "A wild ... appeared!"; emulated frames / 60)
const qreal DimIn = 0.3, DimHold = 4.3, DimOut = 5.0;
const qreal RibbonIn = 0.35, RibbonSwept = 0.75, RibbonLeave = 3.4, RibbonGone = 3.8;
const qreal BubbleIn = 0.9, BubbleOut = 4.6;
const int BurstFrame = 8;           // the IronFx Champion burst (its own 1.2 s)
const int LengthFrames = int(DimOut * 60);
// Bianca's line (the lead's own example, 2026-12-03: LEAD may change it)
const char* const BiancaLine = "Oh my gosh, it's a Champion! This little guy must be really good!";

bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
u32 Rd32(NDS* nds, u32 a) { u32 v; std::memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; }
qreal Ease(qreal x) { x = std::clamp<qreal>(x, 0, 1); return 1 - std::pow(1 - x, 3); }
qreal Ramp(qreal t, qreal a, qreal b) { return std::clamp<qreal>((t - a) / (b - a), 0, 1); }
// a fixed pseudo-random number in [0, 1) per (i, k)
qreal Hash(int i, int k)
{
    u32 h = u32(i) * 0x9E3779B1u ^ u32(k) * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return (h & 0xFFFFFF) / qreal(0x1000000);
}
QColor A(QColor c, qreal a) { c.setAlphaF(std::clamp<qreal>(a, 0, 1)); return c; }
}

u32 ChampionDemo::findDemoSetup(NDS* nds) const
{
    const u8* ram = nds->MainRAM;
    const u32 size = std::min<u32>(nds->MainRAMMask + 1, 0x400000);
    const u32 len = sizeof(SetupName);
    for (u32 o = HeapNameFromHeader; o + len <= size; o += 4)
    {
        if (ram[o] != 'b' || std::memcmp(ram + o, SetupName, len) != 0) continue;
        u16 used;
        std::memcpy(&used, ram + o - HeapNameFromHeader, 2);
        if (used != HeapUsed) continue;
        for (u32 d : HeapNameToData)
        {
            const u32 s = 0x02000000 + o + d;
            const u32 party = Rd32(nds, s + SetupFoeParty);
            if (!InRAM(party) || Rd32(nds, party) != 6 || Rd32(nds, party + 4) > 6) continue;
            if (Rd32(nds, s + SetupType) == TypeCaptureDemo) return s;
        }
    }
    return 0;
}

void ChampionDemo::frame(NDS* nds, bool loaded, bool onNow, bool showMessage, const QString& message,
                         const std::vector<QRectF>& sprites)
{
    if (!loaded)
    {
        isDemo = running = burstDue = done = false;
        setup = 0;
        scan = frames = 0;
        return;
    }
    on = onNow;
    if (!isDemo && !done && (scan++ % 20) == 0)
    {
        setup = anyBattle ? 0 : findDemoSetup(nds);
        if (setup || anyBattle)
        {
            isDemo = true;
            foeSpecies = Purrloin;
            const u32 party = setup ? Rd32(nds, setup + SetupFoeParty) : 0;
            if (InRAM(party) && Rd32(nds, party + 4) >= 1)
            {
                u8 pk[220];
                for (int i = 0; i < 220; i++) pk[i] = nds->MainRAM[(party + 8 + i) & nds->MainRAMMask];
                StatTraining::Mon m;
                bool nick = false, egg = false;
                if (StatTraining::ReadPartyMon(pk, m, nick, egg) && m.species > 0) foeSpecies = m.species;
            }
        }
    }
    if (!isDemo || !on) return;
    if (!running && !done && showMessage && message.contains("appeared"))
    {
        running = true;
        frames = 0;
        starts++;
    }
    if (!running) return;
    // the foe's sprite: the one furthest up and right (not the opening's full-screen wipe, not specks)
    qreal best = 1e9;
    for (const QRectF& r : sprites)
    {
        if (r.width() < 8 || r.height() < 8 || (r.width() > 240 && r.height() > 180)) continue;
        const qreal score = r.center().y() - r.center().x() / 2;
        if (score < best) { best = score; spot = r; }
    }
    frames++;
    if (frames == BurstFrame)
    {
        burstDue = true;
        const QPointF c = spot.isEmpty() ? QPointF(190, 74) : spot.center();   // (its usual place: a wild single's foe)
        burstX = float(c.x());
        burstY = float(c.y());
    }
    if (frames >= LengthFrames) { running = false; done = true; }
}

bool ChampionDemo::takeBurst(float& x, float& y)
{
    if (!burstDue) return false;
    burstDue = false;
    x = burstX;
    y = burstY;
    return true;
}

// the dim with its spotlight, the rays and twinkles: under the battle UI
void ChampionDemo::paintBack(QPainter& p, const QTransform& top, int winW, int winH) const
{
    if (!running) return;
    const qreal T = t();
    const qreal a = Ease(Ramp(T, 0, DimIn)) * (1 - Ease(Ramp(T, DimHold, DimOut)));
    const QRectF sr = top.mapRect(spot.isEmpty() ? QRectF(166, 44, 48, 60) : spot);
    const QPointF c = sr.center();
    const qreal R = std::max<qreal>({sr.width(), sr.height(), winH * 0.12}) * 0.95;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    // "zone everything out, spotlight Purrloin" (the lead): dark everywhere but round it
    QRadialGradient g(c, R * 2.4);
    g.setColorAt(0, QColor(0, 0, 0, 0));
    g.setColorAt(0.28, QColor(0, 0, 0, 0));
    g.setColorAt(0.55, A(QColor(6, 6, 14), 0.55 * a));
    g.setColorAt(1, A(QColor(6, 6, 14), 0.8 * a));
    p.fillRect(QRectF(0, 0, winW, winH), g);
    // a soft pink light on it
    QRadialGradient glow(c, R * 1.3);
    glow.setColorAt(0, A(Duo::Pink, 0.22 * a));
    glow.setColorAt(1, A(Duo::Pink, 0));
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    p.fillRect(QRectF(c.x() - R * 1.3, c.y() - R * 1.3, R * 2.6, R * 2.6), glow);
    // rays turning slowly behind it (from outside its body outwards)
    const int rays = 14;
    for (int i = 0; i < rays; i++)
    {
        const qreal ang = (i * 360.0 / rays + T * 14) * M_PI / 180, half = (2.2 + 1.4 * Hash(i, 1)) * M_PI / 180;
        const qreal pulse = 0.55 + 0.45 * std::sin(T * 3 + i * 1.7);
        const qreal r0 = R * 0.62, r1 = R * (2.0 + 0.8 * Hash(i, 2));
        QPainterPath ray;
        ray.moveTo(c + QPointF(std::cos(ang - half), std::sin(ang - half)) * r0);
        ray.lineTo(c + QPointF(std::cos(ang - half * 2.2), std::sin(ang - half * 2.2)) * r1);
        ray.lineTo(c + QPointF(std::cos(ang + half * 2.2), std::sin(ang + half * 2.2)) * r1);
        ray.lineTo(c + QPointF(std::cos(ang + half), std::sin(ang + half)) * r0);
        ray.closeSubpath();
        QRadialGradient rg(c, r1);
        rg.setColorAt(r0 / r1, A(Duo::Pink, 0.32 * a * pulse));
        rg.setColorAt(1, A(Duo::Pink, 0));
        p.fillPath(ray, rg);
    }
    // the little shine: four-point twinkles round it, each blinking on its own
    for (int i = 0; i < 12; i++)
    {
        const qreal ang = Hash(i, 3) * 2 * M_PI, dist = R * (0.55 + 0.9 * Hash(i, 4));
        const qreal ph = std::fmod(T * (0.9 + 0.8 * Hash(i, 5)) + Hash(i, 6), 1.0);
        const qreal tw = std::sin(ph * M_PI);
        if (tw <= 0.05) continue;
        const qreal s = R * (0.06 + 0.07 * Hash(i, 7)) * tw;
        const QPointF q = c + QPointF(std::cos(ang), std::sin(ang) * 0.8) * dist;
        QPainterPath star;
        star.moveTo(q + QPointF(0, -s * 2));
        star.quadTo(q, q + QPointF(s * 2, 0));
        star.quadTo(q, q + QPointF(0, s * 2));
        star.quadTo(q, q + QPointF(-s * 2, 0));
        star.quadTo(q, q + QPointF(0, -s * 2));
        p.fillPath(star, A(i % 3 ? QColor(255, 255, 255) : Duo::Pink.lighter(130), 0.95 * a * tw));
    }
    p.restore();
}

// the CHAMPION ribbon sweeping across, Bianca's card: over the battle UI
void ChampionDemo::paintFront(QPainter& p, const QTransform& top, int winW, int winH, bool phone) const
{
    (void)top;
    if (!running) return;
    const qreal T = t();
    const qreal k = std::min(winW / (phone ? 1280.0 : 1024.0), winH / 576.0);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    // the ribbon: a slanted pink band from off the left to across the screen, then on off the right
    if (T >= RibbonIn && T <= RibbonGone)
    {
        const qreal in = Ease(Ramp(T, RibbonIn, RibbonSwept)), out = Ease(Ramp(T, RibbonLeave, RibbonGone));
        const qreal dx = (-1.3 + 1.3 * in + 1.3 * out) * winW;
        const qreal bandH = 92 * k, cy = winH * 0.6;
        p.save();
        p.translate(winW / 2.0 + dx, cy);
        p.rotate(-8);
        const QRectF band(-winW * 0.85, -bandH / 2, winW * 1.7, bandH);
        QLinearGradient fill(band.topLeft(), band.bottomLeft());
        fill.setColorAt(0, Duo::Pink.lighter(112));
        fill.setColorAt(1, Duo::Pink.darker(108));
        p.fillRect(band.translated(0, 6 * k), QColor(0, 0, 0, 70));
        p.fillRect(band, fill);
        p.fillRect(QRectF(band.left(), band.top(), band.width(), 3 * k), QColor(255, 255, 255, 235));
        p.fillRect(QRectF(band.left(), band.bottom() - 3 * k, band.width(), 3 * k), QColor(255, 255, 255, 235));
        // a light glint along it once it's in
        const qreal gl = Ramp(T, RibbonSwept, RibbonSwept + 0.7);
        if (gl > 0 && gl < 1)
        {
            const qreal x = -winW * 0.6 + gl * winW * 1.2;
            QLinearGradient s(QPointF(x - 60 * k, 0), QPointF(x + 60 * k, 0));
            s.setColorAt(0, QColor(255, 255, 255, 0));
            s.setColorAt(0.5, QColor(255, 255, 255, 120));
            s.setColorAt(1, QColor(255, 255, 255, 0));
            p.fillRect(band, s);
        }
        QFont f = p.font();
        PanelStyle::SetGameFont(f, std::max(8, int(62 * k)));
        f.setLetterSpacing(QFont::AbsoluteSpacing, 6 * k);
        p.setFont(f);
        const QFontMetricsF fm(f);
        const qreal w = fm.horizontalAdvance("CHAMPION");
        PanelStyle::OutlinedText(p, QRect(int(-w / 2 - 10 * k), int(band.top()), int(w + 20 * k), int(bandH)), Qt::AlignCenter, "CHAMPION",
                                 QColor(255, 255, 255), QColor(120, 30, 70));
        QFont sf = p.font();
        PanelStyle::SetGameFont(sf, std::max(6, int(18 * k)));
        sf.setLetterSpacing(QFont::AbsoluteSpacing, 0);
        p.setFont(sf);
        p.setPen(QColor(70, 16, 44));
        p.drawText(QRectF(-w / 2 - 200 * k, band.top(), 180 * k, bandH), Qt::AlignRight | Qt::AlignVCenter, "a wild");
        p.drawText(QRectF(w / 2 + 20 * k, band.top(), 220 * k, bandH), Qt::AlignLeft | Qt::AlignVCenter,
                   foeSpecies == Purrloin ? QString("Purrloin!") : QString("appeared!"));
        p.restore();
    }
    // Bianca's card over the battle's text box (bottom left)
    const qreal b = Ease(Ramp(T, BubbleIn, BubbleIn + 0.25)) * (1 - Ease(Ramp(T, BubbleOut - 0.3, BubbleOut)));
    if (b > 0)
    {
        p.setOpacity(b);
        const QRectF card(20 * k, winH - 136 * k + 10 * k * (1 - b), 560 * k, 80 * k);
        QPainterPath path;
        path.addRoundedRect(card, 14 * k, 14 * k);
        p.fillPath(path.translated(0, 4 * k), QColor(0, 0, 0, 80));
        p.fillPath(path, QColor(20, 22, 32, 240));
        p.setPen(QPen(Duo::Line, std::max<qreal>(1, 2 * k)));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        const QRectF chip(card.left() + 18 * k, card.top() - 12 * k, 76 * k, 24 * k);
        QPainterPath cp;
        cp.addRoundedRect(chip, 12 * k, 12 * k);
        p.fillPath(cp, Duo::Pink);
        QFont f = p.font();
        PanelStyle::SetGameFont(f, std::max(6, int(13 * k)));
        p.setFont(f);
        p.setPen(QColor(40, 12, 28));
        p.drawText(chip, Qt::AlignCenter, "Bianca");
        PanelStyle::SetGameFont(f, std::max(6, int(17 * k)));
        p.setFont(f);
        p.setPen(Duo::Text);
        p.drawText(card.adjusted(24 * k, 14 * k, -24 * k, -10 * k), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, BiancaLine);
    }
    p.restore();
}

QJsonObject ChampionDemo::state() const
{
    return QJsonObject{{"demo", isDemo}, {"on", on}, {"running", running}, {"done", done}, {"t", t()},
                       {"species", foeSpecies}, {"starts", starts}, {"setup", qint64(setup)}, {"any_battle", anyBattle},
                       {"spot", QJsonArray{spot.x(), spot.y(), spot.width(), spot.height()}}};
}
