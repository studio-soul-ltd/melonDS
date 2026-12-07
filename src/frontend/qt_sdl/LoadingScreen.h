/*
    Duotone: the quick start's loading screen, "Continuing..." (GPL-3.0, same as melonDS).
    docs/EMULATOR_PLATFORM.md "Quick start", docs/MENUS.md "App screens in the shell".

    Quick start (2026-11-25, the user's wish): a save with a game in it skips the logos, the title
    and the menu and continues it, at full speed and silent, under this cover. Decided once, when
    the game has just been loaded (begin()); IRON_NO_QUICKSTART=1 turns it off. It stays up until
    the player has been on the map a moment (then the game is the player's) or 90 s of game time
    have passed (something unexpected: the normal screens show), then fades out over the game
    (0.7 s, eased) while the sound fades in.

    An App screen (Refactor 6, branch 1): its own file and state on the menu screens' interface
    (MenuScreens.h), owned by the App shell (BattlePanel for now), not by MenuScreens. Two needs
    the interface doesn't cover, kept here as this screen's own calls until a second screen
    shares them: it is up because of the shell's view of the field (step(), not a mailbox), and
    it drives the DS buttons itself (drive(): the raw button mask, not MenuPad's presses).

    Threads: begin() / step() / drive() on the emulator thread, paint() / state() on the GUI
    thread, all with the shell's mutex held.
*/
#ifndef LOADINGSCREEN_H
#define LOADINGSCREEN_H

#include <QElapsedTimer>
#include <QImage>

#include "MenuScreens.h"

class LoadingScreen : public MenuScreen
{
public:
    // Emulator thread, once when the game has just been loaded: on = continue the save under the cover
    void begin(bool on) { isUp = on; frameCount = onMapFrames = 0; }
    bool up() const { return isUp; }
    // the cover fading out after it went (paint() ends it)
    bool fading() const { return fadeClock.isValid(); }
    // Emulator thread, every frame while up: onMap = on the map (the zone known), battle = in a
    // battle. true = it has just ended (the cover starts fading; the shell fades the sound in)
    bool step(bool onMap, bool battle);
    bool endedOnMap() const { return onMapFrames > 20; }   // (why it ended: on the map, or gave up)
    int frames() const { return frameCount; }
    // Emulator thread, while up: the DS buttons (active low). A every 12 frames (held 4) through
    // the logos, the title and Continue; nothing once on the map (inField); the player's own
    // buttons wait meanwhile
    void drive(melonDS::u32& mask, bool inField) const;

    bool read(const MenuReader&) override { return isUp; }
    void pad(MenuHost&, const MenuPad&) override {}   // (drive() has the buttons)
    // black, the logo (assets/logos) in the middle, a spinner and "Continuing..." under it, all
    // sized by the window's shorter side (c.screen); while fading, the same at falling opacity
    void paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool keep) override;
    void lift(MenuHost&, QPointF, QPointF) override {}
    bool animating() override { return isUp || fadeClock.isValid(); }   // the spinner, the dots, the fade
    // control port state.loading: up, fading, frames, on_map (frames in a row on the map)
    QJsonObject state() const override;
    QString act(MenuHost& host, const QJsonObject& args) override;

private:
    void paintCover(QPainter& p, int winW, int winH, MenuHost& host);
    bool isUp = false;
    int frameCount = 0, onMapFrames = 0;
    QElapsedTimer fadeClock;   // the cover fading out (invalid = not fading)
    QImage logo, logoScaled;   // painting thread (assets/logos, scaled once per size)
    bool logoTried = false;
};

#endif
