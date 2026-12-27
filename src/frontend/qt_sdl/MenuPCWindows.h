/*
    Duotone: the PC page's windows (GPL-3.0, same as melonDS; what a window is: MenuPCWindow.h).

    About the picked Pokemon (the island's card opens Details and Release too, Pocket piece 4b):
      DetailsWindow   the full summary (every affix and its words);
      ReleaseWindow   "Release X? It won't come back." (a question: its held item goes to the Bag);
      MarksWindow     the six markings, toggled, then OK;
      ItemWindow      what it holds: Take, or Give one from the Bag (a list that scrolls);
      SwapItemWindow  the game refused a Give because it holds one (WhyPcHolding): swap them?

    The middle's own:
      OptionsWindow   the game's boxes: Jump / Rename / Wallpaper, as tabs;
      SortWindow      the store's: the order each Place is shown in, and its pages to jump to;
      SearchWindow    the filters (MenuPCFilters.h); over the store's results page, "Show them".

    They act only through the view (PcView, MenuPCWindow.h). The ids each window answers to are
    the ones the page has always used (the control port's taps and the tests name them): 1 the
    bottom row's close / back / done, 2 its other button.
*/
#ifndef MENUPCWINDOWS_H
#define MENUPCWINDOWS_H

#include <QJsonObject>
#include <QRectF>
#include <QString>
#include <utility>
#include <vector>

#include "AffixLines.h"
#include "AffixRead.h"
#include "MenuPCFilters.h"
#include "MenuPCGame.h"
#include "MenuPCGrid.h"
#include "MenuPCWindow.h"
#include "MenuScroll.h"
#include "UiScroll.h"

namespace PcPage
{
// Rename's keyboard, row by row (its keys' ids: 300 + row * 10 + key)
inline const QString KeyRows[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM .'"};
// a box's name, at most (the game's)
inline constexpr int BoxNameMax = 8;
// Search's name, at most
inline constexpr int SearchTextMax = 12;

class DetailsWindow : public PcWindow
{
public:
    using PcWindow::PcWindow;
    bool aboutPicked() const override { return true; }
    Size size() const override;                                          // (more than four affixes: the whole page's)
    void paint(WinPaint& w) override;
    void look(PcLook::View& v, const LookAt& at) override;
    void hit(int id) override;
    bool hold(QPointF at) override { return asked.press(at, AffixLines::NowMs()); }   // an affix: its numbers
    void letGo(bool lost) override { asked.release(lost, AffixLines::NowMs()); }
    void opened() override { asked.reset(); }
    void placed(const std::vector<QRectF>& affixes, const QRectF& all);  // where the new look drew them
    QJsonObject affixes() const;                                         // (the page's state)

private:
    mutable AffixRead::Kept lines;
    AffixLines::Asked asked;
    u32 about = 0;                    // the Pokemon it was last painted for (its PID): another one starts plain
    QRectF room;                      // what its affixes have to stay in, as painted last
};

class ReleaseWindow : public PcWindow
{
public:
    using PcWindow::PcWindow;
    Size size() const override { return Size::Question; }
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void look(PcLook::View& v, const LookAt& at) override;
    void hit(int id) override;
};

class MarksWindow : public PcWindow
{
public:
    using PcWindow::PcWindow;
    void open(int marks) { draft = marks; }
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void look(PcLook::View& v, const LookAt& at) override;
    void hit(int id) override;

private:
    int draft = 0;   // the markings as toggled so far
};

class ItemWindow : public PcWindow
{
public:
    // `bag`: the Bag's items a Pokemon can hold (item, count), as the page read them
    ItemWindow(PcView& view, const std::vector<std::pair<int, int>>& bag) : PcWindow(view), bag(bag) {}
    void open() { scroll.reset(); more.opened(); }
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void look(PcLook::View& v, const LookAt& at) override;
    void hit(int id) override;
    ShownList list(int focus) override;
    void placed(const QRectF& list) { listRect = list; }   // where the new look drew the list
    // the Give list's scroll (the control port's "scroller")
    const MenuScroll& scrolled() const { return scroll; }
    UiScroll& sign() { return more; }
    const UiScroll& sign() const { return more; }

private:
    const std::vector<std::pair<int, int>>& bag;
    MenuScroll scroll;   // the Give list (rows; MenuScroll.h)
    UiScroll more;       // its sign, in the new look on a phone
    QRectF listRect;
    int cols = 6;        // the items in a row as painted last (5 on a phone; the new look: 2)
};

class SwapItemWindow : public PcWindow
{
public:
    using PcWindow::PcWindow;
    // the item the game refused to give (WhyPcHolding: the picked Pokemon holds one)
    void open(int given) { item = given; }
    Size size() const override { return Size::Question; }
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void look(PcLook::View& v, const LookAt& at) override;
    void hit(int id) override;

private:
    int item = 0;
};

class OptionsWindow : public PcWindow
{
public:
    enum Tab : int { TabJump = 0, TabRename, TabWallpaper };
    OptionsWindow(PcView& view, const PcGame& game, GameBoxGrid& boxes, const PcFilters& filters)
        : PcWindow(view), game(game), boxes(boxes), filters(filters) {}
    // opened: on Jump (`jump`: the pill), else on the tab last shown; the focus to start on
    int open(bool jump);
    void setTab(int t);
    // the box shown's new name, sent (the control port's "rename")
    void rename(const QString& name);
    void paint(WinPaint& w) override;
    void look(PcLook::View& v, const LookAt& at) override;
    void hit(int id) override;
    bool typing() const override { return tab == TabRename; }
    bool type(QChar ch) override;
    QString typed() const override { return nameDraft; }
    void backspace() override { nameDraft.chop(1); }
    void enter() override { saveName(); }

private:
    void saveName();
    const PcGame& game;
    GameBoxGrid& boxes;   // (the box shown: Jump's ring, Rename's and Wallpaper's box)
    const PcFilters& filters;
    int tab = TabJump;
    QString nameDraft;
    bool lower = false;   // the keyboard's letters in lower case
};

class SortWindow : public PcWindow
{
public:
    SortWindow(PcView& view, const StoreGrid& store) : PcWindow(view), store(store) {}
    int open() const { return 500 + int(store.order()); }   // the focus to start on: the order now
    void paint(WinPaint& w) override;
    void hit(int id) override;

private:
    const StoreGrid& store;
};

class SearchWindow : public PcWindow
{
public:
    // (over the results page its Done is "Show them": the new list, from its top)
    SearchWindow(PcView& view, PcFilters& filters) : PcWindow(view), filters(filters) {}
    void paint(WinPaint& w) override;
    void look(PcLook::View& v, const LookAt& at) override;
    void hit(int id) override;
    bool typing() const override { return true; }
    bool type(QChar ch) override;
    QString typed() const override { return filters.text; }
    void backspace() override { filters.text.chop(1); }
    void enter() override { hit(1); }

private:
    PcFilters& filters;
};
}  // namespace PcPage

#endif
