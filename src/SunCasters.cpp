/*
    Duotone: what the sun's shadows are made from (SunCasters.h).
*/
#include "SunCasters.h"

#include <algorithm>
#include <cmath>

#include "GPU.h"

namespace melonDS
{

namespace
{
// A painted shadow: how see-through it is at most and at least (of 1), how bright its picture on
// average (of 1), how far it faces up (its normal's y; the steepest stairs are 0.7).
constexpr float MaxAlpha = 0.75f, MinAlpha = 0.06f, MaxBright = 0.3f, FacesUp = 0.5f;
// A picture that faces the camera: how closely (the cosine).
constexpr float FacesCamera = 0.9999f;
// ... its feet are drawn this far up it (units), and that much north of its lower edge: the shadow
// of the feet lies at the feet.
constexpr float FeetUp = 3;
// Less than this is glass, water, a glow: the light goes through.
constexpr u32 SolidAlpha = 16;

enum TextureFormat { NoTexture = 0, A3I5 = 1, I2 = 2, I4 = 3, I8 = 4, Compressed = 5, A5I3 = 6, Direct = 7 };

int Format(u32 texParam) { return texParam >> 26 & 7; }
u32 Alpha(u32 attr) { return attr >> 16 & 0x1F; }
bool SeeThrough(u32 attr, u32 texParam)
{
    return (Alpha(attr) > 0 && Alpha(attr) < 31) || Format(texParam) == A3I5 || Format(texParam) == A5I3;
}

float Bright(u16 c) { return ((c & 31) * 0.30f + (c >> 5 & 31) * 0.59f + (c >> 10 & 31) * 0.11f) / 31.0f; }
}

void SunCasters::Begin(const GPU& gpu, const GPU3D::Scene& scene)
{
    From = &gpu;
    View = ScenePlaces(scene);
    DarkPictures.clear();
}

// Near black and see-through wherever the picture shows, on average over it.
bool SunCasters::Dark(u32 texParam, u32 texPalette, u32 alpha)
{
    const int format = Format(texParam);
    if (format != A3I5 && format != A5I3 && format != I2 && format != I4 && format != I8) return false;
    const u32 width = 8 << (texParam >> 20 & 7), height = 8 << (texParam >> 23 & 7), at = (texParam & 0xFFFF) << 3;
    const bool firstClear = texParam >> 29 & 1;
    float shown = 0, bright = 0, most = 0;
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
                index = format == I2 ? From->ReadVRAM_Texture<u8>(at + n / 4) >> (n % 4 * 2) & 3 : format == I4 ? From->ReadVRAM_Texture<u8>(at + n / 2) >> (n % 2 * 4) & 15 : From->ReadVRAM_Texture<u8>(at + n);
                a = index || !firstClear ? 1.0f : 0.0f;
            }
            a *= alpha / 31.0f;
            shown += a;
            most = std::max(most, a);
            if (a > 0) bright += a * Bright(From->ReadVRAM_TexPal<u16>((texPalette * (format == I2 ? 4 : 8) + index) * 2));
        }
    return most >= MinAlpha && most <= MaxAlpha && bright <= shown * MaxBright;
}

bool SunCasters::Painted(u32 attr, u32 texParam, u32 texPalette, const s32* const corners[3])
{
    if (!SeeThrough(attr, texParam)) return false;
    const u64 key = u64(texParam) << 32 | (texPalette & 0xFFFF) << 8 | Alpha(attr);
    auto known = DarkPictures.find(key);
    if (known == DarkPictures.end()) known = DarkPictures.emplace(key, Dark(texParam, texPalette, Alpha(attr))).first;
    if (!known->second) return false;
    const WorldVec a = View.Of(corners[0]), b = View.Of(corners[1]), c = View.Of(corners[2]);
    return std::abs(Unit(Cross(b - a, c - a)).y) > FacesUp;
}

bool SunCasters::Painted(const Polygon& p)
{
    if (p.NumVertices < 3) return false;
    const s32* const corners[3] = {p.Vertices[0]->Position, p.Vertices[1]->Position, p.Vertices[2]->Position};
    return Painted(p.Attr, p.TexParam, p.TexPalette, corners);
}

const std::vector<SunCasters::Corner>& SunCasters::Gather(const std::vector<GPU3D::SentPolygon>& sent)
{
    Corners.clear();
    for (const GPU3D::SentPolygon& p : sent)
    {
        const u32 alpha = Alpha(p.Attr);
        if (alpha > 0 && alpha < SolidAlpha) continue;
        const s32* const three[3] = {p.Position[0], p.Position[1], p.Position[2]};
        if (Painted(p.Attr, p.TexParam, p.TexPalette, three)) continue;

        WorldVec at[4];
        for (u32 i = 0; i < p.NumVertices; i++) at[i] = View.Of(p.Position[i]);
        if (std::abs(Dot(Unit(Cross(at[1] - at[0], at[2] - at[0])), View.Back)) > FacesCamera)
        {
            WorldVec feet = at[0];
            for (u32 i = 1; i < p.NumVertices; i++) if (at[i].y < feet.y) feet = at[i];
            for (u32 i = 0; i < p.NumVertices; i++) at[i] = {at[i].x, feet.y - FeetUp + Dot(at[i] - feet, View.Up), feet.z - FeetUp};
        }
        const auto corner = [&](int i) { return Corner {at[i], p.TexCoords[i][0], p.TexCoords[i][1], p.TexParam, p.TexPalette}; };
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
