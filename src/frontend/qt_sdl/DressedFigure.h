/*
    Duotone: a Pokemon in its outfit, as the dressing room shows it (GPL-3.0, same as melonDS).
    Duotone's docs/DRESS_UP.md "The room's screen".

    Both sides' idle loops (PokeSprite.h) with what it wears on them (OutfitDraw.h), a frame dressed
    when it is first shown: a prop dragged along changes the outfit many times a second, and the
    whole loop dressed each time would be too much for a phone. It draws the Pokemon, the shadow at
    its feet, its other side in a mirror and the line round one prop, and says which prop is at a
    point. All places are pixels of the sprite from between its feet, y down.

    set() and wear() on the emulator thread (they read the ROM), the rest on either, all under the
    shell's lock.
*/
#ifndef DRESSEDFIGURE_H
#define DRESSEDFIGURE_H

#include <map>
#include <optional>
#include <tuple>
#include <vector>

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPolygonF>
#include <QRect>

#include "OutfitDraw.h"
#include "PokeSprite.h"
#include "duo_engine.h"
#include "types.h"

class DressedFigure
{
public:
    // The ROM in memory (each frame: it may be reloaded).
    void setRom(const melonDS::u8* rom, melonDS::u32 len);
    // This Pokemon, as it looks in this form. False: the ROM has no picture of it.
    bool set(const DuoMon& mon, int form);
    // What it wears.
    void wear(const DuoOutfit& outfit);
    bool ok() const { return front.ok; }

    // The frame `step` sixtieths of a second into the loop: its number, to know when it changes.
    int frameAt(bool back, long long step) const { return side(back).frameAt(step); }
    // The room it takes undressed, both sides together (it doesn't change with what is worn).
    QRect box() const;

    // Drawn with its feet at (0, 0) of `p`, whose scale says how big. `width`: 1, or narrower while it turns.
    void paint(QPainter& p, bool back, long long step, qreal width = 1);
    void paintShadow(QPainter& p, bool back, qreal width = 1);
    // This side of it as a mirror shows it, with its shadow, standing at `feet` in the glass with these corners
    // (top left, top right, bottom right, bottom left): `most` big, or smaller so that nothing it wears is cut off.
    void paintReflection(QPainter& p, const QPolygonF& glass, const QPointF& feet, qreal most, bool back, long long step, qreal width = 1);
    // A line round the prop in `slot`; `line`: how wide, in pixels of the sprite.
    void paintOutline(QPainter& p, int slot, bool back, long long step, const QColor& colour, qreal line);

    // The prop in `slot` in that frame (none: nothing there, or it isn't seen).
    std::optional<OutfitDraw::Placed> placed(int slot, bool back, long long step);
    // The slot of the prop at this place, the topmost; `near`: how far beside one still counts. -1: none.
    int slotAt(const QPointF& at, bool back, long long step, qreal near);

private:
    struct Frame { QImage picture; QRect box; std::vector<OutfitDraw::Placed> placed; };
    const PokeSprite::Anim& side(bool back) const { return back && this->back.ok ? this->back : front; }
    const Frame& frame(bool back, long long step);
    // Where the prop's drawn pixels are in that frame, in the sprite's pixels.
    static QImage maskOf(const OutfitDraw::Placed& p, QPoint& corner);

    PokeSprite sprites;
    OutfitDraw outfits;
    PokeSprite::Anim front, back;   // undressed
    DuoOutfit worn{};
    int species = 0, form = 0;
    std::map<std::pair<bool, int>, Frame> dressed;                        // by side and frame number
    std::map<std::tuple<bool, int, int, int>, std::pair<QImage, QPointF>> outlines;   // ... slot and scale: picture, corner
};

#endif
