/*
    Duotone: dressed sprites drawn from a ROM (OutfitDraw.h), for Duotone's own renderer to compare
    with, pixel for pixel (tools/dressup/app_check.py: the two were written apart). It prints and
    saves what the app would show; the Python side judges.

        duotone-outfits-tests ROM FOLDER < cases     (Duotone: make emulator-outfits-test)

    A case is a line of numbers: species form base palette, side (0 front, 1 back), then for each of
    the 8 slots prop (-1 nothing), x, y, hidden, tilt. (base, palette: the sprite's first file in a/0/0/4
    and its palette's.) Every tenth frame of the loop, and the first, goes to FOLDER/<case>_<step>.png,
    and "case step x y" is printed: the step of the loop the frame came up at, and the picture's
    corner from the feet. "case none" = the sprite can't be read. Case 0 is the first line.

    What a screen asks is checked here (CheckScreen): it stops at the first case where that is wrong.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "OutfitDraw.h"
#include "PokeSprite.h"

// What the dressing room's screen asks (OutfitDraw.h): every prop that shows has its slot among those said to
// fit this sprite, and a drag as far as a prop moves on the picture is the move that was made. "" or what is wrong.
static std::string CheckScreen(OutfitDraw& outfits, const PokeSprite::Pose& pose, const OutfitDraw::Side& side, const DuoOutfit& outfit)
{
    const int across = 7, down = -4;
    DuoOutfit moved = outfit;
    for (DuoWorn& worn : moved.worn)
        for (DuoOutfitPlace* place : {&worn.front, &worn.back})
        {
            place->x = int8_t(place->x + across);
            place->y = int8_t(place->y + down);
        }
    const auto fits = outfits.fitsOn(side.species, side.form);
    const auto before = outfits.place(pose, side, outfit), after = outfits.place(pose, side, moved);
    if (before.size() != after.size()) return "a prop is gone once it is moved";
    for (size_t i = 0; i < before.size(); i++)
    {
        if (!(fits[size_t(before[i].prop)] >> before[i].slot & 1)) return "a prop shows in a slot it is said not to fit";
        const QPointF drag = after[i].at.map(QPointF(0, 0)) - before[i].at.map(QPointF(0, 0));
        const QPointF back = OutfitDraw::alongAxes(before[i], drag) - QPointF(across, down);
        if (std::abs(back.x()) > 1e-6 || std::abs(back.y()) > 1e-6) return "a drag isn't the move that was made";
    }
    return "";
}

int main(int argc, char** argv)
{
    if (argc != 3) { std::fprintf(stderr, "duotone-outfits-tests ROM FOLDER < cases\n"); return 2; }
    std::ifstream in(argv[1], std::ios::binary);
    const std::vector<char> rom{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto* bytes = reinterpret_cast<const melonDS::u8*>(rom.data());
    PokeSprite sprites;
    OutfitDraw outfits;
    sprites.setRom(bytes, melonDS::u32(rom.size()));
    outfits.setRom(bytes, melonDS::u32(rom.size()));
    if (!outfits.props()) { std::fprintf(stderr, "no duo/outfits.bin in %s\n", argv[1]); return 2; }

    std::string line;
    for (int number = 0; std::getline(std::cin, line); number++)
    {
        std::istringstream words(line);
        int species = 0, form = 0, base = 0, palette = 0, back = 0;
        words >> species >> form >> base >> palette >> back;
        DuoOutfit outfit{};
        for (int slot = 0; slot < DUO_OUTFIT_SLOTS; slot++)
        {
            int prop = -1, x = 0, y = 0, hidden = 0, tilt = 0;
            words >> prop >> x >> y >> hidden >> tilt;
            const DuoOutfitPlace place{int8_t(x), int8_t(y), uint8_t(hidden), int8_t(tilt)};
            if (prop >= 0) outfit.worn[slot] = DuoWorn{1, uint8_t(prop), place, place};
        }
        if (!words) { std::fprintf(stderr, "case %d: too few numbers\n", number); return 2; }

        sprites.setForm(species, form, {base, palette, palette});
        PokeSprite::Anim sides[2];
        sprites.render(species, form, false, false, false, sides[0], sides[1]);
        const PokeSprite::Anim dressed = outfits.dress(sides[back], {species, form, back != 0}, outfit);
        if (!dressed.ok) { std::printf("%d none\n", number); continue; }
        if (const std::string wrong = CheckScreen(outfits, sides[back].poses[0], {species, form, back != 0}, outfit); !wrong.empty())
        {
            std::fprintf(stderr, "case %d: %s\n", number, wrong.c_str());
            return 2;
        }
        int step = 0;
        for (size_t i = 0; i < dressed.frames.size(); step += dressed.dur[i++])
        {
            if (i % 10) continue;
            const std::string path = std::string(argv[2]) + "/" + std::to_string(number) + "_" + std::to_string(step) + ".png";
            if (!dressed.frames[i].save(QString::fromStdString(path))) { std::fprintf(stderr, "can't write %s\n", path.c_str()); return 2; }
            std::printf("%d %d %d %d\n", number, step, dressed.box.x(), dressed.box.y());
        }
    }
    return 0;
}
