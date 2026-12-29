/*
    Duotone: polygons of our own in the game's 3D picture (GPL-3.0, same as melonDS): drawn by the
    3D renderer among the game's, as if the game had sent them, so they have its depth, fog and
    size, and are in every recording. The frontend says which (it derives from this class); the
    game knows nothing of them. Used in battle, for what a dressed Pokemon wears (Duotone's
    docs/DRESS_UP.md) and for the affixes' effects (docs/BATTLE_ENGINE.md "Affix effects"); on the
    software and OpenGL renderers.

    Their pictures are in texture memory the DS leaves free: texture slots 2 and 3, each while the
    game has no memory there (Room), and the last two of the eight palette slots, where a DS can't
    put any.
*/
#pragma once

#include <array>
#include <vector>

#include "GPU3D.h"

namespace melonDS
{

// a flat four-cornered picture
struct AddedQuad
{
    struct Corner { s32 Position[4]; s16 TexCoords[2]; } Corners[4];   // clip coordinates, 1/16 texels
    s32 Color[3] {};            // as Vertex::Color
    s32 Depth = -1;             // the whole quad's place in the depth buffer (-1: from its corners)
    u32 Attr = 0, TexParam = 0, TexPalette = 0;
    bool WBuffer = false;       // as the game's polygon it goes with: Polygon::WBuffer, Polygon::Viewport
    u32 Viewport[6] {};
    u32 Before = 0;             // drawn before this one of GPU3D::RenderPolygonRAM's (which has the opaque first)
};

class AddedPolygons
{
public:
    static constexpr u32 FirstSlot = 2, SlotCount = 2, SlotBytes = 0x20000;
    static constexpr u32 PaletteAt = 0x18000, PaletteBytes = 0x8000;
    // One of the game's texture slots, with our pictures in it: texel addresses from At on.
    struct TextureSlot
    {
        u32 Slot, At = Slot * SlotBytes;
        u32 Used = 0;       // bytes from its start
        alignas(u64) u8 Texels[SlotBytes] {};
    };
    static constexpr size_t MaxQuads = 128;

    virtual ~AddedPolygons() = default;
    // The game's picture is complete and is drawn next: fills Quads. The emulator thread, at VBlank.
    virtual void Collect(const GPU3D& gpu3d) = 0;

    // The picture is drawn now, and the game's textures are as they will be in it (at VBlank it is still
    // writing them): the last moment to change Texels to go with them. Whether it changed any.
    virtual bool Repaint(const GPU& gpu) { (void)gpu; return false; }

    // Puts Quads into the picture (GPU3D::VBlank).
    void Insert(GPU3D& gpu3d);
    // The picture is drawn now (GPU3D::VCount215), and the game may have put memory of its own in a
    // texture slot of ours since: then ours are taken out of the picture again (false).
    bool Keep(GPU& gpu);
    // Whether the game leaves a texture slot to us, on a renderer that draws ours (not the compute one).
    static bool Room(const GPU& gpu, u32 slot);
    // The picture's polygons without ours: what the game sent (a save state has these).
    struct Games { std::array<Polygon*, 2048> List {}; u32 Count = 0; };
    Games GamesOwn(const GPU3D& gpu3d) const;
    void TakeOut(GPU3D& gpu3d);
    // Whether `polygon` is one of ours.
    bool Mine(const Polygon* polygon) const { return polygon >= Polygons && polygon < Polygons + MaxQuads; }

    std::vector<AddedQuad> Quads;
    std::array<TextureSlot, SlotCount> Textures {{{FirstSlot}, {FirstSlot + 1}}};
    alignas(u64) u8 Palette[PaletteBytes] {};
    u32 PaletteUsed = 0;                        // bytes from its start
    // A palette for AddedQuad::TexPalette, its first colour the clear one (0: no room). PaletteUsed = 0
    // gives all of them back.
    u32 AddPalette(const u16* colours, size_t count);
    // Whether the renderer has to put them in its texture memory for the picture it draws next.
    bool InPicture() const { return !Quads.empty(); }

private:
    Polygon Polygons[MaxQuads] {};
    Vertex Vertices[MaxQuads][10] {};
};

}
