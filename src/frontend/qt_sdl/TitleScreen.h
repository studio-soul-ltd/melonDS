/*
    Duotone: the title screen's overlay (GPL-3.0, same as melonDS). docs/EMULATOR_OVERLAYS.md
    "Title screen", docs/MENUS.md "App screens in the shell".

    An App screen (AppScreen.h; Refactor 6b step 6: the first in the shell's list, AppShell::screens),
    owned by the App shell, not by MenuScreens: the game never asks for it through IRONMENU and it
    takes no input (Start goes to the game). It covers what is behind it.

    The title screen draws its 3D (Black Kyurem) on the bottom screen; while it is up the shell
    shows that screen stretched to 16:9 in the window (frame(): AppShellHost::showGameScreen), and
    this screen draws the logo (assets/logos) top left and "PRESS START" bottom right over it,
    pulsing slowly like the game's. In the new look (TitleLook.h) our own Kyurem covers the game's, and
    PRESS START is the game's lettering, from its ROM.

    Threads: frame() on the emulator thread, paint() / state() on the GUI thread, all with the
    shell's mutex held.
*/
#ifndef TITLESCREEN_H
#define TITLESCREEN_H

#include <QImage>

#include "AppScreen.h"
#include "KyuremStage.h"
#include "MenuScreens.h"   // (MenuReader: the game's memory)
#include "RomArt.h"

class TitleScreen : public AppScreen
{
public:
    explicit TitleScreen(AppShellHost& host) : host(host) {}
    const char* name() const override { return "title"; }

    // Emulator thread, every frame (AppShell::frameAtEnd): the game shows its title screen now?
    // Then its bottom screen is shown at 16:9 and this drawn; when it goes, the screen goes back.
    void frame(const AppFrame& f) override;
    bool up() const { return isUp; }   // (the shell's screenLocked())

    bool visible() const override { return isUp; }
    bool covers() const override { return true; }   // (nothing behind it is drawn or asked; it takes nothing)
    bool animating() override { return isUp; }      // PRESS START pulses
    // the logo and PRESS START over the whole window (Android: inside the safe area)
    void paint(QPainter& p, const AppView& v) override;
    // control port state.title: up, logo (found), press_start (its alpha as last painted), look (today, new),
    // kyurem ("away", "coming", "here"; "cannot": the game's own scene shows)
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    // the title's code loaded and its 3D on the bottom screen
    static bool read(const MenuReader& r);
    void loadLogo();
    int pulse() const;                          // PRESS START's alpha now
    void paintToday(QPainter& p, const AppView& v);
    void paintLook(QPainter& p, const AppView& v);
    AppShellHost& host;
    const RomArt* art = nullptr;   // the new look's parts, once a frame while it is up; null: today's
    // Playwright's to decide: he is seen from all round, as on the save screen; or the approved picture's view
    // stays (KyuremStage::Camera::Stands)
    static constexpr KyuremStage::Camera TitleCamera = KyuremStage::Camera::Circles;
    KyuremStage kyurem{TitleCamera};
    bool isUp = false;
    QImage logo, logoScaled;   // painting thread (assets/logos, scaled once per size)
    bool logoTried = false;
    int alphaShown = 0;        // (state: the last PRESS START alpha)
};

#endif
