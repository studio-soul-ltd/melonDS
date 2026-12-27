/*
    Duotone: kept pictures of what the menus draw the same way paint after paint (GPL-3.0, same as
    melonDS). See MenuPictures.h.
*/
#include "MenuPictures.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <QImage>
#include <QPaintDevice>
#include <QPainter>
#include <QTransform>

namespace MenuPictures
{
namespace
{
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
    double usedAt = 0;   // (s, Now())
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

// (every painting thread reads these)
std::atomic<double (*)()> Clock{nullptr};
std::atomic<int> Check{-1};   // -1 = not read yet (IRON_MENU_PICTURES_CHECK)

double Now()
{
    if (double (*clock)() = Clock.load()) return clock();
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool Checking()
{
    if (Check < 0) { const char* e = std::getenv("IRON_MENU_PICTURES_CHECK"); Check = e && e[0] == '1'; }
    return Check == 1;
}

// `t` moved by whole pixels where it is a hair (a density like 2.625, multiplied out) off them
QTransform Snapped(const QTransform& t)
{
    auto whole = [](qreal v) { const qreal r = std::round(v); return std::fabs(v - r) < 1e-6 ? r : v; };
    return QTransform(t.m11(), t.m12(), t.m21(), t.m22(), whole(t.dx()), whole(t.dy()));
}

long long Bytes(const QImage& picture) { return 4LL * picture.width() * picture.height(); }

// `draw` into a fresh picture of `key`'s size and transform
QImage Render(const Key& key, const std::function<void(QPainter&)>& draw)
{
    QImage picture(key.size, QImage::Format_ARGB32_Premultiplied);
    picture.fill(Qt::transparent);
    {
        QPainter q(&picture);
        q.setTransform(key.toPicture);
        draw(q);
    }
    return picture;
}

Kept* Find(Pictures& pp, const Key& key)
{
    for (Kept& k : pp.kept)
        if (k.key == key) { k.used = ++pp.uses; k.usedAt = Now(); return &k; }
    return nullptr;
}

// check mode: the kept picture against the drawing done again now
void CheckCopy(Pictures& pp, const Kept& k, const std::function<void(QPainter&)>& draw)
{
    const QImage fresh = Render(k.key, draw);
    const qsizetype n = std::min(fresh.sizeInBytes(), k.picture.sizeInBytes());
    if (std::memcmp(fresh.constBits(), k.picture.constBits(), size_t(n)) == 0) return;
    if (pp.counts.stale++ < 5)
        fprintf(stderr, "MenuPictures: a kept picture (%dx%d, key of %d numbers) differs from drawing it now: its key misses something\n",
                k.key.size.width(), k.key.size.height(), int(k.key.caller.size()));
}

// Is this miss of `key` the second one? The first is remembered
bool SecondMiss(Pictures& pp, const Key& key)
{
    auto seen = std::find(pp.missed.begin(), pp.missed.end(), key);
    if (seen != pp.missed.end())
    {
        pp.missed.erase(seen);   // (kept from now on)
        return true;
    }
    if (pp.missed.size() < Remembered) pp.missed.push_back(key);
    else pp.missed[pp.missedNext++ % Remembered] = key;
    return false;
}

// makes and keeps `key`'s picture (nullptr: too big to keep)
const QImage* Make(Pictures& pp, const Key& key, const std::function<void(QPainter&)>& draw)
{
    const long long bytes = 4LL * key.size.width() * key.size.height();
    if (bytes > MaxBytes) return nullptr;
    while (!pp.kept.empty() && (pp.kept.size() >= MaxKept || pp.bytes + bytes > MaxBytes))
    {
        auto oldest = std::min_element(pp.kept.begin(), pp.kept.end(), [](const Kept& a, const Kept& b) { return a.used < b.used; });
        pp.bytes -= Bytes(oldest->picture);
        pp.kept.erase(oldest);
    }
    Kept k;
    k.key = key;
    k.used = ++pp.uses;
    k.usedAt = Now();
    k.picture = Render(key, draw);
    k.picture.setDevicePixelRatio(key.dpr);   // (set once: a GPU painter keeps a picture's texture by its cache key)
    pp.bytes += bytes;
    pp.counts.made++;
    pp.kept.push_back(std::move(k));
    return &pp.kept.back().picture;
}
}

void Draw(QPainter& p, const QRectF& bounds, const std::vector<qreal>& key, const std::function<void(QPainter&)>& draw, Keep keep)
{
    Pictures& pp = Here;
    const QTransform dev = p.deviceTransform();   // (logical -> device pixels, the pixel ratio included)
    const QPaintDevice* device = p.device();
    if (!device || dev.type() > QTransform::TxScale || p.compositionMode() != QPainter::CompositionMode_SourceOver 
        || (p.opacity() < 1 && keep != Keep::AtOnce))
    {
        pp.counts.direct++;
        draw(p);
        return;
    }
    // (not clipped to the device: a part of the window (Screen.cpp) is the window's picture shifted
    // by the part's corner, and finds the window's pictures; the callers keep `bounds` in the window)
    const QRect px = dev.mapRect(bounds).toAlignedRect();
    if (px.isEmpty())
    {
        // nothing to draw in: a caller's empty bounds (a canvas with no screen set clipped a panel
        // away once: card 71b6kvvq) is counted and said, never silent
        if (pp.counts.empty++ < 5)
            fprintf(stderr, "MenuPictures: a picture drawn into empty bounds (%g,%g %gx%g): nothing drawn\n",
                    bounds.x(), bounds.y(), bounds.width(), bounds.height());
        return;
    }
    const qreal dpr = device->devicePixelRatio();
    Key k;
    k.caller = key;
    k.toPicture = Snapped(dev * QTransform::fromTranslate(-px.x(), -px.y()));
    k.size = px.size();
    k.dpr = dpr;
    const QImage* picture = nullptr;
    if (const Kept* found = Find(pp, k))
    {
        if (Checking()) CheckCopy(pp, *found, draw);
        picture = &found->picture;
    }
    else if (keep == Keep::AtOnce || SecondMiss(pp, k)) picture = Make(pp, k, draw);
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

void Expire()
{
    Pictures& pp = Here;
    if (pp.kept.empty()) return;
    const double now = Now();
    // (partition, not remove_if: the dropped ones stay whole to be counted out)
    auto gone = std::partition(pp.kept.begin(), pp.kept.end(), [&](const Kept& k) { return now - k.usedAt <= UnusedFor; });
    for (auto it = gone; it != pp.kept.end(); ++it) pp.bytes -= Bytes(it->picture);
    pp.kept.erase(gone, pp.kept.end());
}

Counts ThisThread()
{
    Counts c = Here.counts;
    c.kept = int(Here.kept.size());
    c.bytes = Here.bytes;
    c.check = Checking();
    return c;
}

void SetCheck(bool on) { Check = on ? 1 : 0; }
void SetClock(double (*now)()) { Clock = now; }
void ClearThisThread() { Here = Pictures(); }
}
