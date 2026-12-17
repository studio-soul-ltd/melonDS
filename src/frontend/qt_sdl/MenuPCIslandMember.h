/*
    Duotone: the island's Pokemon card (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md
    "4b's decisions" 2, docs/MENUS.md "The island's cards").

    A tap on a Pokemon (the island's pick: no building in front), or A on it, opens its card beside
    it: its short summary (PaintMonShort) and Details / To party / Move / Release. Its Pokemon is
    the page's picked one (PcView::pick): the card closes once the page's pick is gone (moved,
    released), and when the Pokemon is picked up. Move picks it up on the island (the island
    carries it: Then::Carry); Details and Release open the page's windows; To party sends it.

    The "!" (Duotone docs/POCKET_DIMENSION.md Q19d, docs/MOVES_SCREEN.md "Pocket Dimension's
    badge"): a Pokemon that came to new moves by levelling up from work shows "!" on the island
    (PcIsland), and its card a primary button over the four, "New move: Smog" ("New moves: Smog
    +1"), that opens the Moves page with the first picked (PcView::openNewMoves: its level-ups
    seen, the "!" goes). Opened with no new moves, its level-ups are seen at once (nothing to
    show).
*/
#ifndef MENUPCISLANDMEMBER_H
#define MENUPCISLANDMEMBER_H

#include <QJsonObject>
#include <QRectF>

#include "MenuPCIslandCard.h"

namespace PcPage
{
class MemberCard final : public IslandCard
{
public:
    // its hit ids, among the island's (MenuPCIsland.h): the panel (its gaps: nothing behind is
    // tapped), the four buttons
    enum : int { Panel = 9, Details = 10, Party, Move, Release, NewMoves };
    bool owns(int id) const override { return id >= Panel && id <= NewMoves; }
    int panel() const override { return Panel; }

    bool open() const override { return card >= 0; }
    // its Pokemon's store key (-1: none)
    int key() const { return card; }
    // opened on `key`'s Pokemon (the page picks it)
    void openFor(int key, PcView& view);
    void showing() override { close(); }
    void close() override { card = -1; }
    // a Pokemon under the tap
    bool openOn(const PocketIsland::Under& under, QPointF at, PcView& view) override;
    // closed once the page's pick has gone
    void tick(const Tick& k) override;
    // beside its Pokemon, inside the picture above the strip
    void paint(const Paint& k) override;
    // the card as painted last (empty: none)
    QRectF shown() const { return shownRect; }
    Then act(int id, bool byPad, PcView& view) override;
    Went back() override;
    // the control port: card (its key, -1: none), card_rect
    void stateInto(QJsonObject& into, const PcView& view) const override;

private:
    int card = -1;       // the card's Pokemon (store key), -1: none
    QRectF shownRect;    // as painted last
};
}  // namespace PcPage

#endif
