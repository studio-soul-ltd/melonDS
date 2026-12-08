/*
    Duotone: the round button and its menu (GPL-3.0, same as melonDS).
    docs/MENUS.md ("The fold", "App screens in the shell"), docs/EMULATOR_UI.md.

    A round button with three lines, in the Duotone look. On the map a PC has none (the feature
    menu lives in the X menu's Duotone row, "The fold"); a phone keeps it as a shortcut to the X
    menu. In battle it opens its own small menu: Debug report, Save battle log, Capture frames
    (in a test battle also End test battle). On a PC the menu is a column of rows by the button;
    on a phone (PhoneLayout(), 2026-11-28: the PC's column ran off a phone's screen) a centred
    card (PhoneCard) of big tiles with a Close button, the on-screen controls hidden meanwhile.
    A phone touch is decided when lifted (a tap acts, a drag scrolls the tiles when they don't
    fit, a flick rolls on); the controller walks the tiles (D-pad, A picks, B closes).

    An App screen (Refactor 6, branch 4): its own file and state on the App screen interface,
    owned by the App shell (BattlePanel). What stays the shell's: what an item does (activate(),
    the shell's menuActivate: the dev room, a report, ...), where the button goes (the button's
    tap: the X menu on the map, the shell decides), "Report saved" by the button (ReportNote,
    painted between the button and the open menu: paintButton / paintOpen), and the facts it
    shows (Situation: in battle, a test battle; Place: the labels, the battle panel's top).
    Interface gaps: like the Settings page it takes the shell's raw button edges (buttons()), a
    touch as the shell's pointer gives it (press / dragTo / release), and its hit rects are
    public (Hits) for the shell's test pictures.

    Threads: buttons() on the emulator thread, the rest on the GUI thread, all with the shell's
    mutex held.
*/
#ifndef ROUNDMENU_H
#define ROUNDMENU_H

#include <chrono>
#include <functional>

#include <QRect>

#include "MenuScreens.h"
#include "TestBattles.h"
#include "types.h"

class RoundMenu : public Menu
{
public:
    // the items, in order (MenuBattleLog, Engine 11: the last engine battles saved on their own:
    // battle-N.json, `make replay`)
    static constexpr int Items = 10, DevRoomItem = 5, TestItem = 6, ReportItem = 7, LogItem = 8, CaptureItem = 9;

    // what an item does (the shell's; it closes the menu)
    std::function<void(int item)> activate;
    // which items show: in battle only the last ones, in a test battle End test battle too
    struct Situation { bool inBattle = false, testBattle = false; };
    std::function<Situation()> situation;

    bool isOpen() const { return open; }
    // opens / closes it (opening resets the phone page's scroll and cursor)
    void setOpen(bool o);
    // closed without a reset (the shell's other screens taking over)
    void close() { open = false; }

    // what the labels say and where the button goes
    struct Place
    {
        bool inCoop = false;          // "Co-op room"
        bool inDevRoom = false;       // "Leave dev room"
        qreal battleRegionTop = -1;   // upright battle: where the battle panel starts (else -1)
    };
    // The button (painter set up by the shell: antialiased, saved): placed by the window and the
    // battle, drawn when it shows (in battle, or on a phone); returns its size. The item rects
    // are cleared (paintOpen sets them again).
    int paintButton(QPainter& p, int winW, int winH, const Place& at);
    QRect button() const { return buttonRect; }
    // the open menu, after "Report saved": a phone's card or the PC's rows (shown = the button
    // shows; else its rect is cleared first)
    void paintOpen(QPainter& p, int winW, int winH, bool shown);

    // Emulator thread: the DS buttons' presses this frame (active high); a phone's open menu
    // takes every button (true: the game gets none)
    bool buttons(melonDS::u32 pressed);
    // an open menu's touch (window pixels; the button's own tap is the shell's): a phone's is
    // decided when lifted, a PC row acts now, elsewhere closes it. true = taken (open)
    bool press(int x, int y);
    bool pressed() const { return touch.on; }
    void dragTo(int y);
    void release(int x, int y);   // x < 0: the touch was lost
    void wheelBy(int steps);

    // where it was painted (the shell keeps the window's across a test's picture)
    struct Hits { QRect button, items[Items], card, body, close; };
    Hits hits() const;
    void setHits(const Hits& h);
    void clearButton();   // (set again when the button is painted)

    // a phone page's roll: keep redrawing
    bool animating() override { return open && flingV != 0; }
    melonDS::u32 version() const { return ver; }

    bool read(const MenuReader&) override { return open; }
    void pad(MenuHost&, const MenuPad&) override {}   // (buttons(): the raw edges)
    // (not used: the shell paints the button and the open menu apart, paintButton / paintOpen,
    // with its other layers between them)
    void paint(QPainter&, const MenuStyle::Canvas&, MenuHost&, bool) override {}
    void lift(MenuHost&, QPointF, QPointF) override {}
    // control port state.feature_menu (the shell adds its pages' facts): open, button, close,
    // card, cursor, scroll, max_scroll, items
    QJsonObject state() const override;
    QString act(MenuHost& host, const QJsonObject& args) override;

private:
    melonDS::u32 ver = 0;
    bool open = false;
    Place place;
    bool atTop = false;                  // the PC's rows hang below the button (it's at the top)
    QRect buttonRect, itemRects[Items];
    Situation now() const;
    int first() const;                   // the first item shown (in battle only the last ones)
    int item(int k) const;               // the k-th item shown (-1 past the end; IRON_RELEASE hides dev items)
    int count() const;                   // how many are shown
    static bool devItem(int i);          // a developer's item (hidden in the player build)
    void pick(int i);                    // activate(i)
    // the phone page (paintPhone): its card, tiles and Close; the item the controller is on,
    // tiles across (the D-pad's grid), the scroll when the tiles don't fit
    void paintPhone(QPainter& p, int winW, int winH);
    void tap(int x, int y);              // a phone page tap, lifted
    void stepFling();
    int cursor = 0;
    int cols = 3;
    QRect card, body, closeRect;
    TestBattles::TestPress touch;        // a touch on the phone page (as the test list's)
    qreal scroll = 0, maxScroll = 0, flingV = 0, pitch = 1;
    std::chrono::steady_clock::time_point flingAt;
};

#endif
