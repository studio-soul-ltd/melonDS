/*
    Duotone: what the player's own device says (GPL-3.0, same as melonDS): its battery and its
    clock. For screens that show them as the DS showed its own.
*/
#ifndef DEVICEFACTS_H
#define DEVICEFACTS_H

#include <QString>

namespace DeviceFacts
{
struct Battery
{
    int percent = -1;        // -1: no battery, or the system doesn't say (none is shown)
    bool charging = false;   // ... or plugged in
    bool low() const { return percent >= 0 && percent <= 20 && !charging; }
};
Battery ReadBattery();       // asked of the system at most every 20 seconds. Any one thread at a time
QString Clock();             // "14:36" or "2:36", the way the system writes it, without AM / PM
}

#endif
