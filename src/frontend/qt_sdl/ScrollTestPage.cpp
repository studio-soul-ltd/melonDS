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
#include "PageScroll.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "UiScroll.h"

namespace
{
constexpr int Step = 92, Head = 136;

class ScrollTestPage : public Menu
{
public:
    bool read(const MenuReader&) override { look = UiLook::For(UiLook::Screen::XMenu, TouchControls::PhoneLayout()); return true; }
    void opened() override { more.opened(); list.reset(); whole.reset(); focus = 0; }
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
        if (!usesStick || !host.shell()) return false;
        const qint64 now = host.shell()->clock().nowMs();
        if (free ? whole.stick(y, now) : list.stick(y, now)) host.redraw();
        return true;
    }
    void lift(MenuHost&, QPointF, QPointF) override {}
    void wheel(MenuHost& host, int steps) override { if (free) whole.wheel(steps); else list.wheel(steps); host.redraw(); }
    bool animating() override { return moving(); }

    void paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool keep) override
    {
        if (!look || !host.shell()) return;
        UiPage page(p, c.room(UiPage::Low), *look, false, targets, keep);
        page.back(UiColours::Shade);
        const QRect window(34, 34, 1852, page.high() - 68), room(64, Head, 1792, window.y() + window.height() - 24 - Head);
        const int all = rows * Step;
        const QRect view(room.topLeft(), QSize(room.width(), free ? UiScroll::cut(page, room.height(), all, Step) : std::min(room.height() / Step * Step, all)));
        const int shown = view.height() / Step;
        list.layout(Step * page.unit(), shown, rows);
        list.step();
        if (keep)
        {
            whole.layout(page.unit(), all, view.height());
            whole.step(host.shell()->clock().nowMs());
        }
        const qreal down = free ? whole.at() : list.at() * Step;
        const UiScroll::Length length = free ? UiScroll::Length{qreal(all), qreal(view.height()), down} : UiScroll::Length{qreal(rows), qreal(shown), list.at()};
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
        return {{"sign", more.state()}, {"rows", rows}, {"focus", focus}, {"at", free ? whole.at() : list.at()}, {"push", push},
                {"words", QJsonArray{rowsAt.x(), rowsAt.y(), rowsAt.width(), rowsAt.height()}}, {"moving", moving()}};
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
    bool moving() const { return free ? whole.moving() : list.moving(); }

    const RomArt* look = nullptr;
    UiTargets targets;
    UiScroll more;
    MenuScroll list;    // the page's rows ...
    PageScroll whole;   // ... or all of it, freely
    int rows = 20, focus = 0;
    bool free = false, usesStick = true;
    float push = 0;
    QRectF rowsAt;
};
DUO_MENU_SCREEN(99, "scroll_test", ScrollTestPage);
}
