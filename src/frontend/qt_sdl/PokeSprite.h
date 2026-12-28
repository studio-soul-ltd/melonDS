/*
    Duotone: a Pokemon's battle sprite drawn by the emulator from the loaded ROM (GPL-3.0, same
    as melonDS). Used by the summary card (AffixScreens): its front plays its idle animation, a
    press flips it over to its back.

    Nothing is exported or copied: the pictures are read in place from the ROM the emulator runs
    (the game card's file system, as IronMusic reads the sound archive), rendered once per
    Pokemon shown (a few milliseconds) and kept only while it's shown. So it works the same on a
    PC and on the phone (whose ROM is made there from the player's own Black 2), and the build
    has nothing to do.

    What is read (docs/SPRITES.md, tools/extract_sprite.py: the same renderer, ported):
    - a/0/0/4 (laid out by tools/sprites_layout.py): species n = entries 20n .. 20n + 19
      (front 0-8, back 9-17: +0 still, +1 female still, +2 parts sheet (NCGR 256 x 128 bitmap),
      +3 female sheet, +4 NCER, +5 NANR part animations, +6 NMCR puppets, +7 NMAR body animation,
      +8 the MCSS rectangles (NCEC); 18 / 19 the normal / shiny palette (NCLR)). Forms and the
      Eggs live elsewhere: battle_data.tsv X lines (species, form, base entry, palettes).
    - body sequence 0 (the battle idle loop), 60 steps a second; each step picks a puppet, the
      puppet's nodes play part animations (restarting when the puppet changes), each part a cell,
      each cell drawn as its NCEC rectangles textured from the sheet (nearest pixel), node 0 on top.
    - a flipbook side (our Gen 6 sprites, src/code/field/flipbook.cpp): the sheet file has a
      "PILF" block after its CHAR block naming a ROM file (flip/<n><f|b>.bin) with LZ10 frames;
      each step's frame is written over the sheet at (x, y) before drawing, as the game does.
    Origin = between the feet, at (OriginX, OriginY) of the work canvas.
*/
#ifndef POKESPRITE_H
#define POKESPRITE_H

#include <QImage>
#include <QRect>
#include <QTransform>
#include <algorithm>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "types.h"

class PokeSprite
{
public:
    // What a frame is made of, for what is drawn onto the Pokemon (OutfitDraw.h): its parts, the
    // topmost first, and the flipbook picture shown (0: not a flipbook).
    struct Part { int cell = 0; QTransform at; };   // at: the cell's pixels -> pixels from the feet
    struct Pose { std::vector<Part> parts; int flipFrame = 0; };
    // One side's idle loop: unique frames (cropped to `box`, ARGB32 premultiplied), each held
    // for `dur` steps of 1/60 s; `box` is relative to the feet (origin).
    struct Anim
    {
        bool ok = false, flipbook = false;
        std::vector<QImage> frames;
        std::vector<int> dur;
        std::vector<Pose> poses;   // one per frame (as it was when the frame came up)
        int total = 0;          // the loop's length in 1/60 s
        QRect box;              // DS pixels from the origin
        // the frame shown t steps into the loop
        int frameAt(long long t) const;
        // the frame shown t steps into a sequence played once (a trainer's battle intro): the last
        // one from its end on
        int frameOnce(long long t) const { return t >= total ? int(frames.size()) - 1 : frameAt(std::max(0LL, t)); }
    };
    struct Entries { int base = 0, pal = 0, shiny = 0; };
    // One of the pictures a cell is made of: (u, v) on the sheet, drawn with its corner at (x, y) from
    // the cell's own middle, pixel for pixel.
    struct CellPicture { double x, y, w, h, u, v; };
    // A sprite in a/0/0/4 (species 0: not a Pokemon's).
    struct Which { int species = 0, form = 0; bool back = false; };

    // the ROM in memory (the emulator thread, each frame: it may be reloaded)
    void setRom(const melonDS::u8* rom, melonDS::u32 len);
    bool hasRom() const { return rom != nullptr; }
    // battle_data.tsv X lines: species, form (-1 species = the Egg: form 0, 1 Manaphy's)
    void setForm(int species, int form, Entries e) { forms[{species, form}] = e; }
    // The sprite whose cells are in a/0/0/4's file `cellsFile`, and those cells. (The archive has files
    // past the last species: one of those in a cells file's place gives a species there isn't.)
    Which spriteOf(int cellsFile) const;
    std::vector<std::vector<CellPicture>> cells(int cellsFile) const;
    // Both sides' loops for a Pokemon (cached for the last one asked). false = none readable
    // (the caller keeps its icon).
    bool render(int species, int form, bool female, bool shiny, bool egg, Anim& front, Anim& back);

    // A trainer's battle front (a/0/7/1, 8 files per sprite; the sprite number is the class
    // table's, ARM9 0x2092394: 0 Nate, 1 Rosa, 127 Hugh): its body sequence 0. Not cached.
    bool renderTrainer(int sprite, Anim& out) const;
    // One frame as a still picture (0 = the first, -1 = the last), enlarged `scale` times with
    // sharp pixels (the starter / gift screens: no official art shipped, 2026-12-02). A trainer
    // front's sequence 0 is the battle intro, played once: its first frame is mid-move (Nate
    // crouched), its last the standing pose; the portraits use the last (or play it once).
    static QImage Picture(const Anim& a, int scale, int frame = 0);

