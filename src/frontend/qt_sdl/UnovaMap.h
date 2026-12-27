/*
    Duotone: the Unova map as a view (GPL-3.0, same as melonDS). docs/MENUS.md "The Unova map".

    A stylised map of the region for our own pages (the route Pokedex's first; the Town Map and
    the Pokedex's Area tab later): the land's outline, the routes as lines, towns / places /
    dungeons as nodes, each one a place that can be picked. Our own flat drawing in the menu
    colours; nothing of the game's picture is shown (unless the texture option is on).

    The geometry is the game's own, read in place from the ROM the emulator runs (as PokeSprite
    reads sprites: nothing exported, nothing shipped), on the Town Map's 256 x 168 map:
    - a/0/8/5 #0: the Town Map's places, 54 bytes each (27 x u16): 0 zone, 2 / 3 x / y,
      4 / 5 the cursor's x / y, 6-9 the touch box, 11 kind (0 town / city, 1 route, 2 a place:
      cave, forest, 3 a facility, 4 hidden until its flag, 5 Unity Tower), 12 can be flown to,
      15 the "been there" flag, 16 the hide flag, 17-23 its text lines, 24-26 the Pokedex area
      map's shape number and position.
    - a/0/8/4 #17 (screen) + #5 (tiles, 8 bit): the Town Map's road layer: the routes' lines (a
      route is only a point in the table), the towns' circles and the places' squares. Its orange
      pixels, less the circles, are the lines; each line pixel belongs to the route nearest along
      the road (a walk over the line pixels from every route's point).
    - a/0/8/4 #16 (screen) + #7 (tiles, 8 bit) + #0 (palette): the map's picture. Land = its
      pixels that aren't sea blue, specks smoothed out; the picture itself is the texture option.

    Use: load() once per ROM, add places of our own (generated dungeons), then per paint give
    each place its Mark and the view. Coordinates given back (placeRect, placeAt) are in the
    painter's pixels of the last paint.
*/
#ifndef UNOVAMAP_H
#define UNOVAMAP_H

#include <string>
#include <utility>
#include <vector>

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QRectF>

#include "types.h"

class UnovaMap
{
public:
    static const int W = 256, H = 168;   // the map in its own pixels
    enum Kind { Town = 0, Route = 1, PlaceKind = 2, Facility = 3, Hidden = 4, Tower = 5 };
    struct Place
    {
        int zone = 0;          // the table's zone (one of the place's zones)
        int x = 0, y = 0;      // on the map
        int kind = Town;
        bool ours = false;     // added by us (a generated dungeon)
        bool fly = false;
        int arriveFlag = 0;
    };
    // How a place is drawn
    struct Mark
    {
        bool seen = false;     // lit (been there); else dim
        bool here = false;     // the player is there: their colour + the pin
        bool flag = false;     // a dot in the player's colour (something new there)
        bool hidden = false;   // not drawn, not pickable (a place not reached yet: nothing of it shows)
        QColor dungeon;        // a generated dungeon's accent (PlaceBanner::DungeonAccent): a soft ring in it; invalid = none
        QColor rift;           // today's Rift is open there: its tear in this colour beside the place; invalid = none
    };
    // A Rift's tear, `h` high, its middle on `at`: the mark of the map and of the page's legend
    static void PaintTear(QPainter& p, QPointF at, qreal h, const QColor& colour, const QColor& edge);
    struct Colours
    {
        QColor sea, land, coast;          // the region
        QColor dim, dimEdge;              // places / lines not seen
        QColor lit, litEdge;              // seen
        QColor dungeon;                   // a seen place / dungeon
        QColor you, youLight, youDark;    // the player: here, the flag, the cursor's ring is the caller's
        QColor fog, fogCoast, fogSea;     // the fog over what hasn't been reached (land, its edge, the sea)
    };
    struct View
    {
        // closeUp: zoomed in on `area` (map pixels: the reached places, reachedArea()) at the largest
        // whole scale that fits it, at most MaxZoom x the whole region's, `focus` kept in view; an
        // area as big as the region (or none) = twice the whole region's scale round `focus`.
        // Else the whole region.
        bool closeUp = false;
        int focus = -1;         // a place's index
        QRectF area;
        bool fog = false;       // land / sea far from every place shown fogged (Colours::fog...)
        bool texture = false;   // the game's own map picture under the lines (off by default)
    };
    static constexpr int MaxZoom = 3;
    // The rectangle (map pixels) a close-up should show: every place not hidden, with a margin,
    // at least a comfortable size round a single place; empty = none shown
    QRectF reachedArea(const std::vector<Mark>& marks) const;

