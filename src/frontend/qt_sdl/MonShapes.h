/*
    Duotone: a Pokemon as the summary and the Stats page show it in the new look (GPL-3.0, same as melonDS):
    the light behind it, itself with its shadow, its name plate, the plates under that, a stat's EVs.
    Duotone docs/UI_LOOK_BUILD.md "The Summary"; the approved pictures: the mock-ups' groupA/summary.html.

    Only drawing and places, in the design's pixels. Where a mock-up's page stands on its own grid of 960 x 540,
    `Units` turns its numbers into ours.
*/
#ifndef MONSHAPES_H
#define MONSHAPES_H

#include <QImage>
#include <QRect>
#include <QString>
#include <QStringList>

#include "UiPage.h"

// The Pokemon itself, as it stands now
struct MonFigure
{
    QImage picture;                        // a pixel of its own a pixel; none: nobody
    QPoint at;                             // its corner, seen from its feet
    QRect room;                            // all that both its sides may take: it stands still when it turns round
    qreal wide = 1, high = 1;              // while it turns: how much of it shows
    int hop = 0;                           // ... and how far it is off the ground, of its own pixels
    void add(PictureKey& key) const;
    // Of a picture without a place of its own (an icon)
    static MonFigure Of(const QImage& picture) { return {picture, QPoint(-picture.width() / 2, -picture.height()), QRect(-picture.width() / 2, -picture.height(), picture.width(), picture.height())}; }
};

// Its name plate
struct MonPlate
{
    QImage ball;
    QString name;
    int gender = 2;                        // 0, 1, or none
    bool shiny = false;
    QString before, species, behind;       // "Lit by Victini", "Tepig", "the Swift": its full name, the affixes in their colours
    int level = 0, rarity = -1;            // rarity: -1: not said (a game without affixes)
    void add(PictureKey& key) const;
};

namespace MonShapes
{
constexpr QRect Units(int x, int y, int w, int h) { return QRect(2 * x, 2 * y, 2 * w, 2 * h); }
constexpr UiType Fine = {1, 2};            // the small letters at the page's own size
// ... which a phone's page has in UiType::Note instead: smaller can't be read there
constexpr UiType FineOn(bool phone) { return phone ? UiType::Note : Fine; }
constexpr int Line = 30;                   // UiType::Note's
inline const char* RarityWord(int rarity)
{
    constexpr const char* Words[] = {"Plain", "Trained", "Gifted", "Champion", "Legendary"};
    return Words[rarity < 0 ? 0 : rarity > 4 ? 4 : rarity];
}

constexpr QRect FigureAt(44, 136, 576, 306), PlateAt(78, 444, 524, 144);
constexpr int BlockWide = 524;

// (by: a page that isn't where the design has it; foot: where one that ends sooner has its window's inside end)
void Beams(UiPainter& ui, QPoint by = {}, int foot = 1080);   // over the window's ground, under everything else
void Figure(UiPainter& ui, const MonFigure& f);
void Plate(UiPainter& ui, const MonPlate& m);
void PlateShape(UiPainter& ui, const QRect& r);     // ... its paper alone, anywhere
// "Ability > Blaze" and what it does, from `at` down; gives back where it ends. Its words' lines `step` apart, at least
// `least` of them high
struct Block { QString label, name; QImage icon; QStringList lines; };
int BlockUnder(UiPainter& ui, QPoint at, const Block& b, int step, int least);

// A table's row: the small square and its name on the dark side
void RowName(UiPainter& ui, const QRect& row, const QString& name, UiInk ink = UiInks::White, const QString& sign = QString(), bool phone = false);
void RowLine(UiPainter& ui, int x, int y, int wide);   // under it, over the values
// How far a nature moves a stat, for RowName: its ink and its sign
constexpr UiInk NatureInk(int nature) { return nature > 0 ? UiInks::Raised : nature < 0 ? UiInks::Lowered : UiInks::White; }
inline QString NatureSign(int nature) { return nature > 0 ? QStringLiteral("▲") : nature < 0 ? QStringLiteral("▼") : QString(); }

// A stat's EVs on a bar up to the most one can have; paler: as far as they once were; the mark: what it may have for now
void EvBar(UiPainter& ui, const QRect& r, int now, int once, int may);
// "HP" and the bar that goes with it, 3 grid pixels a pixel of the game's, `wide` in all
void HpBar(UiPainter& ui, QPoint at, int wide, int now, int most);

// `words` in the first of `types` that has room for them in one line (the last one ends them in "…")
void Fitting(UiPainter& ui, const QRect& r, const UiLine& line, UiPainter::Align align = UiPainter::Left);
// As many of `lines` as r has room for, `step` apart; the last one says when there are more
void Lines(UiPainter& ui, const QRect& r, QStringList lines, UiInk ink, int step, UiType type = UiType::Note);
}

#endif
