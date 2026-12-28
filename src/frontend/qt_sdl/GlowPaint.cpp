/*
    Duotone: the paint of the affixes' effects in battle (GPL-3.0, same as melonDS). GlowPaint.h.
*/
#include "GlowPaint.h"

using namespace melonDS;

namespace GlowPaint
{
Rgb Mix(Rgb a, Rgb b, double k, int steps)
{
    k = std::round(Clamp(k) * steps) / steps;
    const auto of = [&](int p, int q) { return int(std::lround(p + (q - p) * k)); };
    return {of(a.r, b.r), of(a.g, b.g), of(a.b, b.b)};
}

double Hash(s32 a, s32 b)
{
    u32 h = u32(a) * 374761393u + u32(b) * 668265263u;
    h = (h ^ h >> 13) * 1274126177u;
    return double(h ^ h >> 16) / 4294967296.0;
}

float Noise(double x, double y)
{
    const double fx = std::floor(x), fy = std::floor(y), u = x - fx, v = y - fy, s = u * u * (3 - 2 * u), q = v * v * (3 - 2 * v);
    const s32 a = s32(fx), b = s32(fy);
    const double top = Hash(a, b) + (Hash(a + 1, b) - Hash(a, b)) * s, bottom = Hash(a, b + 1) + (Hash(a + 1, b + 1) - Hash(a, b + 1)) * s;
    return float(top + (bottom - top) * q);
}

u8 Colours::of(Rgb c)
{
    size_t nearest = 0;
    int least = 1 << 30;
    for (size_t i = 0; i < list.size(); i++)
    {
        const int dr = list[i].r - c.r, dg = list[i].g - c.g, db = list[i].b - c.b, gap = dr * dr + dg * dg + db * db;
        if (gap < least) { least = gap; nearest = i; }
    }
    if (least && list.size() < Most) { list.push_back(c); return u8(list.size()); }
    return u8(nearest + 1);
}

void Layer::put(double x, double y, Rgb c, double a)
{
    const int px = int(std::floor(x)), py = int(std::floor(y));
    if (px < 1 || py < 1 || px >= Side - 1 || py >= Side - 1 || a <= 0) return;
    const size_t i = size_t(SpriteShape::At(px, py));
    const float over = float(std::min(a, 1.0)), rest = alpha[i] * (1 - over);
    if (over >= rest) number[i] = colours.of(c);
    alpha[i] = over + rest;
    used.add(px, py);
}

void Layer::over(const Layer& top)
{
    if (top.used.empty()) return;
    for (int y = top.used.y0; y <= top.used.y1; y++)
        for (int x = top.used.x0; x <= top.used.x1; x++)
        {
            const size_t i = size_t(SpriteShape::At(x, y));
            if (top.alpha[i] <= 0) continue;
            const float rest = alpha[i] * (1 - top.alpha[i]);
            if (top.alpha[i] >= rest) number[i] = top.number[i];
            alpha[i] = top.alpha[i] + rest;
            used.add(x, y);
        }
}

Size SizeOf(const char* drawing)
{
    Size s {0, 1};
    while (drawing[s.w] && drawing[s.w] != '/') s.w++;
    for (const char* p = drawing; *p; p++) s.h += *p == '/';
    return s;
}

void Stamp(Layer& to, double x, double y, const char* drawing, Rgb c, Rgb bright, double a)
{
    const Size s = SizeOf(drawing);
    const double left = std::round(x - s.w / 2.0), top = std::round(y - s.h / 2.0);
    EachOf(drawing, [&](int i, int j, bool high) { to.put(left + i, top + j, high ? bright : c, a); });
}
}
