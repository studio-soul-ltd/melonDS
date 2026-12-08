/*
    Duotone: Test battles, the developers' sprite checklist (GPL-3.0, same as melonDS).
    docs/EMULATOR_BATTLE_UI.md (Test battles), docs/MENUS.md "App screens in the shell".

    A wild battle against each Gen 6 Pokemon with sprites of ours (650-721) and each form ("F"
    lines of battle_data.tsv), ticked off and sent to the bottom once battled both ways (Fight:
    its front; As mine: it as our lead, its back), with problem chips per side; ticks in
    <ROM dir>/test_battles.txt. The list (feature menu / Settings -> More, or the B key) has two
    views (Battle, Problems); in a test battle a small panel (sideways: top left; upright: a
    drawer behind a notch on the battle panel's top edge) ticks problems and ends the battle.
    Test battles run at full speed until the battle's menu is ready, and "End test battle" runs
    from it at full speed (turbo()). Not in a player build (IRON_RELEASE: reopen() does nothing).

    Two App screens (AppScreen.h; Refactor 6b step 6) on one object: the list (TestBattles, entry
    17 of the shell's list, AppShell::screens: every tap and DS button its own while open) and
    the in-battle panel (TestQuickBar below, entry 13: drawn and tapped behind the round menu).
    Owned by the App shell, which still asks them at today's places in its old chains (no order
    changes). What stays the shell's: the wild battle itself (wild(): the co-op session's test
    wild), the round button's menu (started(): it closes), the drive through "End test battle"'s
    menus and messages (ending(): the shell's requests and A taps), and the facts of the frame
    (Frame, update()). Like the Settings page it takes the shell's raw button edges (AppButtons),
    and a touch on the list is decided when lifted (press / drag / release).

    Threads: update() / buttons() on the emulator thread, paint() / the touches / state() on the
    GUI thread, all with the shell's mutex held.
*/
#ifndef TESTBATTLES_H
#define TESTBATTLES_H

#include <chrono>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <QElapsedTimer>
#include <QPoint>
#include <QRect>

#include "AppScreen.h"
#include "types.h"

namespace melonDS { class NDS; }

class TestBattles : public AppScreen
{
public:
    explicit TestBattles(AppShellHost& host) : host(host) {}
    const char* name() const override { return "tests"; }
    static constexpr int TestProblems = 8;
    // a touch on the list, decided when lifted (a tap acts, a drag scrolls); the shell's phone
    // menu keeps its touches the same way
    struct TestPress
    {
        bool on = false, dragged = false, stoppedFling = false, bar = false;   // bar: on the slider
        std::chrono::steady_clock::time_point at;                            // when it went down (a hold: >= 450 ms)
        QPoint start;
        qreal startScroll = 0;
        std::vector<std::pair<std::chrono::steady_clock::time_point, qreal>> samples;   // the finger's recent y
    };
    // the wild battle (species | form << 11; mine: it as our lead, the shell's co-op session)
    std::function<void(melonDS::u16 packed, bool mine)> wild;
    // a test battle was started from the list (the shell closes its round-button menu)
    std::function<void()> started;

    // the ROM folder: test_battles.txt there, the list read
    void load(const std::string& romDir) override;
    bool isOpen() const { return testOpen; }
    void close() { testOpen = false; }
    // the list opened (again): read afresh, where it was left (a player build: nothing)
    void reopen();
    void setView(int view) { testView = view ? 1 : 0; }   // 0 Battle, 1 Problems
    bool fighting() const { return testFighting != 0; }
    // "End test battle" (the shell checked it's in one): the shell drives it while ending()
    void end() { testEnding = true; }
    bool ending() const { return testEnding; }
    // full speed: a test battle starting or being ended
    bool turbo() const { return testTurbo || testEnding; }
    // the control port's test_wild with list / mine: as the list's Fight / As mine (fast start too)
    void startFromList(melonDS::u16 packed, bool mine);

    // Emulator thread, every frame: what the shell knows of it
    struct Foe { bool valid = false; int species = 0, hp = 0; };
    struct Frame
    {
        bool field = false, inBattle = false;
        bool menuReady = false;   // the battle's action menu is up (the first Pokemon's)
        Foe foes[3];              // the foes' slots (left, right, centre)
        bool mayReopen = false;   // nothing of the shell's is up (the list may come back)
        int instance = 0;         // (debug events)
    };
    void update(melonDS::NDS* nds, const Frame& f);

