/*
    Duotone: the Unova map as a view (GPL-3.0, same as melonDS). UnovaMap.h.
*/
#include "UnovaMap.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>

#include <QPainterPath>
#include <QRadialGradient>

#include "PokeSprite.h"

using namespace melonDS;

namespace
{
u16 R16(const u8* p) { return u16(p[0] | p[1] << 8); }
u32 R32(const u8* p) { return u32(p[0] | p[1] << 8 | p[2] << 16 | u32(p[3]) << 24); }

// An 8-bit tile set (NCGR "RAHC": +0x18 the data's size, +0x1C its offset from the block's +8)
bool Tiles(const std::vector<u8>& d, std::vector<const u8*>& out)
{
    if (d.size() < 0x30 || memcmp(d.data() + 0x10, "RAHC", 4) || R32(d.data() + 0x1C) != 4) return false;   // (4 = 8 bits a pixel)
    const u32 size = R32(d.data() + 0x28), off = 0x18 + R32(d.data() + 0x2C);
    if (off + size > d.size()) return false;
    for (u32 t = 0; t + 64 <= size; t += 64) out.push_back(d.data() + off + t);
    return !out.empty();
}

// A screen (NSCR "NRCS": +8 width / height in pixels, +0x10 the data's size, then u16 entries:
// tile 0-9, flips 10 / 11) drawn with its tiles into W x H palette indexes
bool Layer(const std::vector<u8>& scr, const std::vector<u8>& chr, std::vector<u8>& out)
{
    std::vector<const u8*> tiles;
    if (scr.size() < 0x24 || memcmp(scr.data() + 0x10, "NRCS", 4) || !Tiles(chr, tiles)) return false;
    const u32 w = R16(scr.data() + 0x18) / 8, size = R32(scr.data() + 0x20);
    if (!w || 0x24 + size > scr.size()) return false;
    out.assign(UnovaMap::W * UnovaMap::H, 0);
    for (u32 k = 0; k < size / 2; k++)
    {
        const u16 e = R16(scr.data() + 0x24 + 2 * k);
        const u32 t = e & 0x3FF, tx = (k % w) * 8, ty = (k / w) * 8;
        if (t >= tiles.size() || tx >= u32(UnovaMap::W) || ty >= u32(UnovaMap::H)) continue;
        const bool hf = e & 0x400, vf = e & 0x800;
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
                out[(ty + y) * UnovaMap::W + tx + x] = tiles[t][(vf ? 7 - y : y) * 8 + (hf ? 7 - x : x)];
    }
    return true;
}

// A palette (NCLR "TTLP": colours from +0x28, 15 bit)
std::vector<QRgb> Palette(const std::vector<u8>& d)
{
    std::vector<QRgb> out;
    if (d.size() < 0x28 || memcmp(d.data() + 0x10, "TTLP", 4)) return out;
    for (size_t at = 0x28; at + 2 <= d.size(); at += 2)
    {
        const u16 c = R16(d.data() + at);
        out.push_back(qRgb((c & 31) * 255 / 31, (c >> 5 & 31) * 255 / 31, (c >> 10 & 31) * 255 / 31));
    }
    return out;
}
}

int UnovaMap::find(int zone) const
{
    for (size_t i = 0; i < list.size(); i++) if (list[i].zone == zone) return int(i);
    return -1;
}

int UnovaMap::addPlace(int zone, int nearZone, int dx, int dy, int kind)
{
    const int at = find(nearZone);
    if (at < 0) return -1;
    if (const int have = find(zone); have >= 0) return have;
    Place p;
    p.zone = zone;
    p.x = std::clamp(list[at].x + dx, 4, W - 5);
    p.y = std::clamp(list[at].y + dy, 4, H - 5);
    p.kind = kind;
    p.ours = true;
    list.push_back(p);
    composedKey.clear();
    game = QImage();
    return int(list.size()) - 1;
}

