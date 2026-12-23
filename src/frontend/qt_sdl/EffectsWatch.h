/*
    Duotone: whether the world effects slow the game down (GPL-3.0, same as melonDS). Duotone
    docs/WORLD_EFFECTS.md "On a slow computer". The decision alone: no clock, no Qt, no GPU
    (tests/EffectsWatchTests.cpp); EffectsStepDown.h gives it the readings and acts on it.

    A stretch of play (Stretch seconds) is slow because of them when both hold:
      - its frames took SlowBy longer than they should, leaving out the longest twentieth (a hiccup);
      - the effects' own work is WorthIt of such a frame or more. Not "of a frame at full speed": on a
        computer that needs 60 ms a frame for the game itself, 5 ms of effects aren't what is wrong.
    Slow stretches in a row for Patience seconds of play: due(). One good stretch starts it over.

    A frame that says nothing doesn't count: fast forward, a battle, the window in the back ... After
    one the watch rests for a moment (AfterBreak), after a Stall (loading, a laptop waking up) and at
    the start for longer (Settle): what comes first then isn't how the game runs.
*/
#ifndef EFFECTSWATCH_H
#define EFFECTSWATCH_H

#include <algorithm>
#include <cstddef>
#include <vector>

class EffectsWatch
{
public:
    static constexpr double Stretch = 2, Patience = 30;                 // s
    static constexpr double SlowBy = 0.08, WorthIt = 0.2;               // of the frame's time
    static constexpr double Stall = 0.5, Settle = 10, AfterBreak = 1;   // s
    static constexpr std::size_t FewFrames = 20;                        // a stretch has at least this many

    struct Frame
    {
        double took = 0;            // s, from the end of the frame before to the end of this one
        double wanted = 0;          // s, what it takes at the game's speed on this display
        double effects = -1;        // s, of the world effects' own work in it (< 0: not known)
        bool counts = false;        // the game's own speed, in front, the effects on the picture
    };

    void frame(const Frame& f)
    {
        if (f.took > Stall) { rest = Settle; slowFor = 0; startOver(); return; }
        if (!f.counts) { rest = std::max(rest, AfterBreak); startOver(); return; }
        if (rest > 0) { rest -= f.took; return; }
        took.push_back(f.took);
        lasted += f.took;
        effects += f.effects;
        known = known && f.effects >= 0;
        if (lasted < Stretch || took.size() < FewFrames) return;
        slowFor = slow(f.wanted) ? slowFor + lasted : 0;
        startOver();
    }

    bool due() const { return slowFor >= Patience; }
    double slowSince() const { return slowFor; }        // s of slow stretches in a row so far

private:
    bool slow(double wanted)
    {
        if (!known) return false;
        std::sort(took.begin(), took.end());
        const std::size_t usual = took.size() - took.size() / 20;
        double sum = 0;
        for (std::size_t i = 0; i < usual; i++) sum += took[i];
        const double mean = sum / double(usual);
        return mean > wanted * (1 + SlowBy) && effects / double(took.size()) >= mean * WorthIt;
    }
    void startOver() { took.clear(); lasted = effects = 0; known = true; }

    double rest = Settle, slowFor = 0;
    std::vector<double> took;       // this stretch's frames
    double lasted = 0, effects = 0; // ... their sums
    bool known = true;
};

#endif
