/*
    Duotone: text in the game's own letters (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md.

    The letters come from the ROM (RomArt), a width of their own each, and are drawn at a whole number of
    grid pixels per font pixel, so they are as sharp as the parts beside them. A screen writes through
    UiPainter; this is for measuring outside a paint, and what UiPainter draws with.

    A sign the game doesn't have comes out as its "?".
*/
#ifndef UITEXT_H
#define UITEXT_H

#include <vector>

#include <QPainter>
#include <QPoint>
#include <QString>
#include <QStringList>

#include "RomArt.h"

struct UiInk { QRgb letter, shadow; };

// A font of the game's (RomArt::letter) and the grid pixels per font pixel
struct UiType
{
    int face, scale;
    static const UiType Body, Note;    // the dialogue's letters: to be read; second lines, buttons
    static const UiType Small;         // the small ones, for figures and short words
    static const UiType Capitals;      // the outlined capitals, for headings
};
inline constexpr UiType UiType::Body = {0, 3}, UiType::Note = {0, 2}, UiType::Small = {1, 3}, UiType::Capitals = {2, 2};

// A line in more than one ink (a type's word in its colour): its runs, one after the other
struct UiRun { QString words; UiInk ink; };
using UiLine = std::vector<UiRun>;

namespace UiText
{
// How letters follow each other. Decided until Playwright says otherwise (2026-12-27): as the game sets
// them. Mockup: one column after each letter's last, as the approved pictures did
enum class Distance { Game, Mockup };
constexpr Distance Letters = Distance::Game;

int Width(const RomArt& art, const QString& words, UiType type);        // grid pixels, the gap after the last letter included
int High(UiType type);                                                  // a line's height, grid pixels
// `words` as lines no wider than `wide`: broken at spaces, at \n, and inside a word that alone is too wide
QStringList Wrap(const RomArt& art, const QString& words, int wide, UiType type);
void Draw(QPainter& p, const RomArt& art, QPoint topLeft, const UiLine& line, UiType type);
}

#endif
