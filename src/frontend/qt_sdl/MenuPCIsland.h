/*
    Duotone: the PC page's island view (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md
    "4b's decisions" 1, 2 and "Built: the island screen (piece 4b-1)").

    With the Pocket Key (the store's head says `island`), "Someone's PC" opens on the island: the
    store's places as floating plates with their Pokemon, drawn by IslandView.h. It is the PC page's
    second view (decision 1: one PC session, the game's PC side running under it): everything it
    does to a Pokemon goes through the page (PcView, MenuPCWindow.h), the same way the page's own
    windows do, and its windows (Details, Release, Move to) open on the page's window stack.

      the camera   a drag pans (the ground under the finger follows it), the wheel zooms about
                   the middle (a pinch, about the fingers: 4b-2's touch);
      a tap        on a Pokemon: its card beside it (its short summary, Details / To party / Move /
                   Release; decision 2); anywhere else: the card closes;
      List         the store's page (search, sort: MenuPC's list view); its close comes back here.

    The island is built again whenever the store changes (its revision), keeping the camera.
*/
#ifndef MENUPCISLAND_H
#define MENUPCISLAND_H

#include <memory>

#include <QJsonObject>
#include <QPainter>
#include <QPointF>
#include <QRectF>

#include "IslandView.h"
#include "MenuPCWindow.h"
#include "MenuScreens.h"

namespace PcPage
{
class PcIsland
{
public:
    // What a tap / A on the island's own buttons asks of the page
    enum class Asked { Nothing, List, Close };
    // Its hit ids (the page adds them to its own under its offset): the List button, the card's
    // buttons, the Pokemon on screen (a tap on one's rect: the pad's focus walks them in 4b-2)
    enum : int { List = 1, CardDetails = 10, CardParty, CardMove, CardRelease, MemberIds = 100 };

    // `game`: what was read (opened as the Battle Box: the card's "To Battle Box")
    PcIsland(PcView& view, const PcGame& game) : view(view), game(game) {}
    ~PcIsland() { stop(); }
    PcIsland(const PcIsland&) = delete;
    PcIsland& operator=(const PcIsland&) = delete;

    // shown (the island built from the store as it is, on the cart the emulator holds); emulator
    // thread (MenuPC::tick)
    void show(MenuHost& host);
    bool shown() const { return link != nullptr; }
    // the page closes, or shows the list: the island is freed (built again when shown again)
    void stop();
    // once a tick: a new store revision builds the island again; a pick's answer opens the card
    void tick(MenuHost& host, int storeRevision);
    // still drawing (the Pokemon breathe): the page keeps painting
    bool animating() const { return shown(); }

    // into `area` (the frame's body); its rects (its own ids) into `rects` while `keep`
    void paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& area, bool keep, bool padShown,
               int focus, WinRects& rects);
    // input, in the page's pixels: a drag pans; a tap on one of its ids (-1: none) asks for a
    // button's act, else picks what is under it; the wheel zooms about the pointer
    void drag(QPointF from, QPointF to);
    Asked tap(int id, QPointF at);
    void wheel(int notches, QPointF at);
    // the card's Pokemon (its store key; -1: none) and closing it (a tap elsewhere, B)
    int cardKey() const { return card; }
    void closeCard() { card = -1; }

    // the control port's state: {status, progress, layout, frames, members [{id, key, rect}],
    // card, zoom}
    QJsonObject state() const;

private:
    PocketIsland::Answer answerNow() const;
    // a point of the page in the picture's pixels (device pixels from the area's top-left)
    QPointF inPicture(QPointF at) const { return (at - shownArea.topLeft()) * ratio; }
    void cardAct(int id);

    PcView& view;
    const PcGame& game;
    std::shared_ptr<PocketIsland::Link> link;
    int revision = -1, layoutNumber = 0;
    int pickSeen = 0;
    int card = -1;                       // the card's Pokemon (store key), -1: none
    QRectF shownArea;                    // where the picture was painted last (the page's pixels)
    qreal ratio = 1;                     // device pixels per page pixel
};
}  // namespace PcPage

#endif
