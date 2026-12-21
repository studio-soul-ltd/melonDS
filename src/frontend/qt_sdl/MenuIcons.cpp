/*
    Duotone: the X menu's icons (GPL-3.0, same as melonDS). What and why: MenuIcons.h.
*/
#include "MenuIcons.h"

#include <QPainterPath>
#include <QPolygon>
#include <cmath>
#include <cstring>
#include <array>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <QJsonObject>

#include "MenuScreens.h"
#include "PanelStyle.h"
#include "PokeSprite.h"

using namespace melonDS;

namespace
{
u16 R16(const u8* p) { return u16(p[0] | p[1] << 8); }
u32 R32(const u8* p) { return p[0] | p[1] << 8 | p[2] << 16 | u32(p[3]) << 24; }

// a Nitro file's block by its magic ("TTLP", "RAHC"): offset of the block, -1 when missing
long Block(const std::vector<u8>& f, const char* magic)
{
    if (f.size() < 0x10) return -1;
    const u32 hdr = R16(f.data() + 0xC), blocks = R16(f.data() + 0xE);
    u32 at = hdr;
    for (u32 i = 0; i < blocks && at + 8 <= f.size(); i++)
    {
        if (!memcmp(f.data() + at, magic, 4)) return long(at);
        const u32 size = R32(f.data() + at + 4);
        if (size < 8) break;
        at += size;
    }
    return -1;
}

// a palette row of the field menu's NCLR (16 colours, BGR555 -> ARGB)
bool PaletteRow(const std::vector<u8>& nclr, int row, QRgb out[16])
{
    const long b = Block(nclr, "TTLP");
    if (b < 0 || size_t(b) + 0x18 > nclr.size()) return false;
    const u32 size = R32(nclr.data() + b + 0x10), off = R32(nclr.data() + b + 0x14);
    const size_t at = size_t(b) + 8 + off + size_t(row) * 32;
    if (at + 32 > nclr.size() || u32(row + 1) * 32 > size) return false;
    for (int i = 0; i < 16; i++)
    {
        const u16 c = R16(nclr.data() + at + 2 * i);
        auto ch = [](int v) { return (v << 3) | (v >> 2); };
        out[i] = qRgb(ch(c & 31), ch((c >> 5) & 31), ch((c >> 10) & 31));
    }
    return true;
}

// one 32 x 32 frame of a 1D-mapped 4-bit NCGR (16 tiles of 8 x 8 a frame, row by row)
QImage Frame(const std::vector<u8>& ncgr, int frame, const QRgb pal[16])
{
    const long b = Block(ncgr, "RAHC");
    if (b < 0 || size_t(b) + 0x20 > ncgr.size()) return QImage();
    if (R32(ncgr.data() + b + 0xC) != 3) return QImage();   // 4 bit
    const u32 size = R32(ncgr.data() + b + 0x18), off = R32(ncgr.data() + b + 0x1C);
    const size_t base = size_t(b) + 8 + off;
    if (size < u32(frame + 1) * 512 || base + size > ncgr.size()) return QImage();
    QImage img(32, 32, QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    for (int t = 0; t < 16; t++)
    {
        const u8* tile = ncgr.data() + base + (frame * 16 + t) * 32;
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
            {
                const u8 v = (tile[y * 4 + x / 2] >> ((x & 1) * 4)) & 15;
                if (v) img.setPixel((t % 4) * 8 + x, (t / 4) * 8 + y, pal[v]);   // (colour 0 = clear)
            }
    }
    return img;
}

// ---- Duotone's own, drawn in code ----------------------------------------------------------
// Painted with marker colours (no antialiasing), then turned into the game's look: every clear
// pixel touching the shape (8 ways) becomes the outline.
const QRgb MarkDark = qRgb(1, 0, 0), MarkBright = qRgb(2, 0, 0), MarkLine = qRgb(3, 0, 0);

QRgb Mix(QRgb a, QRgb b, qreal t)
{
    return qRgb(int(qRed(a) + (qRed(b) - qRed(a)) * t), int(qGreen(a) + (qGreen(b) - qGreen(a)) * t), int(qBlue(a) + (qBlue(b) - qBlue(a)) * t));
}

QImage Colour(const QImage& mask, QRgb line, QRgb dark, QRgb bright)
{
    QImage out(32, 32, QImage::Format_ARGB32_Premultiplied);
    out.fill(0);
    auto at = [&](int x, int y) -> QRgb { return x < 0 || y < 0 || x > 31 || y > 31 ? 0 : (mask.pixel(x, y) & 0xFFFFFF); };
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
        {
            const QRgb m = at(x, y);
            if (m == (MarkDark & 0xFFFFFF)) out.setPixel(x, y, dark);
            else if (m == (MarkBright & 0xFFFFFF)) out.setPixel(x, y, bright);
            else if (m == (MarkLine & 0xFFFFFF)) out.setPixel(x, y, line);
            else
            {
                bool edge = false;
                for (int dy = -1; dy <= 1 && !edge; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        if (at(x + dx, y + dy)) { edge = true; break; }
                if (edge) out.setPixel(x, y, line);
            }
        }
    return out;
}

void Shape(QImage& m, int which)
{
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(Qt::NoPen);
    auto fill = [&](QRgb c) { p.setBrush(QColor::fromRgb(c)); p.setPen(Qt::NoPen); };
    switch (which)
    {
    case MenuIcons::OwnRouteDex:
    {
        // a folded map, a dotted route and a pin
        fill(MarkBright);
        p.drawPolygon(QPolygon({QPoint(3, 8), QPoint(11, 5), QPoint(20, 8), QPoint(28, 5), QPoint(28, 25), QPoint(20, 28), QPoint(11, 25), QPoint(3, 28)}));
        fill(MarkDark);
        p.drawPolygon(QPolygon({QPoint(11, 5), QPoint(20, 8), QPoint(20, 28), QPoint(11, 25)}));
        fill(MarkLine);
        for (QPoint d : {QPoint(5, 23), QPoint(8, 20), QPoint(13, 18), QPoint(16, 15)}) p.drawRect(d.x(), d.y(), 1, 1);
        p.setBrush(QColor::fromRgb(MarkLine));
        p.drawEllipse(QPoint(23, 13), 4, 4);
        fill(MarkBright);
        p.drawRect(22, 12, 1, 1);
        fill(MarkLine);
        p.drawRect(23, 17, 0, 3);
        break;
    }
    case MenuIcons::OwnStatTraining:
    {
        // a dumbbell
        fill(MarkDark);
        p.drawRect(7, 14, 18, 3);
        fill(MarkBright);
        p.drawRect(3, 8, 5, 15);
        p.drawRect(24, 8, 5, 15);
        fill(MarkDark);
        p.drawRect(9, 10, 3, 11);
        p.drawRect(20, 10, 3, 11);
        fill(MarkLine);
        p.drawRect(8, 10, 0, 11);
        p.drawRect(23, 10, 0, 11);
        break;
    }
    case MenuIcons::OwnCoop:
    {
        // two trainers side by side, the second one behind
        fill(MarkDark);
        p.drawEllipse(QPoint(21, 10), 5, 5);
        p.drawRoundedRect(13, 17, 16, 13, 6, 6);
        p.setPen(QColor::fromRgb(MarkLine));
        p.setBrush(QColor::fromRgb(MarkBright));
        p.drawEllipse(QPoint(11, 12), 5, 5);
        p.drawRoundedRect(2, 19, 17, 12, 6, 6);
        break;
    }
    default:   // Settings: a gear
    {
        QPolygonF gear;
        const int teeth = 8;
        for (int i = 0; i < teeth * 4; i++)
        {
            const qreal a = (i + 0.5) * 2 * M_PI / (teeth * 4);
            const qreal r = (i % 4 < 2) ? 13.6 : 10.2;
            gear << QPointF(15.5 + r * std::cos(a), 15.5 + r * std::sin(a));
        }
        fill(MarkBright);
        p.drawPolygon(gear);
        fill(MarkDark);
        p.drawEllipse(QPointF(15.5, 15.5), 6.5, 6.5);
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.drawEllipse(QPointF(15.5, 15.5), 3, 3);
        break;
    }
    }
}

// a drawn icon (a Shape's marker mask) in a bright colour and its dark one: the normal look (the
// game's near-black outline) and the selected one (the game's way: navy outline, the dark shade
// towards blue-grey, the bright one towards white)
MenuIcons::Icon Toned(const QImage& mask, QRgb bright, QRgb dark)
{
    return MenuIcons::Icon{Colour(mask, qRgb(0x18, 0x18, 0x18), dark, bright),
                Colour(mask, qRgb(0x10, 0x39, 0x52), Mix(dark, qRgb(0x83, 0x96, 0xac), 0.6), Mix(bright, qRgb(255, 255, 255), 0.6))};
}

// the Debug corner's "!" (a bar narrowing to its foot, then the dot), shaded on its right like the
// game's icons
void ShapeBang(QImage& m)
{
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(Qt::NoPen);
    auto fill = [&](QRgb c) { p.setBrush(QColor::fromRgb(c)); };
    fill(MarkBright);
    p.drawRect(12, 3, 8, 13);
    p.drawRect(13, 16, 6, 3);
    p.drawRect(14, 19, 4, 2);
    p.drawRect(12, 24, 8, 6);
    fill(MarkDark);
    p.drawRect(18, 3, 2, 13);
    p.drawRect(17, 16, 2, 3);
    p.drawRect(17, 19, 1, 2);
    p.drawRect(18, 24, 2, 6);
}
}

namespace MenuIcons
{
const Icon& DebugIcon()
{
    static const Icon icon = [] {
        QImage m(32, 32, QImage::Format_ARGB32);
        m.fill(0);
        ShapeBang(m);
        const MenuStyle::OwnTone tone = MenuStyle::DebugTone();
        return Toned(m, tone.bright.rgb(), tone.dark.rgb());
    }();
    return icon;
}

bool LoadGame(const u8* rom, u32 len, bool rosa, GameSet& out)
{
    out = GameSet();
    out.rom = rom;
    out.rosa = rosa;
    PokeSprite ps;
    ps.setRom(rom, len);
    u32 nlen = 0;
    const u8* narc = ps.romFile("a/0/7/0", nlen);
    if (!narc) return false;
    const std::vector<u8> nclr = PokeSprite::NarcMember(narc, nlen, 2);
    // entry -> (NCGR, palette row); MenuIcons.h has the evidence
    struct Src { int item, ncgr, row; };
    const Src srcs[] = {{1, 9, 2}, {2, rosa ? 14 : 13, rosa ? 0 : 2}, {3, rosa ? 8 : 7, 4}, {4, 12, 6},
                        {5, 10, 0}, {6, 6, 8}, {8, 11, 4}};
    int got = 0;
    for (const Src& s : srcs)
    {
        QRgb pal[16], palSel[16];
        if (!PaletteRow(nclr, s.row, pal) || !PaletteRow(nclr, s.row + 1, palSel)) continue;
        const std::vector<u8> g = PokeSprite::NarcMember(narc, nlen, s.ncgr);
        Icon ic{Frame(g, 0, pal), Frame(g, 1, palSel)};
        if (ic.normal.isNull() || ic.selected.isNull()) continue;
        out.items[s.item] = ic;
        got++;
    }
    out.loaded = got == 7;
    return out.loaded;
}

const Icon& OwnIcon(int which, bool rosa)
{
    // one set per colour palette (MenuStyle::OwnPalette) and player; palette 0 = the fold's
    // (Route Pokedex green, Stat training amber, Co-op pink, Settings light grey); dark = the
    // bright one at 45% (Toned: the two looks)
    static std::map<int, std::array<Icon, OwnCount>> sets;
    which = std::clamp(which, 0, OwnCount - 1);
    const int pal = MenuStyle::OwnPalette();
    const int key = pal * 2 + (rosa ? 1 : 0);
    auto it = sets.find(key);
    if (it == sets.end())
    {
        std::array<Icon, OwnCount> icons;
        static const QRgb brights[OwnCount] = {qRgb(0x7b, 0xe0, 0xa5), qRgb(0xff, 0xc7, 0x6a), qRgb(0xff, 0x8f, 0xc8), qRgb(0xce, 0xce, 0xd6)};
        for (int i = 0; i < OwnCount; i++)
        {
            QImage m(32, 32, QImage::Format_ARGB32);
            m.fill(0);
            Shape(m, i);
            QRgb b = brights[i], d = Mix(b, qRgb(0, 0, 0), 0.55);
            if (pal != 0)   // a colour direction: the game's own two tones (MenuStyle::OwnColours)
            {
                const MenuStyle::OwnTone tone = MenuStyle::OwnColours(i, rosa);
                b = tone.bright.rgb();
                d = tone.dark.rgb();
            }
            icons[i] = Toned(m, b, d);
        }
        it = sets.emplace(key, icons).first;
    }
    return it->second[which];
}

QRect Visible(const QImage& img, const QRect& srcIn)
{
    const QRect src = srcIn.isNull() ? img.rect() : srcIn.intersected(img.rect());
    if (img.isNull() || src.isEmpty()) return src;
    // (key: the image's cache key, which changes whenever its pixels do, and the src rect)
    struct Key { qint64 img; int x, y, w, h; bool operator==(const Key& o) const { return img == o.img && x == o.x && y == o.y && w == o.w && h == o.h; } };
    struct Hash { size_t operator()(const Key& k) const { return std::hash<qint64>()(k.img) ^ (size_t(k.x) << 1) ^ (size_t(k.y) << 9) ^ (size_t(k.w) << 17) ^ (size_t(k.h) << 25); } };
    static std::unordered_map<Key, QRect, Hash> cache;
    const Key key{img.cacheKey(), src.x(), src.y(), src.width(), src.height()};
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    if (cache.size() > 4096) cache.clear();
    const QImage a = img.hasAlphaChannel() ? img : QImage();
    int x0 = src.right() + 1, y0 = src.bottom() + 1, x1 = src.left() - 1, y1 = src.top() - 1;
    for (int y = src.top(); y <= src.bottom(); y++)
        for (int x = src.left(); x <= src.right(); x++)
            if (a.isNull() || qAlpha(img.pixel(x, y)) > 0)
            {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    const QRect vis = x1 < x0 ? src : QRect(QPoint(x0, y0), QPoint(x1, y1));
    cache.emplace(key, vis);
    return vis;
}

namespace
{
struct Placed { QRectF cell, visible; bool box; QRectF frame = QRectF(); bool app = false; };
bool logging = false;
std::vector<Placed> logNow;
std::map<std::pair<int, int>, std::vector<Placed>> logBySize;
std::mutex logLock;
QRectF lastVisible;   // (DrawCentred -> Draw: where the visible pixels went)
}

void LogBegin() { logging = true; logNow.clear(); }
void LogEnd(int w, int h)
{
    logging = false;
    std::lock_guard<std::mutex> g(logLock);
    logBySize[{w, h}].swap(logNow);
}
QJsonObject LogJson()
{
    std::lock_guard<std::mutex> g(logLock);
    QJsonObject out;
    auto r4 = [](const QRectF& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    for (const auto& [size, list] : logBySize)
    {
        QJsonArray a;
        for (const Placed& pl : list)
        {
            QJsonObject o{{"cell", r4(pl.cell)}, {"visible", r4(pl.visible)}, {"box", pl.box}};
            if (pl.app) { o["app"] = true; o["frame"] = r4(pl.frame); }   // (an app tile: visible = the tile, frame = the icon's 32 x 32)
            a.append(o);
        }
        out[QString("%1x%2").arg(size.first).arg(size.second)] = a;
    }
    return out;
}

QRectF DrawCentred(QPainter& p, const QPointF& centre, int scale, const QImage& img, const QRect& srcIn)
{
    if (img.isNull()) return {};
    const QRect src = srcIn.isNull() ? img.rect() : srcIn;
    const QRect vis = Visible(img, src);
    const qreal dv = PanelStyle::DeviceScale(p);
    const int s = std::max(1, scale);
    // the visible box's centre, in the picture's pixels from src's corner
    const qreal vx = vis.x() - src.x() + vis.width() / 2.0, vy = vis.y() - src.y() + vis.height() / 2.0;
    // whole device pixels: src's corner lands on one, so every picture pixel is s x s of them
    const qreal x = std::round((centre.x() - vx * s / dv) * dv) / dv, y = std::round((centre.y() - vy * s / dv) * dv) / dv;
    const QRectF dst(x, y, qreal(src.width()) * s / dv, qreal(src.height()) * s / dv);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(dst, img, src);
    p.restore();
    lastVisible = QRectF(x + (vis.x() - src.x()) * s / dv, y + (vis.y() - src.y()) * s / dv, vis.width() * s / dv, vis.height() * s / dv);
    if (logging)
        logNow.push_back({QRectF(centre.x() - dst.width() / 2, centre.y() - dst.height() / 2, dst.width(), dst.height()), lastVisible, false});
    return dst;
}

void Draw(QPainter& p, const QRectF& box, const QImage& img)
{
    if (img.isNull()) return;
    const qreal dv = PanelStyle::DeviceScale(p);
    // the largest whole scale (in window pixels, as before) at which the whole frame fits
    const int s = std::max(1, int(std::floor(std::min(box.width() / img.width(), box.height() / img.height()))));
    DrawCentred(p, box.center(), std::max(1, int(std::lround(s * dv))), img);
    if (logging && !logNow.empty()) logNow.back() = {box, lastVisible, true};
}

QColor Accent(const QImage& img)
{
    static std::unordered_map<qint64, QRgb> cache;
    if (img.isNull()) return PanelStyle::Duo::Blue;
    if (auto it = cache.find(img.cacheKey()); it != cache.end()) return QColor::fromRgb(it->second);
    if (cache.size() > 256) cache.clear();
    // the mockup's pick: the most saturated bright colour, saturation x lightness, lightness < 0.8
    qreal best = -1;
    QRgb pick = PanelStyle::Duo::Blue.rgb();
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
        {
            const QRgb px = img.pixel(x, y);
            if (qAlpha(px) == 0) continue;
            const QColor c = QColor::fromRgb(px);
            const qreal l = c.lightnessF(), sat = c.hslSaturationF();
            const qreal k = l < 0.8 ? sat * l : 0;
            if (k > best) { best = k; pick = px | 0xFF000000; }
        }
    cache.emplace(img.cacheKey(), pick);
    return QColor::fromRgb(pick);
}

QColor OwnAccent(int which, bool rosa)
{
    using namespace PanelStyle;
    if (MenuStyle::OwnPalette() != 0) return MenuStyle::OwnColours(which, rosa).bright;
    static const QColor acc[OwnCount] = {Duo::Green, Duo::Amber, Duo::Pink, Duo::Blue};
    return acc[std::clamp(which, 0, OwnCount - 1)];
}

namespace
{
// The fill's look: navy (the default: charcoal navy with a faint touch of the accent), grey (dark
// grey, faint accent) or tint (the first mockup's strong tint). IRON_APPICON_FILL picks one in a
// developer's build (the lead's before / after stills).
int FillMode()
{
    static int mode = -1;
    if (mode < 0)
    {
        mode = 0;
#ifndef IRON_RELEASE
        const QByteArray e = qgetenv("IRON_APPICON_FILL");
        if (e == "grey") mode = 1;
        else if (e == "tint") mode = 2;
#endif
    }
    return mode;
}

QColor MixC(const QColor& a, const QColor& b, qreal t)
{
    return QColor(int(a.red() + (b.red() - a.red()) * t), int(a.green() + (b.green() - a.green()) * t), int(a.blue() + (b.blue() - a.blue()) * t));
}

// One tile at device pixels: `side` square, the glow's margin `g` round it; the icon at scale k.
QImage MakeApp(const QImage& icon, int side, int k, int g, const QColor& acc, bool sel)
{
    const int S = side + 2 * g;
    QImage out(S, S, QImage::Format_ARGB32_Premultiplied);
    out.fill(0);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal rad = side * 0.24;
    const QRectF tile(g, g, side, side);
    if (sel)
    {
        // a soft glow in the accent: rings growing outwards, fading
        p.setBrush(Qt::NoBrush);
        const int steps = std::max(3, g);
        for (int i = steps; i >= 1; i--)
        {
            QColor c = acc;
            const qreal f = 1.0 - qreal(i) / (steps + 1);
            c.setAlphaF(0.30 * f * f);
            const qreal grow = g * qreal(i) / steps;
            p.setPen(QPen(c, std::max<qreal>(1.0, qreal(g) / steps + 0.6)));
            p.drawRoundedRect(tile.adjusted(-grow, -grow, grow, grow), rad + grow, rad + grow);
        }
    }
    // the fill
    QColor top, bot;
    switch (FillMode())
    {
    case 1: top = MixC(QColor(38, 40, 46), acc, 0.16); bot = MixC(QColor(28, 30, 36), acc, 0.06); break;
    case 2: top = MixC(QColor(22, 26, 34), acc, 0.42); bot = MixC(QColor(22, 26, 34), acc, 0.14); break;
    default: top = MixC(QColor(34, 39, 52), acc, 0.15); bot = MixC(QColor(24, 27, 37), acc, 0.06); break;
    }
    QLinearGradient grad(tile.topLeft(), tile.bottomLeft());
    grad.setColorAt(0, top);
    grad.setColorAt(1, bot);
    p.setPen(Qt::NoPen);
    p.setBrush(grad);
    p.drawRoundedRect(tile, rad, rad);
    // the icon, flush left, clipped to the inner rounded rect (hard edge: the picture stays sharp)
    const int inset = int(side * 0.06);
    const QImage big = icon.scaled(icon.width() * k, icon.height() * k, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    {
        QPainterPath clip;
        clip.addRoundedRect(QRectF(g + inset, g + inset, side - 1 - 2 * inset, side - 1 - 2 * inset), side * 0.2, side * 0.2);
        p.save();
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setClipPath(clip);
        p.drawImage(QPoint(g + inset - k, g + (side - big.height()) / 2), big);
        p.restore();
    }
    // the border in the accent (brighter when selected)
    const qreal bw = std::max<qreal>(1.0, std::round(side * 0.05));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(sel ? MixC(acc, Qt::white, 0.35) : acc, bw));
    p.drawRoundedRect(tile.adjusted(bw / 2, bw / 2, -bw / 2, -bw / 2), rad - bw / 2, rad - bw / 2);
    return out;
}
}

QRectF DrawApp(QPainter& p, const QRectF& box, const QImage& img, const QColor& accent, bool selected)
{
    if (img.isNull()) return {};
    const qreal dv = PanelStyle::DeviceScale(p);
    const qreal avail = std::min(box.width(), box.height()) * dv;
    const qreal per = img.width() * 104.0 / 96.0;   // the tile's side per picture pixel
    const int k = std::max(1, int(std::floor(avail / per)));
    const int side = int(std::lround(per * k));
    const int g = std::max(2, int(std::lround(side * 0.10)));
    struct Key { qint64 img; int side, k, g; QRgb acc; bool sel; int mode;
                 bool operator==(const Key& o) const { return img == o.img && side == o.side && k == o.k && g == o.g && acc == o.acc && sel == o.sel && mode == o.mode; } };
    struct Hash { size_t operator()(const Key& q) const { return std::hash<qint64>()(q.img) ^ (size_t(q.side) << 3) ^ (size_t(q.acc) << 11) ^ (size_t(q.sel) << 1) ^ (size_t(q.mode) << 2); } };
    static std::unordered_map<Key, QImage, Hash> cache;
    const Key key{img.cacheKey(), side, k, g, accent.rgb(), selected, FillMode()};
    auto it = cache.find(key);
    if (it == cache.end())
    {
        if (cache.size() > 256) cache.clear();
        it = cache.emplace(key, MakeApp(img, side, k, g, accent, selected)).first;
    }
    // the tile's corner on a whole device pixel, the tile centred in the box
    const qreal x = std::round(box.center().x() * dv - side / 2.0) / dv, y = std::round(box.center().y() * dv - side / 2.0) / dv;
    const QRectF tile(x, y, side / dv, side / dv);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRectF(x - g / dv, y - g / dv, it->second.width() / dv, it->second.height() / dv), it->second);
    p.restore();
    if (logging)
    {
        const int inset = int(side * 0.06);
        const QRectF frame(x + (inset - k) / dv, y + ((side - img.height() * k) / 2) / dv, img.width() * k / dv, img.height() * k / dv);
        logNow.push_back({box, tile, true, frame, true});
    }
    return tile;
}
}
