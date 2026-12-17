/*
    Duotone: the island's cards, one interface (GPL-3.0, same as melonDS; Duotone docs/MENUS.md
    "The island's cards", docs/POCKET_DIMENSION.md).

    A card is a panel over the island the player opens by a tap (or A) on what it is about, or
    that opens by itself: the Pokemon's (MenuPCIslandMember.h), the land's (MenuPCIslandLand.h),
    the factory's (Build's panel, a machine's card, the Crate Terminal: MenuPCIslandFactory.h) and
    "While you were away" (MenuPCIslandAway.h). The island (MenuPCIsland.h) holds them in one list
    and asks each the same things, so a new card is one class and one entry in that list:
      hit ids      each card owns a range of the island's hit ids (its panel first: tapped, never
                   walked by the pad); the island's static_asserts keep the ranges apart;
      open         a tap's pick (what is under it) is offered to the cards in the list's order, the
                   first that takes it opens (openOn); a card may also open by itself (its tick);
      a tick       each card that doesn't give way, in the list's order (the store asked again,
                   closed once what it shows has gone); then each card that gives way (givesWay:
                   the away card), closed first if any other card shows (wherever it is listed);
      paint        each card in the list's order (the later on top), with the island's layout as
                   this paint draws it (Paint);
      a tap / A    on one of its ids: act(), which says what the island does next (Then);
      B            the cards asked from the top (the list's end) down, the first open one goes back
                   a page or closes (Went: where the pad's focus goes);
      closed       all at once when the player opens another (a tap elsewhere, Build, A on a Pokemon)
                   and when the island stops; showing() when the island shows again;
      state        each card writes its own keys into the island's control-port state.
    The list's order is the order a tap's pick is offered in (a Pokemon before a machine or the
    house, before what covers the land): Pokemon, factory, land, away.
*/
#ifndef MENUPCISLANDCARD_H
#define MENUPCISLANDCARD_H

#include <functional>
#include <vector>

#include <QJsonObject>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QTransform>

#include "IslandView.h"
#include "MenuScreens.h"

namespace PcPage
{
class PcView;

class IslandCard
{
public:
    // A target the card paints: its id and rect (the island keeps it to tap, and, unless it is
    // the card's panel, as a target the pad may walk to)
    using Tappable = std::function<void(int id, const QRectF& r)>;

    // What a card paints with: the island's layout as this paint draws it (the page's pixels)
    struct Paint
    {
        QPainter& p;
        const MenuStyle::Canvas& c;
        const MenuStyle::Theme& t;
        const PcView& view;
        QRectF safe;      // the controls' area (a card stays inside it)
        QRectF clear;     // the picture between the top's controls and the strip
        QRectF strip;     // the strip (the party, along the bottom)
        QRectF build;     // the top bar's Build button
        // the Pokemon on the picture as the island drew them (the picture's pixels) and the
        // picture's pixels to the page's
        const std::vector<PocketIsland::OnScreen>& members;
        QTransform toPage;
        int focusedId;    // the pad's focus on one of the cards' buttons (-1: none)
        bool padShown;    // the pad's focus is shown (the Pokemon's card marks its focus only then)
        bool keep;        // the window's own paint: what is painted is what input meets
        Tappable tappable;
    };

    // What a card's tick is given
    struct Tick
    {
        MenuHost& host;
        const PcView& view;
        int storeRevision;
        bool pictureReady;   // the island's picture is drawn
    };

    // What a tap (or A) on one of a card's ids asks of the island next: nothing; a Pokemon picked
    // up (`key`: held; with A, the pad's marker shown at it); placing began (with A, the pad's
    // marker shown in the middle). `focusLetGo`: first, the pad's focus leaves the card's buttons,
    // whatever acted (a tap or A: the factory lets it go on placing either way)
    struct Then
    {
        enum class Is { Nothing, Carry, Placing } is = Is::Nothing;
        int key = -1;
        bool focusLetGo = false;
    };

    // What B did: nothing open (the next card is asked); a page back (the card stays open);
    // closed (the pad's focus is cleared, wherever it was); closed, and the pad's focus, if it
    // was on the card's buttons, goes back to the card's Pokemon (`member`: its store id)
    struct Went
    {
        enum class Is { Nothing, Page, Closed, ClosedToMember } is = Is::Nothing;
        qint64 member = -1;
    };

    virtual ~IslandCard() = default;

    // its hit ids (its panel's included); its panel's
    virtual bool owns(int id) const = 0;
    virtual int panel() const = 0;
    virtual bool open() const = 0;
    // it closes whenever another card shows (the away card)
    virtual bool givesWay() const { return false; }
    // the island shows again (a new picture): what an earlier showing left is forgotten
    virtual void showing() {}
    virtual void close() = 0;
    // a tap's pick (`under`, at `at`: the page's pixels): opened when it is this card's; false:
    // not this card's (the next card is offered it)
    virtual bool openOn(const PocketIsland::Under& under, QPointF at, PcView& view) = 0;
    virtual void tick(const Tick& k) = 0;
    virtual void paint(const Paint& k) = 0;
    // a tap (`byPad` false) or A on one of its ids
    virtual Then act(int id, bool byPad, PcView& view) = 0;
    virtual Went back() = 0;
    // its keys in the island's control-port state (MenuPCIsland.h's state())
    virtual void stateInto(QJsonObject& into, const PcView& view) const = 0;

protected:
    IslandCard() = default;
    IslandCard(const IslandCard&) = default;
    IslandCard& operator=(const IslandCard&) = default;
};
}  // namespace PcPage

#endif