bool UnovaMap::load(const u8* rom, u32 len)
{
    if (rom == romAt) return loaded;
    romAt = rom;
    loaded = false;
    list.clear();
    composedKey.clear();
    game = QImage();
    lineFor = {-1, 0};
    PokeSprite files;
    files.setRom(rom, len);
    u32 tableLen = 0, gfxLen = 0;
    const u8* tableArc = files.romFile("a/0/8/5", tableLen);
    const u8* gfxArc = files.romFile("a/0/8/4", gfxLen);
    if (!tableArc || !gfxArc) return false;

    // the places (two at one spot: the first stays, e.g. Black City over White Forest)
    const std::vector<u8> table = PokeSprite::NarcMember(tableArc, tableLen, 0);
    if (table.size() < 54 || table.size() % 54) return false;
    for (size_t at = 0; at + 54 <= table.size(); at += 54)
    {
        const u8* r = table.data() + at;
        Place p;
        p.zone = R16(r);
        p.x = R16(r + 4);
        p.y = R16(r + 6);
        p.kind = R16(r + 22);
        p.fly = R16(r + 24) != 0;
        p.arriveFlag = R16(r + 30) == 0xFFFF ? 0 : R16(r + 30);
        if (p.x >= W || p.y >= H || p.kind > Tower) continue;
        bool taken = false;
        for (const Place& o : list) if (o.x == p.x && o.y == p.y) taken = true;
        if (!taken) list.push_back(p);
    }
    if (list.empty()) return false;

    // the road layer: the lines are its orange pixels, without the towns' rings
    std::vector<u8> road, pic;
    const std::vector<QRgb> pal = Palette(PokeSprite::NarcMember(gfxArc, gfxLen, 0));
    if (pal.size() < 256 || !Layer(PokeSprite::NarcMember(gfxArc, gfxLen, 17), PokeSprite::NarcMember(gfxArc, gfxLen, 5), road)
        || !Layer(PokeSprite::NarcMember(gfxArc, gfxLen, 16), PokeSprite::NarcMember(gfxArc, gfxLen, 7), pic))
        return false;
    std::vector<u8> line(W * H, 0);
    for (int i = 0; i < W * H; i++)
    {
        const QRgb c = pal[road[i]];
        line[i] = qRed(c) > 180 && qGreen(c) > 120 && qBlue(c) < 110;
    }
    for (const Place& p : list)
    {
        const int rad = p.kind == Town || p.kind == Facility || p.kind == Tower ? 7 : 0;
        for (int y = std::max(0, p.y - rad); y <= std::min(H - 1, p.y + rad); y++)
            for (int x = std::max(0, p.x - rad); x <= std::min(W - 1, p.x + rad); x++)
                if ((x - p.x) * (x - p.x) + (y - p.y) * (y - p.y) <= rad * rad) line[y * W + x] = 0;
    }
    // each line pixel's route: a walk along the lines from every route's point at once (the
    // towns' cleared circles keep one stretch from running into the next)
    owner.assign(W * H, -1);
    std::deque<int> queue;
    for (size_t i = 0; i < list.size(); i++)
    {
        if (list[i].kind != Route) continue;
        int best = -1, bestD = 12 * 12 + 1;
        for (int y = std::max(0, list[i].y - 12); y <= std::min(H - 1, list[i].y + 12); y++)
            for (int x = std::max(0, list[i].x - 12); x <= std::min(W - 1, list[i].x + 12); x++)
            {
                const int d = (x - list[i].x) * (x - list[i].x) + (y - list[i].y) * (y - list[i].y);
                if (line[y * W + x] && owner[y * W + x] < 0 && d < bestD) { bestD = d; best = y * W + x; }
            }
        if (best >= 0) { owner[best] = s16(i); queue.push_back(best); }
    }
    while (!queue.empty())
    {
        const int at = queue.front();
        queue.pop_front();
        const int x = at % W, y = at / W;
        for (int dy = -2; dy <= 2; dy++)       // (2 pixels: the dotted sea routes' gaps)
            for (int dx = -2; dx <= 2; dx++)
            {
                const int nx = x + dx, ny = y + dy;
                if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
                const int n = ny * W + nx;
                if (line[n] && owner[n] < 0) { owner[n] = owner[at]; queue.push_back(n); }
            }
    }
    for (int i = 0; i < W * H; i++)   // a stretch no route's point reached: the nearest route
    {
        if (!line[i] || owner[i] >= 0) continue;
        int best = -1, bestD = 1 << 30;
        for (size_t k = 0; k < list.size(); k++)
        {
            if (list[k].kind != Route) continue;
            const int d = (i % W - list[k].x) * (i % W - list[k].x) + (i / W - list[k].y) * (i / W - list[k].y);
            if (d < bestD) { bestD = d; best = int(k); }
        }
        owner[i] = s16(best);
    }

    // each route's ends: the places (towns, caves, facilities) its line comes within 10 pixels of
    // (the towns' circles of 7 were cut out of the lines)
    ends.assign(list.size(), {});
    for (int i = 0; i < W * H; i++)
    {
        const int o = owner[i];
        if (o < 0) continue;
        for (size_t k = 0; k < list.size(); k++)
        {
            if (list[k].kind == Route || int(k) == o) continue;
            const int dx = i % W - list[k].x, dy = i / W - list[k].y;
            if (dx * dx + dy * dy <= 10 * 10 && std::find(ends[o].begin(), ends[o].end(), int(k)) == ends[o].end()) ends[o].push_back(int(k));
        }
    }

    // the land: the picture's pixels that aren't sea blue; two rounds of "as most neighbours"
    picture = QImage(W, H, QImage::Format_RGB32);
    land.assign(W * H, 0);
    for (int i = 0; i < W * H; i++)
    {
        const QRgb c = pal[pic[i]];
        picture.setPixel(i % W, i / W, c);
        land[i] = !(qBlue(c) > qGreen(c) + 10 && qBlue(c) > qRed(c) + 25);
    }
    for (int round = 0; round < 2; round++)
    {
        std::vector<u8> next = land;
        for (int y = 1; y < H - 1; y++)
            for (int x = 1; x < W - 1; x++)
            {
                int n = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) n += land[(y + dy) * W + x + dx];
                next[y * W + x] = n >= 5;
            }
        land.swap(next);
    }
    ownRoads(road, pal);
    coast.assign(W * H, 0);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            if (!land[y * W + x]) continue;
            auto sea = [&](int ax, int ay) { return ax >= 0 && ay >= 0 && ax < W && ay < H && !land[ay * W + ax]; };
            coast[y * W + x] = sea(x - 1, y) || sea(x + 1, y) || sea(x, y - 1) || sea(x, y + 1);
        }
    loaded = true;
    return true;
}

