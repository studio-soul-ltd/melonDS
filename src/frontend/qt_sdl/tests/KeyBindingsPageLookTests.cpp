/*
    Duotone: Keys and buttons in the new look (KeyBindingsPageLook.h; Duotone docs/UI_LOOK_BUILD.md): its page alone,
    without a window or a binding behind it:
      - every action, tab, answer and sign has its place to click, inside the window at every shape, and is what a click
        in its middle finds; while it waits for a key only the signs are there, in a question only the answers too;
      - YES and NO never cover what they are about, wherever that stands;
      - what a paint keeps is within what a screen may; another focus draws one column again, and in the other one nothing;
      - long names, a letter the font lacks, a button without a picture don't break anything.

        cmake --build <build> --target duotone-keyslook-tests && [DUO_ROM=<ROM>] <build>/duotone-keyslook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures; DUO_PADS=<folder>: the buttons')

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "KeyBindingsPageLook.h"
#include "MenuPictures.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return false; }

using namespace KeysLook;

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

const RomArt& art()
{
    static const RomArt a(qEnvironmentVariable("DUO_ROM", "/no/such.nds"));
    return a;
}

constexpr int Reset = LeftRows - 1, OnOff = LeftRows + 5, Swap = LeftRows + 7;

// The page as it opens on this tab, the buttons an Xbox controller's
View page(int tab, int picked, const QString& help)
{
    static const char* const names[Slots] = {"UP", "DOWN", "LEFT", "RIGHT", "A", "B", "X", "Y", "RESET TO DEFAULTS",
                                             "L", "R", "START", "SELECT", "FAST FORWARD: HOLD", "FAST FORWARD: ON/OFF", "PAUSE", "SWAP SCREENS", "FULL SCREEN", "AFFIX NUMBERS: HOLD"};
    static const char* const keys[Slots] = {"W", "S", "A", "D", "J", "K", "U", "Y", "RESET", "Q", "E", "ENTER", "BACKSPACE", "TAB", "SPACE", "", "CTRL", "F12", "SHIFT"};
    static const char* const pads[Slots] = {"UP", "DOWN", "LEFT", "RIGHT", "A", "B", "X", "Y", "RESET", "LB", "RB", "MENU", "VIEW", "RT", "LT", "XBOX", "PRESS", "SHARE", "PRESS"};
    static const std::vector<const char*> pictures[Slots] = {{"up", "l3"}, {"down", "l3"}, {"left", "l3"}, {"right", "l3"}, {"a"}, {"b"}, {"x"}, {"y"}, {},
                                                             {"l1"}, {"r1"}, {"start"}, {"select"}, {"r2"}, {"l2"}, {"home"}, {"r3"}, {"share"}, {"l3"}};
    View v;
    v.tab = tab;
    v.there = true;
    if (tab) v.found = "XBOX";
    v.help = help;
    for (int i = 0; i < Slots; i++)
    {
        Slot s;
        s.name = names[i];
        s.value = (tab ? pads : keys)[i];
        if (i == picked) s.state = Slot::Picked;
        if (tab)
            for (const char* one : pictures[i])
                if (const QImage picture(qEnvironmentVariable("DUO_PADS") + "/pad-xbox-" + one + ".png"); !picture.isNull()) s.pictures.push_back(picture);
        v.places.push_back(s);
    }
    return v;
}

View waits(int tab)
{
    View v = page(tab, OnOff, tab ? "Press the new button for FAST FORWARD: ON/OFF.\nWait 5 seconds to keep LT." : "Press the new key for FAST FORWARD: ON/OFF.\nEsc keeps SPACE.");
    v.places[OnOff].state = Slot::Waits;
    v.places[OnOff].value = tab ? "PRESS A BUTTON" : "PRESS A KEY";
    v.foot = tab ? "PRESS ANY BUTTON    WAIT TO CANCEL" : "PRESS ANY KEY    ESC CANCEL";
    return v;
}

View asks(int tab, int about, int same, int answer)
{
    View v = page(tab, about, same < 0 ? "Put every keyboard key back to how it came?\nYour controller's buttons stay as they are."
                                       : "RIGHT STICK PRESS is already SWAP SCREENS. Swap them?\nSWAP SCREENS gets LT.");
    if (same >= 0) v.places[same].state = Slot::Same;
    v.answer = answer;
    return v;
}

struct Sample { std::string what; View view; };
std::vector<Sample> samples()
{
    View none = page(1, OnOff, "No controller connected. Plug one in or pair it,\nand its own buttons show here."), odd = page(0, 7, "The Y button: your registered items on the map.");
    none.there = false;
    none.found = "NOT CONNECTED";
    odd.places[0].value = "UP ARROW";
    odd.places[1].value = "CTRL+SHIFT+PAGE DOWN";
    odd.places[2].value = QString::fromUtf8("\u0424");   // (a Russian keyboard's)
    odd.places[3].shared = odd.places[4].shared = true;
    odd.places[17].value.clear();
    View pad = page(1, 4, "Y is on X and START and SELECT and FAST FORWARD: HOLD and FAST FORWARD: ON/OFF and SWAP SCREENS too.\nAll of them answer.");
    pad.found = "A CONTROLLER WITH A VERY LONG NAME OF ITS OWN";
    pad.places[4].pictures.clear();
    pad.places[4].value = "BUTTON 17 / LEFT STICK UP";
    pad.places[5].shared = true;
    return {{"keyboard", page(0, OnOff - 1, "Speeds the game up while you hold it.")}, {"controller", page(1, OnOff, "Press once to speed the game up, again to go back.")},
            {"none", none}, {"press", waits(0)}, {"controller-press", waits(1)}, {"same", asks(0, OnOff - 1, OnOff, 0)}, {"controller-same", asks(1, OnOff, Swap, 0)},
            {"reset", asks(0, Reset, -1, 1)}, {"odd", odd}, {"controller-odd", pad}};
}

struct Drawn { QImage picture; UiTargets targets; };

Drawn paint(const View& v, QSize window = {1920, 1080}, bool rosa = false)
{
    Drawn d;
    d.picture = QImage(window, QImage::Format_ARGB32_Premultiplied);
    d.picture.fill(0xFF406040);
    QPainter p(&d.picture);
    UiPage page(p, UiRoom(QRectF(QPointF(), window)), art(), rosa, d.targets, true);
    KeyBindings::PadFacts pad;
    pad.there = true;
    const std::vector<UiPrompt> list{{{UiButton::A}, "CHANGE"}, {{UiButton::X}, "CLEAR"}, {{UiButton::L, UiButton::R}, "DEVICE"}, {{UiButton::B}, "BACK"}}, question{{{UiButton::A}, "CHOOSE"}, {{UiButton::B}, "NO"}};
    Paint(page, art(), v, UiPrompts([&](int a) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), pad, v.tab == 1, a); }, v.answer < 0 ? list : question));
    return d;
}

void places()
{
    for (const Sample& s : samples())
        for (const QSize& window : {QSize(1920, 1080), QSize(1280, 720), QSize(2560, 1080), QSize(1024, 768), QSize(853, 480)})
        {
            const std::string where = s.what + " at " + std::to_string(window.width()) + " x " + std::to_string(window.height()) + ": ";
            const UiTargets at = paint(s.view, window).targets;
            const auto is = [&](const QString& name, bool wanted) {
                const QRectF r = at.rect(name);
                check(wanted ? QRectF(QPointF(), window).contains(r) && !r.isEmpty() && at.at(r.center()) == name : r.isEmpty(), where + name.toStdString() + (wanted ? " is there to click" : " isn't there"));
            };
            const bool list = s.view.answer < 0 && s.view.foot.isEmpty();
            for (int i = 0; i < Slots; i++) is(QString("keys.slot.%1").arg(i), list);
            for (int i = 0; i < 2; i++) is(QString("keys.tab.%1").arg(i), list);
            for (const char* answer : {"keys.yes", "keys.no"}) is(answer, s.view.answer >= 0);
            for (const char* sign : {"keys.cross", "keys.arrow"}) is(sign, true);
        }
}

void answers()
{
    for (int about = 0; about < Slots; about++)
        for (int same = -1; same < Slots; same++)
        {
            if (same == about || same == Reset) continue;
            const UiTargets at = paint(asks(0, about, same, 0)).targets;
            const QRectF both = at.rect("keys.yes") | at.rect("keys.no");
            const auto covers = [&](int slot) { return slot >= 0 && both.intersects(QRectF(SlotAt(slot))); };
            check(!covers(about) && !covers(same), "YES and NO cover neither " + std::to_string(about) + " nor " + std::to_string(same));
        }
}

void kept()
{
    for (const Sample& s : samples())
    {
        MenuPictures::ClearThisThread();
        paint(s.view);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, s.what + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
    }
    MenuPictures::ClearThisThread();
    paint(page(0, 0, "Help"));
    const int before = MenuPictures::ThisThread().kept;
    paint(page(0, 1, "Help"));
    check(MenuPictures::ThisThread().kept == before + 1, "another focus in a column draws that column again, and nothing else");
}

void pictures()
{
    const QString folder = qEnvironmentVariable("DUO_LOOK_PICTURES");
    if (folder.isEmpty()) return;
    for (const Sample& s : samples()) paint(s.view).picture.save(folder + "/keys-" + QString::fromStdString(s.what) + ".png");
    paint(samples()[6].view, {1920, 1080}, true).picture.save(folder + "/keys-controller-same-rosa.png");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    places();
    answers();
    kept();
    pictures();
    const QJsonObject report = art().report();
    if (qEnvironmentVariableIsSet("DUO_ROM"))
    {
        check(art().whole(), "every part is in the ROM");
        const QJsonArray mistakes = report["mistakes"].toArray();
        for (const auto& one : mistakes) fprintf(stderr, "  %s\n", qPrintable(one.toString()));
        check(mistakes.isEmpty(), "no wrong name, size or words");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
