/*
    Duotone: the report page over a game that runs on (GPL-3.0, same as melonDS). ReportPage.h, Duotone docs/CRASH_REPORTS.md.

    The report page is a widget of its own over the window. Behind the player's own report a battle with
    another player isn't paused (ReportPause.h): the partner would wait. This is the page's place among the shell's screens then: in
    front of all, it draws nothing and takes every button, digit and tap, so nothing the player presses on the page
    reaches the battle, nor what is still held as the page closes (AppScreen::eatsButtons). The page itself
    reads the buttons before any screen does (EmuInstance::ironPlayerMask).
*/
#ifndef REPORTCOVER_H
#define REPORTCOVER_H

#include "AppScreen.h"

class ReportCover : public AppScreen
{
public:
    void show(bool on) { up = on; }

    const char* name() const override { return "report_cover"; }
    bool visible() const override { return up; }
    bool takesEveryTap() const override { return true; }
    bool buttons(const AppFrame&, melonDS::u32&, const AppButtons&) override { return up; }
    melonDS::u32 eatsButtons() const override { return DsButton::All; }
    bool privateToPlayer() const override { return true; }
    void paint(QPainter&, const AppView&) override {}
    QJsonObject state() const override { return {{"up", up}}; }

private:
    bool up = false;
};

#endif
