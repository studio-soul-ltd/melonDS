// Duotone: the analog stick and grid movement (2026-12-02, docs/CONTROLLER.md).
//
// Black 2 is played on a grid: one press = one tile. This file turns
//   - a controller's analog stick into one D-pad direction (a radial dead zone, four ways by the
//     longer axis, with hysteresis so a diagonal never flickers between two directions), and
//     optionally into how far it's pushed: a light push only turns the player, a medium one walks,
//     a full one runs (B held for the game);
//   - real-time presses into what the game should see, so the controls feel the same at any
//     emulation speed: in fast forward a short tap is exactly one tile (or a turn), a hold keeps
//     walking, a release stops at the next tile; in menus a held direction repeats in real time
//     (first after 300 ms, then every 90 ms), not once per handful of emulated frames.
//
// The logic here is plain C++ with no Qt or melonDS types, so tests/test_ironstick.py compiles it
// alone (emulator/tests/ironstick_test.cpp). IronStick.cpp feeds it from the game each frame.
#pragma once

#include <cmath>
#include <cstdint>

namespace IronStick
{

// Directions, numbered like the game's facing (FieldActor +0x18) and an NPC's facing
enum Dir : int { None = -1, Up = 0, Down = 1, Left = 2, Right = 3 };

// DS key bits of a direction (the key mask: A B Select Start Right Left Up Down R L X Y)
inline uint32_t DirBit(int d)
{
    switch (d)
    {
    case Up: return 1u << 6;
    case Down: return 1u << 7;
    case Left: return 1u << 5;
    case Right: return 1u << 4;
    default: return 0;
    }
}
const uint32_t DpadBits = 0xF0, BitB = 1u << 1;

// How far the stick is pushed (only used with "push strength" on)
enum Band : int { Light = 0, Walk = 1, Run = 2 };

struct Settings
{
    bool stick = true;          // the analog stick moves the player / walks menus
    int side = 0;               // 0 the left stick, 1 the right
    float deadzone = 0.25f;     // radial: below this the stick is at rest
    bool strength = true;       // light push = turn, medium = walk, full = run
    bool exactFF = true;        // fast forward: tile-exact steps, menus repeat in real time
    bool slowStart = true;      // ... and an undecided press runs at the game's speed (Output::slow); IRON_NO_TAP_SLOW=1 = off
    // a controller on Android (AndroidPad below; the PC's buttons are SDL's bindings)
    bool padByLabel = false;    // face buttons by their printed letter (else by place, like the DS)
    bool padHidesTouch = true;  // a controller in use hides the on-screen buttons
    // the phone's on-screen left side (TouchStick below, TouchControls): 0 the D-pad, 1 a stick
    // where the thumb lands (floating), 2 a stick that stays put; its look: 0 glass (the other
    // buttons' white see-through), 1 Duo (dark panel, blue-to-pink rim)
    int touchStick = 0;
    int touchLook = 0;
    bool touchSolid = false;    // every on-screen button solid instead of see-through (TouchControlsLook.h; today's look hasn't got it)
};

// ---- the stick -> a direction --------------------------------------------------------------

// The mapper keeps its last answer: the axis it's on stays until the other axis is clearly longer
// (by `Switch` times: a diagonal at 45 degrees keeps the direction it had), a push stays on until
// it falls below 85% of the dead zone, and the band has a small margin both ways.
struct Mapper
{
    static constexpr float Switch = 1.35f;      // the other axis must be 35% longer to take over (~53.5 degrees)
    static constexpr float Release = 0.85f;     // released below 85% of the dead zone
    static constexpr float WalkAt = 0.45f, RunAt = 0.85f, Margin = 0.04f;   // of the push past the dead zone

    int dir = None;
    int band = Walk;
    float push = 0;             // 0 at the dead zone .. 1 at the rim

