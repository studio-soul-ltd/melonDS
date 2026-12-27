/*
    Duotone: the quick start's loading screen, "Continuing..." (GPL-3.0, same as melonDS).
    docs/EMULATOR_PLATFORM.md "Quick start", docs/MENUS.md "App screens in the shell".

    Quick start (2026-11-25, the user's wish): a save with a game in it skips the logos, the title
    and the menu and continues it, at full speed and silent, under this cover. Decided once, when
    the game has just been loaded (begin()); IRON_NO_QUICKSTART=1 turns it off. It stays up until
    the player has been on the map a moment (then the game is the player's) or 90 s of game time
    have passed (something unexpected: the normal screens show), then fades out over the game
    (0.7 s, eased) while the sound fades in.

    Two App screens (AppScreen.h; Refactor 6b step 6), owned by the App shell: the cover itself
    (LoadingScreen: the front of the shell's list, covering everything) and its fade
    (LoadingFade: the back of the list, under every other screen, design D2). One need is still
    the shell's own call: it begins when the game has just been loaded (begin()). It ends in its
    frame() (just after the battle's read, AppShell::frameAfterRead). While up it takes every DS
    button (buttons(): a cover, the list's front): the player's own wait, and none is pressed (the
    ROM continues the save by itself; the .cpp says why no A).

    Threads: begin() / frame() / buttons() on the emulator thread, paint() / state() on the GUI
    thread, all with the shell's mutex held.
*/
#ifndef LOADINGSCREEN_H
#define LOADINGSCREEN_H

#include <QImage>

#include "AppScreen.h"
#include "MenuScreens.h"
#include "PlayerArt.h"
#include "RomArt.h"

class LoadingScreen : public AppScreen
{
public:
    explicit LoadingScreen(AppShellHost& host) : host(host) {}
    const char* name() const override { return "loading"; }
    // Emulator thread, once when the game has just been loaded: on = continue the save under the cover
    void begin(bool on) { isUp = on; frameCount = onMapFrames = 0; if (on) chooseLook(); }
    bool up() const { return isUp; }
    // the cover fading out after it went (LoadingFade::paint ends it)
    bool fading() const { return fadeClock.isValid(); }
    // Emulator thread, every frame while up: it ends after 20 frames in a row on the map, 90 s
    // of game time or in a battle (the cover starts fading, the sound fades in from silence)
    void frame(const AppFrame& f) override;
    // Emulator thread, while up: every DS button is its own (the shell's walk gives the game none)
    bool buttons(const AppFrame&, melonDS::u32&, const AppButtons&) override { return isUp; }   // asked hidden too (the walk)

    bool visible() const override { return isUp; }
    bool covers() const override { return true; }
    // D1 (Refactor 6b step 7): every tap, key and wheel step is the loading screen's while it is
    // up (before, a tap ran the whole chain under the cover: a hidden game menu's row could pick)
    bool takesEveryTap() const override { return true; }
    bool wantsTurbo() const override { return isUp; }   // the game is continued at full speed under it
    // black, the logo (assets/logos) in the middle, a spinner and "Continuing..." under it, all
    // sized by the window's shorter side. The new look: LoadingLook.h, the player of the save running
    void paint(QPainter& p, const AppView& v) override;
    bool animating() override { return isUp || fadeClock.isValid(); }   // the spinner, the dots, the fade
    // control port state.loading: up, fading, frames, on_map (frames in a row on the map); look (today, new); in
    // the new one runner (Nate, Rosa, or "" when the ROM has no such pictures) and step
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    friend class LoadingFade;
    void paintFade(QPainter& p, int winW, int winH);   // the same cover at falling opacity (0.7 s, eased)
    // LoadingScreenPaint.cpp
    void paintCover(QPainter& p, int winW, int winH);
    void paintToday(QPainter& p, int winW, int winH);
    void loadLogo();
    void chooseLook();                        // once a frame while it is up; the fade keeps it
    void readRunner(const AppFrame& f);       // once, when the new look is on
    AppShellHost& host;
    bool isUp = false;
    int frameCount = 0, onMapFrames = 0;
    OverlayClock::Timer fadeClock{host.clock()};   // the cover fading out (invalid = not fading)
    QImage logo, logoScaled;   // painting thread (assets/logos, scaled once per size)
    bool logoTried = false;
    const RomArt* art = nullptr;       // the new look's parts; null: today's
    std::vector<QImage> runs;          // the save's player running (PlayerArt::Runs)
    bool runnerRead = false, rosa = false;
    int lastStep = 0;                  // the step it goes with: the fade is one picture
    int stepNow() const { return isUp ? int(host.clock().nowMs() / PlayerArt::StepMs % 4) : lastStep; }
};

// The loading cover fading out over the game: draw only, at the back of the shell's list.
class LoadingFade : public AppScreen
{
public:
    explicit LoadingFade(LoadingScreen& cover) : cover(cover) {}
    const char* name() const override { return "loading_fade"; }
    bool visible() const override { return cover.fading(); }
    void paint(QPainter& p, const AppView& v) override { cover.paintFade(p, v.winW, v.winH); }

private:
    LoadingScreen& cover;
};

#endif
