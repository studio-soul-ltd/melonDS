/*
    Duotone: the Keys and buttons page (GPL-3.0, same as melonDS). KeyBindingsPage.h; its drawing:
    KeyBindingsPagePaint.cpp.
*/
#include "KeyBindingsPage.h"

#include <QJsonArray>

#include "MenuGadgets.h"
#include "TouchControls.h"

using namespace melonDS;
using namespace KeyBindings;

namespace
{
constexpr int Yes = 0, No = 1;
}

bool KeyBindingsPage::Offered()
{
#ifdef __ANDROID__
    return false;
#else
    return !TouchControls::PhoneLayout();
#endif
}

int KeyBindingsPage::actionAt(int slot) const
{
    static constexpr int left[LeftRows] = {6, 7, 5, 4, 0, 1, 10, 11, None};   // Up Down Left Right A B X Y, Reset to defaults
    static constexpr int right[][RightRows] = {
        {9, 8, 3, 2, Buttons + HK_FastForward, Buttons + HK_FastForwardToggle, Buttons + HK_AffixNumbers, Buttons + HK_Pause, Buttons + HK_SwapScreens, Buttons + HK_FullscreenToggle},
        {9, 8, 3, 2, Buttons + HK_FastForward, Buttons + HK_FastForwardToggle, Buttons + HK_Pause, Buttons + HK_SwapScreens, Buttons + HK_FullscreenToggle, Buttons + HK_AffixNumbers},   // (the new look)
    };
    slot = std::clamp(slot, 0, Slots - 1);
    return columnOf(slot) ? right[look != nullptr][rowOf(slot)] : left[slot];
}

void KeyBindingsPage::open()
{
    if (!link.load || !Offered()) return;
    readLook();
    now = link.load();
    pad = link.pad();
    mode = Mode::List;
    device = Keyboard;
    slot = 0;
    message.clear();
    repeat.swallow();
    openNow = true;
    changed();
}

void KeyBindingsPage::close()
{
    if (!openNow) return;
    if (waiting()) link.hearPad(false);
    mode = Mode::List;
    openNow = false;
    changed();
}

// --- what it says --------------------------------------------------------------------------------

QStringList KeyBindingsPage::alsoOn(int a) const
{
    QStringList out;
    for (int other : now.holders(device, now.at(device, a), a)) out << actionName(other);
    return out;
}

bool KeyBindingsPage::highlighted(int s) const
{
    return mode == Mode::AskTaken && actionAt(s) != None && std::count(plan.holders.begin(), plan.holders.end(), actionAt(s));
}

QString KeyBindingsPage::question() const
{
    if (mode == Mode::AskReset)
        return device == Keyboard ? "Put every keyboard key back to how it came?\nYour controller's buttons stay as they are."
                                  : "Put every controller button back to how it came?\nYour keyboard's keys stay as they are.";
    QStringList who;
    for (int h : plan.holders) who << actionName(h);
    // (the part they share: a D-pad direction keeps its stick, which isn't what was pressed)
    int shared = plan.code;
    for (int h : plan.holders)
        if (const int part = Shared(device, plan.code, now.at(device, h)); part != None) shared = part;
    const QString names = who.join(" and "), taken = QString("%1 is already %2.").arg(codeName(shared), names);
    if (!plan.swap) return taken + QString(" Take it?\n%1 will have no %2.").arg(names, thing());
    Bindings to = now;
    to.swap(device, action(), plan);
    return taken + QString(" Swap them?\n%1 gets %2.").arg(names, codeName(to.at(device, plan.holders.front())));
}

std::vector<KeyBindingsPage::Tip> KeyBindingsPage::tips() const
{
    static constexpr int A = 0, B = 1, L = 9, R = 8, X = 10;
    if (asking()) return {{{A}, "Enter", "choose"}, {{B}, "Esc", "no"}};
    if (waiting()) return {};
    return {{{A}, "Enter", "change"}, {{X}, "Delete", "clear"}, {{L, R}, "Tab", "device"}, {{B}, "Esc", "back"}};
}