    // x right, y down, each -1 .. 1 (SDL's axes); returns the direction
    int update(float x, float y, float deadzone)
    {
        float r = std::sqrt(x * x + y * y);
        if (r > 1) { x /= r; y /= r; r = 1; }
        const float on = deadzone, off = deadzone * Release;
        if (r < (dir == None ? on : off)) { dir = None; band = Walk; push = 0; return dir; }
        const bool fresh = dir == None;
        const float ax = std::fabs(x), ay = std::fabs(y);
        bool horizontal;
        if (dir == Left || dir == Right) horizontal = !(ay > ax * Switch);
        else if (dir == Up || dir == Down) horizontal = ax > ay * Switch;
        else horizontal = ax >= ay;
        dir = horizontal ? (x > 0 ? Right : Left) : (y > 0 ? Down : Up);
        push = deadzone < 1 ? std::fmin(1.f, std::fmax(0.f, (r - deadzone) / (1 - deadzone))) : 1.f;
        // bands with a margin: up a band past its line + Margin, down below its line - Margin
        // (a fresh push takes its band straight away)
        const int raw = push >= RunAt ? Run : push >= WalkAt ? Walk : Light;
        if (fresh) band = raw;
        else
        {
            while (band < Run && push >= (band == Light ? WalkAt : RunAt) + Margin) band++;
            while (band > Light && push < (band == Run ? RunAt : WalkAt) - Margin) band--;
        }
        return dir;
    }
};

// ---- real time -> the game's frames ----------------------------------------------------------

// Where the player is: on the map and free to walk (no event, none of our overlays), in a menu /
// anything else (lists, the battle screen, our panels), or a screen that wants the D-pad as it is
// (stat training's games: held directions are part of them)
enum Context : int { Field = 0, Menu = 1, Raw = 2 };

struct Input
{
    double nowMs = 0;           // real time (a steady clock)
    int dir = None;             // what the player holds: the stick's direction, else the D-pad's
    int band = Walk;            // the stick's band (the D-pad: Walk)
    bool stick = false;         // the direction comes from the stick
    bool fast = false;          // the emulator runs faster than the game's speed (fast forward)
    int context = Menu;
    int facing = None;          // the player's facing (Field), None = unknown
    bool posKnown = false;      // the player's tile as the actor has it (GPos: moves when a step starts)
    int gx = 0, gz = 0;
};

struct Output
{
    int dir = None;             // the direction the game gets this frame
    bool run = false;           // B held for the game (full push)
    // fast forward only: the press is still undecided (a tap or a hold? the first HoldMs), so the
    // emulator runs at the game's own speed meanwhile (EmuThread). Held at fast forward's speed the
    // game's first step is over in a few real milliseconds and the walk then stood still until the
    // press counted as a hold (a stutter at the start of every move); at the game's speed the first
    // tile just walks on, and a hold then goes on at fast forward's speed from where it is.
    bool slow = false;
};

// What the game needs, measured in a test window (2026-12-02, tools/debug/analog_stick.py
// measure; the player's FieldActor action +0x26): facing another way, a press of one frame turns
// the player (action 0x24-0x27 up / down / left / right, 8 frames); still held on the 9th frame
// the turn becomes a step (walk 0x0C-0x0F, 16 frames; run 0x58-0x5B, 8), which then runs by itself
// to the next tile; facing that way, a press steps at once. Against a wall: 0x1C-0x1F (a bump).
struct Shaper
{
    static constexpr int TurnWalkFrames = 9;        // held this many frames, a turn becomes a step
    static constexpr double HoldMs = 170;           // a press longer than this (real time) is a hold
    static constexpr double RejoinMs = 120;         // pressed again this soon after a hold let go = still that walk
    static constexpr int ReleaseGrace = 24;         // frames a released tap still waits for its step
    static constexpr int TurnFrames = 4;            // a light push presses at most this long (1 frame turns)
    static constexpr double RepeatFirstMs = 300, RepeatMs = 90;   // menus
    static constexpr int PulseDown = 3, PulseUp = 2;               // a menu press: frames down, then up

    enum Phase { Idle, Tap, Hold };
    int ctx = -1;
    // the field
    Phase phase = Idle;
    int cur = None;
    bool curRun = false;
    double tapStart = 0;
    int startFacing = None, startX = 0, startZ = 0;
    bool startKnown = false, stepSeen = false, turnSeen = false;
    double releasedMs = -1;     // the tap's real length, once released
    double holdEndMs = -1e9;    // when the last hold let go (real time)
    int grace = 0;
    int turnPressed = 0, turnDir = None;
    // menus
    int pulseDir = None, pulseCount = 0, pulseDown = 0, pulseUp = 0;
    double nextPulse = 0;

