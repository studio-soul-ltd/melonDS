/*
    Duotone crash reports (Duotone docs/CRASH_REPORTS.md "The freeze watchdog"), macOS only: App Nap
    slows a hidden app's timers, so the GUI thread's 1 s beat could come seconds late and look like
    a freeze. Prevent() tells macOS this app's work is the user's (an NSProcessInfo activity, for
    the process's life): no nap; the Mac may still sleep when idle.

    GPL-3.0, like melonDS.
*/
#ifndef APPNAP_H
#define APPNAP_H

namespace AppNap
{
void Prevent();
}

#endif
