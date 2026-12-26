/*
    Duotone: a Pokemon's outfit (Musical props) drawn onto its battle sprite (GPL-3.0, same as
    melonDS; Duotone's docs/DRESS_UP.md). What it wears comes from the save (Wardrobe.h); this
    only draws, for any screen that shows a PokeSprite.

    Read in place from the ROM the emulator runs:
    - a/0/4/4: the game's own props: a picture each (BTX0), and file 101 their table (12 bytes a
      prop: where it is held, where it fits, whether it goes behind);
    - duo/outfits.bin: which of them are ours to wear, and on every sprite where each point is (the
      ears, the head ...). Duotone's tools/dressup/pack.py has its layout. A ROM without the file (a
      player build) dresses nobody.

    The Musical's rules (the same as Duotone's tools/dressup/draw.py, pixel for pixel): a point is on
    one of the sprite's cells and moves, turns and grows with it; the prop's grip sits on the point.
*/
#ifndef OUTFITDRAW_H
#define OUTFITDRAW_H

#include <QImage>
#include <QTransform>
#include <map>
#include <vector>

#include "PokeSprite.h"
#include "duo_engine.h"
#include "types.h"

class OutfitDraw
{
public:
    // The sprite worn on: a Pokemon's front or back (form: spriteForm).
    struct Side { int species = 0, form = 0; bool back = false; };
    // A prop in one frame: its picture, where it goes (its pixels -> pixels from the feet) and its
    // layer: Behind the sprite, over it, or over the other props too (what a hand holds). part: the one
    // of the pose's parts it is on.
    // slot: the one it is worn in; axes: its point's own axes -> pixels from the feet (alongAxes).
    enum Layer { Behind, Over, Held };
    struct Placed { int prop = 0; QImage picture; QTransform at; Layer layer = Over; int part = 0, slot = -1; QTransform axes; };

    // the ROM in memory (the emulator thread, each frame: it may be reloaded)
    void setRom(const melonDS::u8* rom, melonDS::u32 len);
    // How many props there are (their ids: 0 up to that; 0 = none can be worn).
    int props() const { return propCount; }
    // Its number in the game's own prop archive, which the game's other lists of props go by (-1: no such prop).
    int gameNumber(int prop) const;
    // Its picture as it is seen from the front, cut to its drawn pixels, for a list of props (null: no such prop).
    QImage picture(int prop);
    // Whether prop `prop` can go in `slot` (DUO_OUTFIT_*).
    bool fits(int prop, int slot) const;
    // By prop id: the slots it has a place in on this sprite, front or back, bit n = slot n (DuoDressBody::fits).
    std::vector<melonDS::u8> fitsOn(int species, int form) const;
    // How far a prop that is dragged by `drag` (pixels of the sprite) moves from its point: what to add to its DuoOutfitPlace.
    static QPointF alongAxes(const Placed& p, const QPointF& drag);
    // The form whose sprite a Pokemon shows: its own, or 0 when only its colours differ (Deerling's
    // seasons). What the wardrobe and `Side` are asked with.
    int spriteForm(int species, int form) const { return entry(species, form) ? form : 0; }
    // What `outfit` puts in this frame, the first drawn first. A prop whose point the frame doesn't
    // have, a hidden one and one this build doesn't know are left out.
    std::vector<Placed> place(const PokeSprite::Pose& pose, const Side& side, const DuoOutfit& outfit);
    // The loop with the outfit on (its box grown to hold it), to be drawn as any other.
    PokeSprite::Anim dress(const PokeSprite::Anim& bare, const Side& side, const DuoOutfit& outfit);

private:
    // A prop's picture cut to its drawn pixels; left, top = its corner from the grip.
    struct View { QImage picture; double left = 0, top = 0; };
    struct Prop { View front, back; };
    struct Place { int x = 0, y = 0, turn = 0; };                              // turn: 1/32 of a circle, clockwise
    struct Point { int name = 0, cell = 0; std::vector<Place> places; };      // one place, or one per flipbook picture

    const Prop* prop(int id);
    const melonDS::u8* entry(int species, int form) const;   // its line in duo/outfits.bin (null: none)
    std::vector<Point> points(const Side& side) const;

    const melonDS::u8* rom = nullptr;
    melonDS::u32 romLen = 0;
    const melonDS::u8* file = nullptr;   // duo/outfits.bin
    melonDS::u32 fileLen = 0;
    int propCount = 0, spriteCount = 0;
    std::vector<int> flags;              // each prop's, from the game's table (0: not in it)
    std::map<int, Prop> kept;            // the props read so far
};

#endif