QString KeyBindingsPage::says() const
{
    if (asking()) return question();
    const int a = action();
    const QString had = a == None ? QString() : now.at(device, a) == None ? QString("none") : codeName(now.at(device, a));
    if (mode == Mode::WaitKey) return QString("Press the new key for %1.\nEsc keeps %2.").arg(actionName(a), had);
    if (mode == Mode::WaitPad) return QString("Press the new button for %1.\nWait %2 second%3 to keep %4.").arg(actionName(a)).arg(secondsLeft()).arg(secondsLeft() == 1 ? "" : "s", had);
    if (!message.isEmpty()) return message;
    if (device == Controller && !pad.there) return "No controller connected. Plug one in or pair it,\nand its own buttons show here.";
    if (a == None) return device == Keyboard ? "Every keyboard key back to how it came." : "Every controller button back to how it came.";
    if (now.at(device, a) != None && !reachable(now.at(device, a)))
        return QString("This controller has no %1 button.\n%2").arg(had, Info(a).help);
    const QStringList also = alsoOn(a);
    const std::vector<int> others = now.holders(device, now.at(device, a), a);
    auto isPage = [](int action) { return action >= Buttons && IsPage(action - Buttons); };
    if (!also.isEmpty())
    {
        // (a page opens only from a key that has nothing else: KeyboardInput.h, MainWindow::keyPressEvent)
        const bool pageToo = device == Keyboard && !IsModifier(now.at(device, a)) && (isPage(a) || std::any_of(others.begin(), others.end(), isPage));
        return QString("%1 is on %2 too.\n%3").arg(had, also.join(" and "), pageToo ? "Only one of them answers." : also.size() == 1 ? "Both answer." : "All of them answer.");
    }
    return Info(a).help;
}

// --- what the player does ------------------------------------------------------------------------

void KeyBindingsPage::move(int dx, int dy)
{
    if (asking()) { answer = std::clamp(answer + dx + dy, int(Yes), int(No)); return; }
    const int column = std::clamp(columnOf(slot) + dx, 0, 1);
    const int row = look && slot == Reset && dx > 0 ? RightRows - 1 : rowOf(slot);   // (there it stands on the last row)
    slot = column * LeftRows + std::clamp(row + dy, 0, (column ? RightRows : LeftRows) - 1);
}

void KeyBindingsPage::openTab(Device d)
{
    if (mode == Mode::List) device = d;
}

void KeyBindingsPage::choose(const Spot& s)
{
    if (s.what == Spot::Tab) openTab(Device(s.n));
    else if (s.what == Spot::Close) close();
    else if (s.what == Spot::Back) back();
    else if (s.what == Spot::Answer) reply(s.n == Yes);
    else if (s.what == Spot::Slot)
    {
        slot = s.n;
        if (actionAt(slot) == None) { mode = Mode::AskReset; answer = No; }
        else startWait();
    }
}

void KeyBindingsPage::startWait()
{
    if (device == Controller && !pad.there)
    {
        message.clear();   // (says: connect one)
        return;
    }
    mode = device == Keyboard ? Mode::WaitKey : Mode::WaitPad;
    waited.start();
    if (mode == Mode::WaitPad) link.hearPad(true);
}

void KeyBindingsPage::endWait(const QString& say)
{
    if (mode == Mode::WaitPad) link.hearPad(false);
    mode = Mode::List;
    message = say;
}