// How far each pixel is from what is shown: the places' points and their routes' lines (3 = a step across, 4 = diagonal)
std::vector<int> UnovaMap::away(const std::vector<Mark>& marks) const
{
    std::vector<int> d(W * H, Far);
    for (size_t i = 0; i < list.size() && i < marks.size(); i++)
        if (!marks[i].hidden) d[std::clamp(list[i].y, 0, H - 1) * W + std::clamp(list[i].x, 0, W - 1)] = 0;
    for (int i = 0; i < W * H; i++)
        if (owner[i] >= 0 && size_t(owner[i]) < marks.size() && !marks[owner[i]].hidden) d[i] = 0;
    auto relax = [&](int at, int nx, int ny, int cost) {
        if (nx < 0 || ny < 0 || nx >= W || ny >= H) return;
        const int n = d[ny * W + nx];
        if (n != Far && n + cost < d[at]) d[at] = n + cost;
    };
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            const int at = y * W + x;
            relax(at, x - 1, y, 3); relax(at, x - 1, y - 1, 4); relax(at, x, y - 1, 3); relax(at, x + 1, y - 1, 4);
        }
    for (int y = H - 1; y >= 0; y--)
        for (int x = W - 1; x >= 0; x--)
        {
            const int at = y * W + x;
            relax(at, x + 1, y, 3); relax(at, x + 1, y + 1, 4); relax(at, x, y + 1, 3); relax(at, x - 1, y + 1, 4);
        }
    return d;
}

