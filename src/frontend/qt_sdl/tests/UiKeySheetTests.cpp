/*
    Duotone: the keyboard that slides up (UiKeySheet.h; Duotone docs/UI_LOOK_BUILD.md):
      - every key by a finger and by the controller: letters, Shift, signs, space, erase, OK;
      - a key acts where the finger is lifted; a tap above the sheet, B with nothing typed, OK and
        close() end it; what it takes from the screens below while it is up, and that it takes
        nothing before and after;
      - it slides on the overlay clock and then stands still; no key too near another for a finger,
        at every window's size; a computer's own keys type too.

        cmake --build <build> --target duotone-uikeysheet-tests && <build>/duotone-uikeysheet-tests
        (Duotone: make emulator-look-test)

    TouchControls is this file's own (a phone or not); the shell is a stand-in. Prints each failure
    and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <set>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>

#include "TextAudit.h"
#include "TouchControls.h"
#include "UiKeySheet.h"

namespace { bool g_phone = true; }
bool TouchControls::PhoneLayout() { return g_phone; }
QRectF TouchControls::ContentArea(int w, int h, qreal margin) { return QRectF(0, 0, w, h).adjusted(margin, margin, -margin, -margin); }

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

struct Shell : AppShellHost
{
    int redraws = 0;
    bool controller = false;
    std::string dir;
    GameFacts facts;
    PanelStyle::PlayerTheme look;
    OverlayClock time;
    MessageTaps taps;
    PadPictures pads;
    UiKeySheet* sheet = nullptr;
    void redraw() override { redraws++; }
    void showGameScreen(int) override {}
    void touchScreen(bool) override {}
    bool openMenu(melonDS::u16) override { return false; }
    void activate(int) override {}
    const std::string& dataDir() const override { return dir; }
    const GameFacts& game() const override { return facts; }
    bool overField() const override { return true; }
    const PanelStyle::PlayerTheme& theme() const override { return look; }
    const OverlayClock& clock() const override { return time; }
    MessageTaps& messageTaps() override { return taps; }
    bool onScreenX() const override { return false; }
    FieldPlace::View topViewGiven() const override { return {}; }
    KeyBindings::Hint controlHint(int) const override
    {
        KeyBindings::Hint h;
        h.device = controller ? KeyBindings::Controller : KeyBindings::Keyboard;
        return h;
    }
    const PadPictures& padPictures() override { return pads; }
    UiKeySheet& keySheet() override { return *sheet; }
};

// a screen that wants something typed, and the sheet over it
struct Typing
{
    Shell shell;
    UiKeySheet sheet{shell};
    RomArt art{qEnvironmentVariable("DUO_ROM", "/no/such.nds")};
    QString text;
    int done = 0;
    QSize window{1920, 1080};

    Typing()
    {
        shell.sheet = &sheet;
        shell.time.setRecording(true);   // (the clock goes by frames: this test's)
    }
    void open(UiKeySheet::Letters letters, bool ok = true, std::function<bool(QChar)> may = nullptr)
    {
        UiKeySheet::Field f;
        f.text = [this] { return text; };
        f.type = [this](const QString& s) { text += s; };
        f.erase = [this] { text.chop(1); };
        if (ok) f.done = [this] { done++; };
        f.may = std::move(may);
        f.letters = letters;
        sheet.open(art, f);
        frames(30);
        paint();
    }
    void frames(int n) { while (n--) shell.time.frameEmulated(); }
    QImage paint()
    {
        QImage img(window, QImage::Format_ARGB32_Premultiplied);
        img.fill(0);
        QPainter p(&img);
        AppView v;
        v.winW = window.width();
        v.winH = window.height();
        v.phone = g_phone;
        if (sheet.visible()) sheet.paint(p, v);
        return img;
    }
    QRectF at(const QString& key)
    {
        for (const QJsonValue& k : sheet.state()["keys"].toArray())
            if (k.toObject()["key"] == key)
            {
                const QJsonArray r = k.toObject()["r"].toArray();
                return QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble());
            }
        return {};
    }
    void tap(const QString& key)
    {
        paint();
        const QPoint p = at(key).center().toPoint();
        sheet.press(p);
        sheet.release(p, false);
    }
    bool button(melonDS::u32 b)
    {
        melonDS::u32 mask = 0;
        const bool took = sheet.buttons(AppFrame{}, mask, {b, b});
        sheet.buttons(AppFrame{}, mask, {0, 0});
        return took;
    }
    QString picked() { return sheet.state()["picked"].toString(); }
};

void fingers()
{
    Typing t;
    check(!t.sheet.visible() && !t.sheet.takesEveryTap() && !t.sheet.typing() && !t.sheet.animating() && !t.button(DsButton::A) && !t.sheet.press({10, 10}),
          "before it is opened it takes nothing and isn't there");
    check(t.sheet.wanted(), "a phone wants it");
    t.open(UiKeySheet::Letters::Name);
    check(t.sheet.visible() && t.sheet.takesEveryTap() && t.sheet.typing() && !t.sheet.animating(), "open, and still once it is up");
    t.tap("N"); t.tap("a"); t.tap("Shift"); t.tap("T"); t.tap("e");
    check(t.text == "NaTe", "a name: a capital, then small ones, Shift for one: " + t.text.toStdString());
    t.tap("ERASE"); t.tap("Space"); t.tap("#+=");
    for (const char* s : {"1", "0", "?", "@", ","}) t.tap(s);
    t.tap(QString(QChar(0x2642)));
    t.tap("ABC"); t.tap("e");
    check(t.text == QString("NaT 10?@,") + QChar(0x2642) + "e", "erase, space, signs and back: " + t.text.toStdString());

    // lifted on another key, on none, lost
    t.text.clear();
    t.paint();
    t.sheet.press(t.at("q").center().toPoint());
    t.sheet.drag(t.at("w").center().toPoint());
    t.sheet.release(t.at("w").center().toPoint(), false);
    check(t.text == "w", "the key the finger is lifted on");
    t.sheet.press(t.at("q").center().toPoint());
    t.sheet.release(t.at("q").center().toPoint(), true);
    check(t.text == "w", "a lost finger types nothing");
    // between two keys (8 apart, each felt to the middle): the nearer
    for (int beside : {-2, 2})
    {
        t.sheet.press(t.at("q").center().toPoint());
        t.sheet.release(QPoint(int(t.at("q").right()) + beside, int(t.at("q").center().y())), false);
    }
    check(t.text == "wqw", "between two keys the nearer one: " + t.text.toStdString());

    t.tap("OK");
    check(t.done == 1 && !t.sheet.isOpen() && t.sheet.visible() && !t.sheet.takesEveryTap() && t.sheet.animating(), "OK: said once, the sheet goes down and takes nothing more");
    t.frames(30);
    check(!t.sheet.visible() && !t.sheet.animating(), "and is gone");

    t.open(UiKeySheet::Letters::Words, false);
    check(t.at("OK").isEmpty(), "no OK key without something to do");
    check(t.sheet.press({900, 100}) && !t.sheet.isOpen() && t.done == 1, "a tap above it closes it, and says nothing");

    t.text.clear();
    t.open(UiKeySheet::Letters::Code, true, [](QChar c) { return c != 'O'; });
    check(t.at("Shift").isEmpty() && t.sheet.privateToPlayer(), "a code: capitals, no Shift; the player's alone");
    t.tap("A"); t.tap("O"); t.tap("B");
    check(t.text == "AB", "a sign the field can't take does nothing");
    t.sheet.close();
}

void controller()
{
    Typing t;
    g_phone = false;
    check(!t.sheet.wanted(), "a computer's keyboard: not wanted");
    t.shell.controller = true;
    check(t.sheet.wanted(), "a controller on a computer: wanted");
    t.open(UiKeySheet::Letters::Words);
    check(t.picked() == "q", "it begins on the first key");
    t.button(DsButton::Right); t.button(DsButton::Down); t.button(DsButton::A);
    check(t.text == "s", "right, down, A: " + t.text.toStdString());
    t.button(DsButton::Left); t.button(DsButton::Left);
    check(t.picked() == "'", "round the end of a row");
    t.button(DsButton::Down);
    check(t.picked() == "ERASE", "a wide key under it");
    t.button(DsButton::Down); t.button(DsButton::Down); t.button(DsButton::Up);
    check(t.picked() == "OK", "round the bottom and back: " + t.picked().toStdString());
    // every key can be reached
    std::set<QString> seen;
    for (int row = 0; row < 4; row++, t.button(DsButton::Down))
        for (int i = 0; i < 12; i++, t.button(DsButton::Right)) seen.insert(t.picked());
    check(int(seen.size()) == t.sheet.state()["keys"].toArray().size(), "every key is reached: " + std::to_string(seen.size()));

    t.text = "ab";
    t.button(DsButton::B);
    check(t.text == "a", "B erases");
    t.button(DsButton::L);
    check(!t.at("Q").isEmpty() || (t.paint(), !t.at("Q").isEmpty()), "L is Shift");
    t.button(DsButton::R);
    check(t.sheet.state()["signs"].toBool(), "R shows the signs");
    // held: on after a moment
    melonDS::u32 mask = 0;
    const QString from = t.picked();
    t.sheet.buttons(AppFrame{}, mask, {DsButton::Right, DsButton::Right});
    const QString one = t.picked();
    for (int i = 0; i < 19; i++) t.sheet.buttons(AppFrame{}, mask, {0, DsButton::Right});
    check(from != one && t.picked() == one, "a held direction waits");
    for (int i = 0; i < 10; i++) t.sheet.buttons(AppFrame{}, mask, {0, DsButton::Right});
    check(t.picked() != one, "then goes on");
    t.button(DsButton::B); t.button(DsButton::B);
    check(!t.sheet.isOpen(), "B with nothing typed closes it");
    t.frames(30);
    t.open(UiKeySheet::Letters::Words);
    t.button(DsButton::Start);
    check(t.done == 1, "Start is OK");
    check(!t.button(DsButton::A), "closed: the buttons are the game's again");

    // a computer's own keys
    t.frames(30);
    t.text.clear();
    t.open(UiKeySheet::Letters::Code);
    t.sheet.key(Qt::Key_A, "a"); t.sheet.key(Qt::Key_1, "1"); t.sheet.key(Qt::Key_Shift, "");
    check(t.text == "A1", "a computer's keys type into it");
    t.sheet.key(Qt::Key_Backspace, "\b");
    check(t.text == "A", "its Backspace erases: " + t.text.toStdString());
    t.sheet.key(Qt::Key_Return, "\r");
    check(t.done == 2, "its Enter is OK");
    t.open(UiKeySheet::Letters::Code);
    t.sheet.key(Qt::Key_Escape, "\x1b");
    check(!t.sheet.isOpen() && t.done == 2, "its Esc closes it");
}

void sizes()
{
    g_phone = true;
    for (const QSize& s : {QSize(1920, 1080), QSize(2560, 1440), QSize(1280, 720), QSize(1600, 1200), QSize(2400, 1080), QSize(2100, 1181)})
    {
        Typing t;
        t.window = s;
        QJsonArray texts, targets;
        t.open(UiKeySheet::Letters::Name);
        const QImage img = t.paint();
        const std::string what = std::to_string(s.width()) + " x " + std::to_string(s.height());
        check(img.pixel(0, s.height() - 1) && img.pixel(s.width() - 1, s.height() - 1), what + ": to the window's edges");
        check(!img.pixel(s.width() / 2, 10), what + ": the top stays free");
        {
            const TextAudit listening(texts, targets);
            t.paint();
        }
        int crowded = 0;
        bool inside = true;
        for (const QJsonValue& k : targets)
        {
            const QJsonArray r = k.toObject()["r"].toArray();
            crowded += k.toObject()["crowded"].toBool();
            inside = inside && r[0].toDouble() >= 0 && r[1].toDouble() >= 0 && r[0].toDouble() + r[2].toDouble() <= s.width() + 0.01 && r[1].toDouble() + r[3].toDouble() <= s.height() + 0.01;
        }
        check(targets.size() == 34 && !crowded && inside, what + ": 34 keys, all inside, none crowded: " + std::to_string(targets.size()));
    }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    fingers();
    controller();
    sizes();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES") && qEnvironmentVariableIsSet("DUO_ROM"))   // to look at
    {
        Typing t;
        t.open(UiKeySheet::Letters::Name);
        check(t.paint().save(qEnvironmentVariable("DUO_LOOK_PICTURES") + "/keys.png"), "the picture is saved");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
