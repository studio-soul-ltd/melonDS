/*
    Duotone: which pixels a battle sprite covers (GPL-3.0, same as melonDS). SpriteShape.h.
*/
#include "SpriteShape.h"

#include <algorithm>
#include <cmath>

using namespace melonDS;

namespace
{
// A part of the sprite on the screen: sheet pixels -> DS pixels from the screen's middle, y down.
struct OnScreen
{
    double xu, xv, x0, yu, yv, y0;
    double u0, v0, u1, v1;      // the part on the sheet
    double x(double u, double v) const { return xu * u + xv * v + x0; }
    double y(double u, double v) const { return yu * u + yv * v + y0; }
    double size() const { return (u1 - u0) * (v1 - v0); }
    bool upright() const { return std::fabs(xv) + std::fabs(yu) < 0.02 * (std::fabs(xu) + std::fabs(yv)); }
};

const double HalfWide = 128, HalfHigh = 96;
const int FootRows = 6;
// Where the sprite's parts stand on the canvas: their middle, and their lowest edge.
const int MiddleX = SpriteShape::Side / 2, LowestY = 160;
}

bool SpriteShape::make(const SpritePolygons::List& body, const Texel& texel)
{
    colour.fill(0);
    box = {};
    like = nullptr;
    std::vector<std::pair<s32, OnScreen>> parts;    // with their depth
    for (const auto& [place, polygon] : body)
    {
        const auto clip = SpritePolygons::SheetToClip(*polygon);
        if (!clip) continue;
        if (!like)
        {
            like = polygon;
            first = place;
            nearest = farthest = polygon->FinalZ[0];
            w = polygon->Vertices[0]->Position[3];
            if (w <= 0) return false;
        }
        last = place;
        nearest = std::min(nearest, polygon->FinalZ[0]);
        farthest = std::max(farthest, polygon->FinalZ[0]);
        const auto& of = clip->Of;
        const double kx = HalfWide / w, ky = -HalfHigh / w;
        const auto edge = [&sheet = polygon->TexRect](int k) { return sheet[k] / SpritePolygons::TexelUnit; };
        parts.push_back({polygon->FinalZ[0], {of[0][0] * kx, of[0][1] * kx, of[0][2] * kx, of[1][0] * ky, of[1][1] * ky, of[1][2] * ky,
                                             edge(0), edge(1), edge(2), edge(3)}});
    }
    if (parts.empty()) return false;

    // the grid: the largest part's own, an upright one if there is any
    const OnScreen* grid = nullptr;
    double x0 = 1e9, x1 = -1e9, y1 = -1e9;
    for (const auto& [depth, p] : parts)
    {
        if (!grid || std::pair(p.upright(), p.size()) > std::pair(grid->upright(), grid->size())) grid = &p;
        for (int k = 0; k < 4; k++)
        {
            const double u = k & 1 ? p.u1 : p.u0, v = k & 2 ? p.v1 : p.v0;
            x0 = std::min(x0, p.x(u, v));
            x1 = std::max(x1, p.x(u, v));
            y1 = std::max(y1, p.y(u, v));
        }
    }
    scaleX = std::hypot(grid->xu, grid->yu);
    scaleY = std::hypot(grid->xv, grid->yv);
    if (scaleX < 0.05 || scaleY < 0.05) return false;   // (as good as gone)
    const double gridX = grid->x(grid->u0, grid->v0), gridY = grid->y(grid->u0, grid->v0);
    originX = gridX - scaleX * std::round((gridX - (x0 + x1) / 2) / scaleX + MiddleX);
    originY = gridY - scaleY * std::round((gridY - y1) / scaleY + LowestY);

    std::stable_sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [depth, p] : parts)
    {
        const double det = p.xu * p.yv - p.xv * p.yu;
        if (std::fabs(det) < 1e-6) continue;
        double from[2] = {1e9, 1e9}, to[2] = {-1e9, -1e9};
        for (int k = 0; k < 4; k++)
        {
            const double u = k & 1 ? p.u1 : p.u0, v = k & 2 ? p.v1 : p.v0;
            const double at[2] = {(p.x(u, v) - originX) / scaleX, (p.y(u, v) - originY) / scaleY};
            for (int a = 0; a < 2; a++) { from[a] = std::min(from[a], at[a]); to[a] = std::max(to[a], at[a]); }
        }
        const int cx1 = std::min(Side - 2, int(std::ceil(to[0]))), cy1 = std::min(Side - 2, int(std::ceil(to[1])));
        for (int cy = std::max(1, int(std::floor(from[1]))); cy <= cy1; cy++)
            for (int cx = std::max(1, int(std::floor(from[0]))); cx <= cx1; cx++)
            {
                const double x = originX + (cx + 0.5) * scaleX - p.x0, y = originY + (cy + 0.5) * scaleY - p.y0;
                const double u = (x * p.yv - y * p.xv) / det, v = (y * p.xu - x * p.yu) / det;
                if (u < p.u0 || v < p.v0 || u >= p.u1 || v >= p.v1) continue;
                const int c = texel(int(u), int(v));
                if (!c) continue;
                colour[size_t(At(cx, cy))] = u8(c);
                box.add(cx, cy);
            }
    }
    if (box.empty()) return false;
    measure();
    return true;
}