// The road layer as a picture, and whose each of its pixels is: so a place not reached yet leaves no trace on gameMap
void UnovaMap::ownRoads(const std::vector<u8>& road, const std::vector<QRgb>& pal)
{
    roads = QImage(W, H, QImage::Format_ARGB32);
    roads.fill(0);
    roadOf.assign(W * H, -1);
    // how far a place's own mark goes from its point, its shadow included: a cave's square, a facility's ring, a town's
    auto its = [](int kind, int dx, int dy) {
        if (kind == PlaceKind) return dx >= -3 && dx <= 2 && dy >= -3 && dy <= 4;
        const int from = kind == Facility ? 4 : 7, d2 = dx * dx + dy * dy;
        return kind != Route && kind != Hidden && dx >= -from && dx <= from && dy >= -from && dy <= from + 1 && d2 <= (from + 1) * (from + 1);
    };
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            const int i = y * W + x;
            if (!road[i]) continue;
            roads.setPixel(x, y, pal[road[i]] | 0xFF000000);
            int best = -1, bestD = Far;
            for (size_t k = 0; k < list.size(); k++)
            {
                const int dx = x - list[k].x, dy = y - list[k].y, d = dx * dx + dy * dy;
                if (d < bestD && its(list[k].kind, dx, dy)) { bestD = d; best = int(k); }
            }
            for (int ay = std::max(0, y - 4); best < 0 && ay <= std::min(H - 1, y + 4); ay++)   // else the nearest line's
                for (int ax = std::max(0, x - 4); ax <= std::min(W - 1, x + 4); ax++)
                    if (const int o = owner[ay * W + ax], d = (ax - x) * (ax - x) + (ay - y) * (ay - y); o >= 0 && d < bestD) { bestD = d; roadOf[i] = s16(o); }
            if (best >= 0) roadOf[i] = s16(best);
        }
}

const QImage& UnovaMap::gameMap(const std::vector<Mark>& marks)
{
    std::vector<bool> shown(list.size(), false);
    for (size_t i = 0; i < list.size() && i < marks.size(); i++) shown[i] = !marks[i].hidden;
    if (!loaded || (!game.isNull() && shown == gameOf)) return game;
    gameOf = shown;
    static constexpr int Bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    constexpr float Clear = 17, Grey = 0.72f;   // in colour so many pixels round what is shown; how much darker the rest is
    const std::vector<int> d = away(marks);
    QImage img(W, H, QImage::Format_RGB32);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            const int i = y * W + x, of = roadOf[i];
            if (of >= 0 && shown[of]) { img.setPixel(x, y, roads.pixel(x, y)); continue; }
            const QRgb c = picture.pixel(x, y);
            if (Clear - d[i] / 3.0f > (Bayer[y % 4][x % 4] - 8) / 2.2f) { img.setPixel(x, y, c); continue; }
            const float g = (qRed(c) * 3 + qGreen(c) * 6 + qBlue(c)) / 10.0f;
            img.setPixel(x, y, qRgb(qRound(g * (1 - Grey) + 26 * Grey), qRound(g * (1 - Grey) + 28 * Grey), qRound((g + 6) * (1 - Grey) + 40 * Grey)));
        }
    game = img;
    return game;
}

