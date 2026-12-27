/*
    Duotone: which key and which controller button does what (GPL-3.0, same as melonDS).
    KeyBindings.h.
*/
#include "KeyBindings.h"

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <utility>

#include <QKeySequence>
#include <QStringList>

namespace KeyBindings
{
namespace
{
constexpr int Stick(int axis, int direction, int button = NoButton) { return ByLayout | Axis | axis << 24 | direction << 20 | button; }
constexpr int Pad(int button) { return ByLayout | button; }

constexpr int Up = 6, Down = 7, Rightward = 4, Left = 5, X = 10;   // (the DS buttons' order)
bool IsDirection(int action) { return action >= Rightward && action <= Down; }

// Playwright's keys and Switch Pro Controller (Duotone's tools/configure_melonds.py, checked by its
// tests/test_key_defaults.py). Pause has no key (P opens the route Pokedex); Full screen is F12
// (F11 makes a debug report). The touch
// screen is on Ctrl and the affix numbers on Shift (2026-12-23).
const Action Table[Actions] =
{
    {"A", "A", "The A button: confirm, talk.", Qt::Key_J, Pad(0), true},
    {"B", "B", "The B button: back. Hold it to run.", Qt::Key_K, Pad(1), true},
    {"Select", "Select", "The Select button.", Qt::Key_Backspace, Pad(4), false},
    {"Start", "Start", "The Start button.", Qt::Key_Return, Pad(6), false},
    {"Right", "Right", "The D-pad: walk, and move in menus.", Qt::Key_D, Stick(0, 0, 14), true},
    {"Left", "Left", "The D-pad: walk, and move in menus.", Qt::Key_A, Stick(0, 1, 13), true},
    {"Up", "Up", "The D-pad: walk, and move in menus.", Qt::Key_W, Stick(1, 1, 11), true},
    {"Down", "Down", "The D-pad: walk, and move in menus.", Qt::Key_S, Stick(1, 0, 12), true},
    {"R", "R", "The R button: the next tab.", Qt::Key_E, Pad(10), false},
    {"L", "L", "The L button: the tab before.", Qt::Key_Q, Pad(9), false},
    {"X", "X", "The X button: opens the menu.", Qt::Key_U, Pad(2), true},
    {"Y", "Y", "The Y button: your registered items on the map.", Qt::Key_Y, Pad(3), false},

    {"HK_Lid", "Close / open the lid", "", None, None, false},
    {"HK_Mic", "Microphone", "", None, None, false},
    {"HK_Pause", "Pause", "Stops the whole game, until you press it again.", None, Pad(5), false},
    {"HK_Reset", "Reset the DS", "", None, None, false},
    {"HK_FastForward", "Fast forward: hold", "Speeds the game up while you hold it.", Qt::Key_Tab, Stick(5, 2), false},
    {"HK_FrameLimitToggle", "Frame limit on / off", "", None, None, false},
    {"HK_FullscreenToggle", "Full screen", "The whole screen, or a window.", Qt::Key_F12, Pad(15), false},
    {"HK_SwapScreens", "Swap screens", "Shows or hides the touch screen.", ControlKey(), Pad(8), false},
    {"HK_SwapScreenEmphasis", "Swap the bigger screen", "", None, None, false},
    {"HK_SolarSensorDecrease", "Solar sensor -", "", None, None, false},
    {"HK_SolarSensorIncrease", "Solar sensor +", "", None, None, false},
    {"HK_FrameStep", "One frame", "", None, None, false},
    {"HK_PowerButton", "DSi power button", "", None, None, false},
    {"HK_VolumeUp", "DSi volume up", "", None, None, false},
    {"HK_VolumeDown", "DSi volume down", "", None, None, false},
    {"HK_SlowMo", "Slow motion (hold)", "", None, None, false},
    {"HK_FastForwardToggle", "Fast forward: on/off", "Press once to speed the game up, again to go back.", Qt::Key_Space, Stick(4, 2), false},
    {"HK_SlowMoToggle", "Slow motion (on / off)", "", None, None, false},
    {"HK_GuitarGripGreen", "Guitar grip green", "", None, None, false},
    {"HK_GuitarGripRed", "Guitar grip red", "", None, None, false},
    {"HK_GuitarGripYellow", "Guitar grip yellow", "", None, None, false},
    {"HK_GuitarGripBlue", "Guitar grip blue", "", None, None, false},

    {"HK_RouteDex", "Route Pokédex", "", Qt::Key_P, None, false},
    {"HK_StatTraining", "Stat training", "", Qt::Key_T, None, false},
    {"HK_DuotoneMenu", "Menu", "", Qt::Key_M, None, false},
    {"HK_DebugReport", "Debug report", "", Qt::Key_F11, None, false},
    {"HK_AffixNumbers", "Affix numbers: hold", "Shows the affixes' grades and numbers while you hold it.", Qt::Key_Shift, Pad(7), false},
};

bool HasButton(int pad) { return pad != None && (pad & 0xFFFF) != NoButton; }
bool HasAxis(int pad) { return pad != None && (pad & Axis); }
int AxisPart(int pad) { return HasAxis(pad) ? pad | 0xFFFF : None; }
int ButtonPart(int pad) { return HasButton(pad) ? pad & (0xFFFF | ByLayout) : None; }
bool SameNumbers(int a, int b) { return (a & ByLayout) == (b & ByLayout); }

// a button and a stick in one code, when both can be: else the button
int Join(int button, int axis)
{
    if (button == None) return axis;
    if (axis == None || !SameNumbers(button, axis)) return button;
    return (axis & ~0xFFFF) | (button & 0xFFFF);
}

bool SharesButton(int a, int b) { return HasButton(a) && HasButton(b) && SameNumbers(a, b) && (a & 0xFFFF) == (b & 0xFFFF); }
bool SharesAxis(int a, int b) { return HasAxis(a) && HasAxis(b) && SameNumbers(a, b) && (a & 0x0FF00000) == (b & 0x0FF00000); }
bool Shares(Device d, int a, int b)
{
    if (a == None || b == None) return false;
    return d == Keyboard ? a == b : SharesButton(a, b) || SharesAxis(a, b);
}

// `code` less what it shares with `other`
int Without(Device d, int code, int other)
{
    if (!Shares(d, code, other)) return code;
    if (d == Keyboard) return None;
    return Join(SharesButton(code, other) ? None : ButtonPart(code), SharesAxis(code, other) ? None : AxisPart(code));
}

QString ButtonName(int button, PadStyle style)
{
    // by our numbers (ButtonNumber); Xbox / PlayStation / Switch
    static const char* const names[][PadStyles] = {
        {"A", "Cross", "A"}, {"B", "Circle", "B"}, {"X", "Square", "X"}, {"Y", "Triangle", "Y"},
        {"View", "Share", "Minus"}, {"Xbox", "PS", "Home"}, {"Menu", "Options", "Plus"},
        {"Left stick press", "Left stick press", "Left stick press"}, {"Right stick press", "Right stick press", "Right stick press"},
        {"LB", "L1", "L"}, {"RB", "R1", "R"},
        {"D-pad up", "D-pad up", "D-pad up"}, {"D-pad down", "D-pad down", "D-pad down"},
        {"D-pad left", "D-pad left", "D-pad left"}, {"D-pad right", "D-pad right", "D-pad right"},
        {"Share", "Touchpad", "Capture"},
        {"Paddle 1", "Paddle 1", "Paddle 1"}, {"Paddle 2", "Paddle 2", "Paddle 2"},
        {"Paddle 3", "Paddle 3", "Paddle 3"}, {"Paddle 4", "Paddle 4", "Paddle 4"},
        {"Touchpad", "Microphone", "Touchpad"},
    };
    if (button < 0 || button >= int(std::size(names))) return QString("Button %1").arg(button + 1);
    return names[button][int(style)];
}

QString AxisName(int axis, int direction, PadStyle style)
{
    static const char* const triggers[2][PadStyles] = {{"LT", "L2", "ZL"}, {"RT", "R2", "ZR"}};
    if (axis == 4 || axis == 5) return triggers[axis - 4][int(style)];
    if (axis > 5) return QString("Stick %1 %2").arg(axis + 1).arg(direction == 1 ? "-" : "+");
    const char* way = axis % 2 ? (direction == 1 ? "up" : "down") : (direction == 1 ? "left" : "right");
    return QString("%1 stick %2").arg(axis < 2 ? "Left" : "Right", way);
}
}   // namespace

const Action& Info(int action) { return Table[std::clamp(action, 0, Actions - 1)]; }

// --- the kind of controller ----------------------------------------------------------------------

PadStyle StyleOf(int type, int vendor)
{
    // SDL_GameControllerType (EmuInstanceInput.cpp holds these numbers to SDL's)
    switch (type)
    {
    case 1: case 2: return PadStyle::Xbox;                              // Xbox 360, Xbox One / Series
    case 3: case 4: case 7: return PadStyle::PlayStation;               // PS3, PS4, PS5
    case 5: case 11: case 12: case 13: return PadStyle::Nintendo;       // Switch Pro, a Joy-Con, a pair
    default: break;
    }
    return vendor == 0x054C ? PadStyle::PlayStation : vendor == 0x057E ? PadStyle::Nintendo : PadStyle::Xbox;
}

const char* StyleName(PadStyle style)
{
    static const char* const names[PadStyles] = {"Xbox", "PlayStation", "Switch"};
    return names[int(style)];
}

int ButtonNumber(int button, PadStyle style)
{
    if (style != PadStyle::PlayStation) return button;
    return button == Extra ? TouchPad : button == TouchPad ? Extra : button;
}

bool PadFacts::has(int code) const
{
    if (code == None) return false;
    if (!(code & ByLayout) || HasAxis(code)) return true;
    const int b = code & 0xFFFF;
    return b < 32 && buttons >> b & 1;
}

int ByLetter(int button) { return button >= 0 && button < 4 ? button ^ 1 : button; }

// --- names -------------------------------------------------------------------------------------

int HeldWith(int code)
{
    constexpr int held = int(Qt::ShiftModifier) | int(Qt::ControlModifier) | int(Qt::AltModifier) | int(Qt::MetaModifier);
    return code == None || IsModifier(code) ? 0 : code & held;
}

QString KeyName(int code, System system)
{
    if (code == None) return QString();
    if (const int with = HeldWith(code))   // ("Ctrl+Shift+F")
    {
        static constexpr std::pair<int, int> keys[] = {{int(Qt::ControlModifier), int(Qt::Key_Control)}, {int(Qt::MetaModifier), int(Qt::Key_Meta)},
                                                       {int(Qt::AltModifier), int(Qt::Key_Alt)}, {int(Qt::ShiftModifier), int(Qt::Key_Shift)}};
        QString name;
        for (const auto& [held, key] : keys)
            if (with & held) name += KeyName(key, system) + "+";
        return name + KeyName(code & ~with, system);
    }
    const bool right = code & Right;
    const bool numpad = code & int(Qt::KeypadModifier);
    const int key = code & ~(Right | int(Qt::KeyboardModifierMask));
    const QString side = right ? "Right " : "";
    const bool mac = system == System::Mac;   // (ControlKey)
    const char *ctrl = mac ? "Command" : "Ctrl", *alt = mac ? "Option" : "Alt",
               *meta = mac ? "Control" : system == System::Windows ? "Windows" : "Super";
    if (key == Qt::Key_Shift) return side + "Shift";
    if (key == Qt::Key_Control) return side + ctrl;
    if (key == Qt::Key_Alt) return side + alt;
    if (key == Qt::Key_Meta) return side + meta;
    if (key == Qt::Key_AltGr) return "AltGr";
    if (key == Qt::Key_CapsLock) return "Caps Lock";
    if (key == Qt::Key_Return) return "Enter";
    if (key == Qt::Key_Enter) return "Numpad Enter";
    if (key == Qt::Key_PageUp) return "Page Up";
    if (key == Qt::Key_PageDown) return "Page Down";
    if (key == Qt::Key_Delete) return "Delete";
    if (key == Qt::Key_Insert) return "Insert";
    if (key == Qt::Key_Up) return "Up arrow";
    if (key == Qt::Key_Down) return "Down arrow";
    if (key == Qt::Key_Left) return "Left arrow";
    if (key == Qt::Key_Right) return "Right arrow";   // (a Mac sends the arrows with the number pad's mark)
    const QString name = QKeySequence(key).toString(QKeySequence::PortableText);
    if (name.isEmpty() || (name.size() == 1 && !name[0].isPrint())) return QString("Key %1").arg(key, 0, 16);
    return numpad ? "Numpad " + name : name;
}

QString PadName(int code, PadStyle style)
{
    if (code == None) return QString();
    const bool layout = code & ByLayout;
    QStringList parts;
    if (HasButton(code))
    {
        const int b = code & 0xFFFF;
        if (b & Hat)
        {
            const char* way = b & 1 ? "up" : b & 2 ? "right" : b & 4 ? "down" : "left";
            parts << QString("D-pad %1").arg(way);
        }
        else parts << (layout ? ButtonName(b, style) : QString("Button %1").arg(b + 1));
    }
    if (HasAxis(code))
    {
        const int axis = code >> 24 & 0xF, direction = code >> 20 & 0xF;
        parts << (layout ? AxisName(axis, direction, style)
                         : direction == 2 ? QString("Trigger %1").arg(axis + 1)
                                          : QString("Axis %1 %2").arg(axis + 1).arg(direction == 1 ? "-" : "+"));
    }
    // (the D-pad and the left stick the same way, as by default: said once)
    if (layout && parts.size() == 2 && parts[0].startsWith("D-pad ") && parts[1] == "Left stick " + parts[0].mid(6)) return "D-pad / stick " + parts[0].mid(6);
    return parts.join(" / ");
}

std::vector<const char*> PadPictureNames(int code)
{
    static const char* const buttons[] = {"a", "b", "x", "y", "select", "home", "start", "l3", "r3", "l1", "r1", "up", "down", "left", "right", "share"};
    std::vector<const char*> out;
    if (code == None || !(code & ByLayout)) return out;
    if (HasButton(code))
    {
        const int b = code & 0xFFFF;
        if (b >= int(std::size(buttons))) return out;
        out.push_back(buttons[b]);
    }
    if (HasAxis(code))
    {
        const int axis = code >> 24 & 0xF;
        if (axis > 5) return {};
        out.push_back(axis < 2 ? "stick" : axis < 4 ? "r3" : axis == 4 ? "l2" : "r2");
    }
    return out;
}

QString BesidePicture(const QString& name)
{
    for (const char* part : {"D-pad / stick ", "D-pad ", "Left stick ", "Right stick "})
        if (name.startsWith(part))
        {
            const QString rest = name.mid(int(qstrlen(part)));
            return rest.left(1).toUpper() + rest.mid(1);
        }
    return name;
}

QString Name(Device device, int code, PadStyle style)
{
    return device == Keyboard ? KeyName(code) : PadName(code, style);
}

int Shared(Device d, int code, int other)
{
    if (!Shares(d, code, other)) return None;
    if (d == Keyboard) return code;
    return SharesButton(code, other) ? ButtonPart(code) : AxisPart(code);
}

int KeyCode(int qtKey, int modifiers, bool right)
{
    if (qtKey == Qt::Key_Backtab) qtKey = Qt::Key_Tab;   // (Tab with Shift held)
    if (IsModifier(qtKey)) return right ? qtKey | Right : qtKey;
    return qtKey | (modifiers & int(Qt::KeypadModifier));
}

bool IsModifier(int code)
{
    const int key = code & ~(Right | int(Qt::KeyboardModifierMask));
    return code != None && (key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta || key == Qt::Key_AltGr);
}

// --- a controller's own numbers -----------------------------------------------------------------

namespace
{
// SDL's names, by its numbers (SDL_GameControllerButton / Axis)
int NumberOf(const QString& name, std::initializer_list<const char*> names)
{
    int n = 0;
    for (const char* known : names)
    {
        if (!name.compare(QLatin1String(known), Qt::CaseInsensitive)) return n;
        n++;
    }
    return -1;
}

// "+lefty", "dpup": what the input turns into
bool ReadOutput(QString name, PadBind& b)
{
    const QChar half = name[0];
    if (half == '+' || half == '-') name.remove(0, 1);
    b.output = NumberOf(name, {"leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger"});
    b.toAxis = b.output >= 0;
    if (b.toAxis)
    {
        b.out = IsTrigger(b.output) || half == '+' ? UpperHalf : half == '-' ? LowerHalf : FullAxis;
        return true;
    }
    b.output = NumberOf(name, {"a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick", "leftshoulder", "rightshoulder",
                               "dpup", "dpdown", "dpleft", "dpright", "misc1", "paddle1", "paddle2", "paddle3", "paddle4", "touchpad"});
    return b.output >= 0;
}

// "b3", "h0.4", "a2", "-a1", "a3~"
bool ReadInput(QString from, PadBind& b)
{
    const QChar half = from[0];
    if (half == '+' || half == '-') from.remove(0, 1);
    const bool turned = from.endsWith('~');
    if (turned) from.chop(1);
    if (from.isEmpty()) return false;
    const QChar kind = from[0];
    const QStringList numbers = from.mid(1).split('.');
    bool ok = false;
    b.number = numbers[0].toInt(&ok);
    if (!ok) return false;
    if (kind == 'b') b.input = PadBind::Button;
    else if (kind == 'h')
    {
        if (numbers.size() != 2) return false;
        b.input = PadBind::HatWay;
        b.ways = numbers[1].toInt(&ok);
    }
    else if (kind == 'a')
    {
        b.input = PadBind::AxisPart;
        b.in = half == '+' ? UpperHalf : half == '-' ? LowerHalf : FullAxis;
        if (turned) std::swap(b.in.from, b.in.to);
    }
    else return false;
    return ok;
}

// The code by layout of what this input gives at `at` (an axis's value; a button or a hat: held); None: nothing
int Given(const PadBind& b, int at)
{
    // how far along its range
    const double way = b.input != PadBind::AxisPart ? 1 : double(at - b.in.from) / (b.in.to - b.in.from);
    if (!b.toAxis) return way >= 0.5 ? Pad(b.output) : None;
    const double value = b.out.from + way * (b.out.to - b.out.from);
    if (std::abs(value) < 16384) return None;
    return Stick(b.output, IsTrigger(b.output) ? 2 : value < 0 ? 1 : 0);
}

int ButtonToLayout(int raw, const PadLayout& layout)
{
    const bool hat = raw & Hat;
    for (const PadBind& b : layout.binds)
        if (hat ? b.input == PadBind::HatWay && b.number == (raw >> 4 & 0xF) && (b.ways & raw & 0xF) : b.input == PadBind::Button && b.number == raw)
            return Given(b, 1);
    return None;
}

// (pushed the way the code means: down for 1, up for the others)
int AxisToLayout(int axis, int direction, const PadLayout& layout)
{
    const int at = direction == 1 ? FullAxis.from : FullAxis.to;
    for (const PadBind& b : layout.binds)
        if (b.input == PadBind::AxisPart && b.number == axis && at >= std::min(b.in.from, b.in.to) && at <= std::max(b.in.from, b.in.to))
            return Given(b, at);
    return None;
}
}   // namespace

std::vector<PadBind> ParseMapping(const QString& mapping)
{
    std::vector<PadBind> out;
    const QStringList parts = QString(mapping).remove(' ').split(',');
    for (int i = 2; i < parts.size(); i++)   // (after the guid and the name)
    {
        const int colon = parts[i].indexOf(':');
        if (colon < 1 || colon + 1 >= parts[i].size()) continue;
        PadBind b;
        if (ReadOutput(parts[i].left(colon), b) && ReadInput(parts[i].mid(colon + 1), b)) out.push_back(b);
    }
    return out;
}

bool HasSwitchLetters(const QString& mapping, int type)
{
    for (const QString& part : mapping.split(','))
        if (part.startsWith("face:"))
        {
            if (part == "face:bayx") return true;
            if (part == "face:abxy" || part == "face:axby" || part == "face:sony") return false;
            break;
        }
    if (mapping.contains("SDL_GAMECONTROLLER_USE_GAMECUBE_LABELS")) return false;
    if (mapping.contains("SDL_GAMECONTROLLER_USE_BUTTON_LABELS")) return true;
    return type == 5 || (type >= 11 && type <= 13);   // a Switch Pro, the Joy-Cons
}

namespace
{
// A description from before SDL3 has the D-pad on buttons where SDL3's own drivers have a hat: the
// buttons after it are four lower there (SDL_FixupHIDAPIMapping)
void PutDpadOnHat(std::vector<PadBind>& binds)
{
    constexpr int up = 11, right = 14, ways[] = {1, 4, 8, 2};   // up, down, left, right
    if (std::none_of(binds.begin(), binds.end(), [](const PadBind& b) { return b.input == PadBind::Button && !b.toAxis && b.output == up; })) return;
    for (PadBind& b : binds)
    {
        if (b.input != PadBind::Button || b.toAxis || b.output < up) continue;
        if (b.output > right) b.number -= 4;
        else
        {
            b.input = PadBind::HatWay;
            b.number = 0;
            b.ways = ways[b.output - up];
        }
    }
}
}   // namespace

PadLayout KnownLayout(const SdlPad& pad)
{
    PadLayout l;
    l.pad = PadLayout::Known;
    l.binds = ParseMapping(pad.mapping);
    if (pad.dpadIsHat) PutDpadOnHat(l.binds);
    const bool turn = pad.overSdl3 && HasSwitchLetters(pad.mapping, pad.type);
    for (PadBind& b : l.binds)
        if (!b.toAxis) b.output = ButtonNumber(turn ? ByLetter(b.output) : b.output, pad.style);
    return l;
}

int ToLayout(int code, const PadLayout& layout)
{
    if (code == None || (code & ByLayout)) return code;
    const int first = HasButton(code) ? ButtonToLayout(code & 0xFFFF, layout) : None;
    const int second = HasAxis(code) ? AxisToLayout(code >> 24 & 0xF, code >> 20 & 0xF, layout) : None;
    if ((HasButton(code) && first == None) || (HasAxis(code) && second == None)) return code;
    if (first == None || first == second) return second;
    if (second == None) return first;
    if (HasButton(first) == HasButton(second)) return code;
    return HasButton(first) ? Join(first, second) : Join(second, first);
}

int AsRead(int code, const PadLayout& layout)
{
    if (code == None || layout.pad == PadLayout::NoPad) return code;
    if (layout.pad == PadLayout::Known) return ToLayout(code, layout);
    if (!(code & ByLayout)) return code;
    const int n = code >> 24 & 0xF;
    const bool trigger = HasAxis(code) && (n == 4 || n == 5), home = ButtonPart(code) == Pad(5);
    const int own = Join(home ? None : ButtonPart(code), trigger ? None : AxisPart(code));
    return own == None ? None : own & ~ByLayout;
}

int AsPlayed(int code, const PadLayout& layout) { return layout.pad == PadLayout::Unknown ? AsRead(code, layout) : code; }

// --- the bindings -------------------------------------------------------------------------------

bool HasOwnStick(const Codes& pad, int action)
{
    // (a controller SDL doesn't know has the default without ByLayout: AsRead)
    return IsDirection(action) && HasAxis(pad[action]) && (pad[action] & 0x0FF00000) == (Table[action].pad & 0x0FF00000);
}

bool StickGiven(const Codes& pad, int axis, int own, bool negative)
{
    for (int i = 0; i < Actions; i++)
    {
        if (HasOwnStick(pad, i) || !HasAxis(pad[i])) continue;
        if ((pad[i] >> 24 & 0xF) == ((pad[i] & ByLayout) ? axis : own) && (pad[i] >> 20 & 0xF) == (negative ? 1 : 0)) return true;
    }
    return false;
}

Bindings Bindings::Defaults()
{
    Bindings b;
    for (int i = 0; i < Actions; i++)
    {
        b.codes[Keyboard][i] = Table[i].key;
        b.codes[Controller][i] = Table[i].pad;
    }
    return b;
}

std::vector<int> Bindings::holders(Device d, int code, int except) const
{
    std::vector<int> out;
    for (int i = 0; i < Actions; i++)
        if (i != except && Shares(d, codes[d][i], code)) out.push_back(i);
    return out;
}

bool Bindings::needs(Device d, int action, int giving) const
{
    // (an old file can have no X: the Menu's own key is then the only way in)
    const bool wayIn = action == Buttons + HK_DuotoneMenu && codes[d][X] == None && giving != X;
    return Table[action].needed || wayIn;
}

Plan Bindings::plan(Device d, int action, int code) const
{
    Plan p;
    const int old = codes[d][action];
    p.code = d == Controller && IsDirection(action) ? HasAxis(code) ? Join(ButtonPart(old), code) : Join(code, AxisPart(old)) : code;
    p.holders = holders(d, p.code, action);
    for (int h : p.holders)
        if (needs(d, h, action) && Without(d, codes[d][h], p.code) == None) p.take = false;
    const int freed = Without(d, old, p.code);
    // (a DS button is on a key alone, whatever is held with it: it can't use a hotkey's Ctrl+F)
    const bool usable = d == Controller || !HeldWith(freed) || (p.holders.size() == 1 && p.holders.front() >= Buttons);
    p.swap = p.holders.size() == 1 && freed != None && usable;
    return p;
}

void Bindings::take(Device d, int action, const Plan& p)
{
    for (int h : p.holders) codes[d][h] = Without(d, codes[d][h], p.code);
    codes[d][action] = p.code;
}

void Bindings::swap(Device d, int action, const Plan& p)
{
    if (!p.swap) return;
    int& other = codes[d][p.holders.front()];
    const int freed = Without(d, codes[d][action], p.code), kept = Without(d, other, p.code);
    // (a D-pad direction swapped for a button keeps its stick, one swapped for a stick its button)
    other = d == Keyboard || kept == None ? freed : HasButton(freed) ? Join(ButtonPart(freed), AxisPart(kept)) : Join(ButtonPart(kept), freed);
    codes[d][action] = p.code;
}

bool Bindings::clear(Device d, int action)
{
    if (needs(d, action)) return false;
    codes[d][action] = None;
    return true;
}

Hint HintFor(const Bindings& b, const PadFacts& pad, bool padInUse, int action)
{
    const int button = b.at(Controller, action);
    if (!padInUse || !pad.there || !pad.has(button)) return {Keyboard, KeyName(b.at(Keyboard, action)), {}, pad.style, b.at(Keyboard, action)};
    return {Controller, PadName(button, pad.style), PadPictureNames(button), pad.style, button};
}

void FillUnset(Stored& stored, Device d, bool first, bool desk)
{
    if (first && std::all_of(stored.begin(), stored.end(), [](const std::optional<int>& c) { return c.value_or(None) == None; }))
        stored.fill(std::nullopt);
    auto free = [&](int code, int from, int to) {
        for (int i = from; i < to; i++)
            if (stored[i] && Shares(d, *stored[i], code)) return false;
        return true;
    };
    const bool own = d == Controller && std::any_of(stored.begin(), stored.end(), [](const std::optional<int>& c) { return c.value_or(None) != None && !(*c & ByLayout); });
    for (int i = 0; i < Actions; i++)
    {
        if (stored[i]) continue;
        if (own) { stored[i] = None; continue; }
        const bool page = i >= Buttons && IsPage(i - Buttons);
        const int code = !desk && !page ? None : d == Keyboard ? Table[i].key : Table[i].pad;
        // (the pages' letters won over a hotkey on the same key before they had lines in the file,
        // never over a DS button: so they do in a file from then)
        stored[i] = code != None && free(code, 0, page && first ? Buttons : Actions) ? code : None;
    }
}

void MoveTouchKey(Stored& keys, System system)
{
    std::optional<int>& touch = keys[Buttons + HK_SwapScreens];
    if (touch != int(Qt::Key_Shift) || std::count(keys.begin(), keys.end(), std::optional<int>(ControlKey(system)))) return;
    touch = ControlKey(system);
}

// --- hearing a controller -----------------------------------------------------------------------

bool PadCapture::idle(const PadReading& r)
{
    if (r.buttons) return false;
    for (uint8_t h : r.hats) if (h) return false;
    for (int a = 0; a < int(r.axes.size()); a++)
    {
        if (a == r.walkX || a == r.walkY) continue;
        // (a trigger by the controller's own numbers rests at the bottom of its range)
        const int at = !r.byLayout && r.axes[a] < -28000 ? -32768 : 0;
        if (std::abs(r.axes[a] - at) > 8000) return false;
        rest[a] = int16_t(at);
    }
    return true;
}

std::optional<int> PadCapture::feed(const PadReading& r)
{
    if (state == Letting && idle(r)) state = Listening;
    else if (state == Leaving && idle(r)) state = Off;
    if (state != Listening) return std::nullopt;

    const int numbers = r.byLayout ? ByLayout : 0;
    int code = None;
    for (int b = 0; b < 64 && code == None; b++)
        if (r.buttons >> b & 1) code = numbers | b;
    for (int h = 0; h < int(r.hats.size()) && code == None; h++)
        for (int way = 1; way <= 8 && code == None; way <<= 1)
            if (r.hats[h] & way) code = numbers | Hat | h << 4 | way;
    for (int a = 0; a < int(r.axes.size()) && code == None; a++)
    {
        if (a == r.walkX || a == r.walkY || std::abs(r.axes[a] - rest[a]) < 16384) continue;
        const bool trigger = r.byLayout ? a == 4 || a == 5 : rest[a] < 0;
        code = numbers | Axis | a << 24 | (trigger ? 2 : r.axes[a] < 0 ? 1 : 0) << 20 | NoButton;
    }
    if (code == None) return std::nullopt;
    state = Leaving;
    return code;
}
}
