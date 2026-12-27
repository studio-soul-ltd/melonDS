/*
    Duotone: the Unova map in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md "The Town Map";
    the approved pictures: the mock-ups' groupA/townmap.html.

    The game's own map (UnovaMap::gameMap) with what stands on it: where the player can fly, our dungeons, today's
    Rift, the player, and round the picked place a ring and the game's red arrow, or the place itself in red as in
    the game's Habitat List. For each page that shows the map.
    A map pixel is as large as `at` makes it (4 grid pixels, 8 in the close-up, 3 on a low page); the player and the arrow stay as large as in the game.
*/
#ifndef UNOVAMAPLOOK_H
#define UNOVAMAPLOOK_H

#include <vector>

#include <QImage>

#include "UiPage.h"
#include "UnovaMap.h"

struct GameMapView
{
    struct Mark { QPoint at; int kind = UnovaMap::Town; bool ours = false, fly = false, rift = false; };   // kind: UnovaMap::Kind
    QImage map;                  // UnovaMap::gameMap; null: only the sea's dark ground
    QImage town;                 // a town's ring, for the legend (UnovaMap::markOf)
    QRect shown{0, 0, UnovaMap::W, UnovaMap::H};   // which of its pixels are in view
    std::vector<Mark> marks;     // the places reached
    int picked = -1;             // in `marks`
    bool red = false;            // it is shown in the Habitat List's red, without the ring and the arrow
    QImage line;                 // ... a route's line (UnovaMapLook::LineOf)
    bool youThere = false;
    QPoint you;
    void add(PictureKey& key) const;
};

namespace UnovaMapLook
{
constexpr QSize Whole(UnovaMap::W, UnovaMap::H), CloseUp(UnovaMap::W / 2, UnovaMap::H / 2);   // what is in view
// Into `at`, which `shown` fills: nothing of it comes out over its edge
void Draw(UiPainter& ui, const RomArt& art, const QRect& at, const GameMapView& v);
// For GameMapView::line; null: this place has none
const QImage& LineOf(UnovaMap& map, int place);
// A mark as the legend shows it, its middle on `middle` (the player: their feet under it)
enum class Sign { You, Fly, Place, Dungeon, Rift };
void DrawSign(UiPainter& ui, QPoint middle, Sign sign, const GameMapView& v);
}

#endif