const QImage& UnovaMap::lineOf(int place, QRgb colour)
{
    if (lineFor == std::pair(place, colour)) return line;
    lineFor = {place, colour};
    line = QImage();
    if (!loaded || place < 0 || size_t(place) >= list.size() || list[place].kind != Route) return line;
    constexpr int On = 153, Off = 77;   // the Habitat List's: 60 % over the line and a pixel round it, half of that on the rest of its shadow
    auto with = [&](int alpha) { return qPremultiply(qRgba(qRed(colour), qGreen(colour), qBlue(colour), alpha)); };
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    bool any = false;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            const int of = roadOf[y * W + x];
            if (of >= 0 && of != place) continue;   // (a town's ring stays as it is)
            bool on = false;
            for (int ay = std::max(0, y - 1); ay <= std::min(H - 1, y + 1); ay++)
                for (int ax = std::max(0, x - 1); ax <= std::min(W - 1, x + 1); ax++) on = on || owner[ay * W + ax] == place;
            if (on || of == place) img.setPixel(x, y, with(on ? On : Off));
            any = any || on;
        }
    if (any) line = img;
    return line;
}

QImage UnovaMap::markOf(int place) const
{
    QImage img(16, 16, QImage::Format_ARGB32);
    img.fill(0);
    if (!loaded || place < 0 || size_t(place) >= list.size()) return img;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
        {
            const int mx = list[place].x - 8 + x, my = list[place].y - 8 + y;
            if (mx >= 0 && my >= 0 && mx < W && my < H && roadOf[my * W + mx] == place) img.setPixel(x, y, roads.pixel(mx, my));
        }
    return img;
}

QPoint UnovaMap::closeUpAt(QSize size, QPoint focus, const QRectF& area)
{
    constexpr int Side = 10, Top = 20;   // Top: the plate, and the arrow over the place
    const bool whole = !area.isEmpty() && area.width() <= size.width() && area.height() <= size.height();
    const QPoint middle = whole ? area.center().toPoint() : focus;
    auto along = [](int middle, int wide, int all, int at, int before, int after) {
        const int from = std::clamp(middle - wide / 2, at - wide + 1 + after, at - before);
        return std::clamp(from, 0, all - wide);
    };
    return QPoint(along(middle.x(), size.width(), W, focus.x(), Side, Side), along(middle.y(), size.height(), H, focus.y(), Top, Side));
}

void UnovaMap::placed(const QRectF& box, const QRect& shown)
{
    lastScale = box.width() / shown.width();
    lastZoom = qreal(W) / shown.width();
    lastShown = shown;
    origin = box.topLeft() - QPointF(shown.topLeft()) * lastScale;
}

// The flat picture (W x H): sea, land, coast, each route's line in its own state, and (fog) what
// lies far from every place shown fogged. Made again only when a mark or a colour changes.
void UnovaMap::compose(const std::vector<Mark>& marks, const Colours& c, bool texture, bool fog)
{
    std::vector<u32> key{u32(texture) | u32(fog) << 1, c.sea.rgba(), c.land.rgba(), c.coast.rgba(), c.dim.rgba(), c.lit.rgba(), c.you.rgba(),
                         c.fog.rgba(), c.fogCoast.rgba(), c.fogSea.rgba()};
    for (const Mark& m : marks) key.push_back(u32(m.seen) | u32(m.here) << 1 | u32(m.hidden) << 2);
    if (key == composedKey && !composed.isNull()) return;
    composedKey = key;
    // the fog: each pixel's distance from what is shown (the places' points and their routes'
    // lines; a two-pass chamfer transform, 3 = a step across, 4 = diagonal), clear within FogClear
    // map pixels, full past FogFull, eased between; no place shown = all fog
    std::vector<float> fogAt;
    if (fog)
    {
        const std::vector<int> d = away(marks);
        const float FogClear = 9, FogFull = 26;
        fogAt.resize(W * H);
        for (int i = 0; i < W * H; i++)
        {
            const float px = d[i] == Far ? 1e6f : d[i] / 3.0f;
            const float f = std::clamp((px - FogClear) / (FogFull - FogClear), 0.0f, 1.0f);
            fogAt[i] = f * f * (3 - 2 * f);
        }
    }
    auto blend = [](QRgb a, const QColor& b, float f) {
        if (f <= 0 || !b.isValid()) return a;
        return qRgb(int(qRed(a) + (b.red() - qRed(a)) * f), int(qGreen(a) + (b.green() - qGreen(a)) * f), int(qBlue(a) + (b.blue() - qBlue(a)) * f));
    };
    composed = QImage(W, H, QImage::Format_RGB32);
    for (int y = 0; y < H; y++)
    {
        QRgb* row = reinterpret_cast<QRgb*>(composed.scanLine(y));
        for (int x = 0; x < W; x++)
        {
            const int i = y * W + x;
            QRgb px = texture ? picture.pixel(x, y) : land[i] ? (coast[i] ? c.coast.rgb() : c.land.rgb()) : c.sea.rgb();
            if (!fogAt.empty())
                px = blend(px, land[i] ? (coast[i] ? c.fogCoast : c.fog) : c.fogSea, fogAt[i]);
            const int o = owner[i];
            if (o >= 0 && size_t(o) < marks.size() && !marks[o].hidden)
                px = marks[o].here ? c.you.rgb() : marks[o].seen ? c.lit.rgb() : c.dim.rgb();
            row[x] = px;
        }
    }
}

