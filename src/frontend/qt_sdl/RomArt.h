/*
    Duotone: the game's screen parts and letters, from the player's ROM (GPL-3.0, same as melonDS).
    Duotone docs/UI_LOOK_BUILD.md.

    A part = a menu's tile, a button, an icon: a name in Duotone's src/ui/parts.json, which says where
    it is in the ROM and where it stretches. The reading is Rust (Duotone's engine/ondevice
    screen_art, C interface duo_screen_art_*); this gives its pictures as QImages, 1 picture pixel =
    1 DS pixel. Nothing of the game's is in this repository or written to disk.

    It reads the ROM's file, not the running cart: it works before the game boots, on any thread.
    Once made it never changes, so any thread may ask it. Screens get theirs from UiLook.

    A part is exactly the game's or missing (a cut-off, damaged or other ROM never gives a wrong
    picture): when anything is missing, whole() is false and no screen draws itself in the new look.

    The pages that come before any ROM is known, or while it can't be read, have StandIn(): the same
    pages with our font (Pixelbasel) for the letters and plates drawn in code for the parts. Nothing in it
    comes from a ROM.
*/
#ifndef ROMART_H
#define ROMART_H

#include <utility>
#include <vector>

#include <QImage>
#include <QJsonObject>
#include <QSize>
#include <QString>

#include "duo_engine.h"

class RomArt
{
public:
    using Tones = std::vector<std::pair<const char*, QRgb>>;   // a part's role -> its colour here

    explicit RomArt(const QString& romFile);   // reads everything (a few ms)
    ~RomArt() { if (art) duo_screen_art_free(art); }
    static const RomArt& StandIn();
    RomArt(const RomArt&) = delete;
    RomArt& operator=(const RomArt&) = delete;

    bool ours() const { return !art; }   // StandIn()
    bool whole() const { return ours() || duo_screen_art_missing(art) == 0; }
    // One of the pictures made from the game's 3D models ("badge.big.0"): they are extras, whole() without
    // them too, so a screen asks first and has something else to show. StandIn(): none
    bool has(const char* name) const;

    // The part at its own size, or stretched to `size` (DS pixels; never smaller than its own). A name
    // or role that isn't there, a size it can't be made in: a flat plate, so a mistake shows without
    // breaking the screen, and a line on a developer's console (report()'s "mistakes")
    QImage part(const char* name, const Tones& tones = {}) const { return part(name, QSize(), tones); }
    QImage part(const char* name, QSize size, const Tones& tones = {}) const;

    // A letter of a font (0 the dialogue's, 1 the small one, 2 the outlined capitals). StandIn: the font
    // hasn't got it, `out` is its "?". None: there is no such font
    enum class Letter { None, Itself, StandIn };
    Letter letter(int face, char32_t c, DuoGlyph& out) const;

    // A slip in a screen's code (a wrong name or size, words that don't fit): on the console once and in
    // report()'s "mistakes", in a developer's build. The player's build says nothing
    static void Mistake(const QString& what);

    QJsonObject report() const;   // {"parts", "bytes", "missing": {name: why}, "without": {name: why} (3D models), "mistakes": [what]}

private:
    RomArt() : art(nullptr) {}
    DuoScreenArt* art;   // null: StandIn()
};

#endif
