/*
    Duotone: the lists' scrolling (MenuScroll.h; Duotone docs/MENUS.md "Scrolling"): a wheel step or a finger on the
    bar just after the focus asked for a row (show()) isn't pulled back to that row by the next paint; and which rows count as in view while the list
    still glides.

        cmake --build <build> --target duotone-menuscroll-tests && <build>/duotone-menuscroll-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <string>

#include <QThread>

#include "MenuScroll.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    printf("FAIL: %s\n", what.c_str());
}

constexpr int Shown = 5, Rows = 50;

void paint(MenuScroll& s)
{
    s.layout(20, Shown, Rows);
    s.step();
}

// painted until it rests (five seconds at most)
void rest(MenuScroll& s)
{
    for (int i = 0; i < 1000; i++)
    {
        paint(s);
        if (!s.moving()) return;
        QThread::msleep(5);
    }
    check(false, "the list comes to rest");
}

void isAt(const MenuScroll& s, int row, const std::string& what)
{
    const double pos = s.json()["pos"].toDouble();
    check(std::abs(pos - row) < 0.01, what + ": at row " + std::to_string(pos) + ", not " + std::to_string(row));
}

// opened and painted once: from now on it eases
MenuScroll opened()
{
    MenuScroll s;
    paint(s);
    return s;
}
}

int main()
{
    {
        MenuScroll s = opened();
        s.show(30);
        rest(s);
        isAt(s, 30 - Shown + 1, "show() brings its row into view");
        s.wheel(-3);
        rest(s);
        isAt(s, 30 - Shown + 1 - 3, "the wheel, after a rest");
    }
    {
        MenuScroll s = opened();
        s.show(30);
        s.wheel(2);
        rest(s);
        isAt(s, 2, "the wheel right after show(): its own rows, not the focus's");
    }
    {
        MenuScroll s = opened();
        s.show(30);
        const QRectF list(0, 0, 100, 100), bar(100, 0, 10, 100);
        const QPointF top(105, 1);
        check(s.press(top, list, bar), "a finger on the bar is the list's");
        s.lift(top);
        rest(s);
        isAt(s, 0, "a finger on the bar right after show(): where it pointed");
    }
    {
        MenuScroll s = opened();
        s.show(Shown);   // one row below the view: it glides down one
        check(!s.visible(Shown) && s.staysVisible(Shown), "a row the list is on its way to stays, before the paint");
        paint(s);
        check(!s.visible(Shown) && s.staysVisible(Shown), "... and while it glides");
        check(s.nearestVisible(Shown) == Shown, "... so the focus stays on it");
        check(!s.staysVisible(0) && s.nearestVisible(0) == 1, "the row that leaves doesn't: the nearest is the first one left");
        rest(s);
        check(s.visible(Shown) && s.staysVisible(Shown), "at rest both say the same");
    }
    {
        MenuScroll s = opened();
        s.wheel(10);
        paint(s);
        check(!s.staysVisible(0) && s.nearestVisible(0) == 10, "the wheel turned: the nearest row where the list is going");
        s.show(s.nearestVisible(0));
        rest(s);
        isAt(s, 10, "... and showing that one doesn't pull the list back");
    }
    {
        // a phone's (UiScroll): felt over the arrows too, the handle 20 high in the groove between them
        const QRectF list(0, 0, 100, 200);
        const MenuScroll::Bar bar(QRectF(100, 0, 40, 200), QRectF(110, 30, 20, 140), 20);
        const auto held = [&](qreal y) { MenuScroll s = opened(); check(s.press(QPointF(120, y), list, bar), "a phone's bar is taken hold of over its arrows too"); return s; };
        isAt(held(4), 0, "over the upper arrow: the top");
        isAt(held(196), Rows - Shown, "over the lower arrow: the end");
        isAt(held(160), Rows - Shown, "the handle's middle as low as it goes: the end");
        MenuScroll s = held(40);
        isAt(s, 0, "... as high as it goes: the top");
        s.drag(QPointF(120, 40 + 120 / 3.0));
        isAt(s, (Rows - Shown) / 3, "a third of the handle's way: a third of the rows");
        check(!s.press(QPointF(145, 100), list, bar), "beside it: not the list's");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