void SpriteShape::measure()
{
    for (size_t i = 0; i < colour.size(); i++)
    {
        dist[i] = colour[i] ? 0 : Far;
        deep[i] = colour[i] ? Far : 0;
    }
    // two sweeps, each pixel from its neighbours: near enough to the true distance. The rows above
    // and below are looked at first, on their own: the compiler does those several at a time.
    const auto sweep = [&](std::array<float, Side * Side>& a, const Box& over) {
        const int wide = over.w() + 1;
        const auto row = [&](int y, int by) {
            float* to = a.data() + At(over.x0, y);
            const float* from = to - by * Side;
            float best[Side];
            for (int x = 0; x < wide; x++) best[x] = std::min(std::min(from[x - 1], from[x + 1]) + 1.4f, from[x] + 1);
            for (int x = 0; x < wide; x++) to[x] = std::min(to[x], best[x]);
            if (by > 0) for (int x = 0; x < wide; x++) to[x] = std::min(to[x], to[x - 1] + 1);
            else for (int x = wide - 1; x >= 0; x--) to[x] = std::min(to[x], to[x + 1] + 1);
        };
        for (int y = over.y0; y <= over.y1; y++) row(y, 1);
        for (int y = over.y1; y >= over.y0; y--) row(y, -1);
    };
    sweep(dist, box.wider(Reach));
    sweep(deep, box.wider(0));
    std::array<float, Side> below;
    below.fill(Far);
    for (int y = Side - 1; y >= 0; y--)
        for (int x = 0; x < Side; x++)
        {
            below[size_t(x)] = in(At(x, y)) ? 0 : std::min(Far, below[size_t(x)] + 1);
            up[size_t(At(x, y))] = below[size_t(x)];
        }
    edge.clear();
    const Box near = box.wider(1);
    for (int y = near.y0; y <= near.y1; y++) for (int x = near.x0; x <= near.x1; x++) if (dist[size_t(At(x, y))] == 1) edge.push_back(At(x, y));
    int a = Side, b = 0;
    for (int y = std::max(box.y0, box.y1 - FootRows); y <= box.y1; y++)
        for (int x = box.x0; x <= box.x1; x++) if (in(At(x, y))) { a = std::min(a, x); b = std::max(b, x); }
    footMid = (a + b) / 2.0;
    footWide = b - a;
}

AddedQuad SpriteShape::quad(const Box& pixels) const
{
    AddedQuad quad;
    const int corners[4][2] = {{pixels.x0, pixels.y0}, {pixels.x0, pixels.y1 + 1}, {pixels.x1 + 1, pixels.y1 + 1}, {pixels.x1 + 1, pixels.y0}};
    for (int i = 0; i < 4; i++)
    {
        s32* to = quad.Corners[i].Position;
        to[0] = s32(std::lround((originX + corners[i][0] * scaleX) / HalfWide * w));
        to[1] = s32(std::lround(-(originY + corners[i][1] * scaleY) / HalfHigh * w));
        to[2] = like->Vertices[0]->Position[2];
        to[3] = s32(w);
    }
    std::copy_n(like->Vertices[0]->Color, 3, quad.Color);
    quad.Attr = like->Attr;
    quad.WBuffer = like->WBuffer;
    std::copy_n(like->Viewport, 6, quad.Viewport);
    return quad;
}
