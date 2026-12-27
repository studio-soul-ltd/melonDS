/*
    Duotone: which key and which controller button does what (GPL-3.0, same as melonDS). Duotone's
    docs/EMULATOR_UI.md "Key and controller bindings".

    The logic only: the actions (the twelve DS buttons, melonDS's hotkeys, Duotone's own keys),
    their defaults, the names of keys and buttons, what a new binding takes away from which action,
    and hearing a button on a controller. No drawing, no window, no SDL: the page that shows it is
    KeyBindingsPage.h, the keyboard and the controller are EmuInstanceInput.cpp, the settings file
    Config.cpp. Unit tests: tests/KeyBindingsTests.cpp.

    A code is what the settings file holds ([Instance0.Keyboard] / [Instance0.Joystick]):
      - None (-1): nothing, on purpose. An action the file has no line for was never set, and gets
        its default (FillUnset).
      - the keyboard: a Qt key code; Right on a right-hand Shift / Ctrl / Alt, Qt's KeypadModifier
        on a key of the number pad. A hotkey can be a key with others held (Ctrl+F, Qt's modifiers
        on it): melonDS's own input settings write those, our page never does.
      - a controller: a button in the low 16 bits (NoButton: none; Hat: a hat's direction, 0-15 the
        hat << 4 | 1 up, 2 right, 4 down, 8 left) and / or a stick or trigger (Axis | its number
        << 24 | 0 up to positive, 1 negative, 2 a trigger << 20): melonDS's own codes, numbers as
        the controller sends them. With ByLayout the numbers are SDL's instead
        (SDL_GameControllerButton / Axis: 0 A, 1 B ... 9 L, 10 R; 4 the left trigger, 5 the right),
        the same place on every controller SDL knows (AsRead: on one it doesn't): a raw 6 is + on a Switch Pro Controller and
        View on an Xbox one. The defaults and the page write these.
*/
#ifndef KEYBINDINGS_H
#define KEYBINDINGS_H

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include <QString>
#include <Qt>

// The hotkeys, in the order of their bits in EmuInstance's masks (add at the end). Duotone's own pages
// are HK_RouteDex to HK_DebugReport (KeyBindings::IsPage)
enum
{
    HK_Lid = 0,
    HK_Mic,
    HK_Pause,
    HK_Reset,
    HK_FastForward,
    HK_FrameLimitToggle,
    HK_FullscreenToggle,
    HK_SwapScreens,
    HK_SwapScreenEmphasis,
    HK_SolarSensorDecrease,
    HK_SolarSensorIncrease,
    HK_FrameStep,
    HK_PowerButton,
    HK_VolumeUp,
    HK_VolumeDown,
    HK_SlowMo,
    HK_FastForwardToggle,
    HK_SlowMoToggle,
    HK_GuitarGripGreen,
    HK_GuitarGripRed,
    HK_GuitarGripYellow,
    HK_GuitarGripBlue,
    HK_RouteDex,
    HK_StatTraining,
    HK_DuotoneMenu,
    HK_DebugReport,
    HK_AffixNumbers,    // held: the affixes' grades and numbers show (AffixLines.h)
    HK_MAX
};