    // --- the list as an App screen (AppScreen.h) ---
    bool visible() const override { return testOpen; }
    bool takesEveryTap() const override { return true; }   // (while open: visible())
    bool hidesControls(const AppView&) const override { return true; }   // played by touch: drag, tap, Close
    bool wantsTurbo() const override { return turbo(); }   // a test battle starting or ending (list open or not)
    // Emulator thread: every DS button is the list's while it's open
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    // the list's touches (window pixels), decided when lifted: a tap acts, a drag scrolls
    bool press(QPoint at) override;               // always taken while open
    void drag(QPoint at) override;
    void release(QPoint at, bool lost) override;  // (at is (-1, -1) when lost)
    bool wheel(int steps) override;               // true = taken (while open)
    // the list over the whole window (a phone: less the camera cutout)
    void paint(QPainter& p, const AppView& v) override;

    bool pressed() const { return testPress.on; }
    // in a test battle: a touch on its panel (the drawer's knob, a problem chip, End test)
    // true = taken; endNow = End test was tapped (the shell ends the battle)
    bool quickTouch(int x, int y, bool& endNow);
    bool quickHit(int x, int y) const;
    // the in-battle panel (the shell's battle screen, its safe area): sideways at the top left,
    // upright (regionTop > 0: where the battle panel starts) a drawer behind a notch
    void paintQuick(QPainter& p, const QRectF& safe, bool inBattle, bool subMenu, qreal regionTop);
    // where the in-battle panel's parts were painted (the shell keeps the window's across a test's picture)
    struct Hits { QRect chips[TestProblems], end, knob; };
    Hits hits() const;
    void setHits(const Hits& h);
    void clearHits() { setHits(Hits()); }
    // the list rolls or the drawer slides: keep redrawing
    bool animating() override { return (testOpen && testFlingV != 0) || testDrawerMoving; }
    melonDS::u32 version() const override { return ver; }

