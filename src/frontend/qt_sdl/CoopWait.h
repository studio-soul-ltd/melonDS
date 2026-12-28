/*
    Duotone: "Waiting for <partner>..." over a shared battle's white opening (GPL-3.0, same as
    melonDS). docs/COOP.md "On the Host's battle engine" (the opening's wait), card 4jh754cm.

    A battle together or a VS battle fades in from full white on each game once the engine's
    set-up has reached it; until then the game shows the white screen and looks frozen (a VS
    battle's host waits there through the guest's whole intro, measured 14 s on the Mac). When
    the opening has lasted a second with our game waiting for the other's, this card says so: a
    small Duotone card in the middle of the game's top screen, a spinner and the line, gone the
    moment the battle's first frame is drawn. Later waits in the battle are the battle panel's
    message box's (BattlePanel::readShared, which asks opening() so the two never say it at once).

    An App screen (AppScreen.h; Refactor 6b), entry 7a of the shell's list (AppShell::screens):
    just in front of the BattlePanel, draw only. The shell feeds it twice a frame, on the
    emulator thread:
      - step(), WITHOUT the lock, before the battle's read chooses its message: the opening's
        phase. `phase` belongs to the emulator thread alone (nothing on the GUI thread reads
        it), so it needs no lock;
      - update(), with the shell's mutex held: whether the card is shown, its line, its timers.
    visible() / paint() / state() run on the GUI thread with the mutex held, like every App screen.
*/
#ifndef COOPWAIT_H
#define COOPWAIT_H

#include <QElapsedTimer>
#include <QString>

#include "AppScreen.h"
#include "CoopGearLook.h"

class CoopWait : public AppScreen
{
public:
    explicit CoopWait(const OverlayClock& c) : clock(c) {}
    // shown only after this much of the opening (a normal start's white lasts ~1.05 s, with no wait)
    static constexpr int ShowAfterMs = 1000;

    const char* name() const override { return "coop_wait"; }

    // Emulator thread, no lock, every frame: loaded = a battle's code is loaded on our game;
    // inBattle = its menu is up; white = the top screen is full white (IronFx::TopFade).
    // Returns opening().
    bool step(bool loaded, bool inBattle, bool white);
    // Emulator thread, the lock held, after step(): waitLine = "Waiting for <partner>..." while our
    // game waits for the other's in a shared battle, empty otherwise
    void update(const QString& waitLine);
    // Emulator thread, the lock held, every frame of a room: who the other player is (their model on the map)
    void setPartner(const QString& name, int model) { partner.see(name, model); }

    bool visible() const override { return isShown; }
    melonDS::u32 version() const override { return shownVersion; }
    bool animating() override { return isShown; }   // the spinner
    // the card in the middle of the game's top screen as the window shows it (desk, phone,
    // upright), sized by its shorter side; the whole window while the top screen is hidden.
    // In the new look (UiLook "coop") it is a small C-Gear with both players (CoopGearLook.h)
    void paint(QPainter& p, const AppView& v) override;
    // control port state.coop_wait: shown, the line, whether it was drawn in the new look, ms since the opening began and since our
    // game started waiting in it
    QJsonObject state() const override;

private:
    // the opening (emulator thread only: never call it from a locked method such as visible()): loaded, and its first frame not drawn yet (every battle's is tracked; only a
    // shared battle's wait shows the card)
    bool opening() const { return phase == Phase::Before || phase == Phase::White; }
    // The opening, one step a frame: no battle -> loaded, before the white -> the white -> its
    // first frame drawn (the white seen and gone, or the menu up). Drawn stays until the battle
    // is unloaded: a white flash in the battle is no new opening.
    enum class Phase { None, Before, White, Drawn };
    Phase phase = Phase::None;   // (the emulator thread's: step())

    bool isShown = false;
    melonDS::u32 shownVersion = 0;   // +1 each time isShown changes (the window redraws)
    QString line;
    bool inNewLook = false;          // the last paint was in the new look (state(), for the tests)
    CoopGearLook::Figure partner;    // (the new look shows both players)
    // (real time: how long we have really waited for the partner, not an animation)
    QElapsedTimer opened;   // since the opening began (invalid = none)
    QElapsedTimer waited;   // since our game started waiting in it (invalid = not waiting)
    const OverlayClock& clock;   // the spinner's (OverlayClock.h)
};

#endif