namespace KeyBindings
{
enum Device : int { Keyboard, Controller, Devices };

constexpr int Buttons = 12;                    // the DS's: A B Select Start Right Left Up Down R L X Y
constexpr int Actions = Buttons + HK_MAX;      // then the hotkeys: Buttons + HK_...
constexpr bool IsPage(int hotkey) { return hotkey >= HK_RouteDex && hotkey <= HK_DebugReport; }   // opens one of Duotone's pages
// A hotkey that does something for as long as it is held (the others: once a press)
constexpr bool IsHeld(int hotkey)
{
    return hotkey == HK_Mic || hotkey == HK_FastForward || hotkey == HK_SlowMo || hotkey == HK_PowerButton || hotkey == HK_VolumeUp
        || hotkey == HK_VolumeDown || (hotkey >= HK_GuitarGripGreen && hotkey <= HK_GuitarGripBlue) || hotkey == HK_AffixNumbers;
}

constexpr int None = -1;
constexpr int Right = int(0x80000000u);                 // (keyboard) the right-hand Shift / Ctrl / Alt
constexpr int NoButton = 0xFFFF, Hat = 0x100, Axis = 0x10000, ByLayout = 0x20000;   // (controller)

// The computers, where a key goes by another name or another Qt code
enum class System { Mac, Windows, Linux };
#ifdef __APPLE__
constexpr System ThisSystem = System::Mac;
#elif defined(_WIN32)
constexpr System ThisSystem = System::Windows;
#else
constexpr System ThisSystem = System::Linux;
#endif
// The key that says Ctrl or Control: on a Mac Qt calls Command Control, and Control Meta
constexpr int ControlKey(System s = ThisSystem) { return s == System::Mac ? int(Qt::Key_Meta) : int(Qt::Key_Control); }
constexpr int ControlHeld(System s = ThisSystem) { return s == System::Mac ? int(Qt::MetaModifier) : int(Qt::ControlModifier); }

struct Action
{
    const char* config;     // its name in the settings file
    const char* name;       // on the page
    const char* help;       // ... in its help strip
    int key, pad;           // the defaults
    bool needed;            // the menus can't be used without it: never left empty by the page
};
const Action& Info(int action);

// --- names -------------------------------------------------------------------------------------

// The kinds of controller: whose names and pictures the buttons have (one we don't know: Xbox)
enum class PadStyle { Xbox, PlayStation, Nintendo };
constexpr int PadStyles = 3;
PadStyle StyleOf(int type, int vendor);        // SDL_GameControllerType; by the USB vendor when SDL has no type for it
const char* StyleName(PadStyle style);         // "Xbox", "PlayStation", "Switch"

// The button beside the sticks that takes a picture on most controllers: Xbox's Share, Switch's
// Capture, and, as there is none that is SDL's own on a PlayStation one, its touch pad. SDL numbers
// the touch pad 20 and a PS5's microphone button 15: those two are the other way round in our codes.
constexpr int Extra = 15, TouchPad = 20;
int ButtonNumber(int button, PadStyle style);  // SDL's number <-> ours (its own inverse)
// SDL2 over SDL3 (sdl2-compat) answers "is A down" by the letter on a pad with Nintendo's letters, but says of
// the controller's own numbers (its description) what they are by place: this puts the letter right
int ByLetter(int button);                      // A <-> B, X <-> Y

// The controller in use
struct PadFacts
{
    bool there = false;
    int id = -1;                               // SDL's, a new one each time one is connected
    PadStyle style = PadStyle::Xbox;
    bool known = false;                        // ... its real kind, not the one an unknown one is shown as
    QString name;                              // SDL's
    uint32_t buttons = ~0u;                    // our button numbers it has (all, when SDL doesn't know it)
    bool has(int code) const;                  // it can press this code
    bool operator!=(const PadFacts& o) const { return there != o.there || id != o.id || style != o.style || known != o.known || name != o.name || buttons != o.buttons; }
};

QString KeyName(int code, System system = ThisSystem);   // "Tab", "Shift", "Right Shift", "Numpad 4", "Ctrl+F"; None: ""
QString PadName(int code, PadStyle style);     // "ZR", "D-pad / stick up"; raw: "Button 5"
QString Name(Device device, int code, PadStyle style);
// The pictures of a controller's code (PadPictures.h: "a", "l2", "stick"): none for one without
std::vector<const char*> PadPictureNames(int code);
QString BesidePicture(const QString& name);    // the name next to its picture: "Up" for "Left stick up"
int Shared(Device device, int code, int other);   // the part of `code` that `other` is on too (None: nothing)

// The code of a key event (Qt's key, modifiers and whether it is a right-hand Shift / Ctrl / Alt):
// the key alone, whatever is held with it
int KeyCode(int qtKey, int modifiers, bool right);
bool IsModifier(int code);                     // a Shift, Ctrl, Alt ... alone
int HeldWith(int code);                        // the modifiers a combination wants held (Ctrl+F: Qt's Ctrl); 0: a key alone

// --- a controller's own numbers -----------------------------------------------------------------

// What SDL makes of one of the controller's own inputs: a button (1 while it is down), a hat's
// direction (the same) or a part of an axis turns into a button, or a part of an axis, by layout.
struct PadBind
{
    struct Range { int from = 0, to = 0; };    // let go .. all the way: to < from is an axis turned round
    enum Input { Button, HatWay, AxisPart } input = Button;
    int number = 0;                            // the controller's button, hat or axis
    int ways = 0;                              // (HatWay) SDL's bits: 1 up, 2 right, 4 down, 8 left
    Range in;                                  // (AxisPart)
    bool toAxis = false;
    int output = 0;                            // SDL's button, or its axis
    Range out;                                 // (toAxis)
};
constexpr PadBind::Range FullAxis{-32768, 32767}, UpperHalf{0, 32767}, LowerHalf{0, -32768};
constexpr bool IsTrigger(int axis) { return axis == 4 || axis == 5; }   // (by layout: it gives the upper half only)
// SDL's own description of a controller, read as SDL does (SDL_GameControllerMapping: "guid,name,a:b0,
// dpup:-a1,lefttrigger:b6,righty:a3~,+leftx:h0.2,..."). What isn't an input is passed over; empty: nothing in it
std::vector<PadBind> ParseMapping(const QString& mapping);
// Its lowest button is a B (Nintendo's letters), by that description or else by SDL's type for it:
// SDL3's own answer (SDL_UpdateGamepadFaceStyle), which sdl2-compat turns A / B and X / Y round for
bool HasSwitchLetters(const QString& mapping, int type);

// How the controller in use reads by layout
struct PadLayout
{
    enum { NoPad, Unknown, Known } pad = NoPad;   // no controller; one that isn't SDL's GameController; one that is
    std::vector<PadBind> binds;                // Known: in SDL's order (the first that fits counts), output buttons in our numbers
};
// What SDL says of a controller it knows
struct SdlPad
{
    QString mapping;
    int type = 0;                              // SDL_GameControllerType
    PadStyle style = PadStyle::Xbox;
    bool overSdl3 = false;                     // SDL2 is sdl2-compat: its mapping has the face buttons by place, SDL2's own by letter
    bool dpadIsHat = false;                    // SDL's bind of D-pad up is a hat (SDL3 corrects an old description so, in its binds alone)
};
PadLayout KnownLayout(const SdlPad& pad);
// `code` by layout: what each part of it does, pushed all the way, is by layout. As it was when SDL
// makes nothing of a part, or two different buttons of the two parts (a code has room for one)
int ToLayout(int code, const PadLayout& layout);   // `code` by layout; as it was when a part isn't known
// What a code of the settings file is on this controller: the one answer for the page, the names on
// every screen and "who has this button" (two codes are the same button only in the same numbers). Known:
// by layout. Unknown: the controller's own numbers, a code by layout read as one of them, which for
// many is the same button; but no Home and no triggers, where it often isn't (5 is a shoulder button
// there, 4 and 5 can be a stick, which would pause the game or speed it up). No controller: as it is.
int AsRead(int code, const PadLayout& layout);
// ... and what is asked of the controller while playing: the same button. On a known one the file's own
// code: it plays as it always did, whatever SDL's description of the controller says or leaves out
int AsPlayed(int code, const PadLayout& layout);

// --- the bindings -------------------------------------------------------------------------------

using Codes = std::array<int, Actions>;

// What binding `code` to `action` means for the others, asked before it is done
struct Plan
{
    int code = None;             // what the action gets (a D-pad direction keeps its stick)
    std::vector<int> holders;    // the actions that have (a part of) it now
    bool take = true;            // the holders can lose it: none of them would be left without one it needs
    bool swap = false;           // one holder, and it can have the action's old one instead
};

// Whether the player gave one way of a stick to something: axis = its number as the codes with ByLayout have it,
// own = as the controller itself numbers it (-1: not known). A direction that is on its stick as the controller
// comes isn't meant; one the player put there is
bool StickGiven(const Codes& pad, int axis, int own, bool negative);
// The D-pad's direction `action` has the way of the stick it comes with
bool HasOwnStick(const Codes& pad, int action);

struct Bindings
{
    std::array<Codes, Devices> codes;