    void reset()
    {
        phase = Idle; cur = None; curRun = false; holdEndMs = -1e9; stepSeen = turnSeen = false; releasedMs = -1; grace = 0;
        turnPressed = 0; turnDir = None;
        pulseDir = None; pulseCount = 0; pulseDown = pulseUp = 0;
    }

    // a real time span as the game's frames at its own speed (59.83 fps; 60 is close enough)
    static double framesOf(double ms) { return ms * 60.0 / 1000.0; }

    // the field: the tap's job is done (a step started, or a short tap that only turned)
    bool tapDone(double heldMs) const
    {
        if (stepSeen) return true;
        return turnSeen && framesOf(heldMs) < TurnWalkFrames;
    }

    Output step(const Input& in, const Settings& s)
    {
        if (in.context != ctx) { reset(); ctx = in.context; }
        Output out;
        if (in.context == Raw) { out.dir = in.dir; return out; }
        if (in.context == Menu) return menu(in, s);

        // ---- the field ----
        const bool strength = in.stick && s.strength;
        if (strength && in.dir != None && in.band == Light)
        {
            // a light push: turn to face that way, never step
            if (phase == Hold) holdEndMs = in.nowMs;   // (a stick swept round through the middle)
            phase = Idle;
            if (in.dir != turnDir) { turnDir = in.dir; turnPressed = 0; }
            if (in.facing != None && in.facing != in.dir && turnPressed < TurnFrames)
            {
                turnPressed++;
                out.dir = in.dir;
            }
            return out;
        }
        turnDir = None;
        const bool run = strength && in.band == Run;
        if (!(in.fast && s.exactFF))
        {
            phase = Idle;
            out.dir = in.dir;
            out.run = run && in.dir != None;
            return out;
        }

        // fast forward, tile-exact
        auto observe = [&]() {
            if (in.posKnown && startKnown && (in.gx != startX || in.gz != startZ)) stepSeen = true;
            if (in.facing != None && in.facing == cur && startFacing != cur) turnSeen = true;
        };
        if (in.dir == None)
        {
            if (phase == Tap)
            {
                if (releasedMs < 0) releasedMs = in.nowMs - tapStart;
                observe();
                if (!tapDone(releasedMs) && grace++ < ReleaseGrace)
                {
                    out.dir = cur;
                    out.run = curRun;
                    return out;
                }
            }
            if (phase == Hold) holdEndMs = in.nowMs;
            phase = Idle;
            cur = None;
            return out;
        }
        // already walking: a new direction, or a press straight after letting go (a thumb rolling
        // across the D-pad, the stick passing the dead zone), walks on at fast forward's speed. As
        // a fresh tap it ran at the game's speed for HoldMs on every turn: a stutter each time the
        // player changed direction (the lead's phone, 2026-12-05)
        if (phase == Hold && in.dir != cur) cur = in.dir;
        else if (phase == Idle && in.nowMs - holdEndMs < RejoinMs)
        {
            phase = Hold;
            cur = in.dir;
        }
        else if (phase == Idle || in.dir != cur)
        {
            phase = Tap;
            cur = in.dir;
            tapStart = in.nowMs;
            startFacing = in.facing;
            startKnown = in.posKnown;
            startX = in.gx; startZ = in.gz;
            stepSeen = turnSeen = false;
            releasedMs = -1;
            grace = 0;
        }
        curRun = run;
        if (phase == Tap)
        {
            const double held = in.nowMs - tapStart;
            if (held >= HoldMs) phase = Hold;
            else
            {
                observe();
                out.slow = s.slowStart;
                // at fast forward's speed the step runs by itself; wait to see if it's a hold. At
                // the game's speed (slow) the press goes straight through, as at 1x: released
                // during the first step (a run's 8 frames are shorter than HoldMs) the walk stood
                // still until the press counted as a hold (2026-12-05, card 86cqny7k)
                if (tapDone(held) && !out.slow) return out;
                out.dir = cur;
                out.run = run;
                return out;
            }
        }
        out.dir = cur;
        out.run = run;
        return out;
    }

