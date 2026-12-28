/*
    Duotone: where a battle sprite was a moment ago (GPL-3.0, same as melonDS). SpriteTrail.h.
*/
#include "SpriteTrail.h"

namespace
{
const double EchoEvery = 1 / 15.0;      // how often it keeps a shape
const size_t EchoesKept = 10;
}

void SpriteTrail::note(const SpriteShape& m, double now)
{
    if (!shapes.empty() && now - shapes.back().at < EchoEvery) return;
    Shape s;
    s.at = now;
    for (int y = m.box.y0; y <= m.box.y1; y++)
        for (int x = m.box.x0; x <= m.box.x1; x++)
        {
            const int i = SpriteShape::At(x, y);
            if (m.in(i) && (y % 2 || m.deep[size_t(i)] < 2)) s.echo.push_back(i);
        }
    shapes.push_back(std::move(s));
    if (shapes.size() > EchoesKept) shapes.pop_front();
}

const SpriteTrail::Shape* SpriteTrail::before(double now, double ago) const
{
    for (auto it = shapes.rbegin(); it != shapes.rend(); ++it) if (now - it->at >= ago - EchoEvery / 2) return &*it;
    return nullptr;
}
