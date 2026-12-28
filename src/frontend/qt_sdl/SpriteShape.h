/*
    Duotone: which pixels a battle sprite covers in the game's 3D picture now, and how far every pixel
    round it is from it (GPL-3.0, same as melonDS): what an affix's aura is drawn from (AffixGlow.h;
    Duotone's docs/BATTLE_ENGINE.md "Affix effects").

    The shape is a square canvas of the sprite's own pixels, upright, with the sprite in the middle.
    Its grid lies on the sprite's largest part, so an effect's pixels line up with the Pokemon's.

    Pure: polygons and texels in.
*/
#ifndef SPRITESHAPE_H
#define SPRITESHAPE_H

#include <array>
#include <functional>
#include <vector>

#include "AddedPolygons.h"
#include "SpritePolygons.h"

class SpriteShape
{
public:
    static constexpr int Side = 208;
    static constexpr float Far = 99;            // further away than this isn't told apart
    static constexpr int Reach = 32;            // `dist` is right this far out (Far beyond it)
    struct Box
    {
        int x0 = Side, y0 = Side, x1 = -1, y1 = -1;     // the last pixels are in it
        int w() const { return x1 - x0; }
        int h() const { return y1 - y0; }
        bool empty() const { return x1 < x0; }
        void add(int x, int y) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
        // this much wider each way, on the canvas and not at its very edge
        Box wider(int by) const { return {std::max(1, x0 - by), std::max(1, y0 - by), std::min(Side - 2, x1 + by), std::min(Side - 2, y1 + by)}; }
    };
    // A pixel of the sprite's sheet: its colour's number in the palette (0: clear).
    using Texel = std::function<int(int u, int v)>;

    // The shape of the sprite whose polygons these are. False: none of it is in the picture.
    bool make(const SpritePolygons::List& body, const Texel& texel);

    static int At(int x, int y) { return y * Side + x; }
    bool in(int i) const { return colour[size_t(i)] != 0; }
    std::array<melonDS::u8, Side * Side> colour;    // the sprite's own colour there (0: not a pixel of it)
    std::array<float, Side * Side> dist;            // to the sprite (0 on it)
    std::array<float, Side * Side> deep;            // from outside (0 off it, 1 its outermost pixels)
    std::array<float, Side * Side> up;              // pixels straight down to the sprite (0 on it, Far: none below)
    std::vector<int> edge;                          // the pixels just outside
    Box box;                                        // the sprite's
    double midX() const { return (box.x0 + box.x1) / 2.0; }
    double midY() const { return (box.y0 + box.y1) / 2.0; }
    double footMid = 0, footWide = 0;               // its lowest few rows

    // These pixels of the canvas as a quad in the sprite's plane, like its polygons. The texture, the ID,
    // the depth and the place in the list are the caller's.
    melonDS::AddedQuad quad(const Box& pixels) const;
    melonDS::s32 nearest = 0, farthest = 0;         // the sprite's polygons in the depth buffer
    melonDS::u32 first = 0, last = 0;               // ... in the picture's list
    const melonDS::Polygon* like = nullptr;         // one of them

private:
    void measure();
    double originX = 0, originY = 0, scaleX = 1, scaleY = 1;    // canvas pixel -> DS pixels from the screen's middle
    double w = 1;
};

#endif
