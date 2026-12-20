/*
    Duotone: when the window shows a frame, the unit tests (PresentPacer.h; Duotone docs/MENUS.md
    "Menus at 60 fps", card fnv34toe):
      - not paced (the game's speed, slow motion): every frame is drawn;
      - paced, at 2x, 4x, an uneven 150 fps and 1000 fps: 60 draws a second (not "60 or less"),
        never two in one slot, and each one the frame nearest its slot;
      - after a stall (a pause, a frame that took 0.2 s) the slots start again from then: one draw,
        no burst to catch up;
      - from paced back to the game's speed: every frame again, and back to paced no double draw;
      - the threshold: 1.2x the game's speed is not paced; paused draws are counted;
      - the gaps a test reads: the count, the median and the largest of the last ones.

        cmake --build <build> --target duotone-pacer-tests && <build>/duotone-pacer-tests
        (Duotone: make emulator-pacer-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "PresentPacer.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what.c_str());
}

// the times of the frames drawn over `seconds` of frames `fps` apart, from `start`
std::vector<double> Drawn(PresentPacer& pacer, double fps, double seconds, bool paced, double start = 1.0)
{
    std::vector<double> out;
    const int frames = int(std::lround(fps * seconds));
    for (int i = 0; i < frames; i++)
    {
        const double t = start + i / fps;
        if (pacer.due(t, paced ? 240.0 : 59.8261, 59.8261)) out.push_back(t);
    }
    return out;
}

void testNotPaced()
{
    PresentPacer pacer;
    check(Drawn(pacer, 59.8261, 2, false).size() == 120, "the game's speed: all 120 frames of 2 s drawn");
    PresentPacer slow;
    check(Drawn(slow, 30, 2, false).size() == 60, "slow motion: every frame drawn");
}

void testPaced(double fps)
{
    PresentPacer pacer;
    const std::vector<double> d = Drawn(pacer, fps, 10, true);
    const std::string at = std::to_string(int(fps)) + " fps: ";
    check(std::abs(int(d.size()) - 600) <= 2, at + "600 draws in 10 s (" + std::to_string(d.size()) + ")");
    // never two in one slot, never a slot left out (each gap at most a slot and a frame)
    bool tooClose = false, tooFar = false;
    for (size_t i = 1; i < d.size(); i++)
    {
        const double gap = d[i] - d[i - 1];
        tooClose |= gap < PresentPacer::Period - 1.0 / fps - 1e-9;
        tooFar |= gap > PresentPacer::Period + 1.0 / fps + 1e-9;
    }
    check(!tooClose, at + "no two draws closer than a slot less a frame");
    check(!tooFar, at + "no gap longer than a slot and a frame");
    // each draw within half a frame of a 60 Hz slot from the first
    bool nearest = true;
    for (size_t i = 0; i < d.size(); i++)
    {
        const double slot = d[0] + i * PresentPacer::Period;
        nearest &= std::abs(d[i] - slot) <= 0.5 / fps + 1e-9;
    }
    check(nearest, at + "each draw the frame nearest its slot");
}

void testStall()
{
    PresentPacer pacer;
    Drawn(pacer, 240, 1, true, 1.0);
    // a frame 0.2 s after the last one, then 240 fps again
    const std::vector<double> after = Drawn(pacer, 240, 0.25, true, 2.2);
    check(!after.empty() && after[0] == 2.2, "after a stall: the first frame is drawn");
    int inFirst50ms = 0;
    for (double t : after) inFirst50ms += t < 2.25 ? 1 : 0;
    check(inFirst50ms <= 4, "and no burst to catch up (" + std::to_string(inFirst50ms) + " draws in 50 ms)");
}

void testSwitching()
{
    PresentPacer pacer;
    Drawn(pacer, 240, 1, true, 1.0);
    const std::vector<double> game = Drawn(pacer, 60, 1, false, 2.0);
    check(game.size() == 60, "back to the game's speed: every frame drawn");
    const std::vector<double> again = Drawn(pacer, 240, 0.1, true, 3.0);
    check(!again.empty() && again[0] - game.back() >= PresentPacer::Period - 0.5 / 240, "paced again: no draw sooner than a slot after the last one");
}

void testThreshold()
{
    // a speed under PacedOver x the game's (here 1.2x) is not paced: every frame drawn
    PresentPacer pacer;
    int drawn = 0;
    for (int i = 0; i < 72; i++) drawn += pacer.due(1.0 + i / 72.0, 59.8261 * 1.2, 59.8261);
    check(drawn == 72, "1.2x the game's speed: not paced, every frame drawn");
    // paused (fps 0): never paced, each draw counted
    PresentPacer paused;
    for (int i = 0; i < 5; i++) paused.due(1.0 + i * 0.075, 0, 59.8261);
    check(paused.gaps().draws == 5, "paused: every draw counted");
}

void testGaps()
{
    PresentPacer pacer;
    check(pacer.gaps().draws == 0 && pacer.gaps().n == 0, "no draws yet: no gaps");
    Drawn(pacer, 60, 1, false);
    pacer.due(1.0 + 59 / 60.0 + 0.1, 59.8261, 59.8261);   // one late frame
    const PresentPacer::Gaps g = pacer.gaps();
    check(g.draws == 61, "61 draws counted");
    check(g.n == 60, "60 gaps kept");
    check(std::abs(g.medianMs - 1000 / 60.0) < 0.01, "median gap 16.7 ms");
    check(std::abs(g.maxMs - 100) < 0.01, "the largest gap: the late frame's 100 ms");
    Drawn(pacer, 60, 5, false, 3.0);
    check(pacer.gaps().n == 120, "only the last 120 gaps kept");
}
}  // namespace

int main()
{
    testNotPaced();
    for (double fps : {120.0, 240.0, 150.0, 1000.0}) testPaced(fps);
    testStall();
    testSwitching();
    testThreshold();
    testGaps();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
