/*
    Duotone: what the Keys and buttons page shows and hears in the new look (GPL-3.0, same as melonDS). The page:
    KeyBindingsPage.h; the paint alone: KeyBindingsPageLook.h.
*/
#include "KeyBindingsPage.h"

#include <cstring>

#include "KeyBindingsPageLook.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace KeyBindings;

static_assert(KeysLook::Slots == 19 && KeysLook::LeftRows == 9);

void KeyBindingsPage::readLook()
{
    const RomArt* now = UiLook::For(UiLook::Screen::Keys, TouchControls::PhoneLayout());
    if (now == look) return;
    const int on = actionAt(slot);
    look = now;
    targets = {};
    hits.clear();
    for (int s = 0; s < Slots; s++) if (actionAt(s) == on) slot = s;   // (the looks have them in another order)
    changed();
}

// What does it here: the open tab's own key or button; with nothing on it the page's fixed key
Hint KeyBindingsPage::hintFor(int action) const
{
    const Hint h = HintFor(now, pad, device == Controller, action);
    if (!h.name.isEmpty()) return h;
    for (const Tip& t : tips())
        if (t.actions.front() == action)
        {
            for (int other : t.actions) if (!HintFor(now, pad, device == Controller, other).name.isEmpty()) return h;
            return {Keyboard, t.fixed, {}, pad.style, KeyBindings::None};
        }
    return h;
}

// tips(), and the ways to move where they are keys: a controller's needs no telling
std::vector<UiPrompt> KeyBindingsPage::prompts() const
{
    const bool keys = device == Keyboard || !pad.there, dead = device == Controller && !pad.there && !asking();
    std::vector<UiPrompt> all;
    for (const Tip& t : tips())
    {
        const int a = t.actions.front();
        if (keys && a == (asking() ? UiButton::B : UiButton::L))
            all.push_back(asking() ? UiPrompt{{UiButton::Up, UiButton::Down}, "MOVE"} : UiPrompt{{UiButton::Up, UiButton::Down, UiButton::Left, UiButton::Right}, "CHOOSE"});
        if (dead && (a == UiButton::A || a == UiButton::X) && slot != Reset) continue;   // (there is no button to change)
        all.push_back({t.actions, QString(t.what).toUpper()});
    }
    return all;
}

KeyBindingsPage::Spot KeyBindingsPage::spotOf(const QString& target) const
{
    const auto numbered = [&](const char* before) { return target.startsWith(before) ? target.mid(int(std::strlen(before))).toInt() : -1; };
    if (const int n = numbered("keys.slot."); n >= 0) return {Spot::Slot, n};
    if (const int n = numbered("keys.tab."); n >= 0) return {Spot::Tab, n};
    if (target == "keys.yes") return {Spot::Answer, 0};
    if (target == "keys.no") return {Spot::Answer, 1};
    if (target == "keys.arrow") return {Spot::Back};
    if (target == "keys.cross") return {asking() ? Spot::Back : Spot::Close};   // (a question's: no)
    return {};
}

void KeyBindingsPage::paintLook(QPainter& p, const AppView& v)
{
    KeysLook::View shown;
    shown.tab = device;
    shown.there = pad.there;
    if (device == Controller) shown.found = padKind().toUpper();
    shown.help = says();
    shown.answer = asking() ? answer : -1;
    if (mode == Mode::WaitKey) shown.foot = "PRESS ANY KEY    ESC CANCEL";
    if (mode == Mode::WaitPad) shown.foot = "PRESS ANY BUTTON    WAIT TO CANCEL";
    for (int s = 0; s < Slots; s++)
    {
        const int a = actionAt(s);
        KeysLook::Slot one;
        const bool on = s == slot;
        one.state = on && waiting() ? KeysLook::Slot::Waits : on ? KeysLook::Slot::Picked : highlighted(s) ? KeysLook::Slot::Same : KeysLook::Slot::Plain;
        one.name = a == KeyBindings::None ? QString("RESET TO DEFAULTS") : actionName(a);
        if (a == KeyBindings::None) one.value = "RESET";
        else if (one.state == KeysLook::Slot::Waits) one.value = device == Keyboard ? "PRESS A KEY" : "PRESS A BUTTON";
        else if (const int code = now.at(device, a); code != KeyBindings::None && reachable(code))
        {
            one.value = codeName(code);
            one.shared = !alsoOn(a).isEmpty();
            // (the stick as its letter: the same size as the buttons)
            if (device == Controller)
                for (const char* name : PadPictureNames(code))
                {
                    const QImage* picture = host.padPictures().of(pad.style, std::strcmp(name, "stick") ? name : "l3");
                    if (!picture) { one.pictures.clear(); break; }
                    one.pictures.push_back(*picture);
                }
            if (!one.pictures.empty()) one.value = inLook(BesidePicture(Name(device, code, pad.style)));
        }
        shown.places.push_back(std::move(one));
    }
    UiPage page(p, UiRoom(TouchControls::PageArea(v.winW, v.winH)), *look, host.game().rosa, targets, v.keeps());
    KeysLook::Paint(page, *look, shown, UiPrompts([this](int a) { return hintFor(a); }, prompts()));
    if (!v.keeps()) return;
    // (for the state: as today's page has them)
    for (int s = 0; s < Slots; s++) if (const QRectF r = targets.rect(QString("keys.slot.%1").arg(s)); !r.isEmpty()) hits.push_back({r, {Spot::Slot, s}});
    for (int d = 0; d < Devices; d++) if (const QRectF r = targets.rect(QString("keys.tab.%1").arg(d)); !r.isEmpty()) hits.push_back({r, {Spot::Tab, d}});
    for (const auto& [name, spot] : {std::pair("keys.yes", Spot{Spot::Answer, 0}), std::pair("keys.no", Spot{Spot::Answer, 1}), std::pair("keys.cross", Spot{Spot::Close}), std::pair("keys.arrow", Spot{Spot::Back})})
        if (const QRectF r = targets.rect(name); !r.isEmpty()) hits.push_back({r, spot});
}
