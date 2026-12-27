/*
    Duotone: a Pokemon in its outfit, as the dressing room shows it (GPL-3.0, same as melonDS): DressedFigure.h.
*/
#include "DressedFigure.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <QPainterPath>
#include <QRadialGradient>

#include "GameData.h"
#include "PanelStyle.h"

using namespace melonDS;

namespace
{
const int ShadowRows = 4, ShadowGap = 4;     // a foot: what is drawn in the lowest rows; closer than this is one foot
const qreal ShadowDepth = 0.62, ShadowFlat = 3.2;   // its darkness, half its height
const qreal GlassAir = 0.03;                 // left free between the mirror's frame and the Pokemon, of the glass's width
const int MostOutlines = 24;                 // kept at once
}

void DressedFigure::setRom(const u8* rom, u32 len)
{
    if (!sprites.hasRom()) GameData::SpriteForms(sprites);
    sprites.setRom(rom, len);
    outfits.setRom(rom, len);
}

bool DressedFigure::set(const DuoMon& mon, int wantedForm)
{
    dressed.clear();
    outlines.clear();
    front = back = {};
    species = mon.species;
    form = outfits.spriteForm(species, wantedForm);
    if (!sprites.hasRom()) return false;
    return sprites.render(species, wantedForm, mon.gender == 1, mon.shiny != 0, mon.egg != 0, front, back);
}

void DressedFigure::wear(const DuoOutfit& outfit)
{
    if (!std::memcmp(&outfit, &worn, sizeof worn)) return;   // (bytes alone: no gaps)
    worn = outfit;
    dressed.clear();
    outlines.clear();
}

QRect DressedFigure::box() const { return back.ok ? front.box.united(back.box) : front.box; }

const DressedFigure::Frame& DressedFigure::frame(bool wantBack, long long step)
{
    const PokeSprite::Anim& loop = side(wantBack);
    const int at = loop.frameAt(step);
    auto [kept, fresh] = dressed.try_emplace({wantBack, at});
    if (fresh && at >= 0 && at < int(loop.frames.size()))
    {
        PokeSprite::Anim one = loop;
        one.frames = {loop.frames[size_t(at)]};
        one.poses = {loop.poses[size_t(at)]};
        one.dur = {1};
        one.total = 1;
        const OutfitDraw::Side which{species, form, wantBack && back.ok};
        const PokeSprite::Anim out = outfits.dress(one, which, worn);
        kept->second = {out.frames.front(), out.box, outfits.place(one.poses.front(), which, worn)};
    }
    return kept->second;
}

void DressedFigure::paint(QPainter& p, bool wantBack, long long step, qreal width)
{
    if (!ok()) return;
    const Frame& f = frame(wantBack, step);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.scale(width, 1);
    p.drawImage(QRectF(f.box), f.picture);
    p.restore();
}

