/*
    Duotone: the windows over a PC view (GPL-3.0, same as melonDS): MenuPCWindowStack.h.
*/
#include "MenuPCWindowStack.h"

#include <algorithm>

#include "MenuGadgets.h"

using namespace MenuStyle;

namespace PcPage
{
void WindowStack::open(PcWindow& w, int focusOn, bool over)
{
    under_ = over ? open_ : nullptr;
    underFocus_ = over ? focus_ : 1;
    open_ = &w;
    focus_ = focusOn;
    fresh_.opened();
    w.opened();
}

void WindowStack::close()
{
    open_ = under_;
    focus_ = open_ ? open_->keepFocus(underFocus_) : underFocus_;
    under_ = nullptr;
    underFocus_ = 1;
}

void WindowStack::closeToFresh()
{
    close();
    if (open_) open_->fresh();
}

void WindowStack::closeAll()
{
    open_ = under_ = nullptr;
    underFocus_ = 1;
}

void WindowStack::tick(bool pickedThere)
{
    if (open_ && open_->aboutPicked() && !pickedThere) close();   // (its Pokemon has gone: released, moved off the page)
    if (open_) focus_ = open_->keepFocus(focus_);                  // (a row gone since)
}

void WindowStack::paint(QPainter& p, const Canvas& c, const Theme& t, const QRectF& page, const QRectF& dialog, bool keep, bool padShown,
                        bool pickedThere)
{
    if (keep) { rects_.clear(); dialog_ = dialog; page_ = page; }
    if (!open_ || (open_->aboutPicked() && !pickedThere)) return;   // (its Pokemon has gone: tick closes it)
    p.fillRect(page, QColor(6, 8, 12, 150));
    QRectF d = dialog;
    if (open_->size() == PcWindow::Size::Question)
        d = QRectF(dialog.center().x() - c.u(220), dialog.center().y() - c.u(100), c.u(440), c.u(200));
    else if (open_->size() == PcWindow::Size::Page)
    {
        const qreal edge = c.u(c.phone ? 8 : 20);   // (a phone's words have a smallest size: they need the height)
        d = page.adjusted(c.u(40), edge, -c.u(40), -edge);
    }
    Panel(p, c, d, t);
    const qreal pad = c.u(20);
    WinPaint wp{p, c, t, d.adjusted(pad, pad, -pad, -pad), c.u(c.phone ? 50 : 40), keep, under_ != nullptr, padShown ? focus_ : -1, rects_};
    open_->paint(wp);
}

bool WindowStack::pad(const MenuPad& pd, bool& padShown, const WinRects& places)
{
    if (!open_) return false;
    if (pd.dx || pd.dy)
    {
        if (!padShown) padShown = true;
        else if (!places.empty())
        {
            std::vector<QRectF> rs;
            for (const auto& [id, r] : places) rs.push_back(r);
            const auto at = std::find_if(places.begin(), places.end(), [this](const auto& h) { return h.first == focus_; });
            const int from = at == places.end() ? 0 : int(at - places.begin());
            focus_ = places[MenuGadgets::Navigate(rs, from, pd.dx, pd.dy)].first;
        }
        if (const ShownList l = list(); l.scroll && l.row >= 0) l.scroll->show(l.row);   // (a half-shown row comes into view)
    }
    if (pd.a) { padShown = true; tap(focus_, Hand::Button); }
    if (pd.b) close();
    return true;
}

bool WindowStack::key(int qtKey, const QString& text)
{
    if (!open_) return false;
    if (qtKey == Qt::Key_Escape) { close(); return true; }
    if (!open_->typing()) return false;
    if (qtKey == Qt::Key_Backspace) { open_->backspace(); return true; }
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { open_->enter(); return true; }
    return text.size() == 1 && text[0].isPrint() && open_->type(text[0]);
}

bool WindowStack::wheel(int notches)
{
    const ShownList l = list();
    if (l.scroll) l.scroll->wheel(notches);
    return l.scroll != nullptr;
}
}  // namespace PcPage