    // menus: a held direction is pressed in short pulses, at real-time intervals
    Output menu(const Input& in, const Settings& s)
    {
        Output out;
        const bool pace = in.stick ? s.stick : (in.fast && s.exactFF);
        if (!pace) { out.dir = in.dir; pulseDir = None; return out; }
        if (pulseDown > 0)   // (a pulse always finishes, so the game sees a whole press)
        {
            pulseDown--;
            out.dir = pulseDir;
            if (pulseDown == 0) pulseUp = PulseUp;
            return out;
        }
        if (pulseUp > 0) { pulseUp--; return out; }
        if (in.dir == None) { pulseDir = None; return out; }
        if (in.dir != pulseDir) { pulseDir = in.dir; pulseCount = 0; nextPulse = in.nowMs; }
        if (in.nowMs >= nextPulse)
        {
            nextPulse = in.nowMs + (pulseCount == 0 ? RepeatFirstMs : RepeatMs);
            pulseCount++;
            pulseDown = PulseDown - 1;
            out.dir = pulseDir;
            if (pulseDown == 0) pulseUp = PulseUp;
        }
        return out;
    }
};

// ---- a controller on Android (docs/CONTROLLER.md "Android") ----------------------------------
//
// Qt for Android has no gamepad module and the SDL shim has no joysticks, so the app's activity
// (android/package/src/com/duotone/melonds/DuotoneActivity.java) reads the controller itself and
// hands its state over through JNI (IronStick.cpp): the buttons as Android's key codes, the axes
// as MotionEvent values with the device's flat area already zeroed. PadKeyBit names a key code's
// bit, PadToDS turns the held bits + the hat into the DS key mask's bits (active high here).

enum PadBit : uint32_t
{
    PadSouth = 1u << 0, PadEast = 1u << 1, PadWest = 1u << 2, PadNorth = 1u << 3,   // BUTTON_A / B / X / Y
    PadL1 = 1u << 4, PadR1 = 1u << 5, PadL2 = 1u << 6, PadR2 = 1u << 7,
    PadStart = 1u << 8, PadSelect = 1u << 9, PadThumbL = 1u << 10, PadThumbR = 1u << 11, PadMode = 1u << 12,
    PadUp = 1u << 13, PadDown = 1u << 14, PadLeft = 1u << 15, PadRight = 1u << 16,
};

// Android's KeyEvent.KEYCODE_* -> a PadBit (0 = not a controller key we use)
inline uint32_t PadKeyBit(int keyCode)
{
    switch (keyCode)
    {
    case 96: return PadSouth;    // KEYCODE_BUTTON_A (the bottom face button)
    case 97: return PadEast;     // KEYCODE_BUTTON_B (right)
    case 99: return PadWest;     // KEYCODE_BUTTON_X (left)
    case 100: return PadNorth;   // KEYCODE_BUTTON_Y (top)
    case 102: return PadL1;
    case 103: return PadR1;
    case 104: return PadL2;
    case 105: return PadR2;
    case 106: return PadThumbL;
    case 107: return PadThumbR;
    case 108: return PadStart;
    case 109: return PadSelect;
    case 110: return PadMode;
    case 19: return PadUp;       // KEYCODE_DPAD_* (a controller's D-pad as keys)
    case 20: return PadDown;
    case 21: return PadLeft;
    case 22: return PadRight;
    default: return 0;
    }
}

// The held controller bits + the hat (-1 .. 1) -> DS key bits (A B Select Start Right Left Up Down
// R L X Y = bits 0-11, 1 = held). By place (default): the DS's A is the right face button, B the
// bottom one, X the top, Y the left (a Nintendo layout reads the same letters there; an Xbox-style
// pad's bottom "A" is then the DS's B). By label: Android's BUTTON_A = DS A, and so on.
inline uint32_t PadToDS(uint32_t bits, float hatX, float hatY, bool byLabel)
{
    uint32_t ds = 0;
    const uint32_t A = 1u << 0, B = 1u << 1, X = 1u << 10, Y = 1u << 11;
    if (bits & PadSouth) ds |= byLabel ? A : B;
    if (bits & PadEast) ds |= byLabel ? B : A;
    if (bits & PadWest) ds |= byLabel ? X : Y;
    if (bits & PadNorth) ds |= byLabel ? Y : X;
    if (bits & PadSelect) ds |= 1u << 2;
    if (bits & PadStart) ds |= 1u << 3;
    if (bits & PadR1) ds |= 1u << 8;
    if (bits & PadL1) ds |= 1u << 9;
    if ((bits & PadRight) || hatX > 0.5f) ds |= DirBit(Right);
    if ((bits & PadLeft) || hatX < -0.5f) ds |= DirBit(Left);
    if ((bits & PadUp) || hatY < -0.5f) ds |= DirBit(Up);
    if ((bits & PadDown) || hatY > 0.5f) ds |= DirBit(Down);
    return ds;
}

// How fast the stick that doesn't walk scrolls a page: -1 (up) .. 1 (down), from 0 at the dead zone's edge.
// Pushed further sideways than up or down it doesn't
inline float ScrollPush(float x, float y, float deadzone)
{
    const float push = std::fabs(y), over = push - deadzone;   // (not "far": windows.h defines that away)
    if (over <= 0 || push < std::fabs(x) || deadzone >= 1) return 0;
    return std::copysign(std::fmin(1.f, over / (1 - deadzone)), y);
}

// A stick's axis inside the device's flat area (its own rest wobble, InputDevice.MotionRange
// getFlat) is 0; outside it the value is kept (IronStick's radial dead zone does the rest, as on
// the PC, where SDL's raw values go in)
inline float PadFlat(float v, float flat)
{
    return std::fabs(v) <= flat ? 0.f : std::fmax(-1.f, std::fmin(1.f, v));
}

// shortens the vector (dx, dy) to `max` when it is longer, keeping its direction
inline void ClampLength(float& dx, float& dy, float max)
{
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d > max) { dx *= max / d; dy *= max / d; }
}


