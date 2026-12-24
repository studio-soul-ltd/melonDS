/*
    Duotone: what the sun's shadows are made from (SunCasters.h).
*/
#include "SunCasters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace melonDS
{

namespace
{
// A painted shadow: how solid it is at most and at least (of 1), how bright its picture on
// average (of 1), how far it faces up (its normal's y; the steepest stairs are 0.7).
constexpr float MaxAlpha = 0.75f, MinAlpha = 0.06f, MaxBright = 0.3f, FacesUp = 0.5f;
// A picture that faces the camera: how closely (the cosine).
constexpr float FacesCamera = 0.9999f;
// ... its feet are drawn this far up it (units), and that much north of its lower edge: the shadow
// of the feet lies at the feet.
constexpr float FeetUp = 3;
// Less than this is glass, water, a glow: the light goes through.
constexpr u32 SolidAlpha = 16;

// A card: how much of its picture is cut out at least (of 1; a house wall's windows are 0.15 at most).
constexpr float CutLeast = 0.25f;
// ... what lies this far over its foot is in its shade yet (units): ground that isn't quite level.
constexpr float OverFoot = 8;
constexpr float Tile = 16;

enum TextureFormat { NoTexture = 0, A3I5 = 1, I2 = 2, I4 = 3, I8 = 4, Compressed = 5, A5I3 = 6, Direct = 7 };

u32 Alpha(u32 attr) { return attr >> 16 & 0x1F; }

u64 TileOf(float x, float z)
{
    return u64(u32(s32(std::floor(x / Tile)))) << 32 | u32(s32(std::floor(z / Tile)));
}

WorldVec Normal(const WorldVec* at) { return Unit(Cross(at[1] - at[0], at[2] - at[0])); }
float FacingUp(const WorldVec* at) { return std::abs(Normal(at).y); }

float Bright(u16 c) { return ((c & 31) * 0.30f + (c >> 5 & 31) * 0.59f + (c >> 10 & 31) * 0.11f) / 31.0f; }
}

// A texture, from a polygon's TexParam.
struct SunCasters::Picture
{
    int Format;
    u32 Width, Height, At;
    bool FirstClear;        // colour 0 is cut out

    explicit Picture(u32 texParam)
        : Format(texParam >> 26 & 7), Width(8 << (texParam >> 20 & 7)), Height(8 << (texParam >> 23 & 7)),
          At((texParam & 0xFFFF) << 3), FirstClear(texParam >> 29 & 1) {}

    bool SeeThrough() const { return Format == A3I5 || Format == A5I3; }
    bool PlainIndices() const { return Format == I2 || Format == I4 || Format == I8; }
    u32 Bits() const { return Format == I2 ? 2 : Format == I4 ? 4 : 8; }
    // A texel's bits: its palette index, under a see-through format's alpha.
    u32 Texel(const std::vector<u8>& texels, u32 n) const
    {
        const u32 bit = n * Bits();
        return texels[bit / 8] >> bit % 8 & ((1 << Bits()) - 1);
    }
};

void SunCasters::Load(const Picture& picture)
{
    Texels.resize(picture.Width * picture.Height * picture.Bits() / 8);
    From->Read(picture.At, Texels.data(), u32(Texels.size()));
}

void SunCasters::Begin(const TextureMemory& textures, const GPU3D::Scene& scene)
{
    From = &textures;
    View = ScenePlaces(scene);
    DarkPictures.clear();
    CutPictures.clear();
    Gathered = false;
}

// Whether enough of a picture is cut out for a card, by every second texel each way.
bool SunCasters::CutOut(const Picture& picture)
{
    if (!picture.PlainIndices() || !picture.FirstClear) return false;
    Load(picture);
    u32 cut = 0;
    for (u32 y = 0; y < picture.Height; y += 2)
        for (u32 x = 0; x < picture.Width; x += 2)
            cut += picture.Texel(Texels, y * picture.Width + x) == 0;
    return cut * 4 >= picture.Width * picture.Height * CutLeast;
}

bool SunCasters::Card(const GPU3D::SentPolygon& p)
{
    auto known = CutPictures.find(p.TexParam);
    if (known == CutPictures.end()) known = CutPictures.emplace(p.TexParam, CutOut(Picture(p.TexParam))).first;
    return known->second;
}

// Where the upright cards stand. One on the line between two tiles stands in both.
void SunCasters::FindFeet(const std::vector<GPU3D::SentPolygon>& sent)
{
    constexpr float Edge = 0.2f;
    Feet.clear();
    for (const GPU3D::SentPolygon& p : sent)
    {
        if (!Card(p)) continue;
        WorldVec at[4];
        for (u32 i = 0; i < p.NumVertices; i++) at[i] = View.Of(p.Position[i]);
        if (FacingUp(at) > FacesUp) continue;
        WorldVec low = at[0], high = at[0];
        for (u32 i = 1; i < p.NumVertices; i++)
        {
            low = {std::min(low.x, at[i].x), std::min(low.y, at[i].y), std::min(low.z, at[i].z)};
            high = {std::max(high.x, at[i].x), high.y, std::max(high.z, at[i].z)};
        }
        if (high.x - low.x > 64 * Tile || high.z - low.z > 64 * Tile) continue;    // (nothing that wide is a card)
        for (float x = std::floor((low.x - Edge) / Tile) * Tile; x <= high.x + Edge; x += Tile)
            for (float z = std::floor((low.z - Edge) / Tile) * Tile; z <= high.z + Edge; z += Tile)
            {
                const auto foot = Feet.emplace(TileOf(x + Tile / 2, z + Tile / 2), low.y).first;
                foot->second = std::min(foot->second, low.y);
            }
    }
}

// A card's foot: an upright one's lower edge; a flat one's (a layer of a tree's crown) is that of the
// upright cards round it, or its own height with none there (a tuft on the ground).
float SunCasters::FootOf(const WorldVec* at, u32 count) const
{
    float low = at[0].y;
    WorldVec middle = at[0];
    for (u32 i = 1; i < count; i++) { low = std::min(low, at[i].y); middle = middle + at[i]; }
    if (FacingUp(at) <= FacesUp) return low;
    const auto foot = Feet.find(TileOf(middle.x / count, middle.z / count));
    return foot == Feet.end() ? low : std::min(low, foot->second);
}

// Near black wherever the picture is see-through, on average, and see-through for the most part.
SunCasters::Paint SunCasters::Dark(const Picture& picture, u32 texPalette, u32 alpha)
{
    if (!picture.SeeThrough() && !picture.PlainIndices()) return Paint::None;
    Load(picture);
    const u32 indexBits = picture.Format == A3I5 ? 5 : picture.Format == A5I3 ? 3 : picture.Bits();
    const u32 palette = texPalette * (picture.Format == I2 ? 8 : 16);
    std::array<float, 256> brightness;
    for (u32 i = 0; i < 1u << indexBits; i++) brightness[i] = Bright(From->Colour(palette + i * 2));

    const float whole = float((1u << (8 - indexBits)) - 1);     // (a see-through format's highest alpha)
    float shown = 0, bright = 0, most = 0;
    u32 through = 0, solid = 0;
    for (u32 n = 0; n < picture.Width * picture.Height; n++)
    {
        const u32 texel = picture.Texel(Texels, n), index = texel & ((1u << indexBits) - 1);
        float a = alpha / 31.0f;
        if (picture.SeeThrough()) a *= (texel >> indexBits) / whole;
        else if (!index && picture.FirstClear) a = 0;
        if (a > MaxAlpha) { solid++; continue; }
        through += a > 0;
        shown += a;
        bright += a * brightness[index];
        most = std::max(most, a);
    }
    if (most < MinAlpha || bright > shown * MaxBright || through < solid * 2) return Paint::None;
    if (solid && alpha < 31) return Paint::None;    // (the renderer draws no part of such a polygon as solid)
    return solid ? Paint::ShadowAndSolid : Paint::Shadow;
}

SunCasters::Paint SunCasters::Painted(u32 attr, u32 texParam, u32 texPalette, const s32* const corners[3])
{
    const Picture picture(texParam);
    const u32 alpha = Alpha(attr);
    if (!picture.SeeThrough() && (alpha == 0 || alpha == 31)) return Paint::None;
    const WorldVec at[3] = {View.Of(corners[0]), View.Of(corners[1]), View.Of(corners[2])};
    const WorldVec normal = Normal(at);
    // (a camera that looks down 30 degrees or more sees the pictures that face it from above: smoke, a person)
    if (std::abs(normal.y) <= FacesUp || std::abs(Dot(normal, View.Back)) > FacesCamera) return Paint::None;

    const u64 key = u64(texParam) << 32 | (texPalette & 0xFFFF) << 8 | alpha;
    auto known = DarkPictures.find(key);
    if (known == DarkPictures.end()) known = DarkPictures.emplace(key, Dark(picture, texPalette, alpha)).first;
    return known->second;
}

SunCasters::Paint SunCasters::Painted(const Polygon& p)
{
    if (p.NumVertices < 3) return Paint::None;
    const s32* const corners[3] = {p.Vertices[0]->Position, p.Vertices[1]->Position, p.Vertices[2]->Position};
    return Painted(p.Attr, p.TexParam, p.TexPalette, corners);
}

const std::vector<SunCasters::Corner>& SunCasters::Gather(const std::vector<GPU3D::SentPolygon>& sent)
{
    if (Gathered) return Corners;
    Gathered = true;
    Corners.clear();
    FindFeet(sent);
    for (const GPU3D::SentPolygon& p : sent)
    {
        const u32 alpha = Alpha(p.Attr);
        if (alpha > 0 && alpha < SolidAlpha) continue;
        const s32* const three[3] = {p.Position[0], p.Position[1], p.Position[2]};
        if (Painted(p.Attr, p.TexParam, p.TexPalette, three) != Paint::None) continue;

        WorldVec at[4];
        float shades = std::numeric_limits<float>::max();
        for (u32 i = 0; i < p.NumVertices; i++) at[i] = View.Of(p.Position[i]);
        if (std::abs(Dot(Normal(at), View.Back)) > FacesCamera)
        {
            WorldVec feet = at[0];
            for (u32 i = 1; i < p.NumVertices; i++) if (at[i].y < feet.y) feet = at[i];
            for (u32 i = 0; i < p.NumVertices; i++) at[i] = {at[i].x, feet.y - FeetUp + Dot(at[i] - feet, View.Up), feet.z - FeetUp};
        }
        else if (Card(p)) shades = FootOf(at, p.NumVertices) + OverFoot;
        const auto corner = [&](int i) {
            return Corner {at[i], std::min(at[i].y, shades), p.TexCoords[i][0], p.TexCoords[i][1], p.TexParam, p.TexPalette};
        };
        for (int second = 1; second + 1 < int(p.NumVertices); second++)
        {
            Corners.push_back(corner(0));
            Corners.push_back(corner(second));
            Corners.push_back(corner(second + 1));
        }
    }
    return Corners;
}

}
