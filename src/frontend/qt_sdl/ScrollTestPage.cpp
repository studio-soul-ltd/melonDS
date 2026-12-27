/*
    Duotone: a page for the tests, not for players (GPL-3.0, same as melonDS): the sign that a page scrolls
    (UiScroll.h) and the stick that scrolls it (Menu::scrollStick), before a page of the game has them. Not in the
    player build. Duotone tools/debug/ui_scroll.py opens it: menu_act {"act": "scroll_page"}, then on it
    {"act": "set", "rows": n, "free": bool, "uses_stick": bool}.
*/
#include <algorithm>
#include <memory>
#include <optional>

#include "AppScreen.h"
#include "MenuScreens.h"
#include "MenuScroll.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "UiScroll.h"

namespace
{
constexpr int Step = 92, Head = 136;
constexpr qreal StickSpeed = 1400;   // grid pixels a second, the stick all the way

class ScrollTestPage : public Menu
{
public:
    bool read(const MenuReader&) override { look = UiLook::For(UiLook::Screen::XMenu, TouchControls::PhoneLayout()); return true; }
    void opened() override { more.opened(); list.reset(); at = 0; focus = 0; }
    void pad(MenuHost& host, const MenuPad& pd) override
    {
        if (pd.b) return host.close();
        if (!pd.dy) return;
        focus = std::clamp(focus + pd.dy, 0, rows - 1);
        list.show(focus);
        host.redraw();
    }
    bool scrollStick(MenuHost& host, float y) override
    {
        push = y;
        const qint64 now = host.shell() ? host.shell()->clock().nowMs() : 0;
        const qreal went = y * StickSpeed * std::clamp<qint64>(now - stickAt, 0, 100) / 1000;
        stickAt = now;
        if (!usesStick) return false;
        if (const qreal to = std::clamp(at + went, 0.0, most); free && to != at) { at = to; host.redraw(); }
        return true;
    }
    void lift(MenuHost&, QPointF, QPointF) override {}
    void wheel(MenuHost& host, int steps) override { list.wheel(steps); host.redraw(); }
    bool animating() override { return list.moving(); }

    void paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool keep) override
    {
        if (!look || !host.shell()) return;
        UiPage page(p, c.phone ? c.safe : c.window, *look, false, targets, keep, c.phone ? UiPage::Low : PixelCanvas::High);
        page.back(UiColours::Shade);
        const QRect window(34, 34, 1852, page.high() - 68), room(64, Head, 1792, window.y() + window.height() - 24 - Head);
        const int all = rows * Step;
        const QRect view(room.topLeft(), QSize(room.width(), free ? UiScroll::cut(room.height(), all, Step) : std::min(room.height() / Step * Step, all)));
        const int shown = view.height() / Step;
        list.layout(Step * page.unit(), shown, rows);
        list.step();
        if (keep) most = std::max(0, all - view.height());
        const qreal down = free ? std::min(at, most) : list.top() * Step + list.offsetPx() / page.unit();
        const UiScroll::Length length = free ? UiScroll::Length{qreal(all), qreal(view.height()), down} : UiScroll::Length{qreal(rows), qreal(shown), down / Step};
        const QRect words = UiScroll::beside(page, view, length);

        page.piece(window, PictureKey("test.window"), [&](UiPainter& ui) { ui.window(window, UiGround::Charcoal()); });
        p.save();
        p.setClipRect(page.toWindow(words), Qt::IntersectClip);
        for (int i = int(down) / Step; i < rows && i * Step < down + view.height(); i++)
        {
            const QRect row(words.x(), words.y(), words.width(), Step - 8);
            page.piece(row, PictureKey("test.row") << i << (i == focus), [&](UiPainter& ui) {
                ui.tile(row, i == focus ? UiState::Picked : UiState::Plain);
                ui.text(row.adjusted(40, 0, -24, 0), QString("Row %1").arg(i + 1), UiInks::White);
                ui.text(row.adjusted(40, 0, -24, 0), "end of the row", UiInks::White, UiType::Body, UiPainter::Right);
            }, UiPage::Middle, QPointF(0, i * Step - down));
        }
        p.restore();
        page.touch("test.rows", words);
        more.paint(page, view, length, host.shell()->clock().nowMs(), keep);
        if (keep) rowsAt = page.toWindow(words);
    }

    QJsonObject state() const override
    {
        return {{"sign", more.state()}, {"rows", rows}, {"focus", focus}, {"at", free ? at : list.top()}, {"most", most}, {"push", push},
                {"words", QJsonArray{rowsAt.x(), rowsAt.y(), rowsAt.width(), rowsAt.height()}}, {"moving", list.moving()}};
    }
    QString act(MenuHost& host, const QJsonObject& a) override
    {
        if (a["act"].toString() != "set") return "set is all this page does";
        rows = std::clamp(a["rows"].toInt(rows), 1, 200);
        free = a["free"].toBool(free);
        usesStick = a["uses_stick"].toBool(usesStick);
        opened();
        host.redraw();
        return {};
    }

private:
    const RomArt* look = nullptr;
    UiTargets targets;
    UiScroll more;
    MenuScroll list;
    int rows = 20, focus = 0;
    bool free = false, usesStick = true;
    float push = 0;
    qreal at = 0, most = 0;      // (free) grid pixels
    qint64 stickAt = 0;
    QRectF rowsAt;
};
DUO_MENU_SCREEN(99, "scroll_test", ScrollTestPage);
}
