// Duotone: the app's activity = Qt's, plus a game controller (docs/CONTROLLER.md "Android").
//
// Qt 6 for Android has no gamepad module and melonDS's SDL shim has no joysticks, so a controller's
// stick never reached the game and its buttons arrived as odd key events (or not at all: Android
// turns an unused BUTTON_B into Back, and an unused stick into D-pad keys pressing two ways on a
// diagonal). This activity reads the controller first: its buttons as key codes and its sticks /
// hat / triggers as axis values (the device's flat area zeroed) go through JNI to IronStick.cpp
// (IronStick::PadKey / PadAxes / PadDevices), where the same code as the PC's turns the stick into
// one D-pad direction (dead zone, hysteresis, push strength, tile-exact fast forward, menu pacing).
// Everything else (touch, the phone's keys, a keyboard) goes on to Qt as before.
//
// The manifest names this class; an <activity-alias> keeps the old name
// (org.qtproject.qt.android.bindings.QtActivity) working for launchers and test scripts.
package com.duotone.melonds;

import android.hardware.input.InputManager;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

import org.qtproject.qt.android.bindings.QtActivity;

public class DuotoneActivity extends QtActivity implements InputManager.InputDeviceListener
{
    // IronStick.cpp (Java_com_duotone_melonds_DuotoneActivity_*). Until Qt has loaded the app's
    // library they don't exist yet: calls then throw UnsatisfiedLinkError and the event goes to Qt.
    static native void nativePadAxes(float lx, float ly, float rx, float ry, float hx, float hy, float lt, float rt);
    static native boolean nativePadKey(int keyCode, boolean down);
    static native void nativePadDevices(int count, String name);

    private InputManager m_inputManager;

    @Override
    public void onCreate(Bundle savedInstanceState)
    {
        // crash reports: Android's record of how the last run ended, written before Qt starts the
        // native side (which reads it: CrashGuard::ReportDeadRuns; DuotoneReports.java)
        DuotoneReports.recordExits(this);
        super.onCreate(savedInstanceState);
        m_inputManager = (InputManager) getSystemService(INPUT_SERVICE);
        if (m_inputManager != null) m_inputManager.registerInputDeviceListener(this, null);
    }

    @Override
    protected void onResume()
    {
        super.onResume();
        countDevices(null);   // (one may have come or gone while the app was away)
        DuotoneReports.setForeground(true);
    }

    @Override
    protected void onPause()
    {
        // crash reports: a run that dies from here on was put away (a system kill isn't our crash)
        DuotoneReports.setForeground(false);
        super.onPause();
    }

    @Override
    protected void onDestroy()
    {
        if (m_inputManager != null) m_inputManager.unregisterInputDeviceListener(this);
        super.onDestroy();
    }

    private static boolean isPadSource(int source)
    {
        return (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
            || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    // a real controller (not the phone's own keys, not a virtual device)
    private static boolean isPad(InputDevice d)
    {
        return d != null && !d.isVirtual() && isPadSource(d.getSources());
    }

    private void countDevices(String name)
    {
        int n = 0;
        for (int id : InputDevice.getDeviceIds())
            if (isPad(InputDevice.getDevice(id))) n++;
        try { nativePadDevices(n, name); } catch (UnsatisfiedLinkError e) { }
    }

    @Override public void onInputDeviceAdded(int id) { InputDevice d = InputDevice.getDevice(id); countDevices(isPad(d) ? d.getName() : null); }
    @Override public void onInputDeviceRemoved(int id) { countDevices(null); }
    @Override public void onInputDeviceChanged(int id) { countDevices(null); }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event)
    {
        final int code = event.getKeyCode();
        // a controller's buttons (BUTTON_*: whatever device says so), and the D-pad keys when they
        // come from a controller (the same key codes come from a TV remote or a keyboard: those go
        // to Qt). Repeats are dropped: a held button is held.
        if (KeyEvent.isGamepadButton(code) || (isPadSource(event.getSource()) && code >= KeyEvent.KEYCODE_DPAD_UP && code <= KeyEvent.KEYCODE_DPAD_RIGHT))
        {
            final int action = event.getAction();
            if (action == KeyEvent.ACTION_DOWN || action == KeyEvent.ACTION_UP)
            {
                try
                {
                    if (action == KeyEvent.ACTION_DOWN && event.getRepeatCount() > 0) return true;
                    if (nativePadKey(code, action == KeyEvent.ACTION_DOWN)) return true;
                }
                catch (UnsatisfiedLinkError e) { }
            }
        }
        return super.dispatchKeyEvent(event);
    }

    // an axis's value with the device's flat area (its rest wobble) zeroed; IronStick's own radial
    // dead zone (Settings, Controls) does the rest
    private static float axis(MotionEvent ev, InputDevice d, int a)
    {
        final float v = ev.getAxisValue(a);
        InputDevice.MotionRange r = d != null ? d.getMotionRange(a, ev.getSource()) : null;
        final float flat = r != null ? r.getFlat() : 0f;
        return Math.abs(v) <= flat ? 0f : Math.max(-1f, Math.min(1f, v));
    }

    private static boolean hasAxis(InputDevice d, int a, int source)
    {
        return d != null && d.getMotionRange(a, source) != null;
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent ev)
    {
        final int source = ev.getSource();
        if ((source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK && ev.getAction() == MotionEvent.ACTION_MOVE)
        {
            final InputDevice d = ev.getDevice();
            // the right stick is AXIS_Z / AXIS_RZ on most controllers, AXIS_RX / AXIS_RY on some
            // (Xbox-style pads over some drivers): whichever the device has
            final boolean rxry = !hasAxis(d, MotionEvent.AXIS_Z, source) && hasAxis(d, MotionEvent.AXIS_RX, source);
            final float rx = axis(ev, d, rxry ? MotionEvent.AXIS_RX : MotionEvent.AXIS_Z);
            final float ry = axis(ev, d, rxry ? MotionEvent.AXIS_RY : MotionEvent.AXIS_RZ);
            final float lt = Math.max(axis(ev, d, MotionEvent.AXIS_LTRIGGER), axis(ev, d, MotionEvent.AXIS_BRAKE));
            final float rt = Math.max(axis(ev, d, MotionEvent.AXIS_RTRIGGER), axis(ev, d, MotionEvent.AXIS_GAS));
            try
            {
                nativePadAxes(axis(ev, d, MotionEvent.AXIS_X), axis(ev, d, MotionEvent.AXIS_Y), rx, ry,
                              ev.getAxisValue(MotionEvent.AXIS_HAT_X), ev.getAxisValue(MotionEvent.AXIS_HAT_Y), lt, rt);
                return true;   // ours (Android then makes no D-pad keys of it)
            }
            catch (UnsatisfiedLinkError e) { }
        }
        return super.dispatchGenericMotionEvent(ev);
    }
}