void DressedFigure::paintShadow(QPainter& p, bool wantBack, qreal width)
{
    if (!ok()) return;
    const PokeSprite::Anim& loop = side(wantBack);
    const QImage& still = loop.frames.front();   // (the first frame's feet: the shadow doesn't tremble with the loop)
    // (its own lowest row: the picture is as tall as the whole loop, and another frame may reach lower)
    auto drawnAt = [&still](int x, int y) { return qAlpha(still.pixel(x, y)) > 127; };
    int rows = still.height();
    auto empty = [&](int y) { for (int x = 0; x < still.width(); x++) if (drawnAt(x, y)) return false; return true; };
    while (rows > 0 && empty(rows - 1)) rows--;
    const int bottom = loop.box.top() + rows;
    // the columns with something in the lowest rows, as runs: a run a foot
    std::vector<std::pair<int, int>> feet;
    for (int x = 0; x < still.width(); x++)
    {
        bool drawn = false;
        for (int y = std::max(0, rows - ShadowRows); y < rows; y++) drawn = drawn || drawnAt(x, y);
        if (!drawn) continue;
        if (!feet.empty() && x - feet.back().second <= ShadowGap) feet.back().second = x;
        else feet.emplace_back(x, x);
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const qreal ground = std::min(bottom, 2);   // (one in the air throws it on the stage)
    for (const auto& [from, to] : feet)
    {
        const qreal half = ((to - from + 1) / 2.0 + 3) * width, mid = (loop.box.left() + (from + to + 1) / 2.0) * width;
        p.save();
        p.translate(mid, ground - 1);
        p.scale(std::max(0.5, half), ShadowFlat);
        QRadialGradient g(QPointF(), 1);
        QColor dark = Qt::black;
        for (const auto& [at, much] : {std::pair(0.0, 1.0), std::pair(0.55, 0.7), std::pair(1.0, 0.0)})
        {
            dark.setAlphaF(float(ShadowDepth * much));
            g.setColorAt(at, dark);
        }
        p.setBrush(g);
        p.drawEllipse(QPointF(), 1, 1);
        p.restore();
    }
    p.restore();
}

void DressedFigure::paintReflection(QPainter& p, const QPolygonF& glass, const QPointF& feet, qreal most, bool wantBack, long long step, qreal width)
{
    if (!ok() || glass.size() != 4) return;
    // the upright rectangle that is glass whatever its slant, and a little air
    const qreal left = std::max(glass[0].x(), glass[3].x()), right = std::min(glass[1].x(), glass[2].x());
    const qreal top = std::max(glass[0].y(), glass[1].y()), bottom = std::min(glass[2].y(), glass[3].y());
    const qreal air = (right - left) * GlassAir;
    if (right - left <= 2 * air || feet.y() - top <= air) return;
    // what it takes with all it wears, in every frame seen so far (so it doesn't grow and shrink with the
    // loop), and undressed, so a small prop doesn't change its size
    frame(wantBack, step);
    QRect all = side(wantBack).box;
    for (const auto& [key, f] : dressed) if (key.first == wantBack) all = all.united(f.box);
    qreal k = std::min({most, (right - left - 2 * air) / all.width(), (feet.y() - top - air) / std::max(1, -all.top())});
    if (const int below = all.top() + all.height(); below > 0) k = std::min(k, (bottom - feet.y()) / below);
    // (a mirror swaps left and right; a wide one steps aside rather than being cut)
    const qreal x = std::clamp(feet.x(), left + air + (all.left() + all.width()) * k, right - air + all.left() * k);
    p.save();
    QPainterPath pane;
    pane.addPolygon(glass);
    pane.closeSubpath();
    p.setClipPath(pane, Qt::IntersectClip);
    p.translate(x, feet.y());
    p.scale(-k, k);
    paintShadow(p, wantBack, width);
    paint(p, wantBack, step, width);
    p.restore();
}

std::optional<OutfitDraw::Placed> DressedFigure::placed(int slot, bool wantBack, long long step)
{
    if (ok())
        for (const OutfitDraw::Placed& p : frame(wantBack, step).placed)
            if (p.slot == slot) return p;
    return std::nullopt;
}

QImage DressedFigure::maskOf(const OutfitDraw::Placed& p, QPoint& corner)
{
    const QRect box = p.at.mapRect(QRectF(p.picture.rect())).toAlignedRect();
    corner = box.topLeft();
    QImage out(box.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter q(&out);
    q.translate(-corner);
    q.setTransform(p.at, true);
    q.drawImage(0, 0, p.picture);
    return out;
}

void DressedFigure::paintOutline(QPainter& p, int slot, bool wantBack, long long step, const QColor& colour, qreal line)
{
    const auto prop = placed(slot, wantBack, step);
    const qreal k = PanelStyle::DeviceScale(p);   // (device pixels a sprite's pixel: the line is as sharp as the screen)
    if (!prop || k <= 0) return;
    if (int(outlines.size()) > MostOutlines) outlines.clear();
    auto [kept, fresh] = outlines.try_emplace({wantBack, side(wantBack).frameAt(step), slot, int(k * 16)});
    if (fresh)
    {
        QPoint corner;
        const QImage mask = maskOf(*prop, corner);
        const int wide = std::max(1, int(std::lround(line * k)));
        const QSize size(int(mask.width() * k) + 2 * wide, int(mask.height() * k) + 2 * wide);
        const QRectF at(wide, wide, mask.width() * k, mask.height() * k);
        QImage ring(size, QImage::Format_ARGB32_Premultiplied);
        ring.fill(Qt::transparent);
        QPainter q(&ring);
        for (int n = 0; n < 16; n++)   // (a square's corners too: the line steps as the pixels do)
        {
            const qreal a = n * M_PI / 8;
            q.drawImage(at.translated(std::clamp(std::cos(a) * 1.42, -1.0, 1.0) * wide, std::clamp(std::sin(a) * 1.42, -1.0, 1.0) * wide), mask);
        }
        q.setCompositionMode(QPainter::CompositionMode_SourceIn);
        q.fillRect(ring.rect(), colour);
        q.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        q.drawImage(at, mask);
        q.end();
        kept->second = {ring, QPointF(corner) - QPointF(wide, wide) / k};
    }
    const auto& [ring, corner] = kept->second;
    p.drawImage(QRectF(corner, QSizeF(ring.size()) / k), ring);
}

int DressedFigure::slotAt(const QPointF& at, bool wantBack, long long step, qreal near)
{
    if (!ok()) return -1;
    const std::vector<OutfitDraw::Placed>& all = frame(wantBack, step).placed;
    int best = -1;
    qreal closest = near * near;
    for (auto p = all.rbegin(); p != all.rend(); ++p)   // the topmost first
    {
        QPoint corner;
        const QImage mask = maskOf(*p, corner);
        for (int y = 0; y < mask.height(); y++)
            for (int x = 0; x < mask.width(); x++)
            {
                if (qAlpha(mask.pixel(x, y)) < 128) continue;
                const QPointF off = QPointF(corner) + QPointF(x + 0.5, y + 0.5) - at;
                const qreal far = off.x() * off.x() + off.y() * off.y();
                if (far <= 0.5) return p->slot;   // right on it
                if (far < closest) { closest = far; best = p->slot; }
            }
    }
    return best;
}