// ---- the on-screen stick (phone; TouchControls draws it, ScreenPanel feeds it fingers) --------
//
// One finger holds it. Its home is the base's resting place (the D-pad's, where the dashed ghost
// sits). Floating: the finger's landing point becomes the stick's centre (`ox / oy`, the maths),
// but never further than `HomeLeash` radii from home: a landing further out puts the centre at the
// nearest point within that leash, and the offset already pushes (as a fixed stick's off-centre
// landing does). The base is drawn at the centre, moved in only as far as needed to stay whole on
// the screen (`bx / by`), so a thumb landing at the edge doesn't start pushed. Fixed: the centre is
// home. Either way the centre stays put while the finger moves: past the radius the value clamps
// at 1 the way the finger points, so sliding the thumb back in reacts at once (Playwright
// 2026-12-21, card 9qbxwydp: a centre that followed the finger wandered over the whole screen).
// The value is x right / y down, -1 .. 1 inside the unit circle, exactly what a real stick hands
// IronStick.
struct TouchStick
{
    // how far a floating stick's centre may land from home, in stick radii: 2 = one stick-width,
    // room for a thumb that lands a little off without the stick leaving the left side
    static constexpr float HomeLeash = 2.0f;

    bool active = false;
    int finger = -1;
    float r = 0;                // the radius (window units)
    float hx = 0, hy = 0;       // home
    float leash = 0;            // how far the centre may be from home (0: fixed)
    float ox = 0, oy = 0;       // centre for the maths
    float bx = 0, by = 0;       // centre as drawn
    float x = 0, y = 0;         // the value

    // homeX / homeY: the base's resting place; minX..maxY: where the drawn base's centre may be
    // (the window less the radius, cutout, corners)
    void start(int id, float px, float py, float radius, bool floating, float homeX, float homeY,
               float minX, float minY, float maxX, float maxY)
    {
        active = true;
        finger = id;
        r = radius;
        hx = ox = bx = homeX; hy = oy = by = homeY;
        leash = floating ? HomeLeash * radius : 0;
        if (floating)
        {
            float dx = px - homeX, dy = py - homeY;
            ClampLength(dx, dy, leash);
            ox += dx; oy += dy;
            bx = std::fmin(std::fmax(ox, minX), std::fmax(minX, maxX));
            by = std::fmin(std::fmax(oy, minY), std::fmax(minY, maxY));
        }
        move(px, py);
    }
    void move(float px, float py)
    {
        if (!active || r <= 0) return;
        float dx = px - ox, dy = py - oy;
        ClampLength(dx, dy, r);
        x = dx / r; y = dy / r;
    }
    void end() { active = false; finger = -1; x = y = 0; }
};

}  // namespace IronStick
