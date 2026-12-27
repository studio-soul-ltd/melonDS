/*
    Duotone: a window over a PC view (GPL-3.0, same as melonDS). The PC page (MenuPC.cpp) shows one
    window at a time over the page, or over the window it was opened from (a results row's
    windows, the filters over the results page); the island's view (Pocket piece 4b) shows the
    same windows. A window:

      paint    draws its inside (the stack draws the dim, the dialog and its frame: Size), its
               buttons through WinPaint (the stack's pad focus and tappable rects: a button that
               can't be used gets no rect, so it can't be tapped or reached with the pad);
      hit      what a tap / A on one of its ids does (its ids are its own: 1 is the bottom row's
               "close" button in every window);
      list     a list that scrolls, if it has one (the view's drag, wheel and pad go to it);
      typing   whether the keyboard types into it now (Search's name, a box's new name): type,
               backspace, enter.

    Which window is open, the one under it and the pad's focus are the stack's (WindowStack,
    MenuPCWindowStack.h). A window acts only through the view it is shown over (PcView): the
    Pokemon it is about, the game's commands, the Pokemon's moves, other windows.
*/
#ifndef MENUPCWINDOW_H
#define MENUPCWINDOW_H

#include <QPainter>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <utility>
#include <vector>

#include "MenuGadgets.h"
#include "MenuPCBagMoves.h"
#include "MenuPCGame.h"
#include "MenuPCStore.h"
#include "MenuScreens.h"
#include "MenuScroll.h"

namespace PcLook { struct View; }

namespace PcPage
{
class PcGrid;

// A window's tappable rects as painted (its own ids)
using WinRects = std::vector<std::pair<int, QRectF>>;

// How a window is painted: inside the dialog, with the stack's focus and rects
struct WinPaint
{
    QPainter& p;
    const MenuStyle::Canvas& c;
    const MenuStyle::Theme& t;
    QRectF in;          // the window's inside
    qreal buttonH;      // the bottom row's height
    bool keep;          // a live paint (its rects are the taps')
    bool over;          // opened over another window (Search over the results page: "Show them")
    int focus;          // the pad's focus (-1: the pad isn't shown)
    WinRects& rects;    // the tappable rects, filled while `keep`

    bool focused(int id) const { return focus == id; }
    // a button: drawn, and tappable when it can be used
    void button(const QRectF& r, int id, const QString& label, bool enabled = true, bool primary = false, const QColor& fill = QColor())
    {
        MenuGadgets::Button(p, c, r, t, label, enabled, focused(id), primary, c.phone ? 16 : 14, fill);
        if (enabled) tappable(id, r);
    }
    // the bottom row, right-aligned (id, words); `primary` drawn as the main one
    void bottom(const std::vector<std::pair<int, QString>>& bs, int primary)
    {
        const qreal bw = c.u(c.phone ? 150 : 130);
        qreal x = in.right() - bs.size() * bw - (bs.size() - 1) * c.u(10);
        for (const auto& [id, label] : bs) { button(QRectF(x, in.bottom() - buttonH, bw, buttonH), id, label, true, id == primary); x += bw + c.u(10); }
    }
    // a tappable rect drawn by the window itself (a tile, a key)
    void tappable(int id, const QRectF& r) { if (keep) rects.push_back({id, r}); }
};

// How a window says what it shows in the new look (MenuPCLook.h); its ids are the same
struct LookAt
{
    static constexpr int Ids = 1000;   // the page's number for its id 0 (MenuPC.h's HitOv)
    static constexpr int Field = 8;    // the id of what is typed into, where there is one: the new look's alone
    int focus;                         // the pad's focus (-1: the pad isn't shown)
    bool keep;                         // the window's own paint
    qreal unit;                        // window pixels in one of its grid's
    int itemStep;                      // a row of the list of items, in its grid's
};

// The windows one window may open over itself (the view keeps them: PcView::openWindow)
enum class Win { Details, Release, MoveTo, Search };

// What a window may ask of the view it is shown over: the only way it acts
class PcView
{
public:
    virtual ~PcView() = default;
    // the Pokemon the windows are about (the one picked; its key: MenuPCStore.h), nullptr: none
    // (gone); pick: another one (a results row's)
    virtual const Mon* picked() const = 0;
    virtual int pickedKey() const = 0;
    virtual void pick(int key) = 0;
    // the middle shown (its title, what the filters find, its pages)
    virtual const PcGrid& grid() const = 0;

