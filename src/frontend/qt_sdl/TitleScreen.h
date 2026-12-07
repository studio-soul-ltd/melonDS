/*
    Duotone: the title screen's overlay (GPL-3.0, same as melonDS). docs/EMULATOR_OVERLAYS.md
    "Title screen", docs/MENUS.md "App screens in the shell".

    An App screen (Refactor 6, branch 1): its own file and state on the menu screens' interface
    (MenuScreens.h), owned by the App shell (BattlePanel for now), not by MenuScreens: the game
    never asks for it through IRONMENU and it takes no input (Start goes to the game).

    The title screen draws its 3D (Black Kyurem) on the bottom screen; while it is up the shell
    shows that screen stretched to 16:9 in the window (BattlePanel::frame's overlay request), and
    this screen draws the logo (assets/logos) top left and "PRESS START" bottom right over it,
    pulsing slowly like the game's.

    Threads: read() on the emulator thread, paint() / state() on the GUI thread, all with the
    shell's mutex held.
*/
#ifndef TITLESCREEN_H
#define TITLESCREEN_H

#include <QImage>

#include "MenuScreens.h"

class TitleScreen : public MenuScreen
{
public:
    // Emulator thread, every frame outside a battle: true = the game shows its title screen now
    // (the title's code loaded, its 3D on the bottom screen)
    bool read(const MenuReader& r) override;
    // the shell's record of what read() last said (up = its bottom screen is shown, this drawn)
    void setUp(bool on) { isUp = on; }
    bool up() const { return isUp; }

    void pad(MenuHost&, const MenuPad&) override {}   // (never given input: Start is the game's)
    // the logo and PRESS START over the whole window (c.screen; Android: inside the safe area)
    void paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool keep) override;
    void lift(MenuHost&, QPointF, QPointF) override {}
    bool animating() override { return isUp; }   // PRESS START pulses
    // control port state.title: up, logo (found), press_start (its alpha as last painted)
    QJsonObject state() const override;
    QString act(MenuHost& host, const QJsonObject& args) override;

private:
    bool isUp = false;
    QImage logo, logoScaled;   // painting thread (assets/logos, scaled once per size)
    bool logoTried = false;
    int alphaShown = 0;        // (state: the last PRESS START alpha)
};

#endif
