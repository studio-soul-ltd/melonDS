/*
    Duotone crash reports: the developer's "crash now" switch (see CrashNow.h). Not in the player
    build. GPL-3.0, like melonDS.
*/
#include "CrashNow.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <thread>

#include <QCoreApplication>
#include <QMetaObject>
#include <QTimer>

#include "NDS.h"

namespace CrashNow
{
namespace
{
enum EmuAction { None = 0, Segv, Overflow, EmuFreeze, GameFreezeNow, GameCrashNow };
std::atomic<int> g_emuAction{None};

const char* const Kinds[] = {"segv", "gui-segv", "emu-overflow", "abort", "emu-freeze", "gui-freeze", "game-freeze", "game-crash", "exit"};

void writeNowhere()
{
    volatile int* volatile nowhere = nullptr;
    *nowhere = 1;   // NOLINT(clang-analyzer-core.NullDereference): the crash asked for
}

// Uses up the thread's stack (each call's bytes are read after the next, so no compiler makes it a loop)
int fillStack(int depth)
{
    volatile char bytes[4096];
    bytes[depth % 4096] = static_cast<char>(depth);
    return fillStack(depth + 1) + bytes[depth % 4096];   // NOLINT(misc-no-recursion): the crash asked for
}

[[noreturn]] void sleepForever()
{
    for (;;) std::this_thread::sleep_for(std::chrono::hours(1));
}
}  // namespace

std::string Check(const std::string& kind)
{
    std::string known;
    for (const char* k : Kinds)
    {
        if (kind == k) return "";
        known += (known.empty() ? "" : ", ") + std::string(k);
    }
    return "unknown kind '" + kind + "' (" + known + ")";
}

void Queue(const std::string& kind)
{
    // the GUI thread's ones wait 200 ms: the control port's answer goes out first
    const auto onGui = [](const std::function<void()>& f) {
        QMetaObject::invokeMethod(qApp, [f] { QTimer::singleShot(200, f); }, Qt::QueuedConnection);
    };
    if (kind == "segv") g_emuAction = Segv;
    else if (kind == "emu-overflow") g_emuAction = Overflow;
    else if (kind == "emu-freeze") g_emuAction = EmuFreeze;
    else if (kind == "game-freeze") g_emuAction = GameFreezeNow;
    else if (kind == "game-crash") g_emuAction = GameCrashNow;
    else if (kind == "gui-segv") onGui(writeNowhere);
    else if (kind == "abort") onGui([] { std::abort(); });
    else if (kind == "gui-freeze") onGui([] { sleepForever(); });
    else if (kind == "exit") onGui([] { std::_Exit(1); });   // (no atexit: the mark stays, as after a kill)
}

void EmuFrame(melonDS::NDS* nds)
{
    const int action = g_emuAction.exchange(None);
    if (action == None) return;
    if (action == Segv)
    {
        writeNowhere();
        return;
    }
    if (action == Overflow)
    {
        fillStack(0);
        return;
    }
    if (action == EmuFreeze) sleepForever();
    // a word of main RAM the game ran once at boot and never again (the ARM9 binary's entry):
    // GameFreezeNow puts `b .` there with interrupts off (the CPU never halts again: Watch's
    // freeze), GameCrashNow an undefined instruction (the game's undefined handler: Watch's crash)
    const melonDS::u32 scratch = 0x02000000;
    const bool freeze = action == GameFreezeNow;
    nds->ARM9Write32(scratch, freeze ? 0xEAFFFFFE : 0xE7F000F0);
    nds->ARM9.ICacheInvalidateAll();
    nds->ARM9.CPSR = (nds->ARM9.CPSR & ~0x20u) | (freeze ? 0xC0u : 0u);
    nds->ARM9.JumpTo(scratch);
}
}  // namespace CrashNow
