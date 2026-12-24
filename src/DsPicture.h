/*
    Duotone: a texture of the DS, as a polygon names it (GPL-3.0, same as melonDS): where it is, its
    size and format, and its texels. For what our renderer finds out about the game's polygons
    (SunCasters.h, SurfaceKinds.h).
*/
#pragma once

#include <vector>

#include "types.h"

namespace melonDS
{

// The DS's texture memory, for reading (the pass's is GpuTextures; the unit tests' a few bytes).
class TextureMemory
{
public:
    virtual ~TextureMemory() = default;
    virtual void Read(u32 at, u8* to, u32 bytes) const = 0;     // `at` and `bytes`: multiples of 8
    virtual u16 Colour(u32 at) const = 0;                       // of the palettes
};

enum TextureFormat { NoTexture = 0, A3I5 = 1, I2 = 2, I4 = 3, I8 = 4, Compressed = 5, A5I3 = 6, Direct = 7 };

// A texture, from a polygon's TexParam (a texture set's entry in the ROM has the same bits).
struct DsPicture
{
    int Format;
    u32 Width, Height, At;
    bool FirstClear;        // colour 0 is cut out

    explicit DsPicture(u32 texParam)
        : Format(texParam >> 26 & 7), Width(8 << (texParam >> 20 & 7)), Height(8 << (texParam >> 23 & 7)),
          At((texParam & 0xFFFF) << 3), FirstClear(texParam >> 29 & 1) {}

    bool SeeThrough() const { return Format == A3I5 || Format == A5I3; }
    bool PlainIndices() const { return Format == I2 || Format == I4 || Format == I8; }
    bool Readable() const { return SeeThrough() || PlainIndices(); }     // (Texel knows its layout)
    u32 Bits() const { return Format == I2 ? 2 : Format == I4 ? 4 : 8; }
    u32 Bytes() const { return Width * Height * Bits() / 8; }
    // The bits of a texel that are its colour's number (a see-through format has its alpha over them).
    u32 IndexBits() const { return Format == A3I5 ? 5 : Format == A5I3 ? 3 : Bits(); }
    // Where its colours are, in bytes, from a polygon's TexPalette.
    u32 PaletteAt(u32 texPalette) const { return texPalette * (Format == I2 ? 8 : 16); }
    // A texel's bits: its palette index, under a see-through format's alpha.
    u32 Texel(const std::vector<u8>& texels, u32 n) const
    {
        const u32 bit = n * Bits();
        return texels[bit / 8] >> bit % 8 & ((1 << Bits()) - 1);
    }
};

}
