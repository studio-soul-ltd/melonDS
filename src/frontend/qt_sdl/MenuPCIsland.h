/*
    Duotone: the PC page's island view (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md
    "4b's decisions" 1, 2 and "Built: the island screen (piece 4b-1)").

    With the Pocket Key (the store's head says `island`), the PC opens on the island ("Someone's PC",
    and the Battle Box: its card then says "To Battle Box", 4b-2's strip is its team): the
    store's places as floating plates with their Pokemon, drawn by IslandView.h. It is the PC page's
    second view (decision 1: one PC session, the game's PC side running under it): everything it
    does to a Pokemon goes through the page (PcView, MenuPCWindow.h), the same way the page's own
    windows do, and its windows (Details, Release, Move to) open on the page's window stack.

      the camera   a drag pans (the ground under the finger follows it), the wheel zooms about
                   the middle (a pinch, about the fingers: 4b-2's touch);
      a tap        on a Pokemon: its card beside it (its short summary, Details / To party / Move /
                   Release; decision 2); anywhere else: the card closes;
      List         the store's page (search, sort: MenuPC's list view); its close comes back here.

    The island is built again whenever what it shows changes (the layout, not a nickname or an
    item), keeping the camera. It is stopped whenever it isn't drawn: the list shown, the PC closed,
    or the screen hidden under the page (Menu::hidden: a battle, the title).
*/
#ifndef MENUPCISLAND_H
#define MENUPCISLAND_H

#include <memory>

#include <QByteArray>
#include <QTransform>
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
    // What the island's input asks of the page: nothing more, the list (List, Y), the PC closed (B
    // or Escape with no card open)
    enum class Asked { Nothing, List, Close };
    // Its hit ids (the page adds them to its own under its offset): the List button, the card's
    // buttons, the Pokemon on screen (a tap on one's rect: the pad's focus walks them in 4b-2)
    enum : int { List = 1, CardDetails = 10, CardParty, CardMove, CardRelease, MemberIds = 100 };

    explicit PcIsland(PcView& view) : view(view) {}
    ~PcIsland() { stop(); }
    PcIsland(const PcIsland&) = delete;
    PcIsland& operator=(const PcIsland&) = delete;

    // shown (the island built from the store as it is, on the cart the emulator holds); emulator
    // thread (MenuPC::tick)
    void show(MenuHost& host);
    bool shown() const { return link != nullptr; }
    // the page closes, shows the list or isn't drawn (Menu::hidden): the island is freed, and its
    // card closed (built again when shown again)
    void stop();
    // once a tick: a new store revision builds the island again; a pick's answer opens the card
    void tick(MenuHost& host, int storeRevision);
    // still drawing (the Pokemon breathe): the page keeps painting
    bool animating() const { return shown(); }

    // into `area` (the frame's body); its rects (its own ids) into `rects` while `keep`
    void paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& area, bool keep, bool padShown,
               int focus, WinRects& rects);
    // The input while it shows (and no window is over it), in the page's pixels. The page keeps
    // only its frame's Close (and the windows'): everything else is the island's.
    //   a touch: press(); a drag past `slop` from where it began looks around (true: redraw); the
    //   lift is a tap on one of its ids (-1: none) unless it was a drag (dragging() till then):
    //   a button's act, else what is under it is picked (its card opens; the ground: it closes)
    void press(QPointF at);
    bool drag(QPointF from, QPointF to, qreal slop);
    bool dragging() const { return draggingNow; }
    Asked lift(int id, QPointF at);
    // the wheel: zoom about the middle (no pointer: 4b-2's pinch zooms about the fingers)
    void wheel(int notches);
    // the controller (piece 4b-2 walks the Pokemon): Y the list, B back
    Asked pad(const MenuPad& pd);
    // B / Escape: the card closes, else the PC does
    Asked back();
    // the control port: a drag of `by` page pixels, `notches` of the wheel
    void pan(QPointF by);
    // the card's Pokemon (its store key; -1: none)
    int cardKey() const { return card; }

    // the control port's state: {status, progress, layout, frames, members [{id, key, rect}],
    // card, card_rect, zoom} (rects in the page's pixels, as the window painted them)
    QJsonObject state() const;

private:
    PocketIsland::Answer answerNow() const;
    // a point of the page in the picture's pixels (as the window shows it)
    QPointF inPicture(QPointF at) const { return toPage.inverted().map(at); }
    void cardAct(int id);
    // what is under `at` (the picture's own pick: tick() opens its card)
    void pick(QPointF at);

    PcView& view;
    std::shared_ptr<PocketIsland::Link> link;
    int revision = -1, layoutNumber = 0;
    QByteArray shownLayout;              // the last layout asked for (the same again isn't built)
    int pickSeen = 0;
    int card = -1;                       // the card's Pokemon (store key), -1: none
    QPointF lastAt;                      // the touch's last point (a drag pans by each step)
    bool draggingNow = false;            // the touch has gone past the tap's slop
    QRectF shownArea;                    // where the window painted the picture last (the page's pixels)
    QTransform toPage;                   // the picture's pixels to the page's, as the window painted it
    QRectF cardShown;                    // where the window painted the card last (empty: none)
};
}  // namespace PcPage

#endif
