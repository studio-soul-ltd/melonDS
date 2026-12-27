/*
    Duotone: a legendary's affix acts in battle: its banner over the game (AffixBanner.h).
*/
#include "AffixBanner.h"

#include <algorithm>
#include <cmath>

#include <QFontMetricsF>
#include <QPainterPath>

#include "AffixScreens.h"
#include "BattlePanel.h"
#include "DuoPaint.h"
#include "EmuInstance.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "TouchControls.h"

using DuoPaint::EaseOut;
using DuoPaint::WithAlpha;
namespace Duo = PanelStyle::Duo;

namespace
{
// Everything below is measured on a picture this high; the window's own size scales it.
constexpr qreal High = 1080, Wide = 1920;
constexpr double Slide = 0.22;                              // the cut-in's coming and going
constexpr qreal BandAt = -40, BandHigh = 330, BandTilt = 2.9;   // its middle from the window's, its height, degrees
constexpr qreal TabHigh = 84, TabRoom = 128, TabPoint = 24;     // the tab, the legendary's room in it, its point
constexpr qreal TabFoe = 144, TabOurs = 594;                // its top: ours between the open round menu (its hints end at 54%) and the message box
constexpr int GlowWide = 6;                                 // sprite pixels

double Hash(int a, int b)
{
    const double x = std::sin(a * 127.1 + b * 311.7) * 43758.5453;
    return x - std::floor(x);
}

// `s` with its middle at y; `at`: the x of its left edge, middle or right edge.
void Words(QPainter& p, const QString& s, qreal x, qreal y, qreal size, const QColor& colour, Qt::AlignmentFlag at)
{
    const qreal d = PanelStyle::DeviceScale(p);
    p.save();
    p.translate(x, y);
    p.scale(1 / d, 1 / d);      // (the pixel font in whole device pixels)
    p.setFont(PanelStyle::DeviceGameFont(p, size, d));
    const qreal w = 4000, h = size * d * 2, left = at == Qt::AlignLeft ? 0 : at == Qt::AlignRight ? -w : -w / 2;
    const QRectF r(left, -h / 2, w, h);
    p.setPen(WithAlpha(Duo::Edge, 0.85));
    p.drawText(r.translated(size * d * 0.06, size * d * 0.08), at | Qt::AlignVCenter, s);
    p.setPen(colour);
    p.drawText(r, at | Qt::AlignVCenter, s);
    p.restore();
}

// A sprite's picture `scale` times as big, in whole device pixels, with its pixel `origin` at (x, y).
void Sprite(QPainter& p, const QImage& img, QPointF origin, qreal x, qreal y, qreal scale, bool flip, bool smooth = false)
{
    const qreal d = PanelStyle::DeviceScale(p), k = std::max<qreal>(1, std::round(scale * d)) / d;
    p.save();
    p.translate(x, y);
    p.scale(flip ? -k : k, k);
    p.setRenderHint(QPainter::SmoothPixmapTransform, smooth);
    p.drawImage(QRectF(-origin, QSizeF(img.size())), img);
    p.restore();
}

// A soft light in the shape of a picture, GlowWide pixels wider on every side.
QImage Glow(const QImage& picture, const QColor& colour)
{
    QImage out(picture.size() + QSize(2 * GlowWide, 2 * GlowWide), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const QImage shape = DuoPaint::Tinted(picture, colour, 1);
    QPainter p(&out);
    p.setOpacity(0.09);
    for (int dy = -GlowWide; dy <= GlowWide; dy += 2)
        for (int dx = -GlowWide; dx <= GlowWide; dx += 2)
            if (dx * dx + dy * dy <= GlowWide * GlowWide) p.drawImage(GlowWide + dx, GlowWide + dy, shape);
    return out;
}
}

void AffixBanner::frame(const AppFrame& f)
{
    AffixStage::Frame next = battle.stageFrame();
    next.now = host.clock().nowMs() / 1000.0;
    next.fast = f.inst && f.inst->ironFastForward;
    shows.frame(next);
    if (!next.battle)
    {
        front = nullptr;
        pictures.clear();
    }
    if (const int tier = shows.takeEntrance()) battle.playEntrance(f.nds, tier);
    if (const auto b = now())
        if (const AffixLook* look = AffixLook::Of(b->affix)) front = pictureOf(f.nds, look->species);
    if (const AffixLook* look = AffixLook::Of(shows.takeCry()); look && f.inst) f.inst->ironMusic.playCry(f.nds, look->species, true);
}

// null: none (no game card in, or no such sprite in it)
const PokeSprite::Anim* AffixBanner::pictureOf(melonDS::NDS* nds, int species)
{
    const auto [it, isNew] = pictures.try_emplace(species);
    auto* cart = nds->NDSCartSlot.GetCart();
    if (isNew && cart)
    {
        sprites.setRom(cart->GetROM(), cart->GetROMLength());
        PokeSprite::Anim back;
        if (!sprites.render(species, 0, false, false, false, it->second, back)) it->second = {};
    }
    return it->second.ok ? &it->second : nullptr;
}

// The small tab comes out of the window's own edge; on a phone that is where the controls are, so
// there it comes out beside them.
AppArea AffixBanner::area() const
{
    return TouchControls::PhoneLayout() ? AppArea::Safe : AppArea::Full;
}

bool AffixBanner::animating()
{
    return visible() || drawn;
}

void AffixBanner::paint(QPainter& p, const AppView& v)
{
    const auto b = now();
    if (v.keeps()) drawn = b.has_value();
    const AffixLook* look = b ? AffixLook::Of(b->affix) : nullptr;
    if (!look) return;
    const qreal k = std::min(v.winW / Wide, v.winH / High);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (b->first)
    {
        p.fillRect(QRectF(0, 0, v.winW, v.winH), WithAlpha(Duo::Edge, 0.5 * std::min({b->since / 0.14, (AffixStage::BannerTime - b->since) / Slide, 1.0})));
        p.translate(v.winW / 2.0, v.winH / 2.0);
        p.scale(k, k);
        paintCutIn(p, *b, *look, v.winW / k / 2);
    }
    else
    {
        p.setClipRect(v.area);
        p.translate(b->ours ? v.area.left() : v.area.right(), v.winH / 2.0 + ((b->ours ? TabOurs : TabFoe) - High / 2) * v.winH / High);
        p.scale(k, k);
        paintTab(p, *b, *look);
    }
    p.restore();
}

// Round the window's middle, High units high. Ours comes from the left, a foe's from the right.
void AffixBanner::paintCutIn(QPainter& p, const AffixStage::Banner& b, const AffixLook& look, qreal halfWide) const
{
    const double t = b.since, in = EaseOut(t / Slide), out = EaseOut((t - AffixStage::BannerTime + Slide) / Slide);
    const double open = std::clamp(std::min(t / 0.14, (AffixStage::BannerTime - t) / Slide), 0.0, 1.0);
    const int dir = b.ours ? 1 : -1;
    const QColor deep(look.deep), main(look.main), light(look.light);
    const qreal half = halfWide * 1.15, h = BandHigh * open;

    p.save();
    p.translate(0, BandAt);
    p.rotate(-BandTilt * dir);
    const QRectF band(-half, -h / 2, 2 * half, h);
    QLinearGradient fill(-half * dir, 0, half * dir, 0);
    fill.setColorAt(0, deep);
    fill.setColorAt(0.55, deep);
    fill.setColorAt(1, Duo::Bg);
    p.fillRect(band, fill);
    p.save();
    p.setClipRect(band, Qt::IntersectClip);
    for (int i = 0; i < 34; i++)    // the streaks running past
    {
        const double run = t * (1.6 + Hash(i, 1)) + Hash(i, 2), along = run - std::floor(run), length = 240 + 260 * Hash(i, 6);
        const qreal x = (-half - length + along * (2 * half + length)) * dir;
        p.fillRect(QRectF(dir > 0 ? x : x - length, (Hash(i, 3) - 0.5) * BandHigh, length, 4 + int(6 * Hash(i, 7))),
                   WithAlpha(i % 3 ? main : light, 0.22 + 0.4 * Hash(i, 4)));
    }
    p.restore();
    p.fillRect(QRectF(-half, -h / 2 - 7, 2 * half, 9), main);
    p.fillRect(QRectF(-half, h / 2 - 2, 2 * half, 9), main);
    p.restore();

    if (front)
    {
        const double shake = t > 0.25 && t < 0.9 ? std::sin(t * 75) * 8 * (1 - (t - 0.25) / 0.65) : 0;    // (its cry)
        const QImage& picture = front->frames[front->frameAt(qint64(t * 60))];
        const qreal scale = std::clamp(std::floor(480.0 / picture.height()), 5.0, 9.0);
        const qreal x = dir * (-460 - 700 * (1 - in) + 1300 * out + t * 26) + shake, y = BandAt - 10;
        const QPointF middle(picture.width() / 2.0, picture.height() / 2.0);
        Sprite(p, Glow(picture, main), middle + QPointF(GlowWide, GlowWide), x, y, scale, b.ours, true);
        Sprite(p, picture, middle, x, y, scale, b.ours);
    }

    const double words = EaseOut((t - 0.12) / 0.2);
    const qreal x = dir * (270 + 600 * (1 - words) + 1200 * out);
    p.setOpacity(words * (1 - out));
    const auto affix = AffixScreens::affixOf(b.affix);
    Words(p, b.who, x, BandAt - 86, 32, Duo::Text, Qt::AlignHCenter);
    Words(p, affix ? affix->name : QString(), x, BandAt - 22, 58, light, Qt::AlignHCenter);
    Words(p, b.says, x, BandAt + 56, 42, Duo::Text, Qt::AlignHCenter);
}

// From the edge it comes from at x 0, its top at y 0. Ours points right, a foe's left.
void AffixBanner::paintTab(QPainter& p, const AffixStage::Banner& b, const AffixLook& look) const
{
    const auto affix = AffixScreens::affixOf(b.affix);
    const QString words = affix ? affix->name : QString();
    const qreal d = PanelStyle::DeviceScale(p), size = std::max<qreal>(27, PanelStyle::MinTextPx(9) / p.worldTransform().m22());
    const qreal wide = std::round(QFontMetricsF(PanelStyle::DeviceGameFont(p, size, d)).horizontalAdvance(words) / d) + TabRoom + 62;
    const double t = b.since, out = EaseOut(t / 0.2) - EaseOut((t - AffixStage::BannerTime + AffixStage::TabAway) / AffixStage::TabAway);
    const int dir = b.ours ? 1 : -1;
    p.translate(-dir * wide * (1 - out), 0);

    QPainterPath tab;
    tab.addPolygon(QPolygonF({{-10.0 * dir, 0}, {(wide - TabPoint) * dir, 0}, {wide * dir, TabHigh / 2}, {(wide - TabPoint) * dir, TabHigh}, {-10.0 * dir, TabHigh}}));
    tab.closeSubpath();
    p.fillPath(tab, WithAlpha(Duo::Panel, 0.95));
    QLinearGradient fill(0, 0, dir * (TabRoom + 70), 0);
    fill.setColorAt(0, QColor(look.deep));
    fill.setColorAt(0.45, QColor(look.deep));
    fill.setColorAt(1, WithAlpha(QColor(look.deep), 0));
    p.fillPath(tab, fill);

    if (front)
    {
        p.save();
        p.setClipPath(tab, Qt::IntersectClip);
        const QImage& picture = front->frames.front();
        const QRectF box = PokeSprite::DrawnRect(picture);
        const qreal scale = std::max<qreal>(1, std::round(2 * d)) / d, high = box.height() * scale;
        // the face near the middle, never an empty strip above or below; the body goes on towards the edge
        const qreal top = high <= TabHigh - 6 ? (TabHigh - high) / 2
                                              : std::max(TabHigh - 2 - high, std::min<qreal>(5, TabHigh * 0.47 - look.faceY * scale));
        const qreal at = std::clamp((box.width() - look.faceX) * scale + 6, TabRoom / 2, TabRoom - 40);
        const qreal hop = t > 0.2 && t < 0.65 ? -std::round(std::abs(std::sin((t - 0.2) * 14)) * 2) * 2 : 0;
        const QPointF origin(box.left() + look.faceX, box.top());
        p.setOpacity(0.55);
        Sprite(p, DuoPaint::Tinted(picture, Duo::Edge, 1), origin, at * dir + 3 * dir, top + hop + 3, scale, b.ours);
        p.setOpacity(1);
        Sprite(p, picture, origin, at * dir, top + hop, scale, b.ours);
        // the body fades out before the words
        QLinearGradient end((TabRoom - 22) * dir, 0, (TabRoom + 8) * dir, 0);
        end.setColorAt(0, WithAlpha(Duo::Panel, 0));
        end.setColorAt(1, Duo::Panel);
        p.fillRect(QRectF(dir > 0 ? TabRoom - 22 : -wide, 0, wide - TabRoom + 22, TabHigh), end);
        p.restore();
    }
    p.setPen(QPen(QColor(look.main), 3));
    p.setBrush(Qt::NoBrush);
    p.drawPath(tab);
    Words(p, words, (TabRoom + 12) * dir, TabHigh / 2, size, Duo::Text, b.ours ? Qt::AlignLeft : Qt::AlignRight);
}

QJsonObject AffixBanner::state() const
{
    QJsonObject o = shows.state();
    o["picture"] = front && visible();
    return o;
}
