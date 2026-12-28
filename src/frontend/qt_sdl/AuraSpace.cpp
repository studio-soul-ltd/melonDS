/*
    Duotone: the room round a Pokemon in battle, for an aura in three dimensions (GPL-3.0, same as melonDS).
    AuraSpace.h.
*/
#include "AuraSpace.h"

using namespace GlowPaint;

namespace
{
constexpr double Distance = 170;    // from the eye to the Pokemon, in its pixels
constexpr double Tilt = .30;        // the eye looks down: something nearer stands so much lower in the picture
constexpr double WidestRing = 60;   // where `away` is 1
constexpr double Darkest = .55;     // how much of the dark a piece takes on there

// How large a piece is drawn, so far towards you.
double SizeAt(double toward) { return Distance / (Distance - std::min(toward, Distance / 2)); }
}

double AuraSpace::girth() const { return Clamp(m.box.w() / 2.0, 14, 44); }

AuraPlace AuraSpace::Round(double way, double radius, double up) { return {std::sin(way) * radius, up, std::cos(way) * radius}; }

int AuraSpace::StepsAlong(double length, double radius)
{
    return std::max(1, int(std::fabs(length) * radius * SizeAt(radius) * 1.4));
}

AuraSpace::Piece AuraSpace::at(const AuraPlace& place)
{
    made.push_back({place.toward, pixels.size()});
    Piece piece;
    piece.space = this;
    piece.size = SizeAt(place.toward);
    piece.away = Clamp(-place.toward / WidestRing, -1, 1);
    piece.dark = std::max(0.0, piece.away) * Darkest;
    piece.left = m.midX() + place.right * piece.size;
    piece.top = m.box.y1 - (place.up - place.toward * Tilt) * piece.size;
    return piece;
}

void AuraSpace::Piece::put(double x, double y, Rgb c, double a)
{
    if (a <= 0) return;
    space->pixels.push_back({float(left + x), float(top + y), float(a), dark > 0 ? Mix(c, space->shade, dark, 4) : c});
}

void AuraSpace::stamp(const AuraPlace& place, const char* drawing, Rgb c, Rgb bright, double a)
{
    Piece piece = at(place);
    const Size s = SizeOf(drawing);
    // (a drawing keeps its pixels: at half or double size it would only be blurred)
    EachOf(drawing, [&](int i, int j, bool high) { piece.put(i - s.w / 2, j - s.h / 2, high ? bright : c, a); });
}

void AuraSpace::ball(const AuraPlace& place, double radius, const Palette& p, double a)
{
    Piece piece = at(place);
    const double r = radius * piece.size;
    for (int y = int(-r - 1); y <= r + 1; y++)
        for (int x = int(-r - 1); x <= r + 1; x++)
        {
            const double d = std::hypot(x, y);
            if (d <= r) piece.put(x, y, std::hypot(x + r * .3, y + r * .35) < r * .45 ? p.light : d > r - .9 ? p.deep : p.mid, a);
        }
}

void AuraSpace::paint(Layer& back, Layer& front, Layer& over)
{
    std::vector<size_t> order(made.size());
    for (size_t i = 0; i < order.size(); i++) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [this](size_t a, size_t b) { return made[a].toward < made[b].toward; });
    for (size_t i : order)
    {
        const size_t end = i + 1 < made.size() ? made[i + 1].first : pixels.size();
        for (size_t k = made[i].first; k < end; k++)
        {
            const Pixel& p = pixels[k];
            if (made[i].toward < 0) { back.put(p.x, p.y, p.c, p.a); continue; }
            front.put(p.x, p.y, p.c, p.a);
            over.put(p.x, p.y, p.c, p.a);
        }
    }
    pixels.clear();
    made.clear();
}
