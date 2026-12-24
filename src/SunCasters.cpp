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

// A card, a sheet on the ground: how much of its picture is cut out or see-through at least (of 1; a
// house wall's windows are 0.15 at most, a cliff's or a lawn's edge 0.1).
constexpr float HoledLeast = 0.25f;
// ... what lies this far over its foot is in its shade yet (units): ground that isn't quite level.
constexpr float OverFoot = 8;
// A sheet on the ground: how far over it at most (units: snow, tracks and leaves are laid 2 to 7 over it,
// a lip of rock at the sea 6 to 8; a fence's top rail is 10 or more), and how closely the two face the same
// way (the cosine).
constexpr float LiesOver = 8.5f, LiesAlong = 0.95f;
// A board over a roof: its lower edge is level to this (units), and what is under it slopes at least
// this much (its normal's y at most: 14 degrees; under a gate, a bridge or a sign on posts is flat ground).
constexpr float LevelEdge = 1, RoofSlopes = 0.97f;
constexpr float Tile = 16;

u32 Alpha(u32 attr) { return attr >> 16 & 0x1F; }

u64 TileOf(float x, float z)
{
    return u64(u32(s32(std::floor(x / Tile)))) << 32 | u32(s32(std::floor(z / Tile)));
}

WorldVec Normal(const WorldVec* at) { return Unit(Cross(at[1] - at[0], at[2] - at[0])); }
float FacingUp(const WorldVec* at) { return std::abs(Normal(at).y); }

float Bright(u16 c) { return ((c & 31) * 0.30f + (c >> 5 & 31) * 0.59f + (c >> 10 & 31) * 0.11f) / 31.0f; }
}

void SunCasters::Load(const DsPicture& picture)
{
    Texels.resize(picture.Bytes());
    From->Read(picture.At, Texels.data(), u32(Texels.size()));
}

void SunCasters::Begin(const TextureMemory& textures, const GPU3D::Scene& scene)
{
    From = &textures;
    View = ScenePlaces(scene);
    DarkPictures.clear();
    HoledPictures.clear();
    Gathered = false;
}

// Whether enough of a picture isn't solid, by every second texel each way.
bool SunCasters::Holes(const DsPicture& picture)
{
    if (!picture.SeeThrough() && !(picture.PlainIndices() && picture.FirstClear)) return false;
    Load(picture);
    // (a texel's alpha stands over its index; a cut-out picture's one hole is index 0)
    const u32 solid = picture.SeeThrough() ? ((1u << picture.Bits()) - (1u << picture.IndexBits())) : 1;
    u32 holes = 0;
    for (u32 y = 0; y < picture.Height; y += 2)
        for (u32 x = 0; x < picture.Width; x += 2)
            holes += picture.Texel(Texels, y * picture.Width + x) < solid;
    return holes * 4 >= picture.Width * picture.Height * HoledLeast;
}

bool SunCasters::Holed(u32 texParam)
{
    auto known = HoledPictures.find(texParam);
    if (known == HoledPictures.end()) known = HoledPictures.emplace(texParam, Holes(DsPicture(texParam))).first;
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

// The solid surfaces that face up. Water counts, whatever its picture: foam lies on it.
void SunCasters::FindFloors(const std::vector<GPU3D::SentPolygon>& sent, SurfaceKinds& kinds)
{
    Floors.Clear();
    for (const GPU3D::SentPolygon& p : sent)
    {
        const u32 alpha = Alpha(p.Attr);
        if (alpha > 0 && alpha < SolidAlpha) continue;
        WorldVec at[4];
        for (u32 i = 0; i < p.NumVertices; i++) at[i] = View.Of(p.Position[i]);
        const WorldVec normal = Normal(at);
        if (std::abs(normal.y) <= FacesUp || std::abs(Dot(normal, View.Back)) > FacesCamera) continue;
        if (Holed(p.TexParam) && !kinds.Of(p.TexParam, p.TexPalette)) continue;
        Floors.Add(at, p.NumVertices);
    }
}

bool SunCasters::LiesOnFloor(const WorldVec* at, u32 count) const
{
    const WorldVec normal = Normal(at);
    if (std::abs(normal.y) <= FacesUp) return false;
    WorldVec middle;
    for (u32 i = 0; i < count; i++) middle = middle + at[i] * (1.0f / count);
    const auto floor = Floors.Under(middle);
    return floor && middle.y - floor->Height <= LiesOver && std::abs(Dot(normal, floor->Normal)) >= LiesAlong;
}

// A board's lower edge comes down to the roof under it.
void SunCasters::ReachRoof(WorldVec at[4]) const
{
    if (FacingUp(at) > FacesUp) return;
    std::array<int, 4> low {0, 1, 2, 3};
    std::sort(low.begin(), low.end(), [&](int a, int b) { return at[a].y < at[b].y; });
    WorldVec &one = at[low[0]], &other = at[low[1]];
    if (other.y - one.y > LevelEdge) return;
    const WorldVec middle = (one + other) * 0.5f;
    const auto roof = Floors.Under(middle);
    if (!roof || roof->Normal.y > RoofSlopes) return;
    const float gap = middle.y - roof->Height;
    if (gap <= 0 || gap >= at[low[3]].y - middle.y) return;
    one.y -= gap;
    other.y -= gap;
}

// Near black wherever the picture is see-through, on average, and see-through for the most part.
SunCasters::Paint SunCasters::Dark(const DsPicture& picture, u32 texPalette, u32 alpha)
{
    if (!picture.Readable()) return Paint::None;
    Load(picture);
    const u32 indexBits = picture.IndexBits();
    const u32 palette = picture.PaletteAt(texPalette);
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
    const DsPicture picture(texParam);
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

const std::vector<SunCasters::Corner>& SunCasters::Gather(const std::vector<GPU3D::SentPolygon>& sent, SurfaceKinds& kinds)
{
    if (Gathered) return Corners;
    Gathered = true;
    Corners.clear();
    FindFeet(sent);
    FindFloors(sent, kinds);
    for (const GPU3D::SentPolygon& p : sent)
    {
        const u32 alpha = Alpha(p.Attr);
        if (alpha > 0 && alpha < SolidAlpha) continue;
        if (kinds.Of(p.TexParam, p.TexPalette)) continue;   // (light goes through water: its top layer would darken the ones below)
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
        else if (Holed(p.TexParam) && LiesOnFloor(at, p.NumVertices)) continue;
        else if (Card(p)) shades = FootOf(at, p.NumVertices) + OverFoot;
        else if (p.NumVertices == 4 && !Holed(p.TexParam)) ReachRoof(at);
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
