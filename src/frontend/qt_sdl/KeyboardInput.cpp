/*
    Duotone: what the keys of a computer's keyboard do while they are held (GPL-3.0, same as
    melonDS). KeyboardInput.h.
*/
#include "KeyboardInput.h"

#include <algorithm>

namespace KeyBindings
{
namespace
{
constexpr int Modifiers = int(Qt::ShiftModifier) | int(Qt::ControlModifier) | int(Qt::AltModifier) | int(Qt::MetaModifier);

bool Bound(const Codes& keys, int code) { return code != None && std::count(keys.begin(), keys.end(), code); }

uint32_t Bits(const Codes& keys, int from, int to, int code)
{
    uint32_t bits = 0;
    for (int i = from; i < to; i++)
        if (code != None && keys[i] == code) bits |= 1u << (i - from);
    return bits;
}

uint32_t Hotkeys(bool (*which)(int))
{
    uint32_t bits = 0;
    for (int i = 0; i < HK_MAX; i++) if (which(i)) bits |= 1u << i;
    return bits;
}
}   // namespace

int KeyboardInput::plainKey(const Key& k) const
{
    if (!(k.modifiers & int(Qt::ShiftModifier)) || !k.native) return k.key;
    const auto it = plain.find(k.native);
    return it == plain.end() ? k.key : it->second;
}

void KeyboardInput::heard(const Key& k)
{
    if (k.native && !(k.modifiers & Modifiers) && !IsModifier(k.key)) plain[k.native] = k.key;
    tapped = IsModifier(k.key) ? code(k) : None;
}

KeyboardInput::Does KeyboardInput::on(const Codes& keys, const Key& k) const
{
    int plainCode = code(k);
    if (IsModifier(plainCode) && !Bound(keys, plainCode)) plainCode &= ~Right;
    Does does;
    does.buttons = Bits(keys, 0, Buttons, plainCode);
    // A hotkey can be a key with others held (melonDS's own input settings write those). Shift and
    // Ctrl are the player's hands on the game; with Command, Alt or the Windows key it is somebody
    // else's shortcut, and no hotkey of ours
    const int with = IsModifier(plainCode) ? 0 : k.modifiers & Modifiers;
    if (with && Bound(keys, plainCode | with)) plainCode |= with;
    else if (with & ~(int(Qt::ShiftModifier) | ControlHeld(system))) return does;
    does.hotkeys = Bits(keys, Buttons, Actions, plainCode);
    return does;
}

uint64_t KeyboardInput::id(const Key& k) const
{
    return k.native ? uint64_t(1) << 32 | k.native : uint32_t(code(k));
}

void KeyboardInput::press(const Codes& keys, const Key& k)
{
    Does does = on(keys, k);
    // (the others of a Shift, Ctrl ...: release. Another key's page: the window's, MainWindow::keyPressEvent,
    // which leaves it closed when a DS button is on the key too)
    does.hotkeys &= IsModifier(k.key) ? Hotkeys(IsHeld) : ~Hotkeys(IsPage);
    if (does == Does()) return;
    held[id(k)] = does;
}

uint32_t KeyboardInput::release(const Codes& keys, const Key& k)
{
    held.erase(id(k));
    if (tapped == None || tapped != code(k)) return 0;
    tapped = None;
    const Does does = on(keys, k);
    return does.hotkeys & ~Hotkeys(IsHeld) & ~(does.buttons ? Hotkeys(IsPage) : 0);
}

void KeyboardInput::releaseAll()
{
    held.clear();
    tapped = None;
}

KeyboardInput::Does KeyboardInput::down() const
{
    Does all;
    for (const auto& [key, does] : held)
    {
        all.buttons |= does.buttons;
        all.hotkeys |= does.hotkeys;
    }
    return all;
}
}
