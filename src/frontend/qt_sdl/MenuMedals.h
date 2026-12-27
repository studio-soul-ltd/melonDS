/*
    Duotone: the Medal Box in the Duotone look (GPL-3.0, same as melonDS). Screen 93 on the menu
    framework (MenuScreens.h, docs/MENUS.md "The gadgets"), from mock-up B (build/mockups/B/
    medal-box.html): the 255 medals of Mr. Medal's rally by kind, each as the save has it, the
    chosen one's name, how it is earned (or its hint), the date and its status, and the rank.
    Read only: medals are earned by playing and handed out by Mr. Medal in a Pokemon Center.

    The save (block 68, found by the game's side: src/code/menu/gadget_screens.h; ARM9 0x200F8F4-
    0x200FB58): 255 medals x 4 bytes: u16 date (bits 0-6 the year after 2000, 7-10 the month,
    11-15 the day), u16 +2: bits 0-2 the state, bit 3 "new". States: 0 nothing; 1 Mr. Medal has its
    HINT for you; 2 its Hint Medal is in the box (date = received); 3 EARNED, waiting at Mr. Medal
    (the date stays that of its Hint Medal, if it had one); 4 in the box (date = obtained).
    +0x3FC the favourite (0xFF none), +0x3FD the rank (0 Trainee .. 4 Legend; the next at 50 / 100
    / 150 / 200 medals: ARM9 0x200FA90), +0x3FE the box has been given.
    The game counts (ARM9 0x200FAC8): "Medals Collected" = state 4; "Hint Medals" = state 2, and
    state 3 with a date.

    Text from the ROM the emulator runs, read in place (as MenuBag's): system text 83 the names
    (line 255 "Hint Medal"), 80 what each is for, 81 the hints, 84 the ranks. The kinds are the
    text's own order: Special 0-6, Adventure 7-104, Battle 105-160, Entertainment 161-235,
    Challenge 236-254 (each kind ends with the medal for collecting all of it: 104, 160, 235, 254).

    The game's data (the mailbox's +0x40 block): +0 part (1), +4 GameData, +8 the player's info,
    +0xC the medal block. Commands: 90 Back, 93 Game (the game's own Medal Box).

    Its files: MenuMedals.cpp (reading, input, the control port) and MenuMedalsPaint.cpp (today's
    layout and painting). This header is theirs alone.
*/
#ifndef MENUMEDALS_H
#define MENUMEDALS_H

#include <array>
#include <utility>
#include <vector>

#include "MenuGadgets.h"
#include "MenuScroll.h"
#include "PanelStyle.h"

namespace MedalScreen
{
using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace MenuGadgets;

const int MedalCount = 255;
enum Kind { Special = 0, Adventure, Battle, Entertainment, Challenge, KindCount };
int kindOf(int medal);

enum State { None = 0, HintWaiting = 1, HintMedal = 2, Earned = 3, Collected = 4 };
struct Medal { int state = 0; bool fresh = false; int year = 0, month = 0, day = 0; bool dated() const { return year || month || day; } };

class MenuMedals : public Menu
{
public:
    bool read(const MenuReader& r) override;
    void tick(MenuHost& host) override { if (changed) { changed = false; host.redraw(); } }
    void opened() override { padShown = false; message.clear(); }
    void pad(MenuHost& host, const MenuPad& pd) override;
    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override;

    // the grid follows the finger (MenuScroll: docs/MENUS.md "Scrolling")
    void press(MenuHost& host, QPointF at) override { if (sc.press(at, keptGrid, keptBar)) host.redraw(); }
    void drag(MenuHost& host, QPointF, QPointF to) override { if (sc.drag(to)) host.redraw(); }
    void wheel(MenuHost& host, int steps) override { sc.wheel(steps); host.redraw(); }
    bool animating() override { return sc.moving(); }
    void lift(MenuHost& host, QPointF from, QPointF to) override;
    void lost(MenuHost& host) override { sc.letGo(); host.redraw(); }
    bool key(MenuHost& host, int qtKey, const QString&) override;
    void refused(int why) override { message = QString("The game didn't take that (reason %1).").arg(why); }

    QJsonObject state() const override;
    // menu_act: {"act": "tab", "to": 0-5}, {"act": "mine", "on": bool}, {"act": "focus", "to": n},
    // {"act": "press", "item": "game" | "close"}
    QString act(MenuHost& host, const QJsonObject& a) override;

private:
    void loadRom(const u8* r, u32 len);
    static QString line(const std::vector<QString>& v, int i) { return i >= 0 && i < int(v.size()) ? v[i] : QString(); }
    void counts(int& collected, int& hints, int& waiting) const;
    // in the box as the game shows it: collected, a Hint Medal (also one already earned)
    static bool inBox(const Medal& m) { return m.state == Collected || m.state == HintMedal || (m.state == Earned && m.dated()); }
    std::vector<int> shownList() const;
    void setTab(int to) { tab = to; focus = 0; sc.reset(); }
    void follow(const Canvas& c, int n) { sc.show(std::clamp(focus, 0, std::max(0, n - 1)) / columns(c)); }   // (the view moves only when the focus would leave it)
    QString hint(int collected, int waiting) const;

    // today's look (MenuMedalsPaint.cpp)
    void paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep);
    void drawMedal(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int medal, const Medal& m);
    QRectF cardRect(const Canvas& c) const;
    std::vector<QRectF> tabRects(const Canvas& c) const;
    QRectF gridRect(const Canvas& c) const;
    int columns(const Canvas& c) const;
    qreal cellSize(const Canvas& c) const;
    int visibleRows(const Canvas& c) const;
    std::vector<QRectF> pageRects(const Canvas& c) const;
    // 0 the game's Medal Box, 1 mine / all
    std::vector<QRectF> buttonRects(const Canvas& c) const;

    const u8* rom = nullptr;
    std::vector<QString> names, descriptions, hintsText, ranks;
    std::array<Medal, MedalCount> medals{};
    std::array<u8, MedalCount * 4 + 4> last{};
    int favourite = 0xFF, rank = 0, tab = 0, focus = 0;
    bool given = false, mine = false, padShown = false, changed = true;
    QString message;
    Canvas lastCanvas = MakeCanvas(1024, 576, false);
    std::vector<std::pair<int, QRectF>> keptCells;
    QRectF keptGrid, keptBar;
    MenuScroll sc;   // the grid's scroll (rows)
    std::vector<QRectF> keptTabs, keptPages, keptButtons;
    QRectF keptClose;
};
}  // namespace MedalScreen

#endif
