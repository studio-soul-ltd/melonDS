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
        fast forward).
      - Paused while recording: back on real time (the window's menus keep moving; the video
        gets no frames meanwhile).
    Every switch carries on from the current value: the clock never jumps and never runs back.

    One per emulator instance (AppShell::overlayClock): a co-op pair is two instances in one
    process, each with its own recorder, so a process-wide clock would be wrong.

    What stays on real time, on purpose (a comment at each): input timing (holds, taps, finger
    velocity: a finger moves in real time), profiling, dates, sound, debug, the screens no video
    shows (before boot, the private screens).

    Threads: read on any thread (the GUI thread's paint, the emulator thread's frame and the
    recorder's paint); switched and stepped on the emulator thread. A small lock.

    For C++ beginners: `mutable` lets a const method (nowMs) take the lock, which is no change to
    what the clock means.
*/

#ifndef OVERLAYCLOCK_H
#define OVERLAYCLOCK_H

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
    void frameEmulated();         // one more frame emulated (IronControl recordFrame, every frame recorded)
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
        qint64 now() const { return clock->nowMs(); }   // its clock's time (a spinner's, beside the timer's own animation)
        void invalidate() { valid = false; }
    private:
        const OverlayClock* clock;   // (a pointer, not a reference: a Timer can be assigned)
        qint64 at = 0;
        bool valid = false;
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
    qint64 framesSince = 0;       // frames: the frames emulated since the last switch
};

#endif // OVERLAYCLOCK_H