void UnovaMap::paint(QPainter& p, const QRectF& box, const View& view, const std::vector<Mark>& marksIn, const Colours& c)
{
    if (!loaded) return;
    std::vector<Mark> marks = marksIn;
    marks.resize(list.size());
    lastMarks = marks;
    compose(marks, c, view.texture, view.fog);

    // a whole number of device pixels per map pixel: the whole region fits the box; the close-up
    // is twice that round the focus (kept inside the map)
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1;
    // (a box a few percent short of the next whole scale takes it: the sea's edge is cut, not the map halved)
    const int fit = std::max(1, int(std::floor(std::min(box.width() * dpr / W, box.height() * dpr / H) + 0.08)));
    int s = fit;
    QPointF centre(W / 2.0, H / 2.0);
    const bool hasFocus = view.focus >= 0 && size_t(view.focus) < list.size();
    if (view.closeUp)
    {
        // the reached area at the largest whole scale that fits it (at most MaxZoom x the whole
        // region's); an area that gains nothing over the whole region: twice it round the focus
        int sa = 0;
        if (!view.area.isEmpty())
            sa = std::min(fit * MaxZoom, int(std::floor(std::min(box.width() * dpr / view.area.width(), box.height() * dpr / view.area.height()))));
        if (sa > fit) { s = sa; centre = view.area.center(); }
        else
        {
            s = fit * 2;
            if (hasFocus) centre = QPointF(list[view.focus].x, list[view.focus].y);
        }
        const qreal sc0 = s / dpr, halfW = box.width() / sc0 / 2, halfH = box.height() / sc0 / 2;
        if (hasFocus)   // (the focus kept in view, 10 map pixels in from the edge)
        {
            const qreal fx = list[view.focus].x, fy = list[view.focus].y, m = std::min<qreal>(10, std::min(halfW, halfH) / 2);
            centre.setX(std::clamp(centre.x(), fx - halfW + m, fx + halfW - m));
            centre.setY(std::clamp(centre.y(), fy - halfH + m, fy + halfH - m));
        }
        centre.setX(halfW * 2 >= W ? W / 2.0 : std::clamp<qreal>(centre.x(), halfW, W - halfW));
        centre.setY(halfH * 2 >= H ? H / 2.0 : std::clamp<qreal>(centre.y(), halfH, H - halfH));
    }
    const qreal sc = s / dpr;
    lastScale = sc;
    lastZoom = qreal(s) / fit;
    lastShown = QRectF(centre.x() - box.width() / sc / 2, centre.y() - box.height() / sc / 2, box.width() / sc, box.height() / sc);
    // (the origin on a whole device pixel, so every map pixel is the same size)
    origin = QPointF(std::round((box.center().x() - centre.x() * sc) * dpr) / dpr, std::round((box.center().y() - centre.y() * sc) * dpr) / dpr);

    p.save();
    p.setClipRect(box);
    p.fillRect(box, c.sea);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRectF(origin.x(), origin.y(), W * sc, H * sc), composed);

    // the places: towns as rounded squares, places / dungeons as diamonds, routes as dots
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal pen = std::max<qreal>(1, sc * 0.9);
    for (size_t i = 0; i < list.size(); i++)
    {
        const Place& pl = list[i];
        const Mark& m = marks[i];
        if (m.hidden) continue;
        const QPointF at = placePoint(int(i));
        const bool dungeon = m.dungeon.isValid() && m.seen;
        if (dungeon)
        {
            // a generated dungeon: a soft glow in its accent and a thin ring round its diamond
            QRadialGradient glow(at, sc * 10);
            QColor in = m.dungeon, out = m.dungeon;
            in.setAlpha(110);
            out.setAlpha(0);
            glow.setColorAt(0, in);
            glow.setColorAt(0.55, QColor(in.red(), in.green(), in.blue(), 45));
            glow.setColorAt(1, out);
            p.setPen(Qt::NoPen);
            p.setBrush(glow);
            p.drawEllipse(at, sc * 10, sc * 10);
            QColor ring = m.dungeon;
            ring.setAlpha(210);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(ring, std::max<qreal>(1, sc * 0.75)));
            p.drawEllipse(at, sc * 6.6, sc * 6.6);
        }
        const QColor fill = dungeon ? m.dungeon : m.seen ? (pl.kind == PlaceKind ? c.dungeon : c.lit) : c.dim;
        const QColor edge = m.here ? c.you : m.seen ? c.litEdge : c.dimEdge;
        p.setPen(QPen(edge, m.here ? pen * 1.5 : pen));
        p.setBrush(fill);
        if (pl.kind == Route)
        {
            p.setBrush(m.here ? c.you : fill);
            p.setPen(QPen(c.litEdge, pen));
            p.drawEllipse(at, sc * 2.2, sc * 2.2);
        }
        else if (pl.kind == PlaceKind)
        {
            const qreal r = sc * 4.2;
            QPainterPath d;
            d.moveTo(at.x(), at.y() - r); d.lineTo(at.x() + r, at.y()); d.lineTo(at.x(), at.y() + r); d.lineTo(at.x() - r, at.y());
            d.closeSubpath();
            p.drawPath(d);
        }
        else
        {
            const qreal r = sc * (pl.kind == Town ? 5 : 4);
            p.drawRoundedRect(QRectF(at.x() - r, at.y() - r, 2 * r, 2 * r), sc * 1.6, sc * 1.6);
        }
        if (m.flag)
        {
            p.setPen(QPen(c.litEdge, pen));
            p.setBrush(c.you);
            p.drawEllipse(at + QPointF(sc * 4.6, -sc * 4.6), sc * 1.9, sc * 1.9);
        }
        if (m.rift.isValid()) PaintTear(p, at + QPointF(sc * 7, -sc * 6), sc * 13, m.rift, c.litEdge);
    }
    // the pin over where the player is (last, over its neighbours)
    for (size_t i = 0; i < list.size(); i++)
    {
        if (!marks[i].here || marks[i].hidden) continue;
        const QPointF at = placePoint(int(i)) + QPointF(0, -sc * (list[i].kind == Route ? 3 : 6));
        const qreal r = sc * 3.2;
        QPainterPath pin;
        pin.moveTo(at);
        pin.lineTo(at.x() - r, at.y() - r * 2.0);
        pin.arcTo(QRectF(at.x() - r, at.y() - r * 3.0, 2 * r, 2 * r), 180, -180);
        pin.closeSubpath();
        p.setPen(QPen(c.litEdge, pen));
        p.setBrush(c.you);
        p.drawPath(pin);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(at.x(), at.y() - r * 2.0), r * 0.38, r * 0.38);
    }
    p.restore();
}

