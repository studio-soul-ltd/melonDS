/*
    Duotone: what the sun's shadows are made from (SunCasters.h).
*/
#include "SunCasters.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "GPU.h"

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

int Format(u32 texParam) { return texParam >> 26 & 7; }
u32 IndexBits(int format) { return format == I2 ? 2 : format == I4 ? 4 : 8; }     // (the formats of plain indices)
u32 Alpha(u32 attr) { return attr >> 16 & 0x1F; }
bool SeeThrough(u32 attr, u32 texParam)
{
    return (Alpha(attr) > 0 && Alpha(attr) < 31) || Format(texParam) == A3I5 || Format(texParam) == A5I3;
}

u64 TileOf(float x, float z)
{
    return u64(u32(s32(std::floor(x / Tile)))) << 32 | u32(s32(std::floor(z / Tile)));
}

float FacingUp(const WorldVec* at) { return std::abs(Unit(Cross(at[1] - at[0], at[2] - at[0])).y); }

float Bright(u16 c) { return ((c & 31) * 0.30f + (c >> 5 & 31) * 0.59f + (c >> 10 & 31) * 0.11f) / 31.0f; }
}

void SunCasters::Begin(const GPU& gpu, const GPU3D::Scene& scene)
{
    From = &gpu;
    View = ScenePlaces(scene);
    DarkPictures.clear();
    CutPictures.clear();
}

// A texel's palette index in a picture at `at`, `bits` a texel.
u32 SunCasters::Index(u32 at, u32 texel, u32 bits) const
{
    const u32 bit = texel * bits;
    return From->ReadVRAM_Texture<u8>(at + bit / 8) >> bit % 8 & ((1 << bits) - 1);
}

// How much of a picture is cut out, by every second texel each way.
bool SunCasters::CutOut(u32 texParam) const
{
    const int format = Format(texParam);
    if ((format != I2 && format != I4 && format != I8) || !(texParam >> 29 & 1)) return false;
    const u32 width = 8 << (texParam >> 20 & 7), height = 8 << (texParam >> 23 & 7), at = (texParam & 0xFFFF) << 3;
    const u32 bits = IndexBits(format);
    u32 cut = 0;
    for (u32 y = 0; y < height; y += 2)
        for (u32 x = 0; x < width; x += 2)
        {
            cut += Index(at, y * width + x, bits) == 0;
        }
    return cut * 4 >= width * height * CutLeast;
}

bool SunCasters::Card(const GPU3D::SentPolygon& p)
{
    auto known = CutPictures.find(p.TexParam);
    if (known == CutPictures.end()) known = CutPictures.emplace(p.TexParam, CutOut(p.TexParam)).first;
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
SunCasters::Paint SunCasters::Dark(u32 texParam, u32 texPalette, u32 alpha)
{
    const int format = Format(texParam);
    if (format != A3I5 && format != A5I3 && format != I2 && format != I4 && format != I8) return Paint::None;
    const u32 width = 8 << (texParam >> 20 & 7), height = 8 << (texParam >> 23 & 7), at = (texParam & 0xFFFF) << 3;
    const bool firstClear = texParam >> 29 & 1;
    float shown = 0, bright = 0, most = 0;
    u32 through = 0, solid = 0;
    for (u32 y = 0; y < height; y++)
        for (u32 x = 0; x < width; x++)
        {
            const u32 n = y * width + x;
            u32 index;
            float a;
            if (format == A3I5)      { const u8 t = From->ReadVRAM_Texture<u8>(at + n); index = t & 31; a = (t >> 5) / 7.0f; }
            else if (format == A5I3) { const u8 t = From->ReadVRAM_Texture<u8>(at + n); index = t & 7; a = (t >> 3) / 31.0f; }
            else
            {
                index = Index(at, n, IndexBits(format));
                a = index || !firstClear ? 1.0f : 0.0f;
            }
            a *= alpha / 31.0f;
            if (a > MaxAlpha) { solid++; continue; }
            through += a > 0;
            shown += a;
            most = std::max(most, a);
            if (a > 0) bright += a * Bright(From->ReadVRAM_TexPal<u16>((texPalette * (format == I2 ? 4 : 8) + index) * 2));
        }
    if (most < MinAlpha || bright > shown * MaxBright || through < solid * 2) return Paint::None;
    if (solid && alpha < 31) return Paint::None;    // (the renderer draws no part of such a polygon as solid)
    return solid ? Paint::ShadowAndSolid : Paint::Shadow;
}

SunCasters::Paint SunCasters::Painted(u32 attr, u32 texParam, u32 texPalette, const s32* const corners[3])
{
    if (!SeeThrough(attr, texParam)) return Paint::None;
    const u64 key = u64(texParam) << 32 | (texPalette & 0xFFFF) << 8 | Alpha(attr);
    auto known = DarkPictures.find(key);
    if (known == DarkPictures.end()) known = DarkPictures.emplace(key, Dark(texParam, texPalette, Alpha(attr))).first;
    if (known->second == Paint::None) return Paint::None;
    const WorldVec a = View.Of(corners[0]), b = View.Of(corners[1]), c = View.Of(corners[2]);
    return std::abs(Unit(Cross(b - a, c - a)).y) > FacesUp ? known->second : Paint::None;
}

SunCasters::Paint SunCasters::Painted(const Polygon& p)
{
    if (p.NumVertices < 3) return Paint::None;
    const s32* const corners[3] = {p.Vertices[0]->Position, p.Vertices[1]->Position, p.Vertices[2]->Position};
    return Painted(p.Attr, p.TexParam, p.TexPalette, corners);
}

const std::vector<SunCasters::Corner>& SunCasters::Gather(const std::vector<GPU3D::SentPolygon>& sent)
{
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
        if (std::abs(Dot(Unit(Cross(at[1] - at[0], at[2] - at[0])), View.Back)) > FacesCamera)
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
