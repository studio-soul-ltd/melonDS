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

    The ids each window answers to are the ones the page has always used (the control port's taps
    and the tests name them): 1 the bottom row's close / back / done, 2 its other button.
*/
#ifndef MENUPCWINDOWS_H
#define MENUPCWINDOWS_H

#include <QRectF>
#include <QString>
#include <functional>
#include <utility>
#include <vector>

#include "MenuPCFilters.h"
#include "MenuPCGame.h"
#include "MenuPCGrid.h"
#include "MenuPCSteps.h"
#include "MenuPCWindow.h"
#include "MenuScroll.h"

namespace PcPage
{
class DetailsWindow : public PcWindow
{
public:
    using PcWindow::PcWindow;
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void hit(int id) override;
};

class ReleaseWindow : public PcWindow
{
public:
    using PcWindow::PcWindow;
    Size size() const override { return Size::Question; }
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void hit(int id) override;
};

class MarksWindow : public PcWindow
{
public:
    using PcWindow::PcWindow;
    void open(int marks) { draft = marks; }
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void hit(int id) override;

private:
    int draft = 0;   // the markings as toggled so far
};

class ItemWindow : public PcWindow
{
public:
    // `bag`: the Bag's items a Pokemon can hold (item, count), as the page read them
    ItemWindow(PcView& view, const std::vector<std::pair<int, int>>& bag) : PcWindow(view), bag(bag) {}
    void open() { scroll.reset(); }
    int given() const { return item; }   // the item last given (SwapItemWindow's question)
    void setGiven(int i) { item = i; }   // (a Give sent by the control port)
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void hit(int id) override;
    ShownList list(int focus) override;
    // the Give list's scroll (the control port's "scroller")
    const MenuScroll& scrolled() const { return scroll; }

private:
    int cols() const { return phone ? 5 : 6; }
    const std::vector<std::pair<int, int>>& bag;
    MenuScroll scroll;   // the Give list (rows; MenuScroll.h)
    QRectF listRect;
    bool phone = false;  // the last paint's (the columns)
    int item = 0;
};

class SwapItemWindow : public PcWindow
{
public:
    SwapItemWindow(PcView& view, const ItemWindow& items) : PcWindow(view), items(items) {}
    Size size() const override { return Size::Question; }
    bool aboutPicked() const override { return true; }
    void paint(WinPaint& w) override;
    void hit(int id) override;

private:
    const ItemWindow& items;
};

class OptionsWindow : public PcWindow
{
public:
    enum Tab : int { TabJump = 0, TabRename, TabWallpaper };
    OptionsWindow(PcView& view, PcGame& game, GameBoxGrid& boxes, PcSteps& steps, const PcFilters& filters, std::function<void(int)> goTo)
        : PcWindow(view), game(game), boxes(boxes), steps(steps), filters(filters), goTo(std::move(goTo)) {}
    // opened: on Jump (`jump`: the pill), else on the tab last shown; the focus to start on
    int open(bool jump);
    void setTab(int t);
    // a box's new name, sent (the control port's "rename")
    void rename(int box, const QString& name);
    void paint(WinPaint& w) override;
    void hit(int id) override;
    QString* text(int& max) override;
    void enter() override { saveName(); }

private:
    void saveName();
    PcGame& game;
    GameBoxGrid& boxes;
    PcSteps& steps;
    const PcFilters& filters;
    std::function<void(int)> goTo;
    int tab = TabJump;
    QString nameDraft;
    bool lower = false;   // the keyboard's letters in lower case
};

class SortWindow : public PcWindow
{
public:
    SortWindow(PcView& view, const StoreGrid& store, PcSteps& steps, std::function<void(int)> goTo)
        : PcWindow(view), store(store), steps(steps), goTo(std::move(goTo)) {}
    int open() const { return 500 + int(store.order()); }   // the focus to start on: the order now
    void paint(WinPaint& w) override;
    void hit(int id) override;

private:
    const StoreGrid& store;
    PcSteps& steps;
    std::function<void(int)> goTo;
};

class SearchWindow : public PcWindow
{
public:
    // `grid`: the middle shown (its title and what the filters find); `overResults`: opened from
    // the results page ("Show them"); `done`: the window's Done / Show them
    SearchWindow(PcView& view, PcFilters& filters, std::function<const PcGrid&()> grid, std::function<bool()> overResults,
                 std::function<void()> done)
        : PcWindow(view), filters(filters), grid(std::move(grid)), overResults(std::move(overResults)), done(std::move(done)) {}
    void paint(WinPaint& w) override;
    void hit(int id) override;
    QString* text(int& max) override { max = 12; return &filters.text; }
    void enter() override { hit(1); }

private:
    PcFilters& filters;
    std::function<const PcGrid&()> grid;
    std::function<bool()> overResults;
    std::function<void()> done;
};
}  // namespace PcPage

#endif
