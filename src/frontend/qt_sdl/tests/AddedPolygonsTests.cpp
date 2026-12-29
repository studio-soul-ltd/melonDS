/*
    Duotone: the core's added polygons (AddedPolygons.cpp, GPU3D::IronBuildPolygon) in a real 3D
    engine's list: where they go, the limits, clipping, leaving again, and save states
    (GPL-3.0, same as melonDS). Duotone: make emulator-outfits-test.
*/
#include <algorithm>
#include <cstdio>
#include <memory>

#include "AddedPolygons.h"
#include "GPU.h"
#include "NDS.h"
#include "Savestate.h"

using namespace melonDS;

namespace
{
int failed = 0;
void Check(bool ok, const char* what)
{
    std::printf("%s   %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) failed++;
}

struct Added : AddedPolygons
{
    void Collect(const GPU3D&) override {}
    bool Repaint(const GPU&) override { repaints++; return changes; }
    int repaints = 0;
    bool changes = false;
};

// A renderer that knows nothing of ours, as the compute one
struct Plain : Renderer3D
{
    Plain() : Renderer3D(false) {}
    void Reset(GPU&) override {}
    void RenderFrame(GPU&) override {}
    u32* GetLine(int) override { return nullptr; }
};

// One that draws ours, and notes what it was asked to draw
struct Drawing : Plain
{
    bool IronDrawsAdded() const override { return true; }
    void RenderFrame(GPU& gpu) override { repaints = static_cast<Added&>(*gpu.GPU3D.IronAdded).repaints; same = gpu.GPU3D.RenderFrameIdentical; }
    int repaints = -1;
    bool same = false;
};

const s32 One = 0x1000;
const u32 Effects = AddedPolygons::FirstSlot, Outfits = AddedPolygons::FirstSlot + 1;    // (who has which)
const u32 Viewport[6] = {0, 191, 255, 0, 256, 192};

// A square `half` wide each way around (x, y), in clip coordinates (the screen: -One to One).
AddedQuad Quad(u32 before, s32 x = 0, s32 y = 0, s32 half = One / 4)
{
    AddedQuad quad {};   // (the corners have no values of their own: a depth left unset put it out of the picture on Windows)
    const s32 corners[4][2] = {{-1, 1}, {-1, -1}, {1, -1}, {1, 1}};
    for (int i = 0; i < 4; i++)
    {
        auto& c = quad.Corners[i];
        c.Position[0] = x + corners[i][0] * half;
        c.Position[1] = y + corners[i][1] * half;
        c.Position[3] = One;
        c.TexCoords[0] = s16(corners[i][0] > 0 ? 160 : 0);
        c.TexCoords[1] = s16(corners[i][1] < 0 ? 160 : 0);
    }
    std::copy_n(Viewport, 6, quad.Viewport);
    quad.Attr = 0x001F00C0;
    quad.TexParam = Outfits * AddedPolygons::SlotBytes >> 3;
    quad.Before = before;
    return quad;
}

struct Engine
{
    std::unique_ptr<NDS> nds = std::make_unique<NDS>();
    std::shared_ptr<Added> added = std::make_shared<Added>();
    GPU3D& gpu3d = nds->GPU.GPU3D;

    explicit Engine(u32 games)
    {
        gpu3d.IronAdded = gpu3d.IronAddedNext = added;
        gpu3d.RenderNumPolygons = games;
        for (u32 i = 0; i < games; i++) gpu3d.RenderPolygonRAM[i] = &gpu3d.PolygonRAM[i];
    }
    void insert(const std::vector<AddedQuad>& quads)
    {
        added->Quads = quads;
        added->Insert(gpu3d);
    }
    // The list as numbers: the game's by their place, ours as -1.
    std::vector<int> list() const
    {
        std::vector<int> out;
        for (u32 i = 0; i < gpu3d.RenderNumPolygons; i++)
        {
            const melonDS::Polygon* p = gpu3d.RenderPolygonRAM[i];
            out.push_back(added->Mine(p) ? -1 : int(p - &gpu3d.PolygonRAM[0]));
        }
        return out;
    }
};

void Places()
{
    Engine e(3);
    e.insert({Quad(3, 0), Quad(0), Quad(1, -One / 2), Quad(1, One / 2)});
    Check(e.list() == std::vector<int>({-1, 0, -1, -1, 1, 2, -1}), "before the first, two at one place, after the last");
    const auto& ram = e.gpu3d.RenderPolygonRAM;
    Check(ram[2]->Vertices[0]->FinalPosition[0] < ram[3]->Vertices[0]->FinalPosition[0], "two at one place stay in their order");

    Engine none(0);
    none.insert({Quad(0)});
    Check(none.list() == std::vector<int>({-1}), "into an empty picture");
    Engine nothing(2);
    nothing.insert({});
    Check(nothing.list() == std::vector<int>({0, 1}), "none added: the list as it was");
}

void Limits()
{
    Engine many(1);
    many.insert(std::vector<AddedQuad>(AddedPolygons::MaxQuads + 5, Quad(1)));
    Check(many.gpu3d.RenderNumPolygons == AddedPolygons::MaxQuads + 1, "no more than MaxQuads");

    Engine full(2047);
    full.insert({Quad(2047), Quad(5)});
    const auto list = full.list();
    Check(list.size() == 2048 && list[4] == 4 && list[5] == -1 && list[6] == 5 && list[2047] == 2046, "one place left: one goes in, the game's all stay");
    Engine over(2048);
    over.insert({Quad(0)});
    Check(over.list().size() == 2048 && over.list()[0] == 0, "a full list: none");
}

void Clipping()
{
    Engine e(1);
    e.insert({Quad(1, One), Quad(1, 3 * One)});
    Check(e.list() == std::vector<int>({0, -1}), "out of view: left out");
    const melonDS::Polygon& cut = *e.gpu3d.RenderPolygonRAM[1];
    s32 right = 0, texture = 0;
    for (u32 i = 0; i < cut.NumVertices; i++)
    {
        right = std::max(right, cut.Vertices[i]->FinalPosition[0]);
        texture = std::max<s32>(texture, cut.Vertices[i]->TexCoords[0]);
    }
    Check(right == 256 && std::abs(texture - 80) <= 1, "over the picture's edge: cut there, its picture too");
    Check(cut.TexRect[2] == 160, "... and TexRect is the whole one's");
    s32 most = 0;
    for (u32 i = 0; i < cut.Whole.Count; i++) most = std::max(most, cut.Whole.At[i][0]);
    s32 kept = 0;
    for (u32 i = 0; i < cut.NumVertices; i++) kept = std::max(kept, cut.Vertices[i]->Position[0]);
    Check(cut.Whole.Count == 4 && most > kept, "... and so are its corners");
}

void AsTheSprite()
{
    AddedQuad quad = Quad(0);
    const u32 half[6] = {0, 191, 127, 0, 128, 192};
    std::copy_n(half, 6, quad.Viewport);
    quad.Depth = 1234;
    Engine e(0);
    e.insert({quad});
    const melonDS::Polygon& z = *e.gpu3d.RenderPolygonRAM[0];
    Check(z.XTop < 128 && z.Vertices[0]->FinalPosition[0] == 48, "in the viewport of its sprite, not the engine's last");
    Check(!z.WBuffer && z.FinalZ[0] == 1234 && z.FinalZ[3] == 1234, "at its depth");
    quad.WBuffer = true;
    e.gpu3d.RenderNumPolygons = 0;
    e.insert({quad});
    Check(e.gpu3d.RenderPolygonRAM[0]->WBuffer && e.gpu3d.RenderPolygonRAM[0]->FinalZ[0] != 1234, "with W when its sprite is");
}

void RoomGone()
{
    Engine e(2);
    e.insert({Quad(1)});
    Check(e.added->Keep(e.nds->GPU) && e.list() == std::vector<int>({0, -1, 1}), "the texture slot is free: they stay");
    e.nds->GPU.VRAMMap_Texture[Effects] = 1;
    Check(e.added->Keep(e.nds->GPU) && e.added->InPicture(), "the game took the other slot: they stay");
    e.nds->GPU.VRAMMap_Texture[Outfits] = 1;
    Check(!e.added->Keep(e.nds->GPU) && e.list() == std::vector<int>({0, 1}) && !e.added->InPicture(), "the game took the slot: ours leave the picture");

    Engine other(2);
    other.insert({Quad(1)});
    other.gpu3d.SetCurrentRenderer(std::make_unique<Plain>());
    Check(!AddedPolygons::Room(other.nds->GPU, Effects) && !AddedPolygons::Room(other.nds->GPU, Outfits) && !other.added->Keep(other.nds->GPU) && other.list().size() == 2, "a renderer that doesn't draw them never gets them");
}

void Repainted()
{
    Engine e(1);
    e.gpu3d.SetCurrentRenderer(std::make_unique<Drawing>());
    const auto& drawing = static_cast<const Drawing&>(e.gpu3d.GetCurrentRenderer());
    e.insert({Quad(1)});
    const auto draw = [&](bool changes) {
        e.added->changes = changes;
        e.gpu3d.RenderFrameIdentical = true;
        e.gpu3d.VCount215(e.nds->GPU);
    };
    draw(false);
    Check(drawing.repaints == 1 && drawing.same, "asked for their pictures before they are drawn; none changed: the same picture again");
    draw(true);
    Check(drawing.repaints == 2 && !drawing.same, "... one changed: a new picture");
    e.nds->GPU.VRAMMap_Texture[Outfits] = 1;
    draw(false);
    Check(drawing.repaints == 2 && !drawing.same, "... taken out: not asked");
}

void LetGo()
{
    Engine e(2);
    e.insert({Quad(1)});
    e.gpu3d.IronAddedNext = nullptr;
    Check(e.gpu3d.IronAdded && e.list().size() == 3, "let go of: still there while the last picture may be drawn");
    e.gpu3d.VBlank();
    const auto& ram = e.gpu3d.RenderPolygonRAM;
    Check(!e.gpu3d.IronAdded && e.gpu3d.RenderNumPolygons == 2
          && std::none_of(ram.begin(), ram.end(), [&](const melonDS::Polygon* p) { return e.added->Mine(p); }), "gone at the next VBlank, and nothing points to them");
}

void Palettes()
{
    Added added;
    const u16 colours[] = {1, 2, 3};
    const u32 first = added.AddPalette(colours, 3), second = added.AddPalette(colours, 3);
    const u16* at = reinterpret_cast<const u16*>(added.Palette);
    Check(first * 16 == AddedPolygons::PaletteAt && second == first + 1 && at[0] == 0 && at[1] == 1 && at[3] == 3 && at[9] == 1, "palettes: one after another, the clear colour first");
    u32 got = 0;
    for (u32 i = 0; i < AddedPolygons::PaletteBytes / 16; i++) got += added.AddPalette(colours, 3) != 0;
    Check(got == AddedPolygons::PaletteBytes / 16 - 2, "... until there is no room");
}

void SeeThrough()
{
    AddedQuad quad = Quad(0);
    const auto translucent = [&](u32 format) {
        quad.TexParam = (quad.TexParam & ~(7 << 26)) | format << 26;
        Engine e(0);
        e.insert({quad});
        return e.gpu3d.RenderPolygonRAM[0]->Translucent;
    };
    Check(translucent(1) && translucent(6) && !translucent(4), "a picture with see-through steps is blended, one without isn't");
}

void States()
{
    const auto saved = [](Engine& e) {
        auto state = std::make_unique<Savestate>();
        e.gpu3d.DoSavestate(state.get());
        state->Finish();
        const u8* bytes = (const u8*)state->Buffer();
        return std::vector<u8>(bytes, bytes + state->Length());
    };
    Engine bare(3), dressed(3);
    dressed.insert({Quad(0), Quad(2), Quad(3)});
    auto state = saved(dressed);
    Check(state == saved(bare), "a state saved with them in the picture is the same, byte for byte, as one without");
    Check(dressed.list().size() == 6, "... and they stay in the picture");

    Savestate file(state.data(), u32(state.size()), false);
    dressed.gpu3d.DoSavestate(&file);
    Check(!file.Error && dressed.list() == std::vector<int>({0, 1, 2}), "loaded: the game's, in their order");
}
}  // namespace

int main()
{
    Places();
    Limits();
    Clipping();
    AsTheSprite();
    RoomGone();
    Repainted();
    LetGo();
    Palettes();
    SeeThrough();
    States();
    std::printf("%d failed\n", failed);
    return failed;
}