void KeyBindingsPage::bind(int code)
{
    plan = now.plan(device, action(), code);
    const QString name = actionName(action()), key = codeName(plan.code);
    if (now.at(device, action()) == plan.code) return endWait(QString("%1 is %2 already.").arg(key, name));
    if (!plan.holders.empty() && !plan.swap && !plan.take)
    {
        const QString holder = actionName(plan.holders.front());
        return endWait(QString("%1 is %2, which the menus need.\nGive %2 another %3 first.").arg(codeName(code), holder, thing()));
    }
    endWait(QString());
    if (!plan.holders.empty())
    {
        mode = Mode::AskTaken;
        answer = Yes;
        return;
    }
    Bindings to = now;
    to.take(device, action(), plan);
    apply(to, QString("%1 is now %2.").arg(name, key));
}

void KeyBindingsPage::clearFocused()
{
    const int a = action();
    if (a == None || now.at(device, a) == None) return;
    Bindings to = now;
    if (to.clear(device, a)) apply(to, QString("%1 has no %2 now.").arg(actionName(a), thing()));
    else message = QString("The menus need %1: give it another %2 instead.").arg(actionName(a), thing());
}

void KeyBindingsPage::reply(bool yes)
{
    const Mode asked = mode;
    mode = Mode::List;
    if (!yes) { message.clear(); return; }
    Bindings to = now;
    if (asked == Mode::AskReset)
    {
        to.codes[device] = Bindings::Defaults().codes[device];
        apply(to, device == Keyboard ? "Every keyboard key is back to how it came." : "Every controller button is back to how it came.");
        return;
    }
    if (plan.swap) to.swap(device, action(), plan);
    else to.take(device, action(), plan);
    apply(to, QString("%1 is now %2.").arg(actionName(action()), codeName(plan.code)));
}

void KeyBindingsPage::apply(const Bindings& to, const QString& say)
{
    link.store(now, to);
    now = link.load();   // (the defaults, on a controller SDL doesn't know, as it reads them)
    message = say;
}

void KeyBindingsPage::back()
{
    if (waiting()) endWait(QString());
    else if (asking()) reply(false);
    else close();
}

// --- input ---------------------------------------------------------------------------------------

bool KeyBindingsPage::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    const MenuPad p = repeat.step(~b.held & 0xFFF);
    if (!openNow) return false;
    readLook();
    if (const Pad found = link.pad(); found != pad)
    {
        pad = found;
        // (another controller: its own numbers may read otherwise, so may the button a question is about)
        now = link.load();
        if (mode == Mode::AskTaken && device == Controller) reply(false);
        else if (mode == Mode::WaitPad && !pad.there) endWait("The controller is gone.");
        changed();
    }
    if (mode == Mode::WaitPad)
    {
        if (const int code = link.heard(); code != None) { bind(code); changed(); }
        else if (waited.elapsed() >= WaitMs) { back(); changed(); }
        return true;
    }
    if (mode == Mode::WaitKey)
    {
        // (the keys are the page's while it waits, rawKey: this B is a controller's)
        if (p.b) { back(); changed(); }
        return true;
    }
    if (!p.any()) return true;
    message.clear();
    if (p.dx || p.dy) move(p.dx, p.dy);
    else if (p.b) back();
    else if (p.l) openTab(Keyboard);
    else if (p.r) openTab(Controller);
    else if (p.x) { if (!asking()) clearFocused(); }
    else if (p.a) choose(asking() ? Spot{Spot::Answer, answer} : Spot{Spot::Slot, slot});
    changed();
    return true;
}

