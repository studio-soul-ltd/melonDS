/*
    Duotone: the PC's windows, the unit test (MenuPCWindowStack.h; Duotone docs/MENUS.md "The PC"), with a pretend window:
    no page, no game.
      - in the new look a window that has just opened takes no second click, by a finger, the mouse or A: only a press that
        began when it had stood for a moment (UiFreshGuard.h). Its way back (BACK, CANCEL, NO), B and Esc count at once;
      - a window that opens under a finger that is down doesn't take that press;
      - in today's look every press counts.

        cmake --build <build> --target duotone-pcwindows-tests && <build>/duotone-pcwindows-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>
#include <vector>

#include "MenuGadgets.h"
#include "MenuPCWindowStack.h"

// What the stack draws with and moves its focus by: nothing here is drawn, and the focus is put where it is needed
void MenuStyle::Panel(QPainter&, const Canvas&, const QRectF&, const Theme&) {}
int MenuGadgets::Navigate(const std::vector<QRectF>&, int from, int, int) { return from; }

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what.c_str());
}

using Hand = PcPage::WindowStack::Hand;
constexpr int Yes = 2, Item = 107, Back = PcPage::PcWindow::WayBack;

struct Window : PcPage::PcWindow
{
    explicit Window(PcPage::PcView& v) : PcWindow(v) {}
    void paint(PcPage::WinPaint&) override {}
    void hit(int id) override { did.push_back(id); }
    std::vector<int> did;
};

// The view behind the windows: they only keep it, and these tests ask nothing of it
PcPage::PcView& nobody()
{
    alignas(std::max_align_t) static char none[1];
    return reinterpret_cast<PcPage::PcView&>(none);
}

struct Page
{
    Page() { stack.setGuarded(true); }
    void click(int id, qint64 stood) { stack.standFor(stood); stack.pressed(Hand::Pointer); stack.tap(id); }
    void a(int focus, qint64 stood)
    {
        MenuPad pad;
        pad.a = true;
        bool shown = true;
        stack.standFor(stood);
        stack.pressed(Hand::Button);
        stack.setFocus(focus);
        stack.pad(pad, shown, {});
    }
    Window one{nobody()}, other{nobody()};
    PcPage::WindowStack stack;
};
}

int main()
{
    constexpr int Most = UiFreshGuard::StandsMs;
    using Did = std::vector<int>;
    {
        Page p;
        p.stack.open(p.one, Back);
        p.click(Yes, 0);
        p.click(Item, Most - 1);
        p.a(Yes, 0);
        check(p.one.did.empty(), "a second click, or A, on a window that has just opened does nothing");
        p.stack.pressed(Hand::Pointer);
        p.stack.standFor(Most);
        p.stack.tap(Yes);
        check(p.one.did.empty(), "... nor does a press that began then, however long it is held");
        p.click(Yes, Most);
        p.a(Item, Most);
        check(p.one.did == Did{Yes, Item}, "a press that began later counts");
    }
    {
        Page p;
        p.stack.open(p.one, Back);
        p.stack.standFor(0);
        p.stack.pressed(Hand::Pointer);
        p.a(Item, Most);
        p.stack.tap(Yes);
        check(p.one.did == Did{Item}, "a finger that came too soon and rests there doesn't count because A was pressed later");
    }
    {
        Page p;
        p.stack.open(p.one, Back);
        p.click(Back, 0);
        p.a(Back, 0);
        check(p.one.did == Did{Back, Back}, "the way back counts at once");
        MenuPad pad;
        pad.b = true;
        bool shown = true;
        p.stack.pad(pad, shown, {});
        check(!p.stack.any(), "B too");
        p.stack.open(p.one, Back);
        p.stack.key(Qt::Key_Escape, {});
        check(!p.stack.any(), "Esc too");
    }
    {
        Page p;
        p.stack.open(p.one, Back);
        p.click(Item, Most);
        p.stack.pressed(Hand::Pointer);
        p.stack.open(p.other, Yes, true);   // (the question comes while the finger is down)
        p.stack.tap(Yes);
        check(p.other.did.empty(), "a question that opens under a finger isn't answered by it");
        p.a(Yes, 0);
        check(p.other.did.empty(), "... nor by A, though it opens on YES");
        p.click(Yes, Most);
        check(p.other.did == Did{Yes}, "... and it is by a press that begins later");
    }
    {
        Page p;
        p.stack.setGuarded(false);
        p.stack.open(p.one, Back);
        p.click(Yes, 0);
        check(p.one.did == Did{Yes}, "today's look: every press counts");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
