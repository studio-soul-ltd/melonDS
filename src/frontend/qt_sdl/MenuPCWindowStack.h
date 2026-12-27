/*
    Duotone: the windows over a PC view, one at a time (GPL-3.0, same as melonDS; what a window is:
    MenuPCWindow.h). The PC page holds one, and the island's view (Pocket piece 4b) one, so both
    open the same windows the same way:

      open / close   a window over the view, or over the one open (`over`: a results row's
                     windows, the filters over the results page); closing goes back to the one
                     under it with the pad's focus where it was (kept on a button that is there:
                     PcWindow::keepFocus, review S1 / S2 of 4a-2);
      tick           a window about the picked Pokemon closes once it has gone;
      paint          the dim over the view, the dialog (a question's smaller, centred), the window;
      input          a tap on one of its rects, a tap outside the dialog (closes), the pad (its
                     focus walks the window's rects: MenuGadgets::Navigate), keys (Escape closes;
                     typing), the wheel and a drag (the window's list).

    The view keeps its own hit ids: a window's rects (`rects`, its own ids) are added to the
    view's list by the view, under its own offset.
*/
#ifndef MENUPCWINDOWSTACK_H
#define MENUPCWINDOWSTACK_H

#include <QPointF>
#include <QRectF>
#include <QString>

#include "MenuPCWindow.h"
#include "MenuScreens.h"
#include "UiFreshGuard.h"

namespace PcPage
{
class WindowStack
{
public:
    PcWindow* top() const { return open_; }
    bool any() const { return open_ != nullptr; }
    int focus() const { return focus_; }
    void setFocus(int f) { focus_ = f; }

    // `w` with the pad's focus on `focusOn`, over nothing (closing it goes back to the view) or
    // `over` the one open
    void open(PcWindow& w, int focusOn, bool over = false);
    void close();
    void closeToFresh();   // and the one under it shown from its top (PcWindow::fresh)
    void closeAll();

    // once a tick: `pickedThere` = the picked Pokemon is still there
    void tick(bool pickedThere);
    // over the view's `page` (dimmed), in `dialog` (the full one; a question's is centred in it);
    // `padShown`: the pad's focus is drawn
    void paint(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& page, const QRectF& dialog, bool keep,
               bool padShown, bool pickedThere);
    // the open window's tappable rects as painted last (its ids)
    const WinRects& rects() const { return rects_; }
    // the area dimmed and the full dialog, as painted last (the page's state: tests)
    QRectF shownPage() const { return page_; }
    QRectF shownDialog() const { return dialog_; }
    // the open window's list that scrolls, if it has one
    ShownList list() { return open_ ? open_->list(focus_) : ShownList{}; }

    // a touch on the open window (PcWindow::hold): true while it holds a part of it
    bool hold(QPointF at) { holding_ = open_ && open_->hold(at); return holding_; }
    bool letGo(bool lost) { const bool was = holding_; holding_ = false; if (was && open_) open_->letGo(lost); return was; }

    // a tap on one of the window's ids, if it takes it
    using Hand = UiFreshGuard::Hand;
    void tap(int id, Hand by = Hand::Pointer) { if (takes(id, by)) open_->hit(id); }
    // guarded (the new look, where a window may open under the finger): a press that began before the window had stood
    // for a moment does nothing in it, but for the way back (UiFreshGuard.h)
    bool takes(int id, Hand by) const { return open_ && (!guarded_ || id == PcWindow::WayBack || fresh_.counts(by)); }
    void setGuarded(bool on) { guarded_ = on; }
    void pressed(Hand by) { fresh_.pressed(by); }   // a finger, the mouse or A goes down, on whatever
    void standFor(qint64 ms) { fresh_.standFor(ms); }   // (tests)
    // a tap that met none of its rects: outside the dialog closes it
    void tapOutside(QPointF at) { if (open_ && !dialog_.contains(at)) close(); }
    // the pad: true when the stack took it (a window is open); `places`: the window's ids where they were
    // painted last (rects(), or the new look's)
    bool pad(const MenuPad& pd, bool& padShown, const WinRects& places);
    // a key: true when taken (Escape closes; the open window's typing)
    bool key(int qtKey, const QString& text);
    bool typing() const { return open_ && open_->typing(); }
    // the wheel: true when the open window has a list (it scrolls)
    bool wheel(int notches);

private:
    PcWindow* open_ = nullptr;
    PcWindow* under_ = nullptr;   // the one it was opened over
    int focus_ = 1, underFocus_ = 1;
    bool holding_ = false;
    UiFreshGuard fresh_;
    bool guarded_ = false;
    WinRects rects_;
    QRectF dialog_;               // the full dialog's rect as painted last (a tap outside it closes)
    QRectF page_;                 // the area dimmed under it, as painted last
};
}  // namespace PcPage

#endif
