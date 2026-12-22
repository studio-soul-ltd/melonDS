/*
    Duotone: the App shell's lock, with a meter on the emulator thread's waits (GPL-3.0, same as
    melonDS). Duotone docs/EMULATOR_UI.md "Painting off the lock"; card oufl5ya0.

    AppShell::mutex is taken by the emulator thread several times a frame (frame(), gamepad(),
    moveContext() ...) and by the GUI thread for taps and for the window's paint. The emulator
    thread must never wait long for it: a wait is a frame the game didn't run (on a phone in fast
    forward the battle panel's paint, held under the lock, cost the emulator a fifth of its time,
    2026-12-21). The meter counts every time an emulator thread found the lock taken and how long it
    waited, so a test (tools/debug/paint_lock.py, control state shell_lock) can show it stays near
    nothing. An uncontended lock costs one try_lock, as a plain std::mutex's lock does.

    A plain std::mutex otherwise (lock / try_lock / unlock: std::lock_guard<ShellMutex> works).
*/
#ifndef SHELLLOCK_H
#define SHELLLOCK_H

#include <atomic>
#include <chrono>
#include <mutex>

class ShellMutex
{
public:
    void lock()
    {
        if (m.try_lock()) return;
        if (!meteredThread) { m.lock(); return; }
        const auto from = std::chrono::steady_clock::now();
        m.lock();
        waitNs.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - from).count(),
                         std::memory_order_relaxed);
        waits.fetch_add(1, std::memory_order_relaxed);
    }
    bool try_lock() { return m.try_lock(); }
    void unlock() { m.unlock(); }

    // EmuThread::run, once: this thread's waits are metered (an emulator thread: a co-op pair in
    // one app is two)
    static void MeterThisThread() { meteredThread = true; }

    // Sums since the start (a test takes two readings and divides the differences).
    struct Waits { long long count = 0; double ms = 0; };
    Waits meteredWaits() const
    {
        return {waits.load(std::memory_order_relaxed), waitNs.load(std::memory_order_relaxed) / 1e6};
    }

private:
    std::mutex m;
    std::atomic<long long> waits{0}, waitNs{0};
    static inline thread_local bool meteredThread = false;
};

#endif
