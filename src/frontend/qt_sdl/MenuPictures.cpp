/*
    Duotone: kept pictures of what the menus draw the same way paint after paint (GPL-3.0, same as
    melonDS). See MenuPictures.h.
*/
#include "MenuPictures.h"

#include <algorithm>
#include <cstddef>

#include <QImage>
#include <QPaintDevice>
#include <QPainter>
#include <QTransform>

namespace MenuPictures
{
namespace
{
constexpr std::size_t MaxKept = 48;
constexpr long long MaxBytes = 64LL << 20;
constexpr std::size_t Remembered = 64;   // the misses remembered (a second one makes a picture)

struct Key
{
    std::vector<qreal> caller;
    QTransform toPicture;   // logical -> the picture's pixels: the painter's, less a whole-pixel shift
    QSize size;
    qreal dpr = 1;
    bool operator==(const Key& o) const { return size == o.size && dpr == o.dpr && toPicture == o.toPicture && caller == o.caller; }
};

struct Kept
{
    Key key;
    QImage picture;
    unsigned long long used = 0;
};

struct Pictures
{
    std::vector<Kept> kept;
    std::vector<Key> missed;   // a ring of Remembered
    std::size_t missedNext = 0;
    unsigned long long uses = 0;
    long long bytes = 0;
    Counts counts;
};
thread_local Pictures Here;

const QImage* Find(Pictures& pp, const Key& key)
{
    for (Kept& k : pp.kept)
        if (k.key == key) { k.used = ++pp.uses; return &k.picture; }
    return nullptr;
}

// a miss: remembered the first time (nullptr), made the second
const QImage* Make(Pictures& pp, const Key& key, const std::function<void(QPainter&)>& draw)
{
    auto seen = std::find(pp.missed.begin(), pp.missed.end(), key);
    if (seen == pp.missed.end())
    {
        if (pp.missed.size() < Remembered) pp.missed.push_back(key);
        else pp.missed[pp.missedNext++ % Remembered] = key;
        return nullptr;
    }
    pp.missed.erase(seen);   // (kept from now on)
    const long long bytes = 4LL * key.size.width() * key.size.height();
    if (bytes > MaxBytes) return nullptr;
    while (!pp.kept.empty() && (pp.kept.size() >= MaxKept || pp.bytes + bytes > MaxBytes))
    {
        auto oldest = std::min_element(pp.kept.begin(), pp.kept.end(), [](const Kept& a, const Kept& b) { return a.used < b.used; });
        pp.bytes -= 4LL * oldest->picture.width() * oldest->picture.height();
        pp.kept.erase(oldest);
    }
    Kept k;
    k.key = key;
    k.used = ++pp.uses;
    k.picture = QImage(key.size, QImage::Format_ARGB32_Premultiplied);
    k.picture.fill(Qt::transparent);
    {
        QPainter q(&k.picture);
        q.setTransform(key.toPicture);
        draw(q);
    }
    k.picture.setDevicePixelRatio(key.dpr);   // (set once: a GPU painter keeps a picture's texture by its cache key)
    pp.bytes += bytes;
    pp.counts.made++;
    pp.kept.push_back(std::move(k));
    return &pp.kept.back().picture;
}
}

void Draw(QPainter& p, const QRectF& bounds, const std::vector<qreal>& key, const std::function<void(QPainter&)>& draw)
{
    Pictures& pp = Here;
    const QTransform dev = p.deviceTransform();   // (logical -> device pixels, the pixel ratio included)
    const QPaintDevice* device = p.device();
    if (!device || dev.type() > QTransform::TxScale || p.compositionMode() != QPainter::CompositionMode_SourceOver || p.opacity() < 1)
    {
        pp.counts.direct++;
        draw(p);
        return;
    }
    // (not clipped to the device: a part of the window (Screen.cpp) is the window's picture shifted
    // by the part's corner, and finds the window's pictures; the callers keep `bounds` in the window)
    const QRect px = dev.mapRect(bounds).toAlignedRect();
    if (px.isEmpty()) return;
    const qreal dpr = device->devicePixelRatio();
    Key k;
    k.caller = key;
    k.toPicture = dev * QTransform::fromTranslate(-px.x(), -px.y());
    k.size = px.size();
    k.dpr = dpr;
    const QImage* picture = Find(pp, k);
    if (!picture) picture = Make(pp, k, draw);
    if (!picture)
    {
        pp.counts.direct++;
        draw(p);
        return;
    }
    pp.counts.copied++;
    p.save();
    p.resetTransform();
    p.drawImage(QPointF(px.x() / dpr, px.y() / dpr), *picture);
    p.restore();
}

Counts ThisThread()
{
    Counts c = Here.counts;
    c.kept = int(Here.kept.size());
    c.bytes = Here.bytes;
    return c;
}
}
