// What the player's device says of itself, for the screens that show it (DeviceFacts.cpp, JNI).
package com.duotone.melonds;

import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.BatteryManager;

public final class DuotoneDevice
{
    private DuotoneDevice() { }

    // The battery's percentage, + 1000 while the device is plugged in; -1: no battery, or not known.
    // (The system keeps its last battery message: asking for it waits for nothing and needs no permission.)
    static int battery(Context ctx)
    {
        final Intent b = ctx.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        if (b == null || !b.getBooleanExtra(BatteryManager.EXTRA_PRESENT, true)) return -1;
        final int level = b.getIntExtra(BatteryManager.EXTRA_LEVEL, -1), full = b.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
        if (level < 0 || full <= 0) return -1;
        return level * 100 / full + (b.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0 ? 1000 : 0);
    }
}
