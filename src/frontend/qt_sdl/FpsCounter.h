/*
    Duotone: the FPS counter (GPL-3.0, same as melonDS): the frames a second the game really runs at, on a small
    tab at the window's top edge. Options, Video, "FPS counter"; off until the player switches it on (card 12rx6he2).

    It is the measured speed, not the one fast forward asks for: the emulator thread says how many frames it ran in
    how long (measured()), and the counter shows their average over at least a second. While the game is paused
    there is no speed to show, so no counter.

    Its place is one that nothing else uses, on the map, in the menus and in battle: the top edge a quarter of the
    way across. It is lower than the menus' margin, right of the L button and the battle's menu button, left of the
    TOUCH SCREEN button and the foes' HP boxes. The co-op line and the partner's VS question go under it (foot()).
    It takes no taps, and it is the player's alone: a video doesn't show it.
*/
#ifndef FPSCOUNTER_H
#define FPSCOUNTER_H

#include "AppScreen.h"

class FpsCounter : public AppScreen
{
public:
    const char* name() const override { return "fps_counter"; }

    void show(bool yes) { if (on != yes) ver++; on = yes; }
    // The emulator thread ran so many frames in so many seconds, since it last said so
    void measured(int frames, double seconds);
    void paused();   // it runs none

    bool visible() const override { return on && fps > 0; }
    bool privateToPlayer() const override { return true; }
    melonDS::u32 version() const override { return ver; }
    void paint(QPainter& p, const AppView& v) override;

    // Its lower edge in such a window; 0 while this paint hasn't got it. density: the painter's (PanelStyle::DeviceScale)
    qreal foot(const AppView& v, qreal density) const;

    // control port state.fps_counter: on, visible, fps, rect (window units; [] while it isn't up)
    QJsonObject state() const override;

private:
    bool on = false;
    int fps = 0;             // what it shows; 0: nothing measured
    int frames = 0;          // counted since then, in ...
    double seconds = 0;
    QRectF at;               // where the window's own paint drew it
    melonDS::u32 ver = 0;
};

#endif
