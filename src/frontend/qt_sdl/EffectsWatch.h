/*
    Duotone: whether the world effects slow the game down (GPL-3.0, same as melonDS). Duotone
    docs/WORLD_EFFECTS.md "On a slow computer". The decision alone: no clock, no Qt, no GPU
    (tests/EffectsWatchTests.cpp); EffectsStepDown.h gives it the readings and acts on it.

    Watching: a stretch of play (Stretch seconds) speaks against them when both hold:
      - its frames took SlowBy longer than they should, leaving out the longest twentieth (a hiccup);
      - the effects' own work is WorthIt of such a frame or more. Not "of a frame at full speed": on a
        computer that needs 60 ms a frame for the game itself, 5 ms of effects aren't what is wrong.
    Such stretches in a row for Patience seconds: a trial. One good stretch starts it over.

    Trial: that the effects are long and the game slow doesn't say one is the other's doing (a slow
    processor, a computer busy with something else). So they are off for TrialTime, and:
      - TooMuch: the game won back WonShare of what they should have cost it, against the quickest of
        the last stretches with them. They stay off;
      - Kept: it didn't. They are back, and it isn't tried again;
      - broken off (a battle, a menu, fast forward ...): they are back, and the watch starts over; after
        Trials of those, Kept: a player sees them go and come back no more often than that.

    A frame that says nothing doesn't count: fast forward, a battle, the window in the back ... After
    one the watch rests for a moment (AfterBreak), after a Stall (loading, a pause) and at the start
    for longer (Settle): what comes first then isn't how the game runs.
*/
#ifndef EFFECTSWATCH_H
#define EFFECTSWATCH_H

#include <algorithm>
#include <cstddef>
#include <vector>

class EffectsWatch
{
public:
    static constexpr double Stretch = 2, Patience = 30, TrialTime = 4;  // s
    static constexpr double SlowBy = 0.08, WorthIt = 0.2;               // of the frame's time
    static constexpr double WonShare = 0.6;
    static constexpr double Stall = 0.5, Settle = 10, AfterBreak = 1;   // s
    static constexpr std::size_t FewFrames = 20;                        // a stretch has at least this many
    static constexpr std::size_t Lately = 5;                            // stretches the trial is held against
    static constexpr int Trials = 3;

    enum class Phase { Watching, Trial, Kept, TooMuch };

    // What is measured of a frame, as it comes.
    struct Reading
    {
        double took = 0;                    // s, from the end of the frame before to the end of this one
        double gameFps = 60, askedFps = 60; // the game's own speed, and the one it runs at now (slow motion)
        double refresh = 0;                 // the display's refreshes a second (0: not known)
        int vsync = 0;                      // refreshes a picture waits for (0: vsync is off)
        double graphicsMs = -1;             // the effects' time on the graphics card (< 0: no timer)
        double processorMs = -1;            // ... and on the processor
        bool fastForward = false, recording = false;
        bool front = true;                  // the app is
        bool free = true;                   // the player walks: no battle, script, choice or menu
        bool drawn = true;                  // the effects are on the last picture
    };

    struct Frame
    {
        double took = 0;            // s
        double wanted = 0;          // s, what it takes at the game's speed on this display
        double effects = -1;        // s, of the world effects' own work in it (< 0: not known)
        bool counts = false;        // the game's own speed, in front, the player walks
        bool drawn = false;         // the effects are on the picture
    };

    static Frame Of(const Reading& r)
    {
        Frame f;
        f.took = r.took;
        f.wanted = 1 / r.gameFps;
        // (a display that shows fewer pictures than the game makes holds it back, with vsync)
        if (r.refresh > 0) f.wanted = std::max(f.wanted, r.vsync / r.refresh);
        // The graphics card and the processor work side by side, so the effects hold a frame up by the
        // longer of their two times at most, not by both.
        if (r.graphicsMs >= 0) f.effects = std::max(r.graphicsMs, r.processorMs) / 1000;
        f.counts = !r.fastForward && r.askedFps == r.gameFps && !r.recording && r.front && r.free;
        f.drawn = r.drawn;
        return f;
    }

    void frame(const Frame& f)
    {
        if (settled()) return;
        if (f.took > Stall) { interrupt(Settle); slowFor = 0; return; }
        if (!f.counts || (now == Phase::Watching && !f.drawn)) { interrupt(AfterBreak); return; }
        if (rest > 0) { rest -= f.took; return; }
        took.push_back(f.took);
        effects.push_back(f.effects);
        lasted += f.took;
        if (lasted < (now == Phase::Trial ? TrialTime : Stretch) || took.size() < FewFrames) return;
        const Usual u = usual();
        if (now == Phase::Trial) judge(u, f.wanted);
        else watch(u, f.wanted);
        startOver();
    }

    Phase phase() const { return now; }
    bool settled() const { return now == Phase::Kept || now == Phase::TooMuch; }
    bool effectsOff() const { return now == Phase::Trial || now == Phase::TooMuch; }
    double slowSince() const { return slowFor; }        // s of slow stretches in a row so far
    // It is known already (another window of the app found it).
    void giveUp() { now = Phase::TooMuch; }

    // A stretch's usual frame: how long, and the effects' part (s; < 0: not known).
    struct Usual { double took = 0, effects = -1; };
    const Usual& with() const { return before; }        // the trial's two sides
    const Usual& without() const { return after; }

private:
    void watch(const Usual& u, double wanted)
    {
        const bool slow = u.took > wanted * (1 + SlowBy) && u.effects >= u.took * WorthIt;
        if (!slow) { slowFor = 0; last.clear(); return; }
        slowFor += lasted;
        last.push_back(u);
        if (last.size() > Lately) last.erase(last.begin());
        if (slowFor < Patience) return;
        before = *std::min_element(last.begin(), last.end(), [](const Usual& a, const Usual& b) { return a.took < b.took; });
        now = Phase::Trial;
        rest = AfterBreak;
        slowFor = 0;
        last.clear();
    }

    void judge(const Usual& u, double wanted)
    {
        after = u;
        const double cost = std::min(before.effects, before.took - wanted);     // (never quicker than asked for)
        now = before.took - after.took >= cost * WonShare ? Phase::TooMuch : Phase::Kept;
    }

    void interrupt(double forHow)
    {
        rest = std::max(rest, forHow);
        startOver();
        if (now != Phase::Trial) return;
        now = ++brokenOff < Trials ? Phase::Watching : Phase::Kept;
    }

    Usual usual()
    {
        std::sort(took.begin(), took.end());
        const std::size_t most = took.size() - took.size() / 20;
        double sum = 0;
        for (std::size_t i = 0; i < most; i++) sum += took[i];
        // A low reading of the effects' time: something else on the computer only ever makes one longer.
        std::sort(effects.begin(), effects.end());
        return {sum / double(most), effects[effects.size() / 4]};
    }
    void startOver() { took.clear(); effects.clear(); lasted = 0; }

    Phase now = Phase::Watching;
    double rest = Settle, slowFor = 0;
    int brokenOff = 0;
    std::vector<double> took, effects;  // this stretch's frames
    double lasted = 0;                  // ... how long they took
    std::vector<Usual> last;            // the last slow stretches in a row
    Usual before, after;
};

#endif
