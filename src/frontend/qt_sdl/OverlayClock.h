/*
    Duotone: the overlays' clock (GPL-3.0, same as melonDS). docs/EMULATOR_UI.md "The overlay clock";
    card mpywyqvz (Playwright's OK, 2026-12-12).

    What the App screens animate by. The recorder (IronControl.cpp) writes a frame per emulated
    frame: a video runs on the game's clock. The emulator often runs slower than 60 fps (about 30
    fps at the marketing settings on the Mac), so overlays timed on real time played 2 to 4 times
    too fast in a video. So:
      - Real time (the default, and always when not recording): steady time, as before.
      - While this instance records and its game runs: the frames emulated since the recording
        started x 1000 / 60 ms, so the video shows every animation at its designed speed. The
        window shows them at the game's speed meanwhile (slow when the emulator is slow; fast in
        fast forward). A video made to be as a player sees fast forward (record_start as_seen) is
        that much shorter, and the clock then goes by its frames, not the game's.
      - Paused while recording: back on real time (the window's menus keep moving; the video
        gets no frames meanwhile).
    Every switch carries on from the current value: the clock never jumps and never runs back.

    One per emulator instance (AppShell::overlayClock): a co-op pair is two instances in one
    process, each with its own recorder, so a process-wide clock would be wrong.

    What stays on real time, on purpose (a comment at each): input timing (holds, taps, finger
    velocity: a finger moves in real time), profiling, dates, sound, debug, the screens no video
    shows (before boot, the private screens).

    How a screen reaches it (one rule, review L2):
      - a screen that holds the shell (AppShellHost&) asks it: host.clock();
      - one that doesn't takes `const OverlayClock&` in its constructor (the shell passes its own;
        an OverlayClock::Timer member is made from it);
      - a helper shared by many screens takes the time as an argument (PanelStyle::Spinner's
        nowMs, LevelUpCard::Place::nowMs).
    Something that moves toward a target over time (a fade, a slide) is a Ramp below, worked out
    from the time, never stepped per paint.

    Threads: read on any thread (the GUI thread's paint, the emulator thread's frame and the
    recorder's paint); switched and stepped on the emulator thread. A small lock.

    For C++ beginners: `mutable` lets a const method (nowMs) take the lock, which is no change to
    what the clock means.
*/

#ifndef OVERLAYCLOCK_H
#define OVERLAYCLOCK_H

#include <algorithm>
#include <chrono>
#include <mutex>

#include <QtGlobal>

class OverlayClock
{
public:
    OverlayClock();
    OverlayClock(const OverlayClock&) = delete;   // the screens hold a reference to their instance's one
    OverlayClock& operator=(const OverlayClock&) = delete;

    // The overlay time in ms (any thread). Until the first recording it is steady time's own ms
    // (std::chrono::steady_clock since its epoch), so a value kept from before is still on it.
    qint64 nowMs() const;

    // --- the emulator thread ---
    void setRecording(bool on);   // the recorder started / stopped (IronControl recordStart / recordStop)
    void setRunning(bool on);     // the game is emulating (not paused): each pass of EmuThread's loop
    // one more frame emulated (IronControl recordFrame, every frame recorded). speed: how many of them go by
    // in a frame's time for whoever watches the video (record_start as_seen in fast forward; else 1)
    void frameEmulated(double speed = 1);
    bool followsFrames() const;   // on the game's clock now (state overlay_clock, for tests)

    // A timer on this clock, shaped like QElapsedTimer so a member swaps one for one. Invalid
    // until started.
    class Timer
    {
    public:
        explicit Timer(const OverlayClock& c) : clock(&c) {}
        void start() { at = clock->nowMs(); valid = true; }
        qint64 restart() { const qint64 now = clock->nowMs(), e = valid ? now - at : 0; at = now; valid = true; return e; }
        qint64 elapsed() const { return valid ? clock->nowMs() - at : 0; }
        bool hasExpired(qint64 ms) const { return valid && elapsed() > ms; }
        bool isValid() const { return valid; }
        void invalidate() { valid = false; }
    private:
        const OverlayClock* clock;   // (a pointer, not a reference: a Timer can be assigned)
        qint64 at = 0;
        bool valid = false;
    };

    // A value moving toward its target at a set speed, worked out from the clock's time rather
    // than stepped at each paint: it arrives on time however seldom it is painted (a hidden
    // window), and any paint (the window's, the recorder's) shows where it is at that moment, so a
    // video shows it at its designed speed, fast forward too (review M1, card mpywyqvz). Aiming
    // again at the same target and speed changes nothing; a new one starts from where it is.
    class Ramp
    {
    public:
        explicit Ramp(qreal start = 0) : from(start), to(start), seen(start) {}
        void aim(qreal target, qreal perSecond, qint64 nowMs)
        {
            if (target == to && perSecond == speed) return;
            from = value(nowMs); to = target; speed = perSecond; at = nowMs;
        }
        void jump(qreal v, qint64 nowMs) { from = to = v; at = nowMs; }   // there at once
        qreal value(qint64 nowMs) const
        {
            const qreal d = speed * qreal(std::max<qint64>(0, nowMs - at)) / 1000.0;
            return from < to ? std::min(to, from + d) : std::max(to, from - d);
        }
        qreal target() const { return to; }
        // For what a screen paints and its animating(): paint() = value(), and the window's own paint (keep) is
        // remembered; moving() until such a paint has shown it at the target. With value() alone it can arrive
        // between the last paint and the next look at it, and the picture then stays short of its end.
        qreal paint(qint64 nowMs, bool keep) { const qreal v = value(nowMs); if (keep) seen = v; return v; }
        bool moving(qint64 nowMs) const { return seen != to || value(nowMs) != to; }
    private:
        qreal from = 0, to = 0, speed = 0, seen = 0;
        qint64 at = 0;
    };

private:
    static qint64 steadyMs();
    qint64 value() const;   // (lock held) nowMs
    void reanchor();   // (lock held) start the current mode from the current value

    mutable std::mutex mutex;
    bool recording = false, running = true;
    bool frames = false;          // = recording && running
    qint64 anchorMs = 0;          // the value at the last switch
    qint64 anchorSteadyMs = 0;    // real time: steady ms at the last switch
    double framesSince = 0;       // frames: the video's frames (60 a second) since the last switch
};

#endif // OVERLAYCLOCK_H