    // ---- to the game; `done` is the line once the game has carried it out
    // a command on the picked Pokemon (PcGrid::sendOn)
    virtual void command(melonDS::u16 cmd, u32 a1, u32 a2, const QString& done) = 0;
    // an item from the Bag to the picked Pokemon (`swap`: for the one it holds; refused while it
    // holds one, the view asks: SwapItemWindow)
    virtual void give(int item, bool swap, const QString& done) = 0;
    // a Pokemon's moves (the page's rules: the last that can fight stays, one step each): to the
    // party's end (a full party: picked up, the party Pokemon tapped next swaps), to a Place
    virtual void toParty(int key) = 0;
    virtual void moveToPlace(int key, int place) = 0;
    // any move by keys (a party row's: PlaceParty + i, a stored Pokemon's, a Place's seat): onto a
    // Pokemon swaps with it, onto an empty party row goes to the party's end (the island's strip)
    virtual void moveTo(int from, int to) = 0;
    // the island's (piece 4b-4): `key` to stand at `spot` (StoreGrid::placeAt); two stored ones of
    // one Place trade spots, each shown at `atA` / `atB` (StoreGrid::trade); the island's automatic
    // spots remembered (StoreGrid::rememberSpots)
    virtual void placeAt(int key, PlaceSpot spot) = 0;
    virtual void tradeSpots(int a, PlaceSpot atA, int b, PlaceSpot atB) = 0;
    // the island's land (Pocket piece 4c-1): `key` set to clear `tile` (`what`: the obstacle's
    // name), and a tile's clearing stopped (StoreGrid::clearTile / stopClearing)
    virtual void clearTile(int key, QPoint tile, const QString& what) = 0;
    virtual void stopClearing(QPoint tile) = 0;
    // the island's factory (piece 4c-2): a machine placed, moved, worked ..., a route added
    // (StoreGrid::factory)
    virtual void factory(const PcStore::FactoryOrder& order) = 0;
    // the "isn't a good fit" heads-up was shown, or (`never`) Don't tell me again: the store
    // counts it (the fit piece, D1; StoreGrid::fitTipSeen)
    virtual void fitTipSeen(bool never) = 0;
    // the Pocket Dimension's "!" (Q19d, the island's Pokemon card): the moves a stored Pokemon came
    // to by levelling up from work and doesn't know, lowest level first (StoreGrid::newMoves;
    // empty: none, or nothing new); the player looked at its level-ups (the store's "seen": the
    // "!" goes); the Moves page opened for it, its cursor on `move` (seen too; refused while a
    // step reads or changes it: its record would be a stale copy, `false` and the page says so)
    virtual const std::vector<int>& newMoves(int key) const = 0;
    virtual void levelUpsSeen(int key) = 0;
    virtual bool openNewMoves(int key, int move) = 0;
    // the island's Crate Terminal (Pocket 4c-3b branch 2): whether things may be taken out of the
    // Crates or put in here (the player's own island, opened by the Pocket Key: Answers 11 and
    // 13; a PC's Island button, or a visit, only looks); the Bag's items the Crates take, (item,
    // count) in the Bag's order (PcGame::forCrates); items moved between the Crates and the Bag,
    // one batch (PcSteps::bag, MenuPCBagMoves.h: one line said at its end)
    virtual bool cratesHere() const = 0;
    virtual const std::vector<std::pair<int, int>>& bagForCrates() const = 0;
    virtual void bagMoves(const std::vector<BagMove>& moves) = 0;
    virtual void rememberSpots(const std::vector<SpotOf>& spots) = 0;
    // the Pokemon at a key (nullptr: none there)
    virtual const Mon* monAt(int key) const = 0;
    // the keys of the Pokemon on their way (PcSteps::onTheirWay: shown faded where they were)
    virtual std::vector<int> onTheirWay() const = 0;
    // the middle's page n; the store's order (Sort)
    virtual void goToPage(int n) = 0;
    virtual void setOrder(PcStore::Order o) = 0;
    // the game's boxes (Options): a box's name (sent as the game takes it), its wallpaper
    virtual void renameBox(int box, const QString& name) = 0;
    virtual void setWallpaper(int box, int wallpaper) = 0;

    // ---- the page
    // the affix numbers' key as it is now (MenuHost::affixKey)
    virtual const AffixLines::Key& affixKey() const = 0;
    virtual void say(const QString& message) = 0;
    // a window over this one (its Pokemon: the picked one); canOpen: whether it may open now
    // (Release: never on an Egg, the game refuses it)
    virtual void openWindow(Win w) = 0;
    virtual bool canOpen(Win w) const = 0;
    // toParty's button: "To party", or "To Battle Box" when the PC opened as the Battle Box
    virtual QString toPartyLabel() const = 0;
    // the window closes: back to the one under it, else the view; closeToFresh: the one under it
    // shown from its top (Search's "Show them": the new list)
    virtual void closeWindow() = 0;
    virtual void closeToFresh() = 0;
};

// A list in a window that scrolls: its scroll, its rect, the row the pad is on (-1: none)
struct ShownList
{
    MenuScroll* scroll = nullptr;
    QRectF rect;
    int row = -1;
};

class PcWindow
{
public:
    // the dialog: the full one, a question's (smaller, centred), or nearly all of the page
    enum class Size { Full, Question, Page };

    explicit PcWindow(PcView& view) : view(view) {}
    virtual ~PcWindow() = default;
    virtual Size size() const { return Size::Full; }
    // about the picked Pokemon: not drawn, and closed, once it has gone
    virtual bool aboutPicked() const { return false; }
    virtual void paint(WinPaint& w) = 0;
    static constexpr int WayBack = 1;   // BACK, CANCEL, NO, and SEARCH's SHOW: it counts at once (UiFreshGuard.h), so never something that changes anything
    virtual void hit(int id) = 0;
    // what it shows in the new look; none: it has no new look yet (the store's windows)
    virtual void look(PcLook::View& v, const LookAt& at) { (void)v; (void)at; }
    // a scrolling list (`focus`: the pad's focus id)
    virtual ShownList list(int focus) { (void)focus; return {}; }
    // the pad's focus kept on a button that is there (a row gone since: ResultsWindow)
    virtual int keepFocus(int focus) const { return focus; }
    // a touch going down on a part of it that shows something while it is held (true: it is no tap on
    // the window's buttons), and let go; lost: the touch was taken away, no tap
    virtual bool hold(QPointF at) { (void)at; return false; }
    virtual void letGo(bool lost) { (void)lost; }
    // it comes up (not: back from a window over it)
    virtual void opened() {}
    // shown again from its top (closeToFresh over it)
    virtual void fresh() {}
    // the keyboard: types into it now; a character (false: it doesn't fit), Backspace, Enter
    virtual bool typing() const { return false; }
    virtual bool type(QChar ch) { (void)ch; return false; }
    virtual QString typed() const { return {}; }
    virtual void backspace() {}
    virtual void enter() {}

protected:
    PcView& view;
};
}  // namespace PcPage

#endif