    // control port state.tests: open, view, cursor, col, rows, fighting, form, mine, turbo, ending, chooser
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    AppShellHost& host;
    // the list's own input (the interface's calls above wrap these)
    void padButtons(melonDS::u32 pressed);   // the DS buttons' presses this frame (active high)
    void pressList(int x, int y);
    void dragTo(int y);
    void releaseList(int x, int y);   // x < 0: the touch was lost
    void wheelBy(int steps);
    melonDS::u32 ver = 0;
    static const char* const TestProblemNames[TestProblems];   // shown
    static const char* const TestProblemWords[TestProblems];   // in test_battles.txt
    bool testOpen = false;
    int testCursor = 0;
    QRect testClose;
    // problem chips per row (tap or Left/Right + A toggles; column 0 = fight), saved as words
    int testCol = 0;
    // the rows painted last (GUI thread): where each one's fight button and chips are, for taps;
    // the list scrolls in pixels (drag, wheel; the D-pad keeps its row in view)
    struct TestRowRects { int index = -1; QRect name, mine; QRect chips[2 * TestProblems]; };   // chips: front, then back
    std::vector<TestRowRects> testDrawn;
    QRect testBody;                 // the list's area (rows are clipped to it)
    qreal testScroll = 0, testMaxScroll = 0, testPitch = 1;
    int testShownCursor = -1;       // the cursor last scrolled into view
    TestPress testPress;
    qreal testFlingV = 0;                                   // a flick's roll, scroll pixels a second
    std::chrono::steady_clock::time_point testFlingAt;
    void stepTestFling();
    QRect testBar;                  // the slider's track (right of the rows)
    qreal testThumbH = 1;
    void testScrollToBar(int y);
    void testTap(int x, int y, bool held = false);
    // one button per Pokemon (user, 2026-11-26): a press starts the test it still needs (Fight
    // first, then As mine), a hold fights it again; with both done a press asks which (testChoose)
    void testAct(int index, bool held);
    int testChoose = -1;            // the Pokemon the "which test?" chooser is open for (-1: none)
    int testChooseSel = 0;          // its highlighted button: 0 Fight, 1 As mine
    QRect testChooseFight, testChooseMine, testChooseBox;
    int testView = 0;               // 0 Battle (Fight, As mine), 1 Problems (the chips)
    // the last test (the header's Again button) and the list coming back after a test battle
    int testLastSpecies = -1, testLastForm = 0;
    bool testLastMine = false;
    bool testFightingMine = false;   // the test battle on now is "As mine" (its back is on the screen)
    QRect testAgain;
    int testReopenIn = 0;
    QRect testTabs[2];
    // in a test battle: the problem chips and End test at the top left (paintQuick)
    QRect testQuickChips[TestProblems], testQuickEnd;
    // upright: the problems panel is a drawer from the top edge, opened / closed by its knob
    bool testDrawerOpen = false, testDrawerMoving = false;
    QElapsedTimer testDrawerClock;
    QRect testDrawerKnob;
    void paintTestNotch(QPainter& p, const QRectF& full, qreal regionTop);   // upright test battles: the problems notch
    // a Pokemon or one of its forms (form > 0: test_battles.txt says "<species>/<form>"); still =
    // which sides are still pictures with idle motion ("P" lines of battle_data.tsv: 1 front, 2
    // back, 3 both). front / back: its Fight test (front sprite) / As mine test (back sprite) has
    // been battled; done = both (only then is it ticked off and sent to the bottom; one = cyan)
    struct TestMon { int species = 0; int form = 0; bool done = false, front = false, back = false; unsigned problems = 0; std::string label; int still = 0; };
    std::vector<TestMon> testMons;
    int testFightingForm = 0;
    std::string testFile;
    int testFighting = 0;                // species of the test battle asked for (0 none)
    bool testSeenBattle = false, testWon = false;
    void loadTestMons();
    void sortTestMons();
    void saveTestMons();
    // mine: the tested Pokemon is our lead (its back sprite) against a wild Caterpie
    void startTestBattle(int i, bool mine = false);
    // test battles go fast: from the request until the battle's menu is ready (testTurbo), and
    // while "End test battle" runs from it and presses through the messages (testEnding), the
    // emulator runs flat out with the sound off (turbo(), read by EmuThread every frame)
    bool testTurbo = false, testEnding = false;
    int testTurboFrames = 0;
    // "As mine": the request waits for the next frame on the map (our real lead is copied from
    // RAM first: the game writes the battle's party back over ours, so it's put back afterwards)
    melonDS::u16 testMineReq = 0;
    bool testLeadSaved = false;
    int testLeadRestoreIn = 0;
    melonDS::u8 testLead[220] = {};
    melonDS::u32 testPartyCount = 0, testPartyPids[6] = {};   // to recognise our party's copies
    void paintTestBattles(QPainter& p, int winW, int winH);
};

// The in-battle panel of a test battle (problem chips, End test; upright a drawer behind a notch):
// draw and tap only, entry 13 of the shell's list. It shows in a test battle's battle (the
// shell's GameFacts, read under its lock); the shell tells it the battle panel's place before it
// is painted (place()) and ends the battle when End test is tapped (endBattle).
class TestQuickBar : public AppScreen
{
public:
    TestQuickBar(AppShellHost& host, TestBattles& list, const GameFacts& game, std::function<void()> endBattle)
        : host(host), list(list), game(game), endBattle(std::move(endBattle)) {}
    const char* name() const override { return "test_quick_bar"; }
    // the battle panel's sub-menu is up (the panel hides) / where it starts upright (else -1)
    void place(bool subMenu, qreal regionTop) { placeSubMenu = subMenu; placeRegionTop = regionTop; }

    bool visible() const override { return list.fighting() && game.inBattle; }   // (paintQuick hides it at the rest)
    AppArea area() const override { return AppArea::Full; }
    void paint(QPainter& p, const AppView& v) override { list.paintQuick(p, v.area, v.game.inBattle, placeSubMenu, placeRegionTop); }
    void saveHits() override { saved = list.hits(); }       // (the list's rects too: one Hits for both)
    void restoreHits() override { list.setHits(saved); }
    bool wantsPoint(QPoint at) const override { return list.quickHit(at.x(), at.y()); }
    // a chip toggles, the knob slides the drawer, End test ends the battle: true = taken
    bool press(QPoint at) override;

private:
    AppShellHost& host;
    TestBattles& list;
    const GameFacts& game;   // (the shell's: inBattle)
    std::function<void()> endBattle;
    bool placeSubMenu = false;
    qreal placeRegionTop = -1;
    TestBattles::Hits saved;
};

#endif