bool KeyBindingsPage::rawKey(int code, bool repeated)
{
    if (!openNow) return false;
    if (!repeated) caughtKey = None;
    else if (code == caughtKey) return true;   // (just bound and still down: it doesn't move the focus or the answer)
    const int key = code & ~int(Qt::KeypadModifier);   // (a Mac marks the arrows as the number pad's)
    if (waiting())
    {
        if (repeated) return true;   // (the key that began it, still down)
        if (key == Qt::Key_Escape) back();
        else if (mode == Mode::WaitKey) { bind(code); caughtKey = code; }
        changed();
        return true;
    }
    const int dx = (key == Qt::Key_Right) - (key == Qt::Key_Left), dy = (key == Qt::Key_Down) - (key == Qt::Key_Up);
    const bool enter = key == Qt::Key_Return || key == Qt::Key_Enter, leave = key == Qt::Key_Escape || key == Qt::Key_Backspace;
    if (!dx && !dy && !enter && !leave && key != Qt::Key_Delete && key != Qt::Key_Tab) return false;
    if (repeated && !dx && !dy) return true;
    message.clear();
    if (dx || dy) move(dx, dy);
    else if (leave) back();
    else if (key == Qt::Key_Tab) openTab(device == Keyboard ? Controller : Keyboard);
    else if (key == Qt::Key_Delete) { if (!asking()) clearFocused(); }
    else choose(asking() ? Spot{Spot::Answer, answer} : Spot{Spot::Slot, slot});
    changed();
    return true;
}

bool KeyBindingsPage::press(QPoint at)
{
    if (!openNow) return false;
    if (look)
    {
        targets.press(at);
        host.redraw();
        return true;
    }
    pressed = Spot();
    for (const Hit& h : hits) if (h.r.contains(at)) pressed = h.spot;
    return true;
}

void KeyBindingsPage::release(QPoint at, bool lost)
{
    if (look)
    {
        const Spot on = spotOf(lost ? QString() : targets.lift(at));
        targets.lost();
        if (lost || !openNow) return host.redraw();
        changed();
        if (waiting()) return back();
        if (on.what == Spot::Nothing) return;
        message.clear();
        return choose(on);
    }
    const Spot spot = pressed;
    pressed = Spot();
    if (lost || !openNow) return;
    changed();
    if (waiting()) { back(); return; }
    for (const Hit& h : hits)
        if (h.spot == spot && h.r.contains(at))
        {
            message.clear();
            choose(spot);
            return;
        }
}

// --- tests ---------------------------------------------------------------------------------------

QJsonObject KeyBindingsPage::state() const
{
    static const char* const modes[] = {"list", "wait_key", "wait_pad", "ask_taken", "ask_reset"};
    static const char* const spots[] = {"", "slot", "tab", "close", "answer", "back"};
    QJsonObject o{{"open", openNow}, {"offered", Offered()}};
    if (!openNow) return o;
    QJsonArray slotList, hs;
    QJsonObject keys, pads;
    for (int s = 0; s < Slots; s++) slotList.append(actionAt(s) == None ? "reset" : Info(actionAt(s)).config);
    for (int a = 0; a < Actions; a++)   // (the ones not on the page too)
    {
        if (now.at(Keyboard, a) != None) keys[Info(a).config] = KeyName(now.at(Keyboard, a));
        if (now.at(Controller, a) != None) pads[Info(a).config] = PadName(now.at(Controller, a), pad.style);
    }
    for (const Hit& h : hits) hs.append(QJsonObject{{"what", spots[h.spot.what]}, {"n", h.spot.n}, {"rect", MenuGadgets::RectJson(h.r)}});
    o["look"] = look != nullptr;
    o["mode"] = modes[int(mode)];
    o["tab"] = device == Keyboard ? "keyboard" : "controller";
    o["slots"] = slotList;
    o["slot"] = slot;
    o["keys"] = keys;
    o["pads"] = pads;
    o["answer"] = answer == Yes ? "yes" : "no";
    o["says"] = says();
    o["controller"] = pad.there ? pad.name : QString();
    o["controller_kind"] = !pad.there ? QString() : QString(StyleName(pad.style));
    o["controller_known"] = pad.known;
    QJsonArray missing;
    for (int a = 0; a < Actions; a++) if (pad.there && now.at(Controller, a) != None && !pad.has(now.at(Controller, a))) missing.append(Info(a).config);
    o["missing"] = missing;                  // bound to a button this controller doesn't have
    o["pictures"] = host.padPictures().any();
    o["hits"] = hs;
    return o;
}
