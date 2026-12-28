/*
    Duotone: the "Keys and buttons" page (GPL-3.0, same as melonDS). Duotone's docs/MENUS.md "Keys
    and buttons"; the logic: KeyBindings.h; the drawing: KeyBindingsPagePaint.cpp.

    Options, Controls, first row: the DS's buttons, fast forward held and switched, the affix
    numbers, Pause, Swap screens and Full screen, all on one page, a tab for the keyboard and one for the controller. A,
    then the new key or button: bound and saved. One that another action has is offered as a swap
    (or, with nothing to give back, taken). X clears one, but never what the menus need
    (KeyBindings::Bindings::needs). Reset puts the open tab's defaults back, after a question.

    Waiting: Esc keeps the old key; every controller button can be chosen, so there five seconds
    without a press keep the old one. A click cancels both.

    The page's own keys work whatever is bound: the arrows, Enter (change), Delete (clear), Tab (the
    other tab), Esc and Backspace (back). So do the mouse and, as in every menu, the DS buttons.

    On a computer only (Offered): a phone has no keyboard, and its controllers go another way
    (IronStick::PadToDS), so the setting isn't there.

    In the new look (UiLook "keys"; KeyBindingsPageLook.h): the approved page. The same places in another order
    (actionAt), the names in capitals, a cross and an arrow: both B's way back but for the list, where both close it.

    An App screen of its own in front of the Menus, as the Moves page is: Options stays up behind it
    and shows again when it closes.

    Threads: buttons() on the emulator thread, the rest on the GUI thread, all with the shell's
    mutex held.
*/
#ifndef KEYBINDINGSPAGE_H
#define KEYBINDINGSPAGE_H

#include <algorithm>
#include <functional>
#include <vector>

#include <QElapsedTimer>
#include <QRectF>
#include <QStringList>

#include "AppScreen.h"
#include "KeyBindings.h"
#include "MenuPad.h"
#include "MenuScreens.h"
#include "PadPictures.h"
#include "UiPage.h"
#include "UiPrompts.h"

class KeyBindingsPage : public AppScreen
{
public:
    // What the page asks of the window it is in (EmuInstance, set by the shell)
    using Pad = KeyBindings::PadFacts;
    struct Link
    {
        std::function<KeyBindings::Bindings()> load;
        std::function<void(const KeyBindings::Bindings& from, const KeyBindings::Bindings& to)> store;
        std::function<Pad()> pad;             // the controller in use
        std::function<void(bool)> hearPad;    // wait for its next button / stop
        std::function<int()> heard;           // ... the code it caught, once (else None)
    };

    explicit KeyBindingsPage(AppShellHost& host) : host(host) {}
    void connect(Link l) { link = std::move(l); }
    static bool Offered();                    // this device has the page (its Settings rows show)
    void open();
    void close();
    bool isOpen() const { return openNow; }

    // --- AppScreen ---
    const char* name() const override { return "key_bindings"; }
    bool visible() const override { return openNow; }
    bool covers() const override { return openNow; }
    bool takesEveryTap() const override { return openNow; }
    bool hidesControls(const AppView&) const override { return openNow; }
    melonDS::u32 version() const override { return ver; }
    bool animating() override { return openNow && mode == Mode::WaitPad; }
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool rawKey(int code, bool repeat) override;
    void beginPaint(const AppView& v) override { if (v.keeps()) hits.clear(); }
    void paint(QPainter& p, const AppView& v) override;
    void saveHits() override { savedHits = hits; }   // (the new look's stay the window's by themselves: UiPage's keep)
    void restoreHits() override { hits = savedHits; }
    bool press(QPoint at) override;
    void release(QPoint at, bool lost) override;
    bool wheel(int) override { return openNow; }
    QJsonObject state() const override;

private:
    enum class Mode { List, WaitKey, WaitPad, AskTaken, AskReset };
    // a control: a place on the page (its slot), a tab (its device), Close, a question's Yes (0) / No (1)
    struct Spot
    {
        enum What { Nothing, Slot, Tab, Close, Answer, Back } what = Nothing;
        int n = 0;
        bool operator==(const Spot& o) const { return what == o.what && n == o.n; }
    };
    struct Hit { QRectF r; Spot spot; };