    // The player's picture from the game's own intro (Professor Juniper: "Are you a boy or a
    // girl?"; 2026-12-02): not an MCSS sprite but a texture on a flat quad of the intro's 3D
    // model (a/1/6/8: 22 = intro_bg_b in Black 2, 23 = intro_bg_w; its objects swan_boy1 /
    // swan_girl1). Textures int_swan_m.2 (Nate) / int_swan_f.2 (Rosa): 128 x 256, 256 colours
    // (format 4), colour 0 clear, the whole standing figure; ".1" = the darker copy the game
    // shows for the side not picked (dim). No animation (the game only swaps .1 / .2). The first
    // BMD0 in a/1/6/8 that holds the texture is used. ARGB32 premultiplied, 1 texel = 1 pixel,
    // null when missing. Juniper herself is the archive's one MCSS set (24-30, ov294 0x21A3FA8).
    QImage introArt(int gender, bool dim = false) const;
    // Professor Juniper as the game's intro draws her: the archive's MCSS set (a/1/6/8 24-30, the
    // trainer fronts' format; she has no battle front: none of a/0/7/1's 188 is her). Body
    // sequence `seq`: 0 her idle loop (116 steps: she tosses her Poke Ball and catches it), 2 a
    // wave (148 steps), 1 a short pose. Frames as renderTrainer's; false = none readable.
    bool introProfessor(int seq, Anim& out) const;
    // `img` cut to its non-clear pixels (null stays null)
    static QImage Trim(const QImage& img);
    // ... the rectangle they fill (empty: all clear)
    static QRect DrawnRect(const QImage& img);
    // A texture of an NSBMD's TEX0 by name (+ "_pl" palette), formats 2 / 3 / 4 (2 / 4 / 8 bit
    // palette). Null when missing or another format.
    static QImage BmdTexture(const melonDS::u8* bmd, melonDS::u32 len, const char* name);

    // The one picture of a BTX0 file with its palette, colour 0 clear (a Musical prop: OutfitDraw).
    // Null when it isn't one.
    static QImage BtxTexture(const melonDS::u8* btx, melonDS::u32 len);

    // A character's map sprite: every picture of overworld model `model` (the table a/0/4/7 #0, its BTX0 in
    // a/0/4/8), in the order of their numbers, 1 texel = 1 pixel. Empty when missing.
    std::vector<QImage> mapSprite(int model) const;

    // A ROM file by its path ("a/0/0/4"): pointer + length, null when missing.
    const melonDS::u8* romFile(const std::string& path, melonDS::u32& len) const;
    // ... in any ROM image (`rom`, `romLen` bytes): no PokeSprite needed just for its file table
    static const melonDS::u8* RomFile(const melonDS::u8* rom, melonDS::u32 romLen, const std::string& path, melonDS::u32& len);
    // A NARC member (unpacked when LZ10 / LZ11 compressed). Empty when missing.
    static std::vector<melonDS::u8> NarcMember(const melonDS::u8* narc, melonDS::u32 len, int index);
    // The one NARC walker (NarcMember and EachNarcMember read through it): member `index` in place,
    // not unpacked, `size` bytes (0: an empty member). Null when `narc` isn't a NARC (header, BTAF,
    // GMIF) or `index` is past its file table or out of the file.
    static const melonDS::u8* NarcMemberAt(const melonDS::u8* narc, melonDS::u32 len, int index, melonDS::u32& size);
    // Each member of a NARC, in place and in order: fn(index, data, size) (the items' table, the
    // species' base data, their evolutions: GameBag, MenuBag, MenuParty). Stops at the first
    // member past the table or out of the file.
    template <typename F> static void EachNarcMember(const melonDS::u8* narc, melonDS::u32 len, F fn)
    {
        melonDS::u32 size = 0;
        for (int i = 0; const melonDS::u8* d = NarcMemberAt(narc, len, i, size); i++) fn(i, d, size);
    }
    static std::vector<melonDS::u8> Unpack(const melonDS::u8* d, melonDS::u32 len);

    static const int Canvas = 256, OriginX = 128, OriginY = 176;
    static const int FilesPerSpecies = 20, FilesPerSide = 9, CellsFile = 8;   // in a/0/0/4

private:
    // the members of one MCSS set in a NARC (femaleSheet -1: none)
    struct SetFiles { int sheet = -1, femaleSheet = -1, cellAnims = -1, puppets = -1, body = -1, cells = -1, pal = -1; };
    // one body sequence of a set, every step drawn, repeats merged, cropped to its box
    bool renderSet(const melonDS::u8* narc, melonDS::u32 len, const SetFiles& files, int seqIndex, Anim& out) const;
    bool renderSide(const melonDS::u8* narc, melonDS::u32 len, const Entries& e, int side, bool female,
                    bool shiny, Anim& out, bool trainer = false) const;

    const melonDS::u8* rom = nullptr;
    melonDS::u32 romLen = 0;
    std::map<std::pair<int, int>, Entries> forms;
    std::tuple<int, int, bool, bool, bool> lastKey{-1, -1, false, false, false};
    Anim lastFront, lastBack;
    bool lastOk = false;
};

#endif
