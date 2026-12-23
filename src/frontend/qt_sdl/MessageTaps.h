/*
    Duotone: a tap meant for the message that has just gone (GPL-3.0, same as melonDS).
    Duotone's docs/BATTLE_PANEL_DIRECT.md "A tap meant for the last message".

    A player taps through messages without looking for what comes next. When a menu or a panel comes
    up by itself, the next of those taps lands on it: it opened Fight (2026-12-03), and it picked
    whoever was under the finger on "Send in which?" (Kanban mkh6iv5b). This is the one place that
    knows such a tap: the shell has it (AppShellHost::messageTaps), whoever takes a tap as A for a
    message says so (tapped), a tap nothing takes goes on from there (tappedOn), whatever comes up by itself and can be tapped says so (cameUp), and
    before it acts on a tap it asks meantForMessage().

    Only what comes up straight after a tapped message is guarded: a menu the player opened, or one
    that follows another choice, never loses a tap. Buttons and keys don't ask: a press is never lost.

    Threads: frame() on the emulator thread, the rest on either.
*/
#ifndef MESSAGETAPS_H
#define MESSAGETAPS_H

#include <algorithm>
#include <atomic>
#include <chrono>

class MessageTaps
{
public:
    void frame() { frames = std::min(frames + 1, 1 << 20); }   // every emulated frame

    // (now: only the unit tests give it)
    void tapped(long long now = Now())
    {
        tapAt = now;
        fresh = true;
    }

    // A tap nothing took: between a tapped message and what comes up after it (a battle starting, a
    // ball thrown) the player taps on, still for the message.
    void tappedOn(long long now = Now())
    {
        if (fresh) tapAt = now;
    }

    void cameUp(long long now = Now())
    {
        if (!fresh.exchange(false)) return;
        upAt = now;
        frames = 0;
    }

    bool meantForMessage(long long now = Now()) const
    {
        return now - tapAt < StreakMs && (frames < GuardFrames || now - upAt < GuardMs);
    }

private:
    // Real time, as every finger's: fast forward and the caught screen's full speed run 12 frames in
    // no time. Frames as well: a slow device may not have drawn the panel yet when the time is over.
    static constexpr int StreakMs = 700, GuardMs = 200, GuardFrames = 12;
    static long long Now()
    {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }

    // (never yet: long before any time)
    std::atomic<long long> tapAt{-(1LL << 40)}, upAt{-(1LL << 40)};
    std::atomic<int> frames{1 << 20};
    std::atomic<bool> fresh{false};   // a message was tapped and nothing has come up since
};

#endif
