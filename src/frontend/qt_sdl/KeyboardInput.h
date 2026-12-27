/*
    Duotone: what the keys of a computer's keyboard do while they are held (GPL-3.0, same as
    melonDS). Duotone's docs/EMULATOR_UI.md "Key and controller bindings".

    Between the window's key events and the emulator's masks: which key an event is, whatever is held
    with it, which DS buttons and hotkeys the player put on it (KeyBindings.h), and what is held now.

      - Shift held (the affix numbers) and Ctrl held (the touch screen) change no other key: J is A
        with them too, 1 stays 1 although Qt then calls it "!".
      - A hotkey on Shift, Ctrl, Alt ... that does something once (the touch screen) acts when that
        key is let go, with no other key or click since it went down: Ctrl+O opens a ROM and leaves
        the touch screen alone. A held one (KeyBindings::IsHeld) starts at once, as a DS button does.
      - A key with a DS button on it opens no page (KeyBindings::IsPage), even with one on it too.
      - The right-hand Shift, Ctrl, Alt do what the left ones do, unless they have an action of
        their own.

    No window and no Qt event: EmuInstanceInput.cpp makes the Key of one. GUI thread only. Unit
    tests: tests/KeyBindingsTests.cpp.
*/
#ifndef KEYBOARDINPUT_H
#define KEYBOARDINPUT_H

#include <cstdint>
#include <map>

#include "KeyBindings.h"

namespace KeyBindings
{
class KeyboardInput
{
public:
    // A key event: Qt's key and modifiers, whether it is a right-hand Shift / Ctrl / Alt, and the
    // keyboard's own number for the key (0: not known)
    struct Key { int key = 0, modifiers = 0; bool right = false; uint32_t native = 0; };

    // What the player put on a key: bits by DS button (0-11) and by hotkey
    struct Does
    {
        uint32_t buttons = 0, hotkeys = 0;
        bool operator==(const Does& o) const { return buttons == o.buttons && hotkeys == o.hotkeys; }
    };

    explicit KeyboardInput(System system = ThisSystem) : system(system) {}

    // Every press the window hears, also one that a shortcut or a screen takes
    void heard(const Key& k);
    void forgetTap() { tapped = None; }        // ... every mouse button, and a key a page took: no tap on a Ctrl held now
    int plainKey(const Key& k) const;          // Qt's key as it is without Shift, once this keyboard has shown it
    Does on(const Codes& keys, const Key& k) const;

    void press(const Codes& keys, const Key& k);
    uint32_t release(const Codes& keys, const Key& k);   // the hotkeys that act now, once
    void releaseAll();
    Does down() const;                         // everything held

private:
    uint64_t id(const Key& k) const;           // the same for a key's press and release
    int code(const Key& k) const { return KeyCode(plainKey(k), k.modifiers, k.right); }

    System system;
    std::map<uint32_t, int> plain;             // the keyboard's own number: Qt's key without Shift
    std::map<uint64_t, Does> held;             // the keys down that do something
    int tapped = None;                         // the Shift, Ctrl ... that went down last, nothing since
};
}

#endif
