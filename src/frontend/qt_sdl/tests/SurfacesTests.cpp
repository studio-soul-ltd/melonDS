/*
    Duotone: the surface kinds' unit tests (Surfaces.h, SurfaceKinds.h; Duotone docs/WORLD_EFFECTS.md "Surfaces"):
      - a polygon with a named texture's picture is its kind, wherever the texture lies in the DS's memory
        and whatever else is in its palette's room;
      - one with other texels, other colours, another size or format isn't;
      - surfaces.json: what is wrong with a file is said, and a texture set cut short is never read past its end;
      - given Duotone's own surfaces.json, that it loads and has water.
    Made texture sets and a few bytes of texture memory: no game, no GPU.

        cmake --build <build> --target duotone-surfaces-tests && <build>/duotone-surfaces-tests [surfaces.json]
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "Surfaces.h"

using namespace melonDS;

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what.c_str());
}

using Colours = std::vector<u16>;
const Colours Blue = {0x7C00, 0x7E00, 0x7F00, 0x7FE0}, Red = {0x001F, 0x003F, 0x005F, 0x00FF};
constexpr u32 FourColours = I2 << 26;           // 8 x 8, 16 bytes

std::vector<u8> texels(u8 seed)
{
    std::vector<u8> t(16);
    for (size_t i = 0; i < t.size(); i++) t[i] = u8(seed + i * 37);
    return t;
}

void put(std::vector<u8>& to, u32 value, int bytes) { for (int i = 0; i < bytes; i++) to.push_back(u8(value >> i * 8)); }

// One of a set's lists: `entries` of `size` bytes, and their names.
void putList(std::vector<u8>& to, const std::vector<u32>& entries, int size, const std::vector<std::string>& names)
{
    const u32 count = u32(names.size());
    put(to, count << 8, 4);
    put(to, 8, 4);
    for (u32 i = 0; i < count + 1; i++) put(to, 0, 4);
    put(to, size, 2);
    put(to, 4 + size * count, 2);
    for (u32 e : entries) { put(to, e, std::min(size, 4)); for (int i = 4; i < size; i++) to.push_back(0); }
    for (std::string n : names) { n.resize(16); to.insert(to.end(), n.begin(), n.end()); }
}

// A texture set of one 8 x 8 picture of four colours, `name` with its palette.
std::vector<u8> setOf(const std::string& name, const std::vector<u8>& picture, const Colours& palette)
{
    std::vector<u8> textures, palettes;
    putList(textures, {FourColours}, 8, {name});
    putList(palettes, {0}, 4, {(name + "_pl").substr(0, 16)});
    const u32 head = 0x3C, at = head + u32(textures.size() + palettes.size());
    std::vector<u8> tex(head);
    const auto word = [&](u32 where, u32 value, int bytes) { for (int i = 0; i < bytes; i++) tex[where + i] = u8(value >> i * 8); };
    word(0x0E, head, 2);
    word(0x14, at, 4);
    word(0x34, head + u32(textures.size()), 4);
    word(0x38, at + u32(picture.size()), 4);
    for (const std::vector<u8>& part : {textures, palettes, picture}) tex.insert(tex.end(), part.begin(), part.end());
    for (u16 c : palette) put(tex, c, 2);
    std::vector<u8> set = {'B', 'T', 'X', '0'};
    set.resize(0x14);
    set[0x10] = 0x14;
    set.insert(set.end(), tex.begin(), tex.end());
    return set;
}

struct Memory : TextureMemory
{
    std::vector<u8> texels = std::vector<u8>(256);
    std::vector<u16> colours = std::vector<u16>(64);
    void Read(u32 at, u8* to, u32 bytes) const override { std::memcpy(to, &texels.at(at), bytes); }
    u16 Colour(u32 at) const override { return colours.at(at / 2); }
    void put(u32 at, const std::vector<u8>& picture) { std::copy(picture.begin(), picture.end(), texels.begin() + at); }
    void put(u32 at, const Colours& palette) { std::copy(palette.begin(), palette.end(), colours.begin() + at / 2); }
};

const char* const Water = R"({"_note": "", "glass": {"textures": ["window"]}, "water": {"textures": ["sea", "a_name_of_16_let"]}})";

void kinds()
{
    Surfaces surfaces;
    check(surfaces.load(Water).empty(), "a good file loads");
    check(surfaces.defines() == "#define DUO_SURFACE_GLASS 1\n#define DUO_SURFACE_WATER 2\n", "each kind has its number for the shader");
    SurfaceKinds known;
    for (const auto& [name, seed] : {std::pair<std::string, u8> {"sea", 1}, {"window", 2}, {"roof", 3}, {"a_name_of_16_let", 4}})
    {
        const auto set = setOf(name, texels(seed), Blue);
        surfaces.read(set.data(), u32(set.size()), known);
    }
    check(known.Count() == 3, "only the named textures are kept");

    Memory memory;
    memory.put(64, texels(1));
    memory.put(128, texels(3));
    memory.put(192, texels(4));
    memory.put(16, Blue);
    memory.put(32, Red);
    known.Begin(memory);
    const u32 sea = FourColours | 64 >> 3, roof = FourColours | 128 >> 3;
    check(known.Of(sea, 2) == 2, "the sea's picture is water, at another address");
    check(known.Of(sea | 3 << 16, 2) == 2, "however it repeats");
    check(known.Of(sea, 4) == 0, "the same texels in other colours are not");
    check(known.Of(roof, 2) == 0, "nor is a roof as blue as the sea");
    check(known.Of(FourColours | 192 >> 3, 2) == 2, "a name of all 16 letters has its palette (its name is cut)");
    check(known.Of(sea | 1 << 20, 2) == 0, "nor the same place read as a wider picture");
    check(known.Of((sea & ~(7u << 26)) | A5I3 << 26, 2) == 0, "nor in another format");
    memory.put(64, texels(3));
    check(known.Of(sea, 2) == 2, "a picture is looked at once a frame");
    known.Begin(memory);
    check(known.Of(sea, 2) == 0, "and again in the next, when another texture has its place");
}

void unusedColours()
{
    Surfaces surfaces;
    check(surfaces.load(Water).empty(), "a good file loads");
    const std::vector<u8> flat(16);         // (every texel colour 0)
    const auto set = setOf("sea", flat, Blue);
    SurfaceKinds known;
    surfaces.read(set.data(), u32(set.size()), known);
    Memory memory;
    Colours shared = Red;
    shared[0] = Blue[0];
    memory.put(16, shared);
    known.Begin(memory);
    check(known.Of(FourColours, 2) == 2, "colours it doesn't show may be another picture's");
    memory.put(16, Red);
    known.Begin(memory);
    check(known.Of(FourColours, 2) == 0, "one flat colour is told from another");
}

void wrongFiles()
{
    Surfaces surfaces;
    for (const char* bad : {"{", R"({"water": {}})", R"({"water": {"textures": []}})", R"({"water": {"textures": ["a", "a"]}})",
                            R"({"glass": {"textures": ["a"]}, "water": {"textures": ["a"]}})"})
        check(!surfaces.load(bad).empty(), std::string("refused: ") + bad);
    check(surfaces.load(R"({"lava": {"textures": ["a"]}})") == "water is missing", "a file without the kind the shader names says so");
    std::string many = "{";
    for (u32 i = 0; i <= SurfaceKinds::Most; i++)
        many += (i ? ", \"k" : "\"k") + std::to_string(i) + "\": {\"textures\": [\"t" + std::to_string(i) + "\"]}";
    check(!surfaces.load(many + "}").empty(), "refused: more kinds than the renderer has room for");

    check(surfaces.load(Water).empty(), "a good file loads");
    const auto whole = setOf("sea", texels(1), Blue);
    for (size_t len = 0; len < whole.size(); len++)
    {
        const std::vector<u8> cut(whole.begin(), whole.begin() + len);     // (its own memory: a read past it shows under a sanitizer)
        SurfaceKinds known;
        surfaces.read(cut.data(), u32(len), known);
        if (len + Blue.size() * 2 < whole.size()) check(known.Count() == 0, "a set cut to " + std::to_string(len) + " bytes has nothing");
    }
}
}

int main(int argc, char** argv)
{
    kinds();
    unusedColours();
    wrongFiles();
    if (argc > 1)
    {
        std::ifstream file(argv[1]);
        std::stringstream text;
        text << file.rdbuf();
        Surfaces surfaces;
        const std::string wrong = surfaces.load(text.str());
        check(file.good() && wrong.empty(), std::string(argv[1]) + ": " + wrong);
        check(surfaces.defines().find("DUO_SURFACE_WATER") != std::string::npos, "it has water");
    }
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
