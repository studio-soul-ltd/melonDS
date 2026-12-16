/*
    Duotone: the island's land card (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md
    "Plan: piece 4c-1", "Plan: the fit piece").

    Most of the island is under trees and rocks that Pokemon clear. A tap on one (no Pokemon in
    front: the island's pick says what covers the land under the tap) opens this card beside it:
      what it is   its name, the types that clear it best, the badges it needs (locked: said, and
                   no one can be set to it), how long a one-star Pokemon takes, what it leaves;
      clearing     who is clearing it and how far (a bar), Stop;
      Clear with   the offer (MenuPCIslandFit.h: the best three of the island's Pokemon, any may
                   clear it, F1; their stars and time; then More Pokemon and Recommend); a tap sets
                   one clearing (PcView::clearTile), after the "isn't a good fit" heads-up when it
                   doesn't fit. A tile no cleared ground touches yet says "Clear a way to it first"
                   instead.
    An ore stone seen from afar that no Pokemon has reached yet (the ore piece: a tap on its pillar)
    opens the same card with what it is, its size and what a batch gives, and "Clear a way to it
    first": it is found once a tile next to it is reached, and its card is the factory's then.
    The facts come from the store (MenuHost::storeObstacle: duo_pocket_obstacle), asked when it
    opens, when the store changes and every RefreshTicks (the bar moves); it closes by itself once
    the tile is clear (or the stone found). A carried island Pokemon put down on an obstacle is set
    to clear it too (MenuPCIslandDrop.h's rule).
*/
#ifndef MENUPCISLANDLAND_H
#define MENUPCISLANDLAND_H

#include <functional>
#include <vector>

#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>

#include "MenuPCIslandFit.h"
#include "MenuScreens.h"

namespace PcPage
{
class PcView;

// The island's cards' words (the land's, the factory's): "3 min", "1 min 30 s", "45 s"; "★★☆☆"
// (n of `most`)
QString Duration(int seconds);
QString Stars(int n, int most);
// a thing's name (an amount of duo_pocket_factory's or duo_pocket_obstacle's, 4c-3b): an item's
// from the game's text (the store leaves it null), a material's ours, a group's "Apricorn (any)"
QString ThingName(const QJsonObject& amount);
// The island cards' named counts, one way everywhere (the Crate Terminal, the away card): "Planks
// ×3" (a name and its count); "Oran Berry ×3, Planks ×2" (amounts of the store's: ThingName, their
// "count"); "Tree ×8, Rock ×3" ({name, count} entries: duo_pocket_away's cleared and batches). The
// caller says which shape it holds: nothing is guessed from the JSON. (Drops says a range before
// its name, "2–3 Iron Ore": what a tile may leave, not a count of things.)
QString NamedCount(const QString& name, int count);
QString AmountCount(const QJsonObject& amount, int count);
QString AmountCounts(const QJsonArray& amounts);
QString NameCounts(const QJsonArray& named);
// "2–3 Iron Ore, 1 Stone" (duo_pocket_obstacle's drops: count to most); "Large" (a node's size key)
QString Drops(const QJsonArray& drops);
QString SizeWord(const QJsonValue& size);

class LandCard
{
public:
    // its hit ids, among the island's (MenuPCIsland.h): the panel (its gaps: nothing behind is
    // tapped), Stop, the rows (the page's: Clear with's, More Pokemon's, the fit pages'), Back
    enum : int { Panel = 29, Stop = 30, Rows = 31, Back = 39 };
    static constexpr int RowsMax = FitPages::RowsMost;
    static_assert(Rows + RowsMax <= Back, "the rows end before Back");
    static bool owns(int id) { return id >= Panel && id <= Back; }

    bool open() const { return tile.x() >= 0; }
    QPoint tileShown() const { return tile; }
    // opens on `tileAt` of the land, beside `at` (the page's pixels: where it was tapped)
    void openAt(QPoint tileAt, QPointF at);
    void close() { *this = LandCard{}; }
    // B: a page back (More Pokemon, the fit pages: to the card), else closed; false: nothing open
    bool back();
    // once a tick: the store asked again when the card opened, the store changed
    // (`storeRevision`), or every RefreshTicks; closed once nothing covers the tile
    void tick(MenuHost& host, int storeRevision);
    // a tap (or A) on one of its ids: a row (a Pokemon set to clear the tile, another page), Stop,
    // Back; true: something was done (the card closes once a Pokemon is on its way)
    bool act(int id, PcView& view);

    // A target the pad may walk to: its id and rect (the island makes its Focus of them)
    using Tappable = std::function<void(int id, const QRectF& r)>;
    // over the island, beside the tapped point, kept inside `clear` (the picture above the strip)
    // and `safe` (the controls' area); `focusedId` the pad's focus (-1: none); its ids and rects
    // to `tappable` while `keep`
    void paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const PcView& view, QRectF safe,
               QRectF clear, int focusedId, bool keep, const Tappable& tappable);
    QRectF shown() const { return shownRect; }

    // the control port: {tile [x, z], what ("obstacle", or "node": an ore stone not reached yet),
    // kind, size (a node's, or null), drops, ripens (an Apricorn tree's seconds a fruit, else null), locked, reached, worker, progress, page ("main" /
    // "workers": More Pokemon), rows [{hit, does ("member" / "more" / "recommend"), and a
    // member's id, key, stars, seconds, busy; rect (empty till painted)}] (the offer's),
    // fit (FitPages::state: the heads-up's and Recommend's rows are the hits Rows + n),
    // stop_rect, rect} (null when closed)
    QJsonObject state(const PcView& view) const;

private:
    // duo_pocket_obstacle answered with a node seen from afar's card ("what": "node"), not an
    // obstacle's: its facts only, nobody to set to it (its takes_workers is absent: no offer)
    bool isNode() const { return info["what"].toString() == "node"; }
    FitPages::Offer offer() const;
    FitPages::SetWorking setWorking();
    // the card's insides from the top of `in`, painted when `p` is set (else only measured: the
    // card's height); returns the y below them
    qreal lay(QPainter* p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const PcView& view, QRectF in, int focusedId,
              bool keep, const Tappable& tappable);

    FitPages fit;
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
