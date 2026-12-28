/*
    Duotone: what a battle sprite wears, as polygons among the game's own (OutfitPolygons.h):
    Duotone: make emulator-outfits-test. No game, no window: polygons made here, as the game sends a
    sprite's. Ends with the number of checks that failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <deque>

#include "OutfitPolygons.h"
#include "SpriteMosaic.h"

using namespace melonDS;

namespace
{
int failed = 0;
void Check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

const u32 Sheet = 0x24000, Palette = 0x1000, ShadowPalette = 0x1100;

// The world -> clip coordinates of these tests' camera: moved, turned and further away downwards.
void Clip(double x, double y, s32 to[4])
{
    to[0] = s32(std::lround(300 * x - 80 * y + 5000));
    to[1] = s32(std::lround(-60 * x - 250 * y + 9000));
    to[2] = s32(std::lround(20 * y + 70000));
    to[3] = s32(std::lround(10 * y + 90000));
}

struct Picture
{
    std::deque<Vertex> vertices;
    std::deque<Polygon> polygons;
    std::vector<const Polygon*> list;

    // A cell's picture with the cell's middle at (x, y) in the world, `right` = how much of its width is
    // in view (the rest is cut off, as the 3D engine cuts it at the picture's edge).
    Polygon& add(const PokeSprite::CellPicture& p, double x, double y, s32 depth, u32 attr = 0x001F00C0, u32 palette = Palette, double right = 1)
    {
        Polygon polygon {};
        const double corners[4][2] = {{0, 0}, {0, p.h}, {p.w * right, p.h}, {p.w * right, 0}};
        for (const auto& corner : corners)
        {
            Vertex& v = vertices.emplace_back();
            v = {};
            Clip(x + p.x + corner[0], y + p.y + corner[1], v.Position);
            v.TexCoords[0] = s16((p.u + corner[0]) * 16);
            v.TexCoords[1] = s16((p.v + corner[1]) * 16);
            v.Color[0] = v.Color[1] = v.Color[2] = 0x1FFFF;
            polygon.FinalZ[polygon.NumVertices] = depth;
            polygon.Vertices[polygon.NumVertices++] = &v;
        }
        const double rect[4] = {p.u, p.v, p.u + p.w, p.v + p.h};
        for (int k = 0; k < 4; k++) polygon.TexRect[k] = s16(rect[k] * 16);
        polygon.Attr = attr;
        polygon.TexParam = Sheet >> 3 | 3u << 26;
        polygon.TexPalette = palette >> 4;
        polygon.Translucent = (attr >> 16 & 31) != 31;
        list.push_back(&polygons.emplace_back(polygon));
        return polygons.back();
    }
    OutfitPolygons::Sprite find(const OutfitPolygons::Cells& cells) const
    {
        return OutfitPolygons::Find(list.data(), u32(list.size()), Sheet, Palette, cells);
    }
};

const PokeSprite::CellPicture Head {-8, -20, 24, 24, 0, 0}, Body {-16, -16, 32, 40, 32, 0};
const OutfitPolygons::Cells Cells {{Body}, {Head}};
enum Cell { BodyCell, HeadCell };

OutfitDraw::Placed Prop(int part, double x, double y, OutfitDraw::Layer layer)
{
    return {1, QImage(10, 6, QImage::Format_ARGB32_Premultiplied), QTransform::fromTranslate(x, y), layer, part};
}

const auto AnyPicture = [](const OutfitDraw::Placed&) { return OutfitPolygons::Picture {0x1234, 0x1800}; };

bool Near(const AddedQuad::Corner& corner, double x, double y)
{
    s32 want[4];
    Clip(x, y, want);
    for (int k = 0; k < 4; k++) if (std::abs(corner.Position[k] - want[k]) > 40) return false;   // (a ninth of a pixel)
    return true;
}

void TheCells()
{
    Picture picture;
    picture.add(Body, 50, 60, 9000);
    picture.add(Head, 52, 40, 7000);
    picture.add(Body, 50, 90, 90000, 0x010F00C0, ShadowPalette);
    const auto sprite = picture.find(Cells);
    Check(sprite.body.pose.parts.size() == 2 && sprite.body.pose.parts[0].cell == HeadCell && sprite.body.pose.parts[1].cell == BodyCell,
          "the two cells are found, the nearest first");
    Check(sprite.body.nearest == 7000 && sprite.body.farthest == 9000 && sprite.body.first == 0 && sprite.body.last == 1, "and where they are");
    Check(sprite.shadow.pose.parts.size() == 1 && sprite.shadow.first == 2, "the shadow is apart from the sprite");
    Check(!picture.find({}).body.pose.parts.size(), "a sprite without cells has no parts");
}

void ThePlace(double right, const char* what)
{
    Picture picture;
    picture.add(Head, 52, 40, 7000, 0x001F00C0, Palette, right);
    const auto sprite = picture.find(Cells);
    std::vector<AddedQuad> quads;
    OutfitPolygons::Ids ids;
    OutfitPolygons::Dress(sprite.body, {Prop(0, -30, -26, OutfitDraw::Over)}, AnyPicture, ids, quads);
    // (the prop's corner is at (-30, -26) from the head's middle, which is at (52, 40))
    Check(quads.size() == 1 && Near(quads[0].Corners[0], 22, 14) && Near(quads[0].Corners[1], 22, 20)
          && Near(quads[0].Corners[2], 32, 20) && Near(quads[0].Corners[3], 32, 14), what);
    Check(quads[0].Corners[2].TexCoords[0] == 160 && quads[0].Corners[2].TexCoords[1] == 96, "the whole picture on it");
}

void TheSamePictureTwice()
{
    PokeSprite::CellPicture moved = Head;
    moved.x += 7;
    Picture picture;
    picture.add(Head, 52, 40, 7000);
    const auto sprite = picture.find({{moved}, {Head}});
    std::vector<AddedQuad> quads;
    OutfitPolygons::Ids ids;
    if (sprite.body.pose.parts.size() == 2)
        OutfitPolygons::Dress(sprite.body, {Prop(0, 7, 0, OutfitDraw::Over), Prop(1, 0, 0, OutfitDraw::Over)}, AnyPicture, ids, quads);
    Check(quads.size() == 2 && quads[0].Corners[0].Position[0] == quads[1].Corners[0].Position[0]
          && quads[0].Corners[0].Position[1] == quads[1].Corners[0].Position[1],
          "two cells with one picture: a part each, the same pixel of it at the same place");
}

void TheOrder()
{
    const std::vector<OutfitDraw::Placed> worn = {Prop(0, 0, 0, OutfitDraw::Behind), Prop(0, 0, 0, OutfitDraw::Behind),
                                                  Prop(0, 0, 0, OutfitDraw::Over), Prop(0, 0, 0, OutfitDraw::Held)};
    const auto dressed = [&](u32 attr, u32 otherAttr) {
        Picture picture;
        picture.add(Body, 50, 60, 9000, attr);
        picture.add(Head, 52, 40, 7000, otherAttr);
        std::vector<AddedQuad> quads;
        OutfitPolygons::Ids ids;
        OutfitPolygons::Dress(picture.find(Cells).body, worn, AnyPicture, ids, quads);
        return quads;
    };
    auto quads = dressed(0x001F00C0, 0x001F00C0);
    Check(quads.size() == 4 && quads[0].Depth > quads[1].Depth && quads[1].Depth > 9000 && quads[2].Depth < 7000 && quads[3].Depth < quads[2].Depth,
          "behind the sprite, over it, and what a hand holds over that");
    quads = dressed(0x001000C0, 0x011000C0);
    Check(quads[0].Before == 0 && quads[1].Before == 0 && quads[2].Before == 2 && quads[3].Before == 2,
          "see-through: sent before the sprite and after it");
    Check((quads[0].Attr >> 16 & 31) == 16 && quads[0].Attr >> 24 != quads[1].Attr >> 24 && quads[0].Attr >> 24 > 1, "as see-through as the sprite, each with its own ID");
    quads = dressed(0x001000C0, 0x001000C0);
    Check(quads[0].Before == 0 && quads[0].Depth < quads[1].Depth && quads[3].Before == 2 && quads[3].Attr >> 24 == 0,
          "see-through with one ID for all: the nearest is sent first");
}

void TwoSeeThrough()
{
    // two sprites of one picture, both fading: as in a double, over each other
    std::vector<AddedQuad> quads;
    OutfitPolygons::Ids ids;
    for (const double x : {50.0, 60.0})
    {
        Picture picture;
        picture.add(Body, x, 60, 9000, 0x001000C0).Viewport[4] = 200;
        picture.add(Head, x + 2, 40, 7000, 0x011000C0).Viewport[4] = 200;
        OutfitPolygons::Dress(picture.find(Cells).body, {Prop(0, 0, 0, OutfitDraw::Behind), Prop(0, 0, 0, OutfitDraw::Over)}, AnyPicture, ids, quads);
    }
    std::set<u32> used;
    for (const AddedQuad& quad : quads) used.insert(quad.Attr >> 24 & 63);
    Check(quads.size() == 4 && used.size() == 4 && *used.rbegin() == 62 && *used.begin() > 1, "two see-through sprites: no ID twice, none of the parts' or the speech bubbles'");
    Check(quads[0].Viewport[4] == 200, "a prop goes by its sprite's viewport");
}

void NoRoom()
{
    Picture picture;
    picture.add(Head, 52, 40, 7000);
    std::vector<AddedQuad> quads;
    OutfitPolygons::Ids ids;
    OutfitPolygons::Dress(picture.find(Cells).body, {Prop(0, 0, 0, OutfitDraw::Over)}, [](const auto&) { return OutfitPolygons::Picture(); }, ids, quads);
    Check(quads.empty(), "a prop without room for its picture is left out");
}

// A sheet with an outlined shape at its left in blocks of `side`, begun again every 32 pixels as the game
// does, and the same shape, sharp, further right.
const int SharpFrom = 128;
std::vector<u8> SheetInBlocks(int side)
{
    std::vector<u8> sheet(SpriteMosaic::SheetBytes);
    for (int y = 0; y < SpriteMosaic::SheetHeight; y++)
        for (int x = 0; x < SpriteMosaic::SheetWidth; x++)
        {
            const int block = x < SharpFrom ? x % 32 / side + x / 32 * 32 : x;
            sheet[size_t(y * SpriteMosaic::SheetWidth + x) / 2] |= u8(block % 3 << (x % 2 * 4));
        }
    return sheet;
}

void TheMosaic()
{
    const std::vector<SpriteMosaic::Piece> shown = {{0, 0, 64, 64}, {64, 32, 128, 64}}, sharp = {{SharpFrom, 0, 256, 64}};
    for (int strength = 0; strength <= 8; strength++)
    {
        const std::string at = " at strength " + std::to_string(strength);
        Check(SpriteMosaic::BlockSide(SheetInBlocks(1).data(), shown, strength) == 1, ("a sharp picture" + at).c_str());
        if (strength > 1) Check(SpriteMosaic::BlockSide(SheetInBlocks(strength).data(), shown, strength) == strength, ("blocks on the way up" + at).c_str());
        if (strength < 8) Check(SpriteMosaic::BlockSide(SheetInBlocks(strength + 2).data(), shown, strength) == strength + 2, ("blocks on the way down" + at).c_str());
        Check(SpriteMosaic::BlockSide(SheetInBlocks(4).data(), sharp, strength) == 1, ("only what is shown is looked at" + at).c_str());
    }
    Check(SpriteMosaic::BlockSide(SheetInBlocks(4).data(), {}, 4) == 1, "nothing shown is no blocks");
    Check(SpriteMosaic::Shown(7, 1, 10) == 7, "blocks of one pixel change nothing");
    Check(SpriteMosaic::Shown(4, 4, 10) == 6 && SpriteMosaic::Shown(7, 4, 10) == 6, "a block shows its middle pixel");
    Check(SpriteMosaic::Shown(8, 4, 10) == 9, "and one that is cut off, the last there is");
}
}  // namespace

int main()
{
    TheCells();
    ThePlace(1, "a prop goes where its cell's pixels are");
    ThePlace(0.4, "and where they would be when the picture's edge cuts the cell");
    TheSamePictureTwice();
    TheOrder();
    TwoSeeThrough();
    NoRoom();
    TheMosaic();
    std::printf("%d failed\n", failed);
    return failed;
}
