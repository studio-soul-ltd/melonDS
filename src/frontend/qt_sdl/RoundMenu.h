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

    An App screen (AppScreen.h; Refactor 6b step 6, entry 15 of the shell's list, AppShell::screens),
    owned by the App shell, which still asks it at today's places in its old chains (no order
    changes). What stays the shell's: what an item does (activate(), the shell's menuActivate:
    the dev room, a report, ...), what the button's tap does on the map (openX: the X menu), and
    the facts it shows (Situation: in battle, a test battle; place(): the labels, the battle
    panel's top, given before each paint). "Report saved" (ReportNote, entry 14) is drawn just
    behind it and placed by the button's rect (design F2): layout() places the button, paint()
    draws the button and then the open menu. Like the Settings page it takes the shell's raw
    button edges (AppButtons); a phone's touch is decided when lifted (press / drag / release).

    Threads: buttons() on the emulator thread, the rest on the GUI thread, all with the shell's
    mutex held.
*/
#ifndef ROUNDMENU_H
#define ROUNDMENU_H

#include <chrono>
#include <functional>

#include <QRect>

#include "AppScreen.h"
#include "TestBattles.h"
#include "types.h"

class RoundMenu : public AppScreen
{
public:
    explicit RoundMenu(AppShellHost& host) : host(host) {}
    const char* name() const override { return "round_menu"; }
    // the items, in order (MenuBattleLog, Engine 11: the last engine battles saved on their own:
    // battle-N.json, `make replay`)
    static constexpr int Items = 10, DevRoomItem = 5, TestItem = 6, ReportItem = 7, LogItem = 8, CaptureItem = 9;

    // what an item does (the shell's; it closes the menu)
    std::function<void(int item)> activate;
    // what the game and the other screens are doing (the shell's): which items show (in battle
    // only the last ones, in a test battle End test battle too) and where it shows (visible())
    struct Situation
    {
        bool inBattle = false, testBattle = false;
        GameScene scene = GameScene::Other;   // (GameFacts::scene)
        bool seasonCard = false;              // the season card is up (the button isn't drawn over it)
        bool training = false;                // stat training is open
    };
    std::function<Situation()> situation;
    // the button's tap on the map (a phone: a shortcut to the X menu; the shell's openXMenu)
    std::function<void()> openX;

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
    // what the labels say and where the button goes: the shell, before it asks for a paint
    void place(const Place& at) { placeNow = at; }
    QRect button() const { return buttonRect; }   // (empty when it isn't shown: a PC's map)
    int buttonSize() const { return buttonD; }    // its diameter as last laid out ("Report saved"'s size)

    // --- the App screen interface (AppScreen.h) ---
    // in a battle with its menu, and on the map but under the season card or stat training (on a
    // PC's map it has no button but is still laid out: "Report saved" sits by its place)
    bool visible() const override;
    // placed by the window and the battle (the button's rect: "Report saved" sits by it)
    void layout(const AppView& v) override;
    // the button when it shows (in battle, or on a phone), then the open menu: a phone's card or
    // the PC's rows (when the button doesn't show its rect is cleared first)
    void paint(QPainter& p, const AppView& v) override;
    void saveHits() override { savedHits = hits(); }
    void restoreHits() override { setHits(savedHits); }
    // Emulator thread: a phone's open menu takes every button (true: the game gets none)
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool wantsPoint(QPoint at) const override { return buttonRect.contains(at) || open; }
    bool hidesControls(const AppView& v) const override { return open && v.phone; }   // the phone card's tiles reach over them
    // the button: in battle opens / closes its menu, on the map openX(); an open menu's touch: a
    // phone's is decided when lifted, a PC row acts now, elsewhere closes it. true = taken
    bool press(QPoint at) override;
    bool pressed() const { return touch.on; }
    void drag(QPoint at) override;                // a phone page's tiles scrolled
    void release(QPoint at, bool lost) override;  // (at is (-1, -1) when lost)
    bool wheel(int steps) override;               // a phone's open page scrolled: true = taken

    // where it was painted (the shell keeps the window's across a test's picture)
    struct Hits { QRect button, items[Items], card, body, close; };
    Hits hits() const;
    void setHits(const Hits& h);
    void clearButton();   // (set again when the button is laid out)

    // a phone page's roll: keep redrawing
    bool animating() override { return open && flingV != 0; }
    melonDS::u32 version() const override { return ver; }

    // control port state.feature_menu (the shell adds its pages' facts): open, button, close,
    // card, cursor, scroll, max_scroll, items
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    AppShellHost& host;
    melonDS::u32 ver = 0;
    bool open = false;
    Place placeNow;
    int buttonD = 0;                     // the button's diameter (layout())
    Hits savedHits;
    void paintButton(QPainter& p);       // the button itself (layout() placed it)
    void paintOpen(QPainter& p, int winW, int winH, bool shown);
    bool padButtons(melonDS::u32 pressed);   // presses this frame (active high); true = all taken
    bool pressOpen(int x, int y);        // an open menu's touch
    void dragTo(int y);
    void releaseTouch(int x, int y);     // x < 0: the touch was lost
    void wheelBy(int steps);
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
