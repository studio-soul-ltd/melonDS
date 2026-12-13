/*
    Duotone: the PC page's island view (GPL-3.0, same as melonDS; Duotone docs/POCKET_DIMENSION.md
    "4b's decisions" 1, 2 and "Built: the island screen (piece 4b-1)").

    With the Pocket Key (the store's head says `island`), the PC opens on the island ("Someone's PC",
    and the Battle Box: its card then says "To Battle Box", 4b-2's strip is its team): the
    store's places as floating plates with their Pokemon, drawn by IslandView.h. It is the PC page's
    second view (decision 1: one PC session, the game's PC side running under it): everything it
    does to a Pokemon goes through the page (PcView, MenuPCWindow.h), the same way the page's own
    windows do, and its windows (Details, Release, Move to) open on the page's window stack.

      the camera   a drag on the ground pans (the ground under the finger follows it), the
                   wheel zooms about the middle (a pinch, about the fingers: the gestures' C calls);
      a tap        on a Pokemon: its card beside it (its short summary, Details / To party / Move /
                   Release; decision 2); anywhere else: the card closes;
      the strip    the party (opened as the Battle Box: its team) along the bottom, always on
                   screen (decision 3). A drag that starts on a Pokemon (the island's or the
                   strip's) carries it; a tap on a party Pokemon picks it up (and To party with a
                   full party picks the island's up): the next tap puts it down. Put down on a party
                   row: there (a swap, or the party's end); on an island Pokemon: a party one swaps
                   with it, an island one goes to its Place; on a Place's ground: there. The page's
                   rules hold (its moves: PcView::moveTo); a Pokemon on its way is drawn faded
                   where it was (the island's and the strip's);
      the pad      (decision 4) the focus walks the Pokemon on screen and the strip (and, while
                   one is carried, the Places), the camera following it; A: a Pokemon's card, a
                   party Pokemon picked up, or the carried one put down; L / R zoom out / in; Y the
                   list; B puts the carried one back, closes the card, or leaves;
      List         the store's page (search, sort: MenuPC's list view); its close comes back here.

    The island is built again whenever what it shows changes (the layout, not a nickname or an
    item), keeping the camera. It is stopped whenever it isn't drawn: the list shown, the PC closed,
    or the screen hidden under the page (Menu::hidden: a battle, the title).
*/
#ifndef MENUPCISLAND_H
#define MENUPCISLAND_H

#include <array>
#include <memory>
#include <vector>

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
    // or Escape with nothing open)
    enum class Asked { Nothing, List, Close };
    // Its hit ids (the page adds them to its own under its offset): the List button, the card's
    // buttons, the strip's six rows, the Pokemon on screen (by their place in the answer's list)
    enum : int { List = 1, CardDetails = 10, CardParty, CardMove, CardRelease, StripIds = 20, MemberIds = 1000 };

    explicit PcIsland(PcView& view) : view(view) {}
    ~PcIsland() { stop(); }
    PcIsland(const PcIsland&) = delete;
    PcIsland& operator=(const PcIsland&) = delete;

    // shown (the island built from the store as it is, on the cart the emulator holds); emulator
    // thread (MenuPC::tick)
    void show(MenuHost& host);
    bool shown() const { return link != nullptr; }
    // the page closes, shows the list or isn't drawn (Menu::hidden): the island is freed, its card
    // closed and the carried Pokemon put back (built again when shown again)
    void stop();
    // once a tick: a new store revision builds the island again; the Pokemon on their way are
    // faded; a pick's answer opens the card, or puts the carried Pokemon down
    void tick(MenuHost& host, int storeRevision);
    // still drawing (the Pokemon breathe): the page keeps painting
    bool animating() const { return shown(); }

    // into `area` (the frame's body); its rects (its own ids) into `rects` while `keep`
    void paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& area, bool keep, bool padShown,
               WinRects& rects);
    // the frame's line while nothing else is said: what a tap does, or where the carried one goes
    QString hint() const;
    // The input while it shows (and no window is over it), in the page's pixels. The page keeps
    // only its frame's Close (and the windows'): everything else is the island's.
    //   a touch: press() on one of its ids (-1: none); a drag past `slop` from where it began
    //   carries the Pokemon it began on, else looks around (true: redraw); the lift (on one of its
    //   ids, -1: none) puts the carried one down, else is a tap unless it was a drag (dragging())
    void press(QPointF at, int id);
    bool drag(QPointF from, QPointF to, qreal slop);
    bool dragging() const { return draggingNow; }
    // the touch is looking around (a drag that carries nothing)
    bool looking() const { return draggingNow && !carryDrag; }
    Asked lift(int id, QPointF at);
    // the wheel: zoom about the middle
    void wheel(int notches);
    // the controller; `first`: the first press since the pad was hidden (it only shows the focus)
    Asked pad(const MenuPad& pd, bool first);
    // B / Escape: the carried one put back, else the card closes, else the PC does
    Asked back();
    // the control port: a drag of `by` page pixels
    void pan(QPointF by);
    // `key` picked up (To party with a full party: the party Pokemon tapped next swaps with it)
    void hold(int key);
    // the card's Pokemon (its store key; -1: none)
    int cardKey() const { return card; }

    // the control port's state: {status, progress, layout, frames, members [{id, key, place,
    // rect}], places [{place, rect}], strip [{row, key, rect, faded}], faded [ids], carried,
    // focus, card, card_rect, zoom} (rects in the page's pixels, as the window painted them)
    QJsonObject state() const;

