/*
    Duotone: the round button and its menu (GPL-3.0, same as melonDS).
    docs/MENUS.md ("The fold", "App screens in the shell"), docs/EMULATOR_UI.md.

    A round button with three lines, in the Duotone look. On the map a PC has none (the feature
    menu lives in the X menu's Duotone row, "The fold"); a phone keeps it as a shortcut to the X
    menu only while the on-screen X isn't there (a controller in use, the controls hidden): else
    that X takes its place and its look (xInstead, 2026-12-22). In battle it opens its own
    small menu: Debug report, Save battle log, Capture frames (in a test battle also
    End test battle). On a PC the menu is a column of rows by the button; on a phone
    (PhoneLayout(), 2026-11-28: the PC's column ran off a phone's screen) a centred card
    (PhoneCard) of big tiles with a Close button, the on-screen controls hidden meanwhile.
    A phone touch is decided when lifted (a tap acts, a drag scrolls the tiles when they don't
    fit, a flick rolls on); the controller walks the tiles (D-pad, A picks, B closes).

    An App screen (AppScreen.h; Refactor 6b step 6, entry 15 of the shell's list, AppShell::screens),
    owned by the App shell, which walks it with the rest of the list. What stays the shell's: what an item does (activate(), the shell's menuActivate:
    the dev room, a report, ...), what the button's tap does on the map (openX: the X menu), and
    the facts it shows (the shell's GameFacts through AppShellHost::game(): in battle, the scene,
    the season card, training, co-op on, a dev room), and the battle panel's top upright
    (BattlePanel::panelTop). "Report saved" (ReportNote, entry 14) is drawn just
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
#include "UiLook.h"
#include "UiPage.h"
#include "types.h"

class BattlePanel;

class RoundMenu : public AppScreen
{
public:
    RoundMenu(AppShellHost& host, const TestBattles& tests, const BattlePanel& battle)
        : host(host), tests(tests), battle(battle) {}
    const char* name() const override { return "round_menu"; }
    // the items, in order (MenuBattleLog, Engine 11: the last engine battles saved on their own:
    // battle-N.json, `make replay`)
    static constexpr int Items = 10, DevRoomItem = 5, TestItem = 6, ReportItem = 7, LogItem = 8, CaptureItem = 9;

    // what an item does (the shell's; it closes the menu)
    std::function<void(int item)> activate;
    // the button's tap on the map (a phone: a shortcut to the X menu; the shell's openXMenu)
    std::function<void()> openX;

    bool isOpen() const { return open; }
    // opens / closes it (opening resets the phone page's scroll and cursor)
    void setOpen(bool o);
    // closed without a reset (the shell's other screens taking over)
    void close() { open = false; }

    // Where this picture has it, before or after it is painted; density: PanelStyle::DeviceScale of the painter
    QRect button(const AppView& v, qreal density) const;
    // The new look's page the button is drawn on, and its grid
    static UiRoom room(QSizeF window, bool phone);
    static PixelCanvas grid(QSizeF window, bool phone, qreal density);
    // A sideways battle's button, in window units, in whichever look is on: the square one (RoundMenuLook::InBattle) or
    // today's round one. Whatever keeps clear of it asks here
    static QRectF battleButton(QSizeF window, bool phone, qreal density);
    int buttonSize() const { return buttonD; }    // today's round one's diameter as last laid out ("Report saved"'s size)

    // --- the App screen interface (AppScreen.h) ---
    // in a battle with its menu, and on the map but not under the season card or stat training
    // (the shell's GameFacts; on a map without the button it is still laid out: "Report saved"
    // sits by its place)
    bool visible() const override;
    // the button itself is drawn and takes taps: in battle; on a phone's map unless xInstead()
    bool buttonShown() const;
    // on a phone's map the on-screen X is up: it opens the X menu, so it stands in for the button
    // (TouchControls draws it in the button's colours)
    bool xInstead() const;
    // placed by the window and the battle (the button's rect: "Report saved" sits by it)
    void layout(const AppView& v) override;
    // the button when it shows (buttonShown), then the open menu: a phone's card or
    // the PC's rows (when the button doesn't show its rect is cleared first)
    void paint(QPainter& p, const AppView& v) override;
    void saveHits() override { savedHits = hits(); }
    void restoreHits() override { setHits(savedHits); }
    // Emulator thread: a phone's open menu takes every button (true: the game gets none)
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool wantsPoint(QPoint at) const override { return open || nameAt(at) == "round.button"; }
    bool hidesControls(const AppView& v) const override { return open && v.phone; }   // the phone card's tiles reach over them
    // the button: in battle opens / closes its menu, on the map openX(); an open menu's touch: a
    // phone's is decided when lifted, a PC row acts now, elsewhere closes it. true = taken
    bool press(QPoint at) override;
    bool pressed() const { return touch.on; }
    void drag(QPoint at) override;                // a phone page's tiles scrolled
    void release(QPoint at, bool lost) override;  // (at is (-1, -1) when lost)
    bool wheel(int steps) override;               // a phone's open page scrolled: true = taken

    void beginPaint(const AppView& v) override;   // the button forgotten (set again as it lays out)

    // a phone page's roll: keep redrawing
    bool animating() override { return open && flingV != 0; }
    melonDS::u32 version() const override { return ver; }

    // control port state.feature_menu (the shell adds its pages' facts): open, button, close,
    // card, cursor, scroll, max_scroll, items
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    // where it was painted (saveHits / restoreHits: the window's kept across a test's picture)
    struct Hits { QRect button, items[Items], card, body, close; };
    Hits hits() const;
    void setHits(const Hits& h);
    AppShellHost& host;
    const TestBattles& tests;            // (a test battle: End test battle among the items)
    const BattlePanel& battle;           // (upright in battle: the button sits above its panel)
    melonDS::u32 ver = 0;
    bool open = false;
    int buttonD = 0;                     // the button's diameter (layout())
    Hits savedHits;
    // What can be tapped has a name, the same in both looks: "round.button", "round.close", "round.card" (the open
    // menu, beside its rows), "round.save" and the like. The new look asks its targets for it, today's its rects
    QString nameAt(QPoint at) const;
    void tap(const QString& name);       // what it does; none: a tap beside the menu closes it
    // the new look (RoundMenuLook.h), sideways only: an upright window keeps today's
    UiLook::Sideways sideways{UiLook::Screen::RoundMenu};
    void paintLook(QPainter& p, const AppView& v, const RomArt& art);
    bool topLeft() const;                // a sideways window's button, in both looks (layout, paintLook): in battle, or a box is along the foot
    bool newPainted() const { return !targets.rect("round.button").isEmpty(); }
    UiTargets targets;                   // as last painted; empty with today's look
    // today's look (RoundMenuPaint.cpp): the button itself (layout() placed it), the open menu
    void paintButton(QPainter& p);
    void paintOpen(QPainter& p, int winW, int winH);
    bool atTop = false;                  // the PC's rows hang below the button (it's at the top)
    QRect buttonRect, itemRects[Items];
    bool testBattle() const;             // in a test battle (its menu has End test battle)
    int first() const;                   // the first item shown (in battle only the last ones)
    int item(int k) const;               // the k-th item shown (-1 past the end; IRON_RELEASE hides dev items)
    int count() const;                   // how many are shown
    static bool devItem(int i);          // a developer's item (hidden in the player build)
    void pick(int i);                    // activate(i)
    // the phone page (paintPhone): its card, tiles and Close; the item the controller is on,
    // tiles across (the D-pad's grid), the scroll when the tiles don't fit
    void paintPhone(QPainter& p, int winW, int winH);
    void stepFling();
    int cursor = 0;
    int cols = 3;
    QRect card, body, closeRect;
    TestBattles::TestPress touch;        // a touch on the phone page (as the test list's)
    qreal scroll = 0, maxScroll = 0, flingV = 0, pitch = 1;
    std::chrono::steady_clock::time_point flingAt;
};

#endif
