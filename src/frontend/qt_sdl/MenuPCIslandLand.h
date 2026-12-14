/*
    Duotone: the island's land card (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md
    "Plan: piece 4c-1").

    Most of the island is under trees and rocks that Pokemon clear. A tap on one (no Pokemon in
    front: the island's pick says what covers the land under the tap) opens this card beside it:
      what it is   its name, the types that can clear it, the badges it needs (locked: said, and
                   no one can be set to it), how long a one-star Pokemon takes, what it leaves;
      clearing     who is clearing it and how far (a bar), Stop;
      Clear with   the island's Pokemon that can clear it, best first (their stars and time; one
                   with another job says it leaves it): a tap sets it clearing (PcView::clearTile).
    The facts come from the store (MenuHost::storeObstacle: duo_pocket_obstacle), asked when it
    opens, when the store changes and every RefreshTicks (the bar moves); it closes by itself once
    the tile is clear. A carried island Pokemon put down on an obstacle is set to clear it too
    (MenuPCIslandDrop.h's rule).
*/
#ifndef MENUPCISLANDLAND_H
#define MENUPCISLANDLAND_H

#include <functional>
#include <vector>

#include <QJsonObject>
#include <QPainter>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>

#include "MenuScreens.h"

namespace PcPage
{
class PcView;

// The island's cards' words (the land's, the factory's): "3 min", "1 min 30 s", "45 s"; "★★☆☆"
// (n of `most`)
QString Duration(int seconds);
QString Stars(int n, int most);

class LandCard
{
public:
    // its hit ids, among the island's (MenuPCIsland.h): the panel (its gaps: nothing behind is
    // tapped), Stop, the "Clear with" rows
    enum : int { Panel = 29, Stop = 30, Rows = 31 };
    static constexpr int RowsMax = 5;
    static bool owns(int id) { return id >= Panel && id < Rows + RowsMax; }

    bool open() const { return tile.x() >= 0; }
    QPoint tileShown() const { return tile; }
    // opens on `tileAt` of the land, beside `at` (the page's pixels: where it was tapped)
    void openAt(QPoint tileAt, QPointF at);
    void close() { *this = LandCard{}; }
    // once a tick: the store asked again when the card opened, the store changed
    // (`storeRevision`), or every RefreshTicks; closed once nothing covers the tile
    void tick(MenuHost& host, int storeRevision);
    // a tap (or A) on one of its ids: a row's Pokemon set to clear the tile, Stop; true: done
    // (the card closes after a row: the Pokemon is on its way)
    bool act(int id, PcView& view);

    // A target the pad may walk to: its id and rect (the island makes its Focus of them)
    using Tappable = std::function<void(int id, const QRectF& r)>;
    // over the island, beside the tapped point, kept inside `clear` (the picture above the strip)
    // and `safe` (the controls' area); `focusedId` the pad's focus (-1: none); its ids and rects
    // to `tappable` while `keep`
    void paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const PcView& view, QRectF safe,
               QRectF clear, int focusedId, bool keep, const Tappable& tappable);
    QRectF shown() const { return shownRect; }

    // the control port: {tile [x, z], kind, locked, worker, progress, rows [{id, key, stars,
    // seconds, busy, rect (empty till painted), hit}], stop_rect, rect} (null when closed)
    QJsonObject state() const;

private:
    QPoint tile{-1, -1};
    QPointF anchor;              // the tap (the page's pixels)
    QJsonObject info;            // duo_pocket_obstacle's answer (empty: not read yet)
    int askedRevision = -2;      // the store's revision when last asked (-2: never)
    int ticks = 0;               // since it was last asked
    QRectF shownRect, stopRect;  // as painted last
    std::vector<QRectF> rowRects;
};
}  // namespace PcPage

#endif
