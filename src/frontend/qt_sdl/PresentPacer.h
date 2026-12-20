/*
    Duotone: when the window shows a frame (GPL-3.0, same as melonDS). Duotone docs/MENUS.md
    "Menus at 60 fps"; card fnv34toe (Playwright, 2026-12-20: "make the menus not lag, be fixed at
    60 FPS ... especially when they're in fast forward").

    The emulator thread used to draw the window (the DS screens, then our overlays' picture: the
    menus, the battle panel ...) after every emulated frame. At the game's speed that is one draw
    per display refresh (vsync paces it). Faster than that (fast forward, a test battle's turbo, a
    fast test window) every extra draw was wasted, the display shows 60 a second, yet each one
    cost a present and, while a menu moved, a repaint of the picture, all on the thread that
    emulates. So a menu up in fast forward slowed the game, and the game's frames decided when the
    menu was painted.

    One rule now: the window is drawn at most once per display refresh, on real time.
      - Not paced (the emulator runs at the display's rate or slower: normal speed, slow motion):
        every emulated frame is drawn, as before (vsync paces it).
      - Paced (the speed asked for is PacedOver the game's or more): a frame is drawn when it is the nearest one to the next
        60 Hz slot (the slots go on in steps of 1/60 s, so the rate is 60 a second, not "60 or
        less" from rounding); the frames between are emulated and not drawn. After a stall (a
        pause, a slow frame) the slots start again from now, without catching up.
    Recordings and screenshots don't depend on this: the recorder paints its own picture of every
    emulated frame (IronControl.cpp recordFrame, the overlay clock: OverlayClock.h).

    It also keeps what a test reads (control `stick_state` -> "present"): the draws so far and the
    gaps between the last ones (tools/debug/menu_fps.py).

    Emulator thread only (one per emulator instance: EmuInstance::presentPacer). Times in seconds
    of a steady clock, passed in (the unit tests give their own: tests/PresentPacerTests.cpp).
*/
#ifndef PRESENTPACER_H
#define PRESENTPACER_H

#include <algorithm>
#include <array>
#include <cstddef>

class PresentPacer
{
public:
    static constexpr double DisplayHz = 60.0;
    static constexpr double Period = 1.0 / DisplayHz;

    // Paced when the speed asked for is over the game's own by this much (fast forward is 2x or
    // more; the game's speed and slow motion are at or under it)
    static constexpr double PacedOver = 1.25;

    // After an emulated frame, at `now`: draw the window? `fps` = the speed asked for (the last
    // frame's), `gameFps` = the game's own (59.83). A paused emulator's draws come through here
    // too (fps 0: never paced), so they are counted.
    bool due(double now, double fps, double gameFps)
    {
        const bool paced = fps > gameFps * PacedOver;
        const double frameGap = lastFrame >= 0 ? now - lastFrame : 0;
        lastFrame = now;
        if (!paced) { next = now + Period; return shown(now); }
        // the next frame (about frameGap away) would be nearer the slot: wait for it
        if (next - now > frameGap / 2) return false;
        // the slot after this one; after a stall (more than a slot late) from now, no catching up
        next = now - next > Period ? now + Period : next + Period;
        return shown(now);
    }

    // What a test reads: windows drawn, the gaps between the last ones (ms)
    struct Gaps { long long draws = 0; int n = 0; double medianMs = 0, p95Ms = 0, maxMs = 0; };
    Gaps gaps() const
    {
        Gaps g;
        g.draws = draws;
        g.n = int(std::min<long long>(draws > 0 ? draws - 1 : 0, Kept));
        if (g.n == 0) return g;
        std::array<double, Kept> s{};
        std::copy(gap.begin(), gap.begin() + g.n, s.begin());
        std::sort(s.begin(), s.begin() + g.n);
        g.medianMs = s[g.n / 2] * 1000;
        g.p95Ms = s[std::min(g.n - 1, g.n * 95 / 100)] * 1000;
        g.maxMs = s[g.n - 1] * 1000;
        return g;
    }

private:
    static constexpr std::size_t Kept = 120;   // the last 2 s at 60 a second

    bool shown(double now)
    {
        if (draws > 0) gap[std::size_t(draws - 1) % Kept] = now - lastShown;
        lastShown = now;
        draws++;
        return true;
    }

    double next = 0;          // the next slot (paced)
    double lastFrame = -1;    // the last emulated frame's time
    double lastShown = 0;
    long long draws = 0;
    std::array<double, Kept> gap{};   // a ring: gap i = between draws i and i + 1 (mod Kept)
};

#endif
