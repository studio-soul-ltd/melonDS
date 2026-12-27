/*
    Duotone: the keys' and controller buttons' unit tests (KeyBindings.h; Duotone docs/EMULATOR_UI.md
    "Key and controller bindings"):
      - the defaults: Playwright's, both ways to fast forward among them, no key or button twice;
      - never set and cleared told apart: a new file, a file from before the defaults (all -1, the
        player's own, the pages' letters), one from after, a phone's;
      - names of keys and buttons, by layout and a controller's own numbers;
      - an older file on a controller with a D-pad on an axis, a trigger on a button, an axis turned
        round or half of one: the same button as a caught one, by its right name, played as before;
        whose letters are Nintendo's; an old description SDL3 corrects;
      - a new binding: free, on another action (swap, take, refused where the menus need it), a
        D-pad direction's stick kept, clearing;
      - the touch screen's key moved from Shift to Ctrl once, on each system, and when it isn't;
      - the keyboard (KeyboardInput.h): Shift or Ctrl held changes no other key, Ctrl alone acts when
        it is let go and not with another key or a click, the right-hand ones, nothing left held;
      - hearing a controller: what began it isn't heard, a trigger, a stick, the walking stick never,
        nothing played until it is let go.

        cmake --build <build> --target duotone-keybindings-tests && <build>/duotone-keybindings-tests
        (Duotone: make emulator-keybindings-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <Qt>

#include "KeyBindings.h"
#include "KeyboardInput.h"

using namespace KeyBindings;

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what.c_str());
}

void same(const QString& got, const char* want, const std::string& what)
{
    check(got == QString::fromUtf8(want), what + ": " + got.toStdString() + ", not " + want);
}

constexpr int A = 0, B = 1, Select = 2, Start = 3, Left = 5, Up = 6, L = 9;
constexpr int Hold = Buttons + HK_FastForward, Toggle = Buttons + HK_FastForwardToggle, Pause = Buttons + HK_Pause,
              RouteDex = Buttons + HK_RouteDex, Report = Buttons + HK_DebugReport, Training = Buttons + HK_StatTraining,
              Touch = Buttons + HK_SwapScreens, Numbers = Buttons + HK_AffixNumbers;
constexpr System Systems[] = {System::Mac, System::Windows, System::Linux};
constexpr int UpBoth = ByLayout | Axis | 1 << 24 | 1 << 20 | 11;   // D-pad up / left stick up

void defaults()
{
    const Bindings d = Bindings::Defaults();
    same(KeyName(d.at(Keyboard, A)), "J", "A's key");
    same(KeyName(d.at(Keyboard, Up)), "W", "Up's key");
    same(KeyName(d.at(Keyboard, Start)), "Enter", "Start's key");
    same(KeyName(d.at(Keyboard, Hold)), "Tab", "fast forward (hold)");
    same(KeyName(d.at(Keyboard, Toggle)), "Space", "fast forward (on / off)");
    same(KeyName(d.at(Keyboard, Buttons + HK_FullscreenToggle)), "F12", "full screen");
    check(d.at(Keyboard, Pause) == None, "Pause has no key");
    check(d.at(Keyboard, Touch) == ControlKey(), "the touch screen is on this computer's Ctrl");
    same(KeyName(ControlKey(System::Mac), System::Mac), "Control", "the touch screen on a Mac");
    same(KeyName(ControlKey(System::Windows), System::Windows), "Ctrl", "... on Windows");
    same(KeyName(ControlKey(System::Linux), System::Linux), "Ctrl", "... on Linux");
    same(KeyName(Qt::Key_Control, System::Mac), "Command", "Qt's Control on a Mac is Command");
    for (System s : Systems) same(KeyName(d.at(Keyboard, Numbers), s), "Shift", "the affix numbers");
    same(PadName(d.at(Controller, Touch), PadStyle::Xbox), "Right stick press", "the touch screen on a controller");
    same(PadName(d.at(Controller, Numbers), PadStyle::Xbox), "Left stick press", "the affix numbers on a controller");
    check(IsHeld(HK_AffixNumbers) && IsHeld(HK_FastForward) && !IsHeld(HK_SwapScreens) && !IsHeld(HK_FastForwardToggle), "what is held");
    check(!IsPage(HK_AffixNumbers) && IsPage(HK_RouteDex) && IsPage(HK_DebugReport) && !IsPage(HK_GuitarGripBlue), "what opens a page");
    same(PadName(d.at(Controller, Hold), PadStyle::PlayStation), "R2", "fast forward (hold) on a controller");
    same(PadName(d.at(Controller, Toggle), PadStyle::Nintendo), "ZL", "fast forward (on / off) on a controller");
    check(d.at(Controller, Up) == UpBoth, "Up is the D-pad and the left stick");
    for (int dev = 0; dev < Devices; dev++)
        for (int i = 0; i < Actions; i++)
        {
            check(d.holders(Device(dev), d.at(Device(dev), i), i).empty(), std::string("a default used twice: ") + Info(i).config);
            check(!Info(i).needed || d.at(Device(dev), i) != None, std::string("needed, with no default: ") + Info(i).config);
        }
}

void unset()
{
    const Bindings d = Bindings::Defaults();
    auto all = [](std::optional<int> c) { Stored s; s.fill(c); return s; };
    auto isDefault = [&](const Stored& s, Device dev) {
        for (int i = 0; i < Actions; i++) if (s[i] != d.at(dev, i)) return false;
        return true;
    };
    for (Device dev : {Keyboard, Controller})
    {
        Stored fresh;
        FillUnset(fresh, dev, true, true);
        check(isDefault(fresh, dev), "a new file gets the defaults");
        Stored never = all(None);
        FillUnset(never, dev, true, true);
        check(isDefault(never, dev), "a file from before with nothing bound was never set");
        Stored cleared = all(None);
        FillUnset(cleared, dev, false, true);
        check(cleared == all(None), "everything cleared after the defaults stays cleared");
        Stored again = fresh;
        again[Toggle] = None;
        const Stored was = again;
        FillUnset(again, dev, false, true);
        check(again == was, "one cleared stays cleared");
    }
    // the player's own from before: A on Z, the rest -1; the pages had no lines
    Stored own = all(None);
    own[A] = Qt::Key_Z;
    for (int i = Buttons + HK_RouteDex; i < Actions; i++) own[i].reset();
    FillUnset(own, Keyboard, true, true);
    check(own[A] == int(Qt::Key_Z) && own[B] == None && own[Toggle] == None, "a player's own bindings stay as they are, unbound ones too");
    check(own[RouteDex] == int(Qt::Key_P) && own[Report] == int(Qt::Key_F11), "the pages' letters go on working");
    check(own[Numbers] == int(Qt::Key_Shift), "the affix numbers, new, get their key");
    // Playwright's file: Pause on P, where P always opened the route Pokedex
    Stored lead = own;
    lead[Pause] = Qt::Key_P;
    lead[RouteDex].reset();
    lead[L] = Qt::Key_T;
    lead[Buttons + HK_StatTraining].reset();
    FillUnset(lead, Keyboard, true, true);
    check(lead[RouteDex] == int(Qt::Key_P) && lead[Pause] == int(Qt::Key_P), "P still opens the route Pokedex, Pause keeps it too");
    check(lead[Buttons + HK_StatTraining] == None, "a DS button on T keeps T for itself");
    // an action with no line, its default taken by the player
    Stored later = all(None);
    later[A] = Qt::Key_Space;
    later[Toggle].reset();
    later[Hold].reset();
    FillUnset(later, Keyboard, false, true);
    check(later[Toggle] == None && later[Hold] == int(Qt::Key_Tab), "a new action's default never lands on a used key");
    // a controller's own numbers in the file: which button is which isn't known here, so nothing new lands on one
    Stored raw = all(None);
    raw[A] = 1;
    raw[Toggle].reset();
    raw[Numbers].reset();
    FillUnset(raw, Controller, false, true);
    check(raw[A] == 1 && raw[Toggle] == None && raw[Numbers] == None, "a file with a controller's own numbers: a new action has no button");
    raw[A] = ByLayout | 1;
    raw[Numbers].reset();
    FillUnset(raw, Controller, false, true);
    check(raw[Numbers] == d.at(Controller, Numbers), "... one by layout: its default");
    Stored phone;
    FillUnset(phone, Keyboard, true, false);
    check(phone[A] == None && phone[RouteDex] == int(Qt::Key_P), "a phone: no DS buttons on keys, the pages' letters as before");
    check(phone[Numbers] == None && phone[Touch] == None, "... and no Shift or Ctrl");
}

// A file from before the affix numbers: the touch screen on its old default
void movedOnce()
{
    for (System s : Systems)
    {
        auto file = [&] {   // (what an app before this one saved: every line but the new one)
            Stored f;
            for (int i = 0; i < Actions; i++) f[i] = Bindings::Defaults().at(Keyboard, i);
            f[Touch] = int(Qt::Key_Shift);
            f[Numbers].reset();
            return f;
        };
        auto after = [&](Stored f) { MoveTouchKey(f, s); FillUnset(f, Keyboard, false, true); return f; };
        Stored f = after(file());
        check(f[Touch] == ControlKey(s) && f[Numbers] == int(Qt::Key_Shift), "Shift becomes Ctrl, the affix numbers get Shift");
        Stored was = f;
        f[Touch] = was[Touch] = int(Qt::Key_Shift);
        f[Numbers] = was[Numbers] = None;
        FillUnset(f, Keyboard, false, true);
        check(f == was, "put back on Shift later (no second move), it stays");

        f = file();
        f[B] = ControlKey(s);
        f = after(f);
        check(f[Touch] == int(Qt::Key_Shift) && f[B] == ControlKey(s) && f[Numbers] == None, "Ctrl is B's: the touch screen keeps Shift, the numbers get none");
        f = file();
        f[Touch] = int(Qt::Key_V);
        f = after(f);
        check(f[Touch] == int(Qt::Key_V) && f[Numbers] == int(Qt::Key_Shift), "a key of the player's own stays");
        f = file();
        f[Touch] = None;
        check(after(f)[Touch] == None, "none stays none");
        f = file();
        f[Touch] = int(Qt::Key_Shift) | Right;
        f = after(f);
        check(f[Touch] == (int(Qt::Key_Shift) | Right) && f[Numbers] == int(Qt::Key_Shift), "the right Shift was chosen: it stays, the left one is the numbers'");
        f = file();
        f[B] = int(Qt::Key_Shift);
        f[Touch] = int(Qt::Key_V);
        f = after(f);
        check(f[B] == int(Qt::Key_Shift) && f[Numbers] == None, "Shift is B's: the numbers get none");
        f = file();
        f[B] = int(Qt::Key_Shift);
        f = after(f);
        check(f[B] == int(Qt::Key_Shift) && f[Touch] == ControlKey(s) && f[Numbers] == None, "Shift was both's: B keeps it");
        f = file();
        f[B] = ControlKey(s) | Right;
        check(after(f)[Touch] == ControlKey(s), "the right Ctrl is another key");
    }
    Stored fresh;
    MoveTouchKey(fresh);
    check(fresh == Stored(), "a new file: nothing to move");
}

void keyboard()
{
    using Key = KeyboardInput::Key;
    const int shift = Qt::ShiftModifier, alt = Qt::AltModifier, numpad = Qt::KeypadModifier;
    auto bit = [](int action) { return 1u << (action < Buttons ? action : action - Buttons); };
    for (System s : Systems)
    {
        Codes keys = Bindings::Defaults().codes[Keyboard];
        keys[Touch] = ControlKey(s);
        const int ctrl = ControlHeld(s);
        const Key Shift{Qt::Key_Shift, shift}, Ctrl{ControlKey(s), ctrl}, ShiftUp{Qt::Key_Shift}, CtrlUp{ControlKey(s)};
        KeyboardInput k(s);
        auto press = [&](const Key& key) { k.heard(key); k.press(keys, key); };
        auto tap = [&](const Key& down, const Key& up) { press(down); return k.release(keys, up); };

        // the touch screen: when Ctrl comes up, alone
        press(Ctrl);
        check(k.down().hotkeys == 0, "Ctrl down: nothing yet");
        check(k.release(keys, CtrlUp) == bit(Touch), "Ctrl let go: the touch screen");
        check(k.release(keys, CtrlUp) == 0, "... once");
        check(tap({ControlKey(s), ctrl, true}, {ControlKey(s), 0, true}) == bit(Touch), "the right Ctrl too");
        press(Ctrl);
        k.heard({Qt::Key_O, ctrl});   // (the menu took it)
        check(k.release(keys, CtrlUp) == 0, "a shortcut with Ctrl leaves the touch screen alone");
        press(Ctrl);
        press({Qt::Key_Tab, ctrl});
        k.release(keys, {Qt::Key_Tab, ctrl});
        check(k.release(keys, CtrlUp) == 0 && k.down() == KeyboardInput::Does(), "Control+Tab too");
        press(Ctrl);
        k.forgetTap();
        check(k.release(keys, CtrlUp) == 0, "and Ctrl with a click");
        press(Ctrl);
        k.releaseAll();
        check(k.release(keys, CtrlUp) == 0, "and a window left meanwhile");
        press({Qt::Key_W});
        check(tap(Ctrl, CtrlUp) == bit(Touch) && k.down().buttons == bit(Up), "a direction held before it doesn't matter");
        k.release(keys, {Qt::Key_W});

        // the affix numbers: held, and in nobody's way
        press(Shift);
        check(k.down().hotkeys == bit(Numbers) && k.down().buttons == 0, "Shift down: the affix numbers");
        check(tap(Ctrl, {ControlKey(s), shift}) == bit(Touch), "the touch screen with Shift held");
        press({Qt::Key_J, shift});
        check(k.down().buttons == bit(A), "J is A with Shift held");
        press({Qt::Key_Backtab, shift});
        check(k.down().hotkeys == (bit(Numbers) | bit(Hold)), "Tab is fast forward with Shift held");
        check(k.release(keys, ShiftUp) == 0 && k.down().hotkeys == bit(Hold), "Shift let go first: only the numbers go");
        k.release(keys, {Qt::Key_Tab});
        k.release(keys, {Qt::Key_J});
        check(k.down() == KeyboardInput::Does(), "nothing left held");
        press({Qt::Key_Shift, shift, true});
        check(k.down().hotkeys == bit(Numbers), "the right Shift too");
        press(Shift);
        k.release(keys, {Qt::Key_Shift, shift, true});
        check(k.down().hotkeys == bit(Numbers), "both, one let go: still held");
        k.releaseAll();

        check(k.on(keys, {Qt::Key_J, ctrl}).buttons == bit(A) && k.on(keys, {Qt::Key_Space, ctrl}).hotkeys == bit(Toggle), "Ctrl held changes no key");
        check(k.on(keys, {Qt::Key_P, shift | ctrl}).hotkeys == bit(RouteDex), "nor do both");
        check(k.on(keys, {Qt::Key_P, alt}).hotkeys == 0, "with Alt it is somebody's shortcut");
        if (s == System::Mac) check(k.on(keys, {Qt::Key_P, int(Qt::ControlModifier)}).hotkeys == 0, "and with Command");

        // keys Qt calls something else with Shift held
        Codes mine = keys;
        mine[A] = Qt::Key_1;
        mine[Up] = Qt::Key_Up | numpad;   // (a Mac's arrow)
        check(k.on(mine, {Qt::Key_Up, numpad | shift}).buttons == bit(Up), "an arrow with Shift held");
        k.heard({Qt::Key_1, 0, false, 18});
        check(k.on(mine, {Qt::Key_Exclam, shift, false, 18}).buttons == bit(A), "1 is 1 with Shift held");
        k.press(mine, {Qt::Key_1, 0, false, 18});
        k.release(mine, {Qt::Key_Exclam, shift, false, 18});
        check(k.down().buttons == 0, "... and isn't left held");
        KeyboardInput unseen(s);
        mine[B] = Qt::Key_At;
        unseen.press(mine, {Qt::Key_At, shift, false, 19});
        unseen.release(mine, {Qt::Key_2, 0, false, 19});
        check(unseen.down().buttons == 0, "a key first seen with Shift held isn't left held either");

        // actions of their own on the right-hand keys, others on Shift and Ctrl
        mine = keys;
        mine[B] = Qt::Key_Shift | Right;
        check(k.on(mine, {Qt::Key_Shift, shift, true}) == (KeyboardInput::Does{bit(B), 0}), "the right Shift is B, not the numbers");
        check(k.on(mine, Shift) == (KeyboardInput::Does{0, bit(Numbers)}), "... the left one the numbers");
        mine[Touch] = Qt::Key_Shift;
        mine[Numbers] = None;
        k.heard(Shift);
        k.press(mine, Shift);
        check(k.down().hotkeys == 0 && k.release(mine, ShiftUp) == bit(Touch), "the touch screen on Shift: when it is let go");
        mine[RouteDex] = Qt::Key_Alt;
        k.heard({Qt::Key_Alt, alt});
        check(k.release(mine, {Qt::Key_Alt}) == bit(RouteDex), "a page on Alt opens so too");
        mine[Start] = ControlKey(s);
        k.heard(Ctrl);
        k.press(mine, Ctrl);
        check(k.down().buttons == bit(Start), "a DS button on Ctrl is held at once");
        k.release(mine, CtrlUp);
        // a DS button and a page on one key (melonDS's own input settings ask nothing): the button alone
        mine = keys;
        mine[L] = mine[Training] = Qt::Key_T;
        press({Qt::Key_T});   // (by `keys`: the page alone, which the window opens)
        check(k.down() == KeyboardInput::Does(), "a page's key is the window's: nothing held");
        k.press(mine, {Qt::Key_T});
        check(k.down() == (KeyboardInput::Does{bit(L), 0}), "L and stat training on T: L, no page");
        k.release(mine, {Qt::Key_T});
        mine[L] = mine[Training] = Qt::Key_Alt;
        k.heard({Qt::Key_Alt, alt});
        k.press(mine, {Qt::Key_Alt, alt});
        check(k.down().buttons == bit(L) && k.release(mine, {Qt::Key_Alt}) == 0, "... nor on Alt, when it is let go");
        mine[Toggle] = Qt::Key_F | shift;   // (melonDS's own input settings)
        check(k.on(mine, {Qt::Key_F, shift}).hotkeys == bit(Toggle) && k.on(mine, {Qt::Key_F}).hotkeys == 0, "a hotkey that wants Shift held");
    }
}

void names()
{
    same(KeyName(Qt::Key_Shift), "Shift", "Shift");
    same(KeyName(Qt::Key_Shift | Right), "Right Shift", "the right Shift");
    same(KeyName(Qt::Key_4 | int(Qt::KeypadModifier)), "Numpad 4", "the number pad");
    same(KeyName(Qt::Key_Left | int(Qt::KeypadModifier)), "Left arrow", "a Mac's arrow");
    same(KeyName(Qt::Key_Backspace), "Backspace", "Backspace");
    same(KeyName(None), "", "nothing");
    const int ctrlF = Qt::Key_F | int(Qt::ControlModifier), all = ctrlF | int(Qt::ShiftModifier) | int(Qt::AltModifier) | int(Qt::MetaModifier);
    same(KeyName(ctrlF, System::Windows), "Ctrl+F", "a combination");
    same(KeyName(ctrlF, System::Mac), "Command+F", "... on a Mac");
    same(KeyName(Qt::Key_F | int(Qt::MetaModifier), System::Mac), "Control+F", "... with its Control");
    same(KeyName(all, System::Linux), "Ctrl+Super+Alt+Shift+F", "... with all of them");
    same(KeyName(Qt::Key_4 | int(Qt::KeypadModifier) | int(Qt::ShiftModifier)), "Shift+Numpad 4", "... on the number pad");
    check(HeldWith(ctrlF) == int(Qt::ControlModifier) && !HeldWith(Qt::Key_F) && !HeldWith(Qt::Key_4 | int(Qt::KeypadModifier)) && !HeldWith(None)
              && !HeldWith(Qt::Key_Control | int(Qt::ControlModifier)) && !HeldWith(int(Qt::Key_Shift) | Right), "what is a combination");
    same(PadName(ByLayout | 6, PadStyle::Nintendo), "Plus", "+");
    same(PadName(ByLayout | 6, PadStyle::Xbox), "Menu", "Menu");
    same(PadName(ByLayout | 0, PadStyle::PlayStation), "Cross", "Cross");
    same(PadName(UpBoth, PadStyle::Xbox), "D-pad / stick up", "both");
    same(PadName(4, PadStyle::Xbox), "Button 5", "a raw button");
    same(PadName(Hat | 1, PadStyle::Xbox), "D-pad up", "a raw hat");
    check(KeyCode(Qt::Key_Backtab, Qt::ShiftModifier, false) == Qt::Key_Tab, "Tab with Shift held is Tab");
    check(KeyCode(Qt::Key_J, Qt::ControlModifier, false) == Qt::Key_J, "a key alone, whatever is held");
    check(IsModifier(Qt::Key_Shift | Right) && IsModifier(Qt::Key_Meta) && !IsModifier(Qt::Key_J | int(Qt::ShiftModifier)) && !IsModifier(None), "a Shift, Ctrl ... alone");

    // an Xbox controller's own numbers on Windows: LB 4, View 6, the D-pad a hat
    PadLayout xbox;
    xbox.binds = ParseMapping("0300,Xbox 360 Controller,leftshoulder:b4,back:b6,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,lefty:a1,platform:Windows,");
    check(ToLayout(4, xbox) == (ByLayout | 9), "a raw button by layout");
    check(ToLayout(Hat | 1 | Axis | 1 << 24 | 1 << 20, xbox) == UpBoth, "a raw hat and stick by layout");
    check(ToLayout(30, xbox) == 30, "an unknown one stays as it is");
    check(ToLayout(None, xbox) == None && ToLayout(ByLayout | 3, xbox) == (ByLayout | 3), "nothing to do");

    // the same file on a controller SDL knows, one it doesn't, and none
    const Bindings d = Bindings::Defaults();
    PadLayout stranger;
    stranger.pad = PadLayout::Unknown;
    xbox.pad = PadLayout::Known;
    check(AsRead(4, xbox) == (ByLayout | 9) && AsRead(ByLayout | 3, xbox) == (ByLayout | 3), "known: by layout");
    check(AsRead(4, stranger) == 4 && AsRead(ByLayout | 3, stranger) == 3, "unknown: its own numbers");
    check(AsRead(UpBoth, stranger) == (UpBoth & ~ByLayout), "... a direction's stick too");
    check(AsRead(d.at(Controller, Pause), stranger) == None && AsRead(d.at(Controller, Hold), stranger) == None
              && AsRead(d.at(Controller, Toggle), stranger) == None, "... no Home, no triggers: those are guesses");
    check(AsRead(ByLayout | Axis | 5 << 24 | 2 << 20 | 3, stranger) == 3, "... only the trigger's half goes");
    check(AsRead(4, PadLayout()) == 4 && AsRead(ByLayout | 5, PadLayout()) == (ByLayout | 5) && AsRead(None, stranger) == None, "no controller, or nothing: as it is");
    check(AsPlayed(4, xbox) == 4 && AsPlayed(ByLayout | 3, xbox) == (ByLayout | 3) && AsPlayed(4, PadLayout()) == 4, "played on a known one: the file's code");
    for (int i = 0; i < Actions; i++)
        check(AsPlayed(d.at(Controller, i), stranger) == AsRead(d.at(Controller, i), stranger), std::string("played on a stranger: as the page says: ") + Info(i).config);
    Bindings on = d;
    for (int& code : on.codes[Controller]) code = AsRead(code, stranger);
    const Plan p = on.plan(Controller, B, 0);
    check(p.holders == std::vector<int>{A} && p.swap && !p.take, "a stranger's button 0 for B: A has it");
    for (int i = 0; i < Actions; i++) check(on.holders(Controller, on.at(Controller, i), i).empty(), std::string("a stranger's button used twice: ") + Info(i).config);
}

// Controllers with their inputs in other places (lines of SDL's own list, shortened): the page finds a
// button of an older file again when it is caught, and names it right; what plays is the file's code
void unusual()
{
    constexpr int Trig = Axis | 2 << 20 | NoButton, Plus = Axis | NoButton, Minus = Plus | 1 << 20;   // (an axis's number << 24 with them)
    auto with = [](int axis, int button) { return (axis & ~NoButton) | button; };
    auto layout = [](const char* mapping) {
        PadLayout l;
        l.pad = PadLayout::Known;
        l.binds = ParseMapping(QString("03000000,A pad,") + mapping);
        return l;
    };
    // the file's code, on the controller; what the page catches there now, and its name
    auto found = [](int file, const PadLayout& l, int caught, const char* name, const std::string& what) {
        Bindings b = Bindings::Defaults();
        b.codes[Controller].fill(None);
        b.codes[Controller][Hold] = AsRead(file, l);
        check(b.at(Controller, Hold) == (ByLayout | caught), what + ": the caught button's code");
        check(b.plan(Controller, L, ByLayout | caught).holders == std::vector<int>{Hold}, what + ": the page finds who has it");
        same(PadName(b.at(Controller, Hold), PadStyle::Xbox), name, what + ": its name");
        check(AsPlayed(file, l) == file, what + ": plays as it did");
    };

    const PadLayout dpad = layout("dpup:-a1,dpdown:+a1,dpleft:-a0,dpright:+a0,a:b2,");
    found(Minus | 1 << 24, dpad, 11, "D-pad up", "a D-pad on an axis, up");
    found(Plus | 1 << 24, dpad, 12, "D-pad down", "... down");
    found(Minus, dpad, 13, "D-pad left", "... left");
    found(Plus, dpad, 14, "D-pad right", "... right");

    const PadLayout trigger = layout("lefttrigger:b6,righttrigger:b7,leftshoulder:b4,");
    found(6, trigger, Trig | 4 << 24, "LT", "a trigger on a button");
    found(7, trigger, Trig | 5 << 24, "RT", "... the right one");
    found(4, trigger, 9, "LB", "... a shoulder button beside it");

    const PadLayout turned = layout("leftx:a1,lefty:a0~,lefttrigger:a3~,rightx:a2~,righty:a5,");
    found(Plus, turned, Minus | 1 << 24, "Left stick up", "a turned axis, up");
    found(Minus, turned, Plus | 1 << 24, "Left stick down", "... down");
    found(Minus | 1 << 24, turned, Minus, "Left stick left", "... an axis beside it isn't");
    found(Plus | 2 << 24, turned, Minus | 2 << 24, "Right stick left", "... the right stick");
    found(Minus | 3 << 24, turned, Trig | 4 << 24, "LT", "... a trigger that rests at the top");
    check(AsRead(Plus | 3 << 24, turned) == (Plus | 3 << 24), "... which gives nothing there: as it is");
    found(Plus | 5 << 24, turned, Plus | 3 << 24, "Right stick down", "an axis by another number");

    const PadLayout halves = layout("lefttrigger:+a2,righttrigger:-a2,+lefty:+a4,-lefty:-a1,");
    found(Plus | 2 << 24, halves, Trig | 4 << 24, "LT", "both triggers on one axis, the left");
    found(Minus | 2 << 24, halves, Trig | 5 << 24, "RT", "... the right");
    found(Plus | 4 << 24, halves, Plus | 1 << 24, "Left stick down", "a stick on two half axes, down");
    found(Minus | 1 << 24, halves, Minus | 1 << 24, "Left stick up", "... up");
    check(AsRead(Plus | 1 << 24, halves) == (Plus | 1 << 24), "... the half SDL makes nothing of: as it is");

    const PadLayout stick = layout("+leftx:h0.2,+lefty:h0.4,-leftx:h0.8,-lefty:h0.1,leftx:a0,lefty:a1,lefttrigger:b9,");
    found(Hat | 1, stick, Minus | 1 << 24, "Left stick up", "a D-pad that is the left stick");
    found(with(Minus | 1 << 24, Hat | 1), stick, Minus | 1 << 24, "Left stick up", "... with the stick in one code: once");
    found(with(Minus | 1 << 24, 9), layout("lefttrigger:b9,dpup:-a1,"), with(Trig | 4 << 24, 11), "D-pad up / LT", "a button and an axis the other way about");

    const int both = with(Minus | 1 << 24, 2);
    check(AsRead(both, dpad) == both, "two buttons in one code: as it is");
    check(AsRead(Trig | 5 << 24, layout("righttrigger:a5,")) == (ByLayout | Trig | 5 << 24) && AsRead(Plus | 5 << 24, layout("righttrigger:a5,")) == (ByLayout | Trig | 5 << 24),
          "a trigger is the trigger, however the file has its axis");

    check(ParseMapping("").empty() && ParseMapping("03000000,A pad").empty() && ParseMapping("a:b0,b:b1").empty(), "no description");
    check(ParseMapping("03,Pad,:b1,a:,+:a0,a:+,a:~,a:bx,a:h0,a:h0.x,a:z1,misc9:b3,type:ps4,hint:!SDL_X:=1,crc:1234,,").empty(), "what isn't an input is passed over");
    check(ParseMapping("03,Pad, A : b3 ,LeftX:a2").size() == 2, "spaces and capitals, as SDL reads them");
}

// Which raw button is A, B, X, Y: by letter over sdl2-compat only where SDL3 turns them round
void letters()
{
    constexpr const char* Labels = "hint:!SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,";
    constexpr const char* GameCube = "hint:!SDL_GAMECONTROLLER_USE_GAMECUBE_LABELS:=1,";
    // raw buttons 0-4 by layout
    auto read = [](const QString& inputs, int type, int vendor, bool overSdl3) {
        SdlPad pad;
        pad.mapping = "03000000,A pad," + inputs;
        pad.type = type;
        pad.style = StyleOf(type, vendor);
        pad.overSdl3 = overSdl3;
        const PadLayout l = KnownLayout(pad);
        std::string out;
        for (int raw = 0; raw < 5; raw++)
        {
            const int code = AsRead(raw, l);
            out += code & ByLayout ? "ABXY"[code & 3] : '-';
        }
        return out;
    };
    auto is = [&](const std::string& got, const char* want, const std::string& what) { check(got == want, what + ": " + got + ", not " + want); };

    // SDL3's list
    const QString nes30 = QString("a:b1,b:b0,back:b10,dpdown:+a1,dpleft:-a0,dpright:+a0,dpup:-a1,leftshoulder:b6,rightshoulder:b7,start:b11,x:b4,y:b3,") + Labels;
    is(read(nes30, 0, 0x1235, true), "AB-XY", "8BitDo NES30");
    is(read(QString("a:b1,b:b0,back:b10,leftshoulder:b6,leftx:a0,lefty:a1,rightshoulder:b7,start:b11,x:b4,y:b3,") + Labels, 0, 0x2DC8, true), "AB-XY", "8BitDo SN30, Zero 2");
    is(read(QString("a:b1,b:b0,back:b10,dpup:h0.1,guide:b12,leftshoulder:b6,lefttrigger:b8,leftx:a0,lefty:a1,start:b11,x:b4,y:b3,") + Labels, 0, 0x2DC8, true), "AB-XY", "8BitDo Pro 2");
    is(read(QString("a:b0,b:b2,dpup:b7,lefttrigger:a4,lefty:a1~,start:b8,x:b1,y:b3,") + GameCube, 0, 0x057E, true), "AXBY-", "a GameCube adapter, Nintendo's vendor number");
    is(read("a:b1,b:b0,x:b4,y:b3,", 0, 0x057E, true), "BA-YX", "Nintendo's vendor number alone says nothing");
    // SDL2's own list has the letters in it
    is(read("a:b0,b:b1,x:b3,y:b4,hint:SDL_GAMECONTROLLER_USE_BUTTON_LABELS:=1,", 0, 0x1235, false), "AB-XY", "NES30 on SDL2 itself");

    // face: before the hints, they before the type
    is(read(QString("a:b0,b:b1,x:b2,y:b3,face:bayx,") + GameCube, 0, 0, true), "BAYX-", "face:bayx");
    for (const char* face : {"face:abxy,", "face:axby,", "face:sony,"})
        is(read(QString("a:b0,b:b1,x:b2,y:b3,") + face + Labels, 5, 0x057E, true), "ABXY-", face);
    is(read(QString("a:b0,b:b1,x:b2,y:b3,face:new,") + Labels, 0, 0, true), "BAYX-", "a face SDL doesn't know: the hint");
    is(read(QString("a:b0,b:b1,x:b2,y:b3,") + GameCube, 5, 0x057E, true), "ABXY-", "GameCube letters before the type");

    // real Switch, Xbox and PlayStation ones as before: the Switch's by letter over sdl2-compat, else as SDL has them
    for (int type : {1, 2, 3, 4, 5, 7, 11, 12, 13})
        for (bool overSdl3 : {false, true})
            for (int vendor : {0x045E, 0x054C, 0x057E, 0x1234})
            {
                const bool pro = StyleOf(type, vendor) == PadStyle::Nintendo;
                is(read("a:b0,b:b1,x:b2,y:b3,back:b4,", type, vendor, overSdl3), pro && overSdl3 ? "BAYXA" : "ABXYA",
                   "type " + std::to_string(type) + (overSdl3 ? " over SDL3" : " on SDL2"));   // (raw 4 is Select: 4 & 3)
            }
    is(read(QString("a:b0,b:b1,x:b2,y:b3,back:b4,") + Labels, 5, 0x057E, true), "BAYXA", "a Switch Pro as SDL3's own driver describes it");
}

// SDL3's own drivers have the D-pad as a hat; it corrects a description from before in its binds, not in the string
void corrected()
{
    SdlPad ps5;
    ps5.mapping = "03000000,PS5 Controller,a:b0,leftshoulder:b9,dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,touchpad:b15,misc1:b16,lefttrigger:a4,lefty:a1,";
    ps5.type = 7;
    ps5.style = PadStyle::PlayStation;
    ps5.overSdl3 = true;
    PadLayout l = KnownLayout(ps5);
    check(AsRead(11, l) == (ByLayout | 11) && AsRead(15, l) == (ByLayout | Extra) && AsRead(16, l) == (ByLayout | TouchPad), "a D-pad on buttons, as described");
    ps5.dpadIsHat = true;
    l = KnownLayout(ps5);
    check(AsRead(Hat | 1, l) == (ByLayout | 11) && AsRead(Hat | 4, l) == (ByLayout | 12) && AsRead(Hat | 8, l) == (ByLayout | 13) && AsRead(Hat | 2, l) == (ByLayout | 14), "... on a hat, as SDL3 has it");
    check(AsRead(11, l) == (ByLayout | Extra) && AsRead(12, l) == (ByLayout | TouchPad), "... the touch pad's and the microphone's numbers four lower");
    check(AsRead(9, l) == (ByLayout | 9) && AsRead(0, l) == ByLayout && AsRead(Axis | 1 << 24 | NoButton, l) == (ByLayout | Axis | 1 << 24 | NoButton), "... the others where they were");
    ps5.mapping = "03000000,PS5 Controller,dpup:h0.1,touchpad:b11,";
    l = KnownLayout(ps5);
    check(AsRead(Hat | 1, l) == (ByLayout | 11) && AsRead(11, l) == (ByLayout | Extra), "a description that has the hat already: as it is");
}

void binding()
{
    Bindings b = Bindings::Defaults();
    Plan p = b.plan(Keyboard, A, Qt::Key_Z);
    check(p.holders.empty() && p.take, "a free key");
    b.take(Keyboard, A, p);
    check(b.at(Keyboard, A) == Qt::Key_Z, "... is bound");

    p = b.plan(Keyboard, Hold, Qt::Key_Space);
    check(p.holders == std::vector<int>{Toggle} && p.swap && p.take, "a used key says who has it: swap or take");
    Bindings s = b;
    s.swap(Keyboard, Hold, p);
    check(s.at(Keyboard, Hold) == Qt::Key_Space && s.at(Keyboard, Toggle) == Qt::Key_Tab, "swapped");
    s = b;
    s.take(Keyboard, Hold, p);
    check(s.at(Keyboard, Hold) == Qt::Key_Space && s.at(Keyboard, Toggle) == None, "taken");

    p = b.plan(Keyboard, Hold, Qt::Key_K);
    check(!p.take && p.swap, "B's key can only be swapped: the menus need B");
    check(b.clear(Keyboard, Hold) && !b.clear(Keyboard, B) && b.at(Keyboard, B) == Qt::Key_K, "cleared; B can't be");
    p = b.plan(Keyboard, Hold, Qt::Key_K);
    check(!p.take && !p.swap, "nothing to swap for B's key: refused");
    p = b.plan(Keyboard, Hold, Qt::Key_Q);
    check(p.take && !p.swap, "nothing to swap for L's key: taken");

    // a combination (melonDS's own input settings) is no key a DS button can be on
    s = b;
    s.codes[Keyboard][Hold] = Qt::Key_F | int(Qt::ControlModifier);
    p = s.plan(Keyboard, Hold, Qt::Key_K);
    check(!p.swap && !p.take, "Ctrl+F isn't given to B for its key: refused");
    p = s.plan(Keyboard, Hold, Qt::Key_Q);
    check(!p.swap && p.take, "nor to L: taken");
    p = s.plan(Keyboard, Hold, Qt::Key_Space);
    check(p.swap, "another hotkey can have it");
    s.swap(Keyboard, Hold, p);
    check(s.at(Keyboard, Toggle) == (Qt::Key_F | int(Qt::ControlModifier)) && s.at(Keyboard, Hold) == Qt::Key_Space, "... and does");

    // no X (an old file can have none): the Menu's own key is the way in, and stays
    Bindings noX = b;
    constexpr int X = 10, Menu = Buttons + HK_DuotoneMenu;
    noX.codes[Keyboard][X] = None;
    check(b.clear(Keyboard, Menu), "the Menu's key can go while X opens it");
    check(!noX.clear(Keyboard, Menu) && !noX.plan(Keyboard, Hold, Qt::Key_M).take, "with no X it can't go");
    check(noX.plan(Keyboard, X, Qt::Key_M).take, "... but to X itself");

    // a controller: a direction keeps its stick
    p = b.plan(Controller, Up, ByLayout | 2);
    check(p.code == ((UpBoth & ~0xFFFF) | 2) && p.swap && !p.take, "Up on X: with the stick; X is needed");
    s = b;
    s.swap(Controller, Up, p);
    check(s.at(Controller, 10) == (ByLayout | 11), "X gets the D-pad's Up, no stick");
    p = b.plan(Controller, Select, ByLayout | 11);
    check(p.take && p.swap, "Select on the D-pad's Up: Up has the stick left");
    s = b;
    s.take(Controller, Select, p);
    check(s.at(Controller, Up) == (UpBoth | 0xFFFF) && s.at(Controller, Select) == (ByLayout | 11), "... taken, the stick kept");
    s = b;
    s.swap(Controller, Select, p);
    check(s.at(Controller, Up) == ((UpBoth & ~0xFFFF) | 4), "... swapped, the stick kept");
    // no pair the page can make leaves a silent double, or takes a needed one away
    for (Device d : {Keyboard, Controller})
        for (int i = 0; i < Actions; i++)
            for (int j = 0; j < Actions; j++)
            {
                const Bindings from = Bindings::Defaults();
                if (i == j || from.at(d, j) == None) continue;
                const Plan q = from.plan(d, i, from.at(d, j));
                for (int way = 0; way < 2; way++)
                {
                    if (way ? !q.swap : !q.take) continue;
                    Bindings to = from;
                    if (way) to.swap(d, i, q); else to.take(d, i, q);
                    for (int k = 0; k < Actions; k++)
                    {
                        check(to.holders(d, to.at(d, k), k).empty(), std::string("a double after ") + Info(i).config + " on " + Info(j).config);
                        check(!Info(k).needed || to.at(d, k) != None, std::string("lost ") + Info(k).config + " to " + Info(i).config);
                    }
                }
            }
}

void hearing()
{
    PadCapture c;
    PadReading r;
    r.byLayout = true;
    r.walkX = 0;
    r.walkY = 1;
    check(!c.busy(), "off at first");
    c.start();
    r.buttons = 1;   // the A that began it, still down
    check(!c.feed(r) && c.listening(), "the button that began it isn't heard");
    r.buttons = 0;
    check(!c.feed(r), "let go");
    r.axes[1] = -32000;
    check(!c.feed(r), "the walking stick is never bound");
    r.axes[1] = 0;
    r.axes[5] = 32000;
    const auto trigger = c.feed(r);
    check(trigger && *trigger == Bindings::Defaults().at(Controller, Hold), "R2 is fast forward's default code");
    check(c.busy() && !c.listening() && !c.feed(r), "heard once, still busy while it's down");
    r.axes[5] = 0;
    c.feed(r);
    check(!c.busy(), "let go: the controller plays again");

    c.start();
    c.feed(r);
    r.axes[3] = -30000;
    check(c.feed(r) == std::optional<int>(ByLayout | Axis | 3 << 24 | 1 << 20 | NoButton), "the other stick, up");
    c.lost();
    check(!c.busy(), "a controller unplugged isn't waited for");

    PadReading raw;
    raw.axes[2] = -32768;   // a trigger at rest, by its own numbers
    c.start();
    c.feed(raw);
    raw.axes[2] = 20000;
    check(c.feed(raw) == std::optional<int>(Axis | 2 << 24 | 2 << 20 | NoButton), "a raw trigger");
    c.lost();
    raw.axes[2] = -32768;
    c.start();
    c.feed(raw);
    raw.hats[0] = 8;
    check(c.feed(raw) == std::optional<int>(Hat | 8), "a raw hat");
    c.lost();
    c.start();
    c.stop();
    check(c.busy(), "stopped: busy until it's let go");
}
}

void kinds()
{
    // SDL_GameControllerType: 1 Xbox 360, 2 Xbox One, 3 PS3, 4 PS4, 5 Switch Pro, 7 PS5, 11-13 Joy-Cons; 0 unknown, 6 virtual, 8-10 others
    const std::pair<int, PadStyle> types[] = {{1, PadStyle::Xbox}, {2, PadStyle::Xbox}, {3, PadStyle::PlayStation}, {4, PadStyle::PlayStation},
        {7, PadStyle::PlayStation}, {5, PadStyle::Nintendo}, {11, PadStyle::Nintendo}, {12, PadStyle::Nintendo}, {13, PadStyle::Nintendo},
        {0, PadStyle::Xbox}, {8, PadStyle::Xbox}, {9, PadStyle::Xbox}, {10, PadStyle::Xbox}};
    for (auto [type, style] : types) check(StyleOf(type, 0) == style, "the kind of SDL's type " + std::to_string(type));
    check(StyleOf(0, 0x057E) == PadStyle::Nintendo && StyleOf(6, 0x054C) == PadStyle::PlayStation, "no type: by the maker");
    check(StyleOf(1, 0x057E) == PadStyle::Xbox, "a type wins over the maker");

    // Full screen's button on each: Share, the touch pad, Capture
    const int full = Bindings::Defaults().at(Controller, Buttons + HK_FullscreenToggle);
    same(PadName(full, PadStyle::Xbox), "Share", "full screen on an Xbox controller");
    same(PadName(full, PadStyle::PlayStation), "Touchpad", "... a PlayStation one");
    same(PadName(full, PadStyle::Nintendo), "Capture", "... a Switch one");
    check(ButtonNumber(TouchPad, PadStyle::PlayStation) == Extra && ButtonNumber(Extra, PadStyle::PlayStation) == TouchPad, "a PlayStation's touch pad and microphone");
    for (int b = 0; b < 21; b++)
        for (int k = 0; k < PadStyles; k++) check(ButtonNumber(ButtonNumber(b, PadStyle(k)), PadStyle(k)) == b, "there and back");
    check(ByLetter(0) == 1 && ByLetter(2) == 3 && ByLetter(4) == 4, "a Switch's letters");

    PadFacts old;   // an Xbox controller with no Share button
    old.there = true;
    old.buttons = 0x7FFF;
    check(!old.has(full) && old.has(ByLayout | 0) && old.has(Bindings::Defaults().at(Controller, Hold)) && old.has(20), "the buttons it has; a code of its own numbers can't be told");

    // every default has its pictures
    for (int i = 0; i < Actions; i++)
        if (const int code = Bindings::Defaults().at(Controller, i); code != None) check(!PadPictureNames(code).empty(), std::string("a picture for ") + Info(i).config);
    check(PadPictureNames(UpBoth).size() == 2 && PadPictureNames(4).empty() && PadPictureNames(ByLayout | 16).empty(), "both of a direction; none for a raw code or a paddle");
    same(BesidePicture("D-pad / stick up"), "Up", "beside its picture");
    same(BesidePicture("Right stick press"), "Press", "beside the right stick's");
    same(BesidePicture("ZR"), "ZR", "beside ZR's");

    // what a screen says to press
    Bindings b = Bindings::Defaults();
    PadFacts ps;
    ps.there = true;
    ps.style = PadStyle::PlayStation;
    Hint h = HintFor(b, ps, false, Numbers);
    check(h.device == Keyboard && h.pictures.empty(), "a controller connected, the keyboard played on: the key");
    same(h.name, "Shift", "the affix numbers' key");
    h = HintFor(b, ps, true, Numbers);
    check(h.device == Controller && h.style == PadStyle::PlayStation && h.pictures.size() == 1 && std::string(h.pictures[0]) == "l3", "the controller played on: its button's picture");
    same(h.name, "Left stick press", "... and its name");
    b.codes[Controller][Numbers] = None;
    same(HintFor(b, ps, true, Numbers).name, "Shift", "no button for it: the key");
    ps.there = false;
    same(HintFor(Bindings::Defaults(), ps, true, Touch).name, KeyName(ControlKey()).toUtf8().constData(), "the controller gone: the key");
    b.codes[Keyboard][Numbers] = None;
    check(HintFor(b, ps, false, Numbers).name.isEmpty(), "on nothing: empty");
}

// A stick's way the player gave to something of their own
void given()
{
    constexpr int RightY = 3, LeftY = 1, OwnY = 4, Y = 11;
    Codes pad = Bindings::Defaults().codes[Controller];
    for (int axis : {RightY, LeftY})
        for (bool up : {false, true}) check(!StickGiven(pad, axis, OwnY, up), "a controller as it comes: nothing is on a stick but the D-pad");
    pad[Y] = ByLayout | Axis | RightY << 24 | 1 << 20 | NoButton;
    check(StickGiven(pad, RightY, OwnY, true) && !StickGiven(pad, RightY, OwnY, false), "Y on the right stick up: up is given, down isn't");
    check(!StickGiven(pad, LeftY, OwnY, true), "... nor the other stick");
    pad[Y] = Axis | OwnY << 24 | 0 << 20 | 3;
    check(StickGiven(pad, RightY, OwnY, false) && !StickGiven(pad, RightY, OwnY, true), "by the controller's own numbers, with a button: down is given");
    check(!StickGiven(pad, RightY, -1, false), "... of a stick whose number isn't known: no");
    pad = Bindings::Defaults().codes[Controller];
    pad[Buttons + HK_RouteDex] = ByLayout | Axis | RightY << 24 | 0 << 20 | NoButton;
    check(StickGiven(pad, RightY, OwnY, false), "a page's button counts too");

    constexpr int UpWay = 6, DownWay = 7;
    pad = Bindings::Defaults().codes[Controller];
    check(HasOwnStick(pad, UpWay) && HasOwnStick(pad, DownWay) && !HasOwnStick(pad, Y), "the D-pad is on the stick it comes with");
    pad[UpWay] = ByLayout | Axis | RightY << 24 | 1 << 20 | NoButton;
    check(!HasOwnStick(pad, UpWay) && HasOwnStick(pad, DownWay), "up put on the right stick: that one is the player's");
    check(StickGiven(pad, RightY, OwnY, true) && !StickGiven(pad, RightY, OwnY, false), "... so up there is given, down isn't");
    pad[UpWay] = Axis | LeftY << 24 | 1 << 20 | NoButton;
    check(HasOwnStick(pad, UpWay), "a controller that isn't known has it by its own numbers");
}

int main()
{
    defaults();
    unset();
    movedOnce();
    keyboard();
    names();
    unusual();
    letters();
    corrected();
    kinds();
    binding();
    hearing();
    given();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
