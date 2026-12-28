/*
    Duotone: the overlays' clock (GPL-3.0, same as melonDS). OverlayClock.h says what it is.
*/

#include "OverlayClock.h"

OverlayClock::OverlayClock()
{
    anchorSteadyMs = anchorMs = steadyMs();
}

qint64 OverlayClock::steadyMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

qint64 OverlayClock::nowMs() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return value();
}

qint64 OverlayClock::value() const
{
    // a game frame is 1/60 s: the recorder's video is 60 frames per game second
    return frames ? anchorMs + qint64(framesSince * 1000 / 60) : anchorMs + (steadyMs() - anchorSteadyMs);
}

void OverlayClock::reanchor()
{
    anchorMs = value();
    frames = recording && running;
    anchorSteadyMs = steadyMs();
    framesSince = 0;
}

void OverlayClock::setRecording(bool on)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (on == recording) return;
    recording = on;
    reanchor();
}

void OverlayClock::setRunning(bool on)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (on == running) return;
    running = on;
    reanchor();
}

void OverlayClock::frameEmulated(double speed)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (frames) framesSince += 1 / speed;
}

bool OverlayClock::followsFrames() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return frames;
}