void UnovaMap::PaintTear(QPainter& p, QPointF at, qreal h, const QColor& colour, const QColor& edge)
{
    const QPointF up(h * 0.08, -h / 2), aside(h * 0.24, 0);
    QPainterPath tear(at + up);
    tear.quadTo(at + aside, at - up);
    tear.quadTo(at - aside, at + up);
    QRadialGradient glow(at, h * 0.7);
    QColor in = colour, out = colour;
    in.setAlpha(150);
    out.setAlpha(0);
    glow.setColorAt(0, in);
    glow.setColorAt(1, out);
    p.setPen(Qt::NoPen);
    p.setBrush(glow);
    p.drawEllipse(at, h * 0.7, h * 0.7);
    p.setPen(QPen(colour, std::max<qreal>(1.5, h * 0.12)));
    p.setBrush(edge);
    p.drawPath(tear);
}

const std::vector<int>& UnovaMap::routeEnds(int route) const
{
    static const std::vector<int> none;
    return route >= 0 && size_t(route) < ends.size() ? ends[route] : none;
}

QRectF UnovaMap::reachedArea(const std::vector<Mark>& marks) const
{
    // MinW x MinH: a single place's comfortable close-up (a third of the region across); the
    // margin keeps the outermost places' names and the fog's edge in view
    const qreal Margin = 16, MinW = 84, MinH = 56;
    qreal l = 1e9, t = 1e9, r = -1e9, b = -1e9;
    for (size_t i = 0; i < list.size() && i < marks.size(); i++)
    {
        if (marks[i].hidden) continue;
        l = std::min<qreal>(l, list[i].x); r = std::max<qreal>(r, list[i].x + 1);
        t = std::min<qreal>(t, list[i].y); b = std::max<qreal>(b, list[i].y + 1);
    }
    if (r < l) return QRectF();
    QRectF a(QPointF(l - Margin, t - Margin), QPointF(r + Margin, b + Margin));
    if (a.width() < MinW) a.adjust(-(MinW - a.width()) / 2, 0, (MinW - a.width()) / 2, 0);
    if (a.height() < MinH) a.adjust(0, -(MinH - a.height()) / 2, 0, (MinH - a.height()) / 2);
    return a;
}

