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
    (LoadingFade: the back of the list, under every other screen, design D2). Two needs are still
    the shell's own calls: it is up because of the shell's view of the field (step()), and it
    drives the DS buttons itself (drive(): in gamepad(), next to the route Pokedex's zone update
    it needs).

    Threads: begin() / step() / drive() on the emulator thread, paint() / state() on the GUI
    thread, all with the shell's mutex held.
*/
#ifndef LOADINGSCREEN_H
#define LOADINGSCREEN_H

#include <QElapsedTimer>
#include <QImage>

#include "AppScreen.h"
#include "MenuScreens.h"

class LoadingScreen : public AppScreen
{
public:
    explicit LoadingScreen(AppShellHost& host) : host(host) {}
    const char* name() const override { return "loading"; }
    // Emulator thread, once when the game has just been loaded: on = continue the save under the cover
    void begin(bool on) { isUp = on; frameCount = onMapFrames = 0; continueSeen = continueGone = false; }
    bool up() const { return isUp; }
    // the cover fading out after it went (LoadingFade::paint ends it)
    bool fading() const { return fadeClock.isValid(); }
    // Emulator thread, every frame while up: onMap = on the map (the zone known), battle = in a
    // battle. true = it has just ended (the cover starts fading; the shell fades the sound in)
    bool step(bool onMap, bool battle);
    bool endedOnMap() const { return onMapFrames > 20; }   // (why it ended: on the map, or gave up)
    int frames() const { return frameCount; }
    // Emulator thread, every frame while up: the DS buttons (active low). A every 12 frames (held 4)
    // until Continue's screen has gone (then never again: no press may reach the map; see the .cpp);
    // the player's own buttons wait meanwhile
    void drive(melonDS::NDS* nds, melonDS::u32& mask, bool inField);

    bool visible() const override { return isUp; }
    bool covers() const override { return true; }
    // D1 (Refactor 6b step 7): every tap, key and wheel step is the loading screen's while it is
    // up (before, a tap ran the whole chain under the cover: a hidden game menu's row could pick)
    bool takesEveryTap() const override { return true; }
    bool wantsTurbo() const override { return isUp; }   // the game is continued at full speed under it
    // black, the logo (assets/logos) in the middle, a spinner and "Continuing..." under it, all
    // sized by the window's shorter side
    void paint(QPainter& p, const AppView& v) override;
    bool animating() override { return isUp || fadeClock.isValid(); }   // the spinner, the dots, the fade
    // control port state.loading: up, fading, frames, on_map (frames in a row on the map)
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    friend class LoadingFade;
    void paintFade(QPainter& p, int winW, int winH);   // the same cover at falling opacity (0.7 s, eased)
    void paintCover(QPainter& p, int winW, int winH);
    AppShellHost& host;
    bool isUp = false;
    int frameCount = 0, onMapFrames = 0;
    bool continueSeen = false, continueGone = false;   // Continue's proc: has run / has ended (drive)
    QElapsedTimer fadeClock;   // the cover fading out (invalid = not fading)
    QImage logo, logoScaled;   // painting thread (assets/logos, scaled once per size)
    bool logoTried = false;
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
