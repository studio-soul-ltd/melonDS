/*
    Duotone: a window over a PC view (GPL-3.0, same as melonDS). The PC page (MenuPC.cpp) shows one
    window at a time over the page, or over the results page (its rows' windows, the filters); the
    island's view (Pocket piece 4b) shows the same windows over the island. A window:

      paint    draws its inside (the view draws the dim, the dialog and its frame: Size), its
               buttons through WinPaint (the view's own pad focus and hit list: a button that
               can't be used gets no hit, so it can't be tapped or reached with the pad);
      hit      what a tap / A on one of its ids does (its ids are its own: 1 is the bottom row's
               "close" button in every window);
      list     a list that scrolls, if it has one (the view's drag, wheel and pad go to it);
      text     the text the keyboard types into, if any (Search's name, a box's new name).

    It acts on the game through what the view under it offers (PcView): the Pokemon it is about,
    a command on it, a line to say, closing itself.
*/
#ifndef MENUPCWINDOW_H
#define MENUPCWINDOW_H

#include <QPainter>
#include <QRectF>
#include <QString>
#include <functional>
#include <utility>
#include <vector>

#include "MenuGadgets.h"
#include "MenuPCGame.h"
#include "MenuScreens.h"
#include "MenuScroll.h"

namespace PcPage
{
// How a window is painted: inside the dialog, with the view's focus and hit list
struct WinPaint
{
    QPainter& p;
    const MenuStyle::Canvas& c;
    const MenuStyle::Theme& t;
    QRectF in;                                       // the window's inside
    qreal buttonH;                                   // the bottom row's height
    bool keep;                                       // a live paint (its rects are the taps')
    std::function<bool(int)> focused;                // the pad's focus is on this id
    std::function<void(int, const QRectF&)> hit;     // record a tappable rect

    // a button: drawn, and tappable when it can be used
    void button(const QRectF& r, int id, const QString& label, bool enabled = true, bool primary = false, const QColor& fill = QColor())
    {
        MenuGadgets::Button(p, c, r, t, label, enabled, focused(id), primary, c.phone ? 16 : 14, fill);
        if (keep && enabled) hit(id, r);
    }
    // the bottom row, right-aligned (id, words); `primary` drawn as the main one
    void bottom(const std::vector<std::pair<int, QString>>& bs, int primary)
    {
        const qreal bw = c.u(c.phone ? 150 : 130);
        qreal x = in.right() - bs.size() * bw - (bs.size() - 1) * c.u(10);
        for (const auto& [id, label] : bs) { button(QRectF(x, in.bottom() - buttonH, bw, buttonH), id, label, true, id == primary); x += bw + c.u(10); }
    }
    // a tappable rect drawn by the window itself (a tile, a key)
    void tappable(int id, const QRectF& r) { if (keep) hit(id, r); }
};

// What a window may ask of the view under it
class PcView
{
public:
    virtual ~PcView() = default;
    // the Pokemon the window is about (the one picked; its key: MenuPCStore.h), nullptr: none (gone)
    virtual const Mon* picked() const = 0;
    virtual int pickedKey() const = 0;
    // a command on it (PcGrid::sendOn); `done` is the line once the game has carried it out
    virtual void command(melonDS::u16 cmd, u32 a1, u32 a2, const QString& done) = 0;
    // a line for when the game's next change comes back, and a line said now
    virtual void setDoneLine(const QString& line) = 0;
    virtual void say(const QString& message) = 0;
    // the window closes: back to the one under it, else the view
    virtual void closeWindow() = 0;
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
    // the dialog: the full one, or a question's (smaller, centred)
    enum class Size { Full, Question };

    explicit PcWindow(PcView& view) : view(view) {}
    virtual ~PcWindow() = default;
    virtual Size size() const { return Size::Full; }
    // about the picked Pokemon: not drawn, and closed, once it has gone
    virtual bool aboutPicked() const { return false; }
    virtual void paint(WinPaint& w) = 0;
    virtual void hit(int id) = 0;
    // a scrolling list (`focus`: the pad's focus id)
    virtual ShownList list(int focus) { (void)focus; return {}; }
    // the text typed into (nullptr: none), at most `max` characters; Enter
    virtual QString* text(int& max) { (void)max; return nullptr; }
    virtual void enter() {}

protected:
    PcView& view;
};
}  // namespace PcPage

#endif
