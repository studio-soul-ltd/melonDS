/*
    Duotone: what the game's polygons are made of (SurfaceKinds.h).
*/
#include "SurfaceKinds.h"

#include <algorithm>
#include <cstring>

namespace melonDS
{

u64 SurfaceKinds::LookOf(const DsPicture& picture, const std::vector<u8>& texels, const std::function<u16(u32)>& colour)
{
    // (FNV-1a, a 64-bit word a step; a shift between, or a word's high bits would never reach the low ones)
    u64 look = 0xcbf29ce484222325;
    const auto add = [&](u64 word) { look = (look ^ word) * 0x100000001b3; look ^= look >> 32; };
    add(u64(picture.Format) << 32 | picture.Width << 16 | picture.Height);
    for (size_t i = 0; i + 8 <= texels.size(); i += 8)
    {
        u64 eight;
        std::memcpy(&eight, &texels[i], 8);
        add(eight);
    }
    // only the colours it shows: what else lies in the palette's room can be another picture's
    std::vector<bool> shows(size_t(1) << picture.IndexBits());
    for (u32 n = 0; n < picture.Width * picture.Height; n++) shows[picture.Texel(texels, n) & (shows.size() - 1)] = true;
    for (u32 i = 0; i < shows.size(); i++)
        if (shows[i] && !(i == 0 && picture.FirstClear && picture.PlainIndices())) add(u64(i) << 16 | (colour(i) & 0x7FFF));
    return look;
}

void SurfaceKinds::Add(u32 texParam, u64 look, u8 kind)
{
    Known[look] = kind;
    const u32 shape = ShapeOf(texParam);
    if (std::find(Shapes.begin(), Shapes.end(), shape) == Shapes.end()) Shapes.push_back(shape);
}

u8 SurfaceKinds::Of(u32 texParam, u32 texPalette)
{
    if (std::find(Shapes.begin(), Shapes.end(), ShapeOf(texParam)) == Shapes.end()) return 0;
    const DsPicture picture(texParam);
    const u64 key = u64(texParam & 0x3FF0FFFF) << 16 | (texPalette & 0xFFFF);   // (not how it repeats)
    const auto seen = Seen.find(key);
    if (seen != Seen.end()) return seen->second;
    Texels.resize(picture.Bytes());
    From->Read(picture.At, Texels.data(), picture.Bytes());
    const u32 palette = picture.PaletteAt(texPalette);
    const auto known = Known.find(LookOf(picture, Texels, [&](u32 i) { return From->Colour(palette + i * 2); }));
    return Seen[key] = known == Known.end() ? 0 : known->second;
}

}
