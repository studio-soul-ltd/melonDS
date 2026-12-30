/*
    Duotone: the red "!" in battles (GPL-3.0, same as melonDS). Duotone docs/EMULATOR_BATTLE_UI.md "The bug button".

    It stands under the round menu button and opens the small menu of the X menu's Debug corner (BugCorner.h,
    BugCornerLook.h): send a bug report, save a debug report, save the battle's log. The new look only
    (UiLook::Screen::Battle); an upright window and today's look have none.

    With its words ("FOUND AN ISSUE?") until the first Gym badge, then only the "!". Before the badge the menu has a
    checkbox that turns the words off (the app's own setting, Duotone.BattleReportWords). Where the words would come near
    the foes' HP boxes only the "!" is drawn.

    It shows while the battle's own screen has its corner free (BattlePanel::cornerFree) and the round menu is closed.
    An open menu takes every tap and button; the battle goes on behind it, so it never holds a partner up. When
    something comes over the battle's screen meanwhile (which Pokemon comes in next, the Bag, the battle's end), the menu
    closes, and for a moment every tap, button and key is still taken here: it was meant for the menu, not for what
    has just come up (Guard).

    Controller: Select opens it; in it the D-pad moves, A picks, B or Select closes. Select never reaches the game while
    the button shows. In a dungeon run Select is the run card's (RunCard.h), so there the button is only tapped. Keys:
    in the open menu 1-4 pick a row, Backspace or Esc closes.

    A tap counts when it is lifted. Threads: frame() and buttons() on the emulator thread, the rest on the GUI
    thread, all with the shell's mutex held.
*/
#ifndef BATTLEBUGBUTTON_H
#define BATTLEBUGBUTTON_H

#include <chrono>
#include <functional>
#include <optional>

#include "AppScreen.h"
#include "BugCorner.h"
#include "MenuPad.h"
#include "UiPage.h"

class BattlePanel;
class RoundMenu;
class RunCard;

class BattleBugButton : public AppScreen
{
public:
    BattleBugButton(AppShellHost& host, const BattlePanel& battle, const RoundMenu& roundMenu, const RunCard& run)
        : host(host), battle(battle), roundMenu(roundMenu), run(run) {}
    const char* name() const override { return "battle_bug"; }

    std::function<void(bool on)> keepWords;   // the checkbox was ticked or cleared: the shell saves it
    void setWords(bool on);                   // ... as it was saved
    void setBadges(std::optional<int> n);     // the save's Gym badges, read on the map; none: not known
    void close();                             // a battle starts or ends

    void frame(const AppFrame& f) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    melonDS::u32 keepsButtons() const override { return ownsSelect() ? DsButton::Select : 0; }
    melonDS::u32 eatsButtons() const override { return DsButton::All; }

    bool visible() const override { return up() || guarding(); }
    bool takesEveryTap() const override { return corner.isOpen() || guarding(); }
    bool privateToPlayer() const override { return true; }
    melonDS::u32 version() const override { return ver; }

    void beginPaint(const AppView& v) override;
    void paint(QPainter& p, const AppView& v) override;
    bool wantsPoint(QPoint at) const override;
    bool press(QPoint at) override;
    void drag(QPoint at) override { targets.drag(at); }
    void release(QPoint at, bool lost) override;
    bool key(int qtKey, const QString& text) override;
    bool numberKey(int digit) override;

    // control port: state.battle_bug {up, words, words_setting, badges (-1: not known), guard, and BugCorner::state's}; act
    // {"open": true | false}, {"pick": "send" | "save" | "log" | "words"}, in a developer build {"badges": n}
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    using Clock = std::chrono::steady_clock;   // real time, as every finger's
    static constexpr std::chrono::milliseconds Guard{500};

    bool up() const;                           // the button shows
    bool guarding() const { return Clock::now() < guardEnds; }
    bool ownsSelect() const;
    bool fullAllowed() const { return badges == 0; }   // before the first badge (not known: only the "!")
    void rowsNow();                            // the checkbox, while there is something to turn off
    void did(const BugCorner::Did& what);
    // Where it stands: how far the X menu's place (BugCornerLook::Button) is moved
    QPointF place(const UiPage& page, const AppView& v, qreal density) const;

    AppShellHost& host;
    const BattlePanel& battle;
    const RoundMenu& roundMenu;
    const RunCard& run;
    BugCorner corner;
    MenuPadRepeat repeat;
    UiTargets targets;
    std::optional<QPoint> downAt;              // the touch that went down here
    int badges = -1;
    bool wordsOn = true;
    bool wordsShown = false, upWas = false;    // as last painted in the window; as last seen by frame()
    Clock::time_point guardEnds{};
    melonDS::u32 ver = 0;
};

#endif
