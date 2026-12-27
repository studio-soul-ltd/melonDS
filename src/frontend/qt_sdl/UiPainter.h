/*
    Duotone: the new look's pieces, drawn on the pixel grid (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md.

    What a screen draws its picture with: the game's letters and parts, the game's kinds of window and
    paper, and the controls. Every rectangle is in grid pixels (PixelCanvas.h), which are half a DS
    pixel: a shape's own rectangle is best at even numbers, so its steps fall where the game's do. The
    player (Nate, Rosa) is known here, so a screen only says what is picked.

    A screen gets one from UiPage::piece. It keeps nothing: drawing the same again gives the same.
*/
#ifndef UIPAINTER_H
#define UIPAINTER_H

#include <functional>
#include <utility>
#include <vector>

#include <QPainter>
#include <QRect>

#include "RomArt.h"
#include "UiColours.h"
#include "UiText.h"

// How far a sheet's corners are cut, DS pixels: its top right and bottom left, as the game's paper
struct UiCuts { int topRight = 0, bottomLeft = 0; };

class UiPainter
{
public:
    static constexpr int Dot = 2;    // grid pixels per DS pixel for the game's parts
    static constexpr int Big = 3;    // ... for icons
    enum Align { Left, Centre, Right };

    UiPainter(QPainter& p, const RomArt& art, bool rosa) : p(p), art(art), rosa(rosa) {}

    // ---- letters ----
    // One line in the height's middle of `r`, at its left, centre or right; gives back its width. Several inks: a UiLine
    int text(const QRect& r, const QString& words, UiInk ink, UiType type = UiType::Body, Align align = Left) { return text(r, UiLine{{words, ink}}, type, align); }
    int text(const QRect& r, const UiLine& line, UiType type = UiType::Body, Align align = Left);
    // Lines from r's top, broken to its width, as many as fit; `gap` between them. False: some didn't fit
    bool paragraph(const QRect& r, const QString& words, UiInk ink, UiType type = UiType::Body, int gap = 0);
    int width(const QString& words, UiType type = UiType::Body) const { return UiText::Width(art, words, type); }

    // ---- pictures ----
    void fill(const QRect& r, QRgb colour) { p.fillRect(r, QColor::fromRgba(colour)); }
    void fill(const QRect& r, const UiGround& ground);
    // a part of the game's (Duotone's src/ui/parts.json) stretched over `r`; at its own size from `at`
    void part(const QRect& r, const char* name, const RomArt::Tones& tones = {});
    void part(QPoint at, int scale, const char* name, const RomArt::Tones& tones = {}) { picture(at, scale, art.part(name, tones)); }
    // a picture of the app's (a Pokemon, an item, a type's sign); from: a piece of it
    void picture(QPoint at, int scale, const QImage& img, const QRect& from = QRect());
    // pixel art of ours: rows of characters, each a colour or nothing
    void pixels(QPoint at, int scale, const std::vector<const char*>& rows, const std::vector<std::pair<char, QRgb>>& colours);

    // ---- windows and paper ----
    // A page's window: a black edge, Duotone's ring, a rim, the ground
    void window(const QRect& r, const UiGround& ground, QRgb rim = UiColours::Rim);
    // The same without the ring, for a panel inside a window
    void panel(const QRect& r, const UiGround& ground, QRgb rim = UiColours::Rim);
    void sheet(const QRect& r, UiCuts cuts = {});               // the summary's paper
    void band(const QRect& r);                                  // the grey band a sheet's heading stands on
    // Labels on navy, values on paper, in one frame; `column` = where the values begin (0: only paper)
    void table(const QRect& r, int column, UiCuts cuts = {});
    // The game's white box, its words at the left (none: only the box)
    void message(const QRect& r, const QString& words = QString());
    void heading(const QRect& r, const QString& words, UiInk ink = UiInks::Heading, QRgb rule = UiColours::Rule);   // small capitals, a rule to r's right edge
    void rule(int x, int y, int wide);                          // Duotone's: blue, then pink

    // ---- controls ----
    void tile(const QRect& r, UiState state);                                                          // a list's row, a menu's entry
    void pill(const QRect& r, const QString& words, UiState state, Align align = Centre);              // a button
    void toggle(const QRect& r, const QString& words, bool on, bool picked);                           // on: the player's colour
    void tab(const QRect& r, const QString& words, bool on);
    // cut: its corners', DS pixels (9 on Close, 43 wide); sign: "sign.close", "sign.back", ...
    void octagon(const QRect& r, int cut, UiState state, const char* sign = nullptr);
    void scrollBar(const QRect& r, int first, int seen, int all);                                      // no handle while all is seen
    void bar(const QRect& r, int now, int most, const UiColours::Bar& tone);                           // HP (UiColours::Hp), EXP, EVs

    // Where a stack of `count` answers stands, the last at the bottom right corner `end`: YES over NO
    static std::vector<QRect> Stack(QPoint end, int count, QSize each);

private:
    QPainter& p;
    const RomArt& art;
    const bool rosa;
};

#endif
