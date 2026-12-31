// Duotone: see PlaceFade.h (GPL-3.0, same as melonDS).
#include "PlaceFade.h"

#include <algorithm>
#include <cmath>

namespace melonDS
{

namespace
{
constexpr float Full = 31;          // a channel's most
constexpr float Rounding = 0.02f;   // Keep is known to about this
constexpr double MostOff = 1.5;     // colours further from a fade than this (of 31, the mean) have changed some other way

int Channel(u16 colour, int channel) { return colour >> (5 * channel) & 31; }
}

void PlaceFade::Unfade()
{
    Keep = 1;
    std::fill(std::begin(Add), std::end(Add), 0.0f);
}

PlaceFade::Palette PlaceFade::PaletteOf(const TextureMemory& textures, u32 texParam, u32 texPalette)
{
    const DsPicture picture(texParam);
    std::vector<u8> texels(picture.Bytes());
    textures.Read(picture.At, texels.data(), picture.Bytes());
    // the colours it uses alone: what lies behind them may be another picture's
    bool used[256] {};
    for (u32 n = 0; n < picture.Width * picture.Height; n++) used[picture.Texel(texels, n)] = true;
    if (picture.FirstClear) used[0] = false;

    Palette palette {texParam, texPalette, {}, {}};
    for (u32 i = 0; i < 256; i++)
    {
        if (!used[i]) continue;
        palette.At.push_back(picture.PaletteAt(texPalette) + i * 2);
        palette.Unfaded.push_back(textures.Colour(palette.At.back()));
    }
    return palette;
}

void PlaceFade::Learn(const TextureMemory& textures, const std::vector<GPU3D::SentPolygon>& sent)
{
    for (const GPU3D::SentPolygon& p : sent)
    {
        if (!OfThePlace(p.Attr) || !DsPicture(p.TexParam).PlainIndices()) continue;
        const bool known = std::any_of(Palettes.begin(), Palettes.end(), [&](const Palette& k)
            { return k.TexParam == p.TexParam && k.TexPalette == p.TexPalette; });
        if (!known) Palettes.push_back(PaletteOf(textures, p.TexParam, p.TexPalette));
    }
}

// The fade that takes the unfaded colours nearest to those now (least squares: one Keep, an Add a channel).
PlaceFade::Fit PlaceFade::Compare(const TextureMemory& textures)
{
    double count = 0, was[3] {}, is[3] {}, wasWas = 0, wasIs = 0, isIs = 0;
    for (const Palette& palette : Palettes)
    {
        for (size_t i = 0; i < palette.At.size(); i++)
        {
            const u16 now = textures.Colour(palette.At[i]);
            count++;
            for (int c = 0; c < 3; c++)
            {
                const double a = Channel(palette.Unfaded[i], c), b = Channel(now, c);
                was[c] += a;
                is[c] += b;
                wasWas += a * a;
                wasIs += a * b;
                isIs += b * b;
            }
        }
    }
    if (count == 0) return Fit::None;
    for (int c = 0; c < 3; c++)
    {
        wasWas -= was[c] * was[c] / count;
        wasIs -= was[c] * is[c] / count;
        isIs -= is[c] * is[c] / count;
    }
    if (wasWas < count) return Fit::None;       // all of one colour: it says nothing
    const double keep = wasIs / wasWas;
    if (keep > 1 + Rounding) return Fit::Brighter;
    if (keep < -Rounding || (isIs - keep * wasIs) / (count * 3) > MostOff * MostOff) return Fit::Other;

    Keep = float(std::clamp(keep, 0.0, 1.0));
    for (int c = 0; c < 3; c++) Add[c] = float((is[c] - keep * was[c]) / count) / Full;
    return Fit::Faded;
}

void PlaceFade::Gather(const TextureMemory& textures, const std::vector<GPU3D::SentPolygon>& sent)
{
    // A fade only takes from the differences between colours. More of them than were known: those were faded already.
    if (Compare(textures) != Fit::Faded)
    {
        Palettes.clear();
        Unfade();
    }
    if (Keep > 1 - Rounding) Learn(textures, sent);
}

}