QPointF UnovaMap::placePoint(int i) const
{
    if (i < 0 || size_t(i) >= list.size()) return QPointF();
    return origin + QPointF((list[i].x + 0.5) * lastScale, (list[i].y + 0.5) * lastScale);
}

int UnovaMap::placeAt(QPointF at, qreal reach) const
{
    int best = -1;
    qreal bestD = reach * reach;
    for (size_t i = 0; i < list.size(); i++)
    {
        if (i < lastMarks.size() && lastMarks[i].hidden) continue;
        const QPointF d = placePoint(int(i)) - at;
        const qreal dd = d.x() * d.x() + d.y() * d.y();
        if (dd <= bestD) { bestD = dd; best = int(i); }
    }
    return best;
}

int UnovaMap::step(int from, int dx, int dy, const std::vector<Mark>& marks) const
{
    if (from < 0 || size_t(from) >= list.size()) return from;
    // the nearest place within 60 degrees of the direction; distance counts sideways drift double
    int best = from;
    qreal bestScore = 1e9;
    for (size_t i = 0; i < list.size(); i++)
    {
        if (int(i) == from || (i < marks.size() && marks[i].hidden)) continue;
        const qreal ax = list[i].x - list[from].x, ay = list[i].y - list[from].y;
        const qreal along = ax * dx + ay * dy, side = std::abs(ax * dy - ay * dx);
        if (along <= 0 || side > along * 1.75) continue;
        const qreal score = along + side * 2;
        if (score < bestScore) { bestScore = score; best = int(i); }
    }
    return best;
}