    static Bindings Defaults();
    int at(Device d, int action) const { return codes[d][action]; }
    std::vector<int> holders(Device d, int code, int except) const;   // the actions that share a key / button with `code`
    // The menus can't be used (or, with no X, not even opened) without it. giving: an action about to get a key
    bool needs(Device d, int action, int giving = None) const;
    Plan plan(Device d, int action, int code) const;
    void take(Device d, int action, const Plan& p);    // the action gets it, the holders lose it
    void swap(Device d, int action, const Plan& p);    // ... the one holder gets the action's old one
    bool clear(Device d, int action);                  // false: needed, so kept
};

// How a screen tells the player what to press for an action, "Shift: numbers": the key's name, or the
// controller's button while that is what they play with (EmuInstance::controlHint, from a screen
// AppShellHost::controlHint). Its pictures: PadPictures::paint, the name when there are none.
struct Hint
{
    Device device = Keyboard;
    QString name;                              // empty: nothing is on it
    std::vector<const char*> pictures;         // PadPictureNames; none for a key
    PadStyle style = PadStyle::Xbox;
    int code = None;                           // ... on that device
};
Hint HintFor(const Bindings& b, const PadFacts& pad, bool padInUse, int action);

// What a settings file says of each action: nothing (never set), None (cleared) or a code
using Stored = std::array<std::optional<int>, Actions>;
// Gives what was never set its default, unless another action has that key already (then None).
//   first: this file comes from before the defaults (Duotone.KeyDefaultsDone not in it), when every
//          read wrote -1 for what wasn't set: a device with nothing bound at all was never set.
//          One with anything bound is the player's, and stays as it is.
//   A controller's line with the controller's own numbers in it (an older file, melonDS's own input
//          settings): nothing here can tell which of its buttons a default would land on, so what was
//          never set stays None. The player gives it a button on the page.
//   desk:  a computer; a phone has no DS buttons on keys (only the pages' letters)
void FillUnset(Stored& stored, Device d, bool first, bool desk);
// The touch screen's key was Shift until Shift became the affix numbers' (Playwright, 2026-12-23). A file that
// still has it there gets Ctrl instead, unless another action has Ctrl: then Shift stays the touch
// screen's (and the affix numbers get no key: FillUnset). Once a file (Duotone.TouchKeyMoved), before
// FillUnset; the right-hand Shift, or any other key, was somebody's choice and stays.
void MoveTouchKey(Stored& keys, System system = ThisSystem);

// --- hearing a controller -----------------------------------------------------------------------

// Everything a controller reports at one moment
struct PadReading
{
    bool byLayout = false;                     // SDL's numbers (else the controller's own)
    uint64_t buttons = 0;
    std::array<int16_t, 16> axes{};
    std::array<uint8_t, 4> hats{};             // SDL's bits: 1 up, 2 right, 4 down, 8 left
    int walkX = -1, walkY = -1;                // the axes of the stick that walks (IronStick): never bound
};

// Waits for one new button, trigger or stick. The controller plays nothing from start() until it is
// let go of after the end (busy), so the button that began it and the one it caught do nothing else.
class PadCapture
{
public:
    void start() { state = Letting; }
    void stop() { if (state != Off) state = Leaving; }
    bool listening() const { return state == Letting || state == Listening; }
    bool busy() const { return state != Off; }
    std::optional<int> feed(const PadReading& r);   // each frame while busy; the code, once
    void lost() { if (state == Leaving) state = Off; }   // no controller to let go of
private:
    enum State { Off, Letting, Listening, Leaving } state = Off;
    std::array<int16_t, 16> rest{};
    bool idle(const PadReading& r);
};
}

#endif
