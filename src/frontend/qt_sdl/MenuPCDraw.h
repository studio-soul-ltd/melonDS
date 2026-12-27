/*
    Duotone: the PC page's drawing pieces, shared by the page (MenuPC.cpp), its windows
    (MenuPCWindows.h, MenuPCResults.h) and the island's card (Pocket piece 4b) (GPL-3.0, same as
    melonDS): a Pokemon's icon (an Egg drawn: the game has no icon for one in our set), the
    picked Pokemon's summary in two sizes (the page's right column; the Details window), the
    game's wallpapers as two colours, and the fill of the button that can't be undone (Release).
*/
#ifndef MENUPCDRAW_H
#define MENUPCDRAW_H

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <utility>
#include <vector>

#include "AffixLines.h"
#include "MenuIcons.h"
#include "MenuPCGame.h"
#include "MenuScreens.h"

namespace PcPage
{
// Release's fill (the action bar's button, a results row's): the one red of the page
const QColor ReleaseFill(120, 36, 40);

// The game's 16 standard wallpapers (their names in the box app) as two colours each
struct Wall { const char* name; QColor top, bottom; };
extern const Wall Walls[Wallpapers];
extern const char* const Natures[25];
extern const char* const MarkSymbols[6];
extern const char TierLetter[5];

inline QPainterPath RoundPath(const QRectF& r, qreal radius)
{
    QPainterPath pp;
    pp.addRoundedRect(r, radius, radius);
    return pp;
}

void DrawEgg(QPainter& p, const QRectF& r);
// `m`'s icon in the square `box` (an Egg, or a species without an icon: the drawn egg)
void DrawMonIcon(QPainter& p, const QRectF& box, const Mon& m);
// The same with the island's selection (docs/POCKET_DIMENSION.md "Plan: piece 4b-3"): a white
// outline round the icon's own shape, pulsing with `ms` (any running clock, in ms). The outline
// is the icon's white silhouette, made once per species and size (kept: DrawMonIconSelected
// paints every frame while the island shows), drawn at eight offsets under the icon. `colour`:
// white for the selection, PanelStyle::Duo::Blue for a swap (piece 4b-4: the carried one and the
// one it would swap with, as the island outlines them)
void DrawMonIconSelected(QPainter& p, const QRectF& box, const Mon& m, qint64 ms, QColor colour = Qt::white);
// The selection's pulse at `ms`: its brightness and its alpha, the island's own curve (flyview's
// effects::pulse: one cycle every SelectCycleMs; each its own clock)
constexpr qint64 SelectCycleMs = 700;
std::pair<qreal, qreal> SelectPulse(qint64 ms);
// its type badges from `at` (none for an Egg), radius `r`
void PaintTypes(QPainter& p, QPointF at, const Mon& m, qreal r);
// The summary at a glance (the page's right column, the island's card): icon, name, species and
// level, rarity, types, item, ability, nature, markings, the affixes' count. `in`: the inside
void PaintMonShort(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& in, const Mon& m);
// The full summary (the Details window): the above, larger, with every affix and its words
// (its affixes: whose numbers show, the key that asks for them; returns where each affix is)
std::vector<QRectF> PaintMonLong(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& r, const Mon& m,
                                 const std::vector<AffixLines::Line>& affixes, const AffixLines::Asked& asked, const AffixLines::Key& key);
}  // namespace PcPage

#endif