private:
    // What the pad's focus is on: a Pokemon (its store id), a strip row, a Place (while one is
    // carried) or one of the card's buttons (its id)
    struct Focus
    {
        enum class On { Nothing, Member, Strip, Place, Button } on = On::Nothing;
        qint64 n = -1;
        bool operator==(const Focus& o) const { return on == o.on && n == o.n; }
    };
    // what the pad may walk, as last painted (the page's pixels)
    struct Target
    {
        Focus focus;
        QRectF rect;
    };

    PocketIsland::Answer answerNow() const;
    // a point of the page in the picture's pixels (as the window shows it)
    QPointF inPicture(QPointF at) const { return toPage.inverted().map(at); }
    void cardAct(int id);
    // what is under `at` (the picture's own pick: tick() opens its card, or puts `dropKey` down)
    void pick(QPointF at);
    // the strip's row `row` tapped (or A on it): the carried one put there, else its Pokemon held
    void tapStrip(int row);
    // the carried one put down on a touch's lift / a tap: on a strip row, else where the picture
    // says (a pick)
    void drop(int id, QPointF at);
    // `from` put down on island Pokemon `member` (-1: none) / the ground of Place `place` (-1: off
    // the Places)
    void dropOn(int from, qint64 member, int place);
    // the pad's walk (dx, dy) to the nearest target that way; none: the camera looks that way
    void walk(int dx, int dy);
    // the camera follows the focused Pokemon (it stays clear of the edges and the strip)
    void follow(const QRectF& r);
    QString nameOf(int key) const;

    PcView& view;
    std::shared_ptr<PocketIsland::Link> link;
    int revision = -1, layoutNumber = 0;
    QByteArray shownLayout;              // the last layout asked for (the same again isn't built)
    int pickSeen = 0;
    int card = -1;                       // the card's Pokemon (store key), -1: none
    int carried = -1;                    // the Pokemon picked up (a store or party key), -1: none
    bool carryDrag = false;              // it follows the touch (else: held till the next tap / A)
    QPointF carryAt;                     // where the touch is (the page's pixels)
    int dropKey = -1;                    // carried, put down where the pick in flight says
    int pressId = -1;                    // what the touch began on (its own ids, -1: none)
    std::vector<int> ways;               // the keys on their way (PcView::onTheirWay), this tick
    Focus focus;                         // the pad's
    QPointF lastAt;                      // the touch's last point (a drag pans by each step)
    bool draggingNow = false;            // the touch has gone past the tap's slop
    QRectF shownArea;                    // where the window painted the picture last (the page's pixels)
    QRectF clearArea;                    // its part above the strip (the camera keeps the focus in it)
    QTransform toPage;                   // the picture's pixels to the page's, as the window painted it
    QRectF cardShown;                    // where the window painted the card last (empty: none)
    std::array<QRectF, 6> stripShown;    // the strip's rows as painted last
    std::vector<Target> targets;         // the pad's, as painted last
};
}  // namespace PcPage

#endif