    // Reads the geometry from the ROM (once per ROM; false = not this game's files)
    bool load(const melonDS::u8* rom, melonDS::u32 len);
    bool ok() const { return loaded; }
    // A place of our own, `dx` / `dy` map pixels from the place whose table zone is `nearZone`
    // (-1 when that isn't on the map). Returns its index.
    int addPlace(int zone, int nearZone, int dx, int dy, int kind);
    const std::vector<Place>& places() const { return list; }
    int find(int zone) const;   // the place with this table zone, -1 none
    // The places (not routes) a route's line runs into: its ends (within a few pixels of its
    // line). A route between two places reached has been walked (the game keeps no record of routes)
    const std::vector<int>& routeEnds(int route) const;

    // Draws the map inside `box` (clipped to it) at a whole number of device pixels per map
    // pixel. marks: one per place.
    void paint(QPainter& p, const QRectF& box, const View& view, const std::vector<Mark>& marks, const Colours& c);
    // (after paint) a place's centre / the place at a point (within `reach` pixels; -1 none)
    QPointF placePoint(int i) const;
    int placeAt(QPointF at, qreal reach) const;

    // ---- the game's own map, for a page that draws it itself (the new look: UnovaMapLook.h) ----
    // W x H: the game's picture and its roads and marks where the places not hidden are, grey everywhere else (the
    // edge between them in dots, as the DS mixes two pictures). The same image until a mark changes
    const QImage& gameMap(const std::vector<Mark>& marks);
    // A route's line on it, to lay over it: `colour` on the line and round it, fainter on its shadow. W x H, clear
    // elsewhere; null: this place has none. The same image until another one is asked for
    const QImage& lineOf(int place, QRgb colour);
    // A place's own mark on it (a town's ring), 16 x 16 with its point at (8, 8): for a page's legend
    QImage markOf(int place) const;
    // What a close-up of `size` map pixels shows, its top left: the middle of `area` (reachedArea()), or round `focus`
    // when the area is larger; `focus` stays clear of the edges, most of the top one: the arrow and the player stand over it
    static QPoint closeUpAt(QSize size, QPoint focus, const QRectF& area);
    // The page drew the map pixels `shown` into `box` (its painter's units): placePoint, scale, zoom and shown say so
    void placed(const QRectF& box, const QRect& shown);
    qreal scale() const { return lastScale; }   // painter pixels per map pixel at the last paint
    qreal zoom() const { return lastZoom; }     // that scale / the whole region's (1 = the whole region)
    QRectF shown() const { return lastShown; }  // the map pixels in view at the last paint
    // The place a D-pad step leads to from `from` (the nearest one in that direction among
    // those not hidden; `from` itself when there is none)
    int step(int from, int dx, int dy, const std::vector<Mark>& marks) const;

private:
    void compose(const std::vector<Mark>& marks, const Colours& c, bool texture, bool fog);
    std::vector<int> away(const std::vector<Mark>& marks) const;   // W x H: thirds of a pixel to what is shown; Far where nothing is
    static constexpr int Far = 1 << 28;
    void ownRoads(const std::vector<melonDS::u8>& road, const std::vector<QRgb>& pal);

    bool loaded = false;
    const melonDS::u8* romAt = nullptr;
    std::vector<Place> list;
    std::vector<melonDS::u8> land, coast;        // W x H: 1 = land / the land's edge
    std::vector<melonDS::s16> owner;             // W x H: the route (place index) a line pixel belongs to, -1 none
    std::vector<std::vector<int>> ends;          // per place: a route's ends (routeEnds)
    QImage picture;                              // the game's map picture (the texture option; gameMap)
    QImage roads;                                // the game's road layer, clear beside it
    std::vector<melonDS::s16> roadOf;            // W x H: the place a pixel of it belongs to (a town's ring, a cave's square, a route's line and shadow), -1 none
    QImage game;                                 // the last gameMap
    std::vector<bool> gameOf;                    // ... which places it shows
    QImage line;                                 // the last lineOf
    std::pair<int, QRgb> lineFor{-1, 0};         // ... and what was asked
    QImage composed;                             // the last flat picture (W x H)
    std::vector<melonDS::u32> composedKey;
    QPointF origin;                              // painter position of map pixel (0, 0) at the last paint
    qreal lastScale = 1, lastZoom = 1;
    QRectF lastShown;
    std::vector<Mark> lastMarks;
};

#endif