    static constexpr int WaitMs = 5000;
    // the places, by number: the left column down, then the right one (actionAt)
    static constexpr int LeftRows = 9, RightRows = 10, Slots = LeftRows + RightRows;
    static constexpr int columnOf(int s) { return s >= LeftRows; }
    static constexpr int rowOf(int s) { return s - columnOf(s) * LeftRows; }

    bool waiting() const { return mode == Mode::WaitKey || mode == Mode::WaitPad; }
    bool asking() const { return mode == Mode::AskTaken || mode == Mode::AskReset; }
    static constexpr int Reset = LeftRows - 1;
    int actionAt(int slot) const;             // None: Reset to defaults
    int action() const { return actionAt(slot); }
    // (the new look has the names in capitals, as the game has its buttons')
    QString inLook(const QString& name) const { return look ? name.toUpper() : name; }
    QString codeName(int code) const { return inLook(KeyBindings::Name(device, code, pad.style)); }
    QString actionName(int a) const { return inLook(KeyBindings::Info(a).name); }
    QString padKind() const { return !pad.there ? QString("Not connected") : pad.known || pad.name.isEmpty() ? QString(KeyBindings::StyleName(pad.style)) : pad.name; }
    const char* thing() const { return device == KeyBindings::Keyboard ? "key" : "button"; }
    QStringList alsoOn(int a) const;          // the other actions on the same key / button
    bool highlighted(int s) const;            // the slot a question is about, besides the focused one
    bool reachable(int code) const { return device == KeyBindings::Keyboard || !pad.there || pad.has(code); }   // (else shown as None)
    struct Tip { std::vector<int> actions; const char* fixed; const char* what; };   // "J, or Enter: change"
    std::vector<Tip> tips() const;
    QString says() const;                     // the help strip
    QString question() const;
    int secondsLeft() const { return int((WaitMs - std::min<qint64>(WaitMs, waited.elapsed()) + 999) / 1000); }

    void move(int dx, int dy);
    void choose(const Spot& s);
    void openTab(KeyBindings::Device d);
    void startWait();
    void endWait(const QString& say);
    void bind(int code);                      // a key / button caught: bound, or the question
    void clearFocused();
    void reply(bool yes);
    void apply(const KeyBindings::Bindings& to, const QString& say);
    void back();
    void paintTips(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& r) const;
    void paintSlot(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const QRectF& r, int s) const;
    void changed() { ver++; host.redraw(); }
    // the new look (KeyBindingsPageLookView.cpp)
    void readLook();
    void paintLook(QPainter& p, const AppView& v);
    KeyBindings::Hint hintFor(int action) const;
    std::vector<UiPrompt> prompts() const;
    Spot spotOf(const QString& target) const;
    static const std::vector<std::pair<const char*, Spot>>& fixedSpots();

    AppShellHost& host;
    Link link;
    bool openNow = false;
    Mode mode = Mode::List;
    KeyBindings::Bindings now{};
    Pad pad;
    KeyBindings::Device device = KeyBindings::Keyboard;   // the open tab
    int slot = 0;                             // the focus (columnOf, rowOf)
    int answer = 0;                           // ... in a question: Yes, No
    KeyBindings::Plan plan;                   // what AskTaken asks about
    QString message;                          // the last thing done, until the next press
    QElapsedTimer waited;
    int caughtKey = KeyBindings::None;        // the key a wait just took, until another goes down: its repeats do nothing
    MenuPadRepeat repeat;
    const RomArt* look = nullptr;             // the new one, or today's
    UiTargets targets;                        // ... and what can be tapped in it
    std::vector<Hit> hits, savedHits;
    Spot pressed;
    melonDS::u32 ver = 1;
};

#endif
