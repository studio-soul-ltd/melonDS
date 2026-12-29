/*
    Duotone: the keyboard that slides up (UiKeySheet.h; Duotone docs/UI_LOOK_BUILD.md):
      - every key by a finger and by the controller: letters, Shift, signs, space, erase, OK;
      - a name has every sign of the game's own keyboard, and no other; an address opens on the digits; how many
        a field takes, and that a controller's key goes to OK then; what isn't for a video;
      - the button that closes it isn't one for the page behind; a screen that is gone is never called again;
      - a field that stays is ended by OK alone; OK says another word while nothing is typed, for a field that has one;
      - a key acts where the finger is lifted; a tap above the sheet, B with nothing typed, OK and
        close() end it; what it takes from the screens below while it is up, and that it takes
        nothing before and after;
      - a question: its letters, its two answers by finger, controller and keys; the second only once it is ready, and
        whatever else closes the sheet is the first;
      - it slides on the overlay clock and then stands still; no key too near another for a finger,
        at every window's size; a computer's own keys type too.

        cmake --build <build> --target duotone-uikeysheet-tests && <build>/duotone-uikeysheet-tests
        (Duotone: make emulator-look-test)

    TouchControls is this file's own (a phone or not); the shell is a stand-in. Prints each failure
    and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <optional>
#include <set>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>

#include "GameData.h"
#include "NameSigns.h"
#include "TextAudit.h"
#include "TouchControls.h"
#include "UiKeySheet.h"

namespace { bool g_phone = true; qreal g_below = 0; }   // below: what a phone keeps free at its foot
char16_t GameData::GlyphCode(char32_t c) { return c == U'\u2605' ? 0x2473 : c == U'\u2642' ? 0x246D : char16_t(c); }   // (a few of GameData.cpp's)
bool TouchControls::PhoneLayout() { return g_phone; }
QRectF TouchControls::ContentArea(int w, int h, qreal margin) { return QRectF(0, 0, w, h - g_below).adjusted(margin, margin, -margin, -margin); }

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
    KeyBindings::Hint controlHint(int) const override { return {}; }
    bool padInUse() const override { return controller; }
    const AffixLines::Key& affixKey() const override { static const AffixLines::Key none; return none; }
    const PadPictures& padPictures() override { return pads; }
    UiKeySheet& keySheet() override { return *sheet; }
    AccountDoor accountDoor() const override { return {}; }
    void accountFor(const QString&, bool) override {}
};

// a screen that wants something typed, and the sheet over it
struct Typing
{
    Shell shell;
    UiKeySheet sheet{shell};
    RomArt art{qEnvironmentVariable("DUO_ROM", "/no/such.nds")};
    QString text;
    int done = 0, asked = 0;           // asked: how often the sheet called the screen
    bool there = true;                 // the screen is up
    QSize window{1920, 1080};
    // the page behind, as a menu's: it takes a button that wasn't down before
    struct { melonDS::u32 held = 0; int presses = 0; } behind;

    Typing()
    {
        shell.sheet = &sheet;
        shell.time.setRecording(true);   // (the clock goes by frames: this test's)
    }
    void open(UiKeySheet::Letters letters, bool ok = true, std::function<bool(QChar)> may = nullptr, int most = 0, const QString& label = QString(), std::optional<UiRoom> over = {})
    {
        UiKeySheet::Field f;
        f.text = [this] { asked++; return text; };
        f.type = [this](const QString& s) { text += s; };
        f.erase = [this] { text.chop(1); };
        if (ok) f.done = [this] { done++; };
        f.may = std::move(may);
        f.letters = letters;
        f.most = most;
        f.label = label;
        f.over = over;
        sheet.open(art, [this] { asked++; return there; }, f);
        frames(30);
        paint();
    }
    void frames(int n) { while (n--) shell.time.frameEmulated(); }
    QImage paint(AppPicture picture = AppPicture::Window)
    {
        QImage img(window, QImage::Format_ARGB32_Premultiplied);
        img.fill(0);
        QPainter p(&img);
        AppView v;
        v.winW = window.width();
        v.winH = window.height();
        v.phone = g_phone;
        v.picture = picture;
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
    // a frame with these buttons down, seen by the sheet, else by the page behind
    void hold(melonDS::u32 held)
    {
        melonDS::u32 mask = 0;
        const bool took = sheet.buttons(AppFrame{}, mask, {held & ~wasHeld, held});
        wasHeld = held;
        if (took) return;
        behind.presses += (held & ~behind.held) != 0;
        behind.held = held;
    }
    melonDS::u32 wasHeld = 0;
    bool can(const QString& key)
    {
        for (const QJsonValue& k : sheet.state()["keys"].toArray()) if (k.toObject()["key"] == key) return k.toObject()["can"].toBool();
        return false;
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
    for (const char* s : {"1", "0", "?", "%", ","}) t.tap(s);
    t.tap(QString(QChar(0x246D)));
    t.tap("ABC"); t.tap("e");
    check(t.text == QString("NaT 10?%,") + QChar(0x246D) + "e", "erase, space, signs and back: " + t.text.toStdString());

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
    check(t.sheet.animating(), "until a paint has shown it gone");
    t.paint();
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
    check(t.sheet.state()["page"] == 1, "R shows the signs");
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

    // the last letter that fits: on to OK, as in the game
    t.frames(30);
    t.text.clear();
    t.open(UiKeySheet::Letters::Words, true, nullptr, 2);
    t.button(DsButton::A);
    check(t.text == "q" && t.picked() == "q", "room for one more: the key stays");
    t.button(DsButton::A);
    check(t.text == "qq" && t.picked() == "OK", "full: on to OK, not " + t.picked().toStdString());
    t.button(DsButton::Left);
    check(t.picked() == ".", "it can still go elsewhere: " + t.picked().toStdString());
    t.button(DsButton::A);
    check(t.text == "qq" && t.picked() == "OK", "A on a sign that doesn't fit: OK again");
    t.button(DsButton::A);
    check(t.done == 2, "and A there is OK");
    t.done = 1;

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

// What closes the sheet is still down a moment later: not a press on the page behind
void letGo()
{
    g_phone = false;
    Typing t;
    t.shell.controller = true;
    t.behind.held = DsButton::A;   // (A opened it; the page heard nothing since)
    const struct { melonDS::u32 button; const char* what; } ways[] = {{DsButton::B, "B with nothing typed"}, {DsButton::A, "A on OK"}, {DsButton::Start, "Start"}};
    for (const auto& way : ways)
    {
        t.open(UiKeySheet::Letters::Words);
        t.hold(0);
        if (way.button == DsButton::A) { t.button(DsButton::Down); t.button(DsButton::Down); t.button(DsButton::Down); t.button(DsButton::Left); }
        t.behind.presses = 0;
        for (int i = 0; i < 40; i++) t.hold(way.button);
        check(!t.sheet.isOpen() && t.behind.presses == 0, std::string(way.what) + ": held on, nothing for the page behind");
        t.hold(0);
        t.hold(way.button);
        check(t.behind.presses == 1, std::string(way.what) + ": let go and pressed again, it is the page's");
        t.hold(0);
    }
    // the next field from OK: A still down types nothing into it
    t.text = "q";
    t.open(UiKeySheet::Letters::Words);
    t.hold(DsButton::B);
    check(t.text.isEmpty() && t.sheet.isOpen(), "B erases the last sign");
    for (int i = 0; i < 60; i++) t.hold(DsButton::B);
    check(t.sheet.isOpen(), "... and held on it doesn't close the sheet");
    t.text = "abcdef";
    t.hold(0);
    for (int i = 0; i < 40; i++) t.hold(DsButton::B);
    check(t.text.size() < 4, "held it erases more: " + t.text.toStdString());
    g_phone = true;
}

// The screen that asked goes without a word
void gone()
{
    Typing t;
    t.text = "ab";
    t.open(UiKeySheet::Letters::Words, true, [&t](QChar) { t.asked++; return true; }, 0, "Name:");
    const QImage full = t.paint();
    t.there = false;
    t.sheet.frame(AppFrame{});
    check(!t.sheet.isOpen(), "a screen that is gone: the sheet goes");
    t.asked = 0;
    t.text = "changed";
    t.paint();
    check(t.sheet.state()["text"] == "ab", "it goes down with what it showed");
    t.tap("q");
    t.sheet.frame(AppFrame{});
    t.frames(5);
    t.paint();
    check(t.asked == 0 && t.text == "changed", "nothing of the screen's is called again: " + std::to_string(t.asked));

    // done that empties the text: the band keeps it on its way down
    t.there = true;
    t.frames(30);
    t.text = "ab";
    t.open(UiKeySheet::Letters::Words, true, nullptr, 0, "Name:");
    t.tap("OK");
    t.text.clear();
    check(t.paint() == full, "the band keeps its text on the way down");
}

// a field's own function that closes the sheet: it is the one running, and goes on whole
void closedInside()
{
    const QString long_ = QString(64, 'x');   // (kept in the function itself, so using it once that is gone shows)
    for (const bool erases : {false, true})
        for (const bool next : {false, true})   // ... and opens it for the next field
        {
            Typing t;
            QString kept;
            t.text = erases ? "N" : "";
            UiKeySheet::Field f;
            f.letters = UiKeySheet::Letters::Name;
            f.text = [&t] { return t.text; };
            const auto closes = [&t, &kept, next, long_] {
                t.text.clear();
                t.sheet.close();
                if (next) t.sheet.open(t.art, [] { return true; }, {.text = [&t] { return t.text; }, .type = [](const QString&) {}, .erase = [] {}, .letters = UiKeySheet::Letters::Name});
                kept = long_;
            };
            f.type = [closes](const QString&) { closes(); };
            f.erase = closes;
            t.sheet.open(t.art, [] { return true; }, f);
            t.frames(30);
            t.tap(erases ? "ERASE" : "N");
            const std::string how = std::string(erases ? "erase" : "type") + (next ? ", the next field" : "");
            check(kept == long_ && t.sheet.isOpen() == next, "closed by the field's own " + how + ": it ends whole");
            t.paint();
            check(!next || !t.at("N").isEmpty(), "... and the next name begins with a capital: " + how);
        }
}

void fields()
{
    // a name: the game's signs, all of them and no others
    Typing t;
    t.open(UiKeySheet::Letters::Name);
    std::set<char16_t> has, wants;
    for (const auto& page : NameSigns::GameKeys) for (const char16_t* row : page) for (; *row; row++) if (*row != ' ') wants.insert(*row);
    auto collect = [&] { t.paint(); for (const QJsonValue& k : t.sheet.state()["keys"].toArray()) if (const QString s = k.toObject()["key"].toString(); s.size() == 1) { has.insert(s[0].unicode()); check(t.can(s), "it can have " + s.toStdString()); } };
    collect();
    t.tap("Shift"); collect();
    t.tap("#+="); collect();
    t.tap(QString::fromUtf16(u"\u2473\u2479")); collect();
    check(has == wants, "a name's keys are the game's: " + std::to_string(has.size()) + " of " + std::to_string(wants.size()));
    t.tap("#+="); t.paint(); check(!t.at("1").isEmpty(), "from the pictures to the signs");
    t.tap("ABC"); t.paint(); check(!t.at("q").isEmpty(), "and to the letters");
    for (const char* no : {"_", "&", "@", "\""}) t.sheet.key(0, no);
    check(t.text.isEmpty(), "typed on a computer, what the game hasn't got is left out");
    t.sheet.key(0, QString(QChar(0x2605)));
    check(t.text == QString(QChar(0x2473)), "... and what it has is its own code");

    // a first letter again once all is erased; no more than it takes
    t.text.clear();
    t.open(UiKeySheet::Letters::Name, true, nullptr, 2);
    t.tap("A");
    check(!t.sheet.state()["capitals"].toBool(), "small after the first");
    t.tap("ERASE");
    check(t.sheet.state()["capitals"].toBool(), "a capital again when it is empty");
    t.tap("A"); t.tap("b"); t.tap("c");
    check(t.text == "Ab" && !t.can("c") && !t.can("Space") && t.can("ERASE"), "full: " + t.text.toStdString());

    // an address: the digits first, small letters, never in a video
    t.text.clear();
    t.open(UiKeySheet::Letters::Address, true, [](QChar c) { return c.isLetterOrNumber() || c == '.' || c == ':'; });
    t.paint();
    check(t.sheet.privateToPlayer() && !t.at("1").isEmpty() && t.can(":") && t.can(".") && !t.can("Space") && !t.can("?"), "an address opens on the digits, and isn't for a video");
    t.tap("ABC");
    t.paint();
    check(!t.at("a").isEmpty(), "its letters are small ones");
    t.sheet.close();
    t.open(UiKeySheet::Letters::Words);
    check(!t.sheet.privateToPlayer(), "words can be in a video");

    // a computer's other keys go on to the game
    check(!t.sheet.key(Qt::Key_F12, "") && !t.sheet.key(Qt::Key_Left, "") && !t.sheet.key(Qt::Key_Shift, ""), "F12, an arrow, Shift alone: not the sheet's");
    check(t.sheet.key(Qt::Key_Back, "") && !t.sheet.isOpen(), "a phone's Back closes it");

    // a long text: its end is in the band
    if (t.art.whole())
    {
        t.frames(30);
        t.text = QString(60, 'W') + "a";
        t.open(UiKeySheet::Letters::Words, true, nullptr, 0, "Name:");
        const QImage a = t.paint();
        t.text = QString(60, 'W') + "b";
        check(a != t.paint(), "a long text shows its end");
    }
}

// A field that is all its screen is there for: only OK ends it; and its own player's colours
// what the OK key says while nothing is typed: another word for a field that has one, "OK" for every other
void emptyWord()
{
    for (const bool keeps : {false, true})
    {
        Typing t;
        UiKeySheet::Field f;
        f.text = [&t] { return t.text; };
        f.type = [&t](const QString& s) { t.text += s; };
        f.erase = [&t] { t.text.chop(1); };
        f.done = [&t] { t.done++; };
        f.letters = UiKeySheet::Letters::Name;
        f.stays = true;
        if (keeps) f.empty = "KEEP NAME";
        t.sheet.open(t.art, [] { return true; }, f);
        t.frames(30);
        t.paint();
        const std::string what = keeps ? "a field with a word for nothing typed: " : "a field without one: ";
        const QString first = keeps ? "KEEP NAME" : "OK";
        const QRectF at = t.at(first);
        check(!at.isEmpty() && t.can(first) && t.at(keeps ? "OK" : "KEEP NAME").isEmpty(), what + first.toStdString() + " while nothing is typed");
        if (keeps && qEnvironmentVariableIsSet("DUO_LOOK_PICTURES") && t.art.whole()) check(t.paint().save(qEnvironmentVariable("DUO_LOOK_PICTURES") + "/keys-keep-name.png"), "saved: keys-keep-name");
        t.tap("N");
        t.paint();
        check(t.at("OK") == at && t.at("KEEP NAME").isEmpty(), what + "OK once something is, in the same place");
        t.tap("ERASE");
        t.paint();
        check(t.at(first) == at, what + "the first word again when it is erased");
        t.tap(first);
        check(t.done == 1 && t.text.isEmpty() && !t.sheet.isOpen(), what + "the key ends it");
    }
}

void stays()
{
    for (bool rosa : {false, true})
    {
        Typing t;
        UiKeySheet::Field f;
        f.text = [&t] { return t.text; };
        f.type = [&t](const QString& s) { t.text += s; };
        f.erase = [&t] { t.text.chop(1); };
        f.done = [&t] { t.done++; };
        f.letters = UiKeySheet::Letters::Name;
        f.stays = true;
        f.rosa = rosa;
        t.sheet.open(t.art, [] { return true; }, f);
        t.frames(30);
        t.paint();
        check(t.sheet.press({900, 100}) && t.sheet.isOpen(), "stays: a tap above it doesn't close it");
        t.sheet.release({900, 100}, false);
        check(t.button(DsButton::B) && t.sheet.isOpen(), "stays: nor B with nothing typed");
        check(!t.sheet.key(Qt::Key_Escape, "\x1b") && !t.sheet.key(Qt::Key_Back, "") && t.sheet.isOpen(), "stays: nor Esc and Back, which aren't its then");
        t.button(DsButton::Right);   // (shows the picked key)
        const QImage seen = t.paint();
        const QPoint edge = t.at(t.picked()).topLeft().toPoint() + QPoint(40, 6);
        check(seen.pixel(edge) == (rosa ? 0xFFFFB8C8 : 0xFFA8D8FF), "a field says whose colours it has");
        t.button(DsButton::Start);
        check(!t.sheet.isOpen() && t.done == 1, "stays: OK does");
    }
}

// Something confirmed by typing it: `go` waits for the word, everything else that closes the sheet is `keep`
struct Confirms : Typing
{
    std::vector<bool> answers;
    int most = 4;
    void ask()
    {
        text.clear();
        UiKeySheet::Field f;
        f.text = [this] { asked++; return text; };
        f.type = [this](const QString& s) { text += s; };
        f.erase = [this] { text.chop(1); };
        f.letters = UiKeySheet::Letters::Name;
        f.most = most;
        f.asks.emplace();
        f.asks->words = [this] { asked++; return UiLine{{text == "Nate" ? "Delete it?" : "Write Nate.", UiInks::White}}; };
        f.asks->keep = "KEEP IT";
        f.asks->go = "DELETE";
        f.asks->ready = [this] { asked++; return text == "Nate"; };
        f.asks->answer = [this](bool go) { answers.push_back(go); };
        sheet.open(art, [this] { return there; }, f);
        frames(30);
        paint();
    }
    void write(const char* word) { for (const char* c = word; *c; c++) tap(QString(QChar(*c))); }
    // what it answered since the last call, and the sheet is gone; "": nothing, and it is still there
    std::string said()
    {
        std::string all;
        for (bool go : answers) all += go ? "go " : "keep ";
        answers.clear();
        return all.empty() == sheet.isOpen() ? all : all + "(the sheet is wrong)";
    }
};

void questions()
{
    g_phone = true;
    Confirms t;
    t.ask();
    check(t.at("OK").isEmpty() && !t.at("KEEP IT").isEmpty() && !t.at("DELETE").isEmpty() && t.can("KEEP IT") && !t.can("DELETE"), "a question: two answers over the keys, no OK, the second off");
    check(!t.at("KEEP IT").intersects(t.at("DELETE")) && t.at("DELETE").bottom() < t.at("P").top(), "... they stand apart from each other and from the keys");
    const QImage none = t.paint();
    t.tap("DELETE");
    check(t.said().empty(), "off, a tap on it does nothing");
    t.write("Natr");
    t.tap("DELETE");
    check(t.said().empty() && t.text == "Natr", "... nor with another word of its length");
    t.tap("ERASE");
    t.tap("e");
    check(t.can("DELETE") && t.said().empty(), "the word: it can be given, and isn't by itself");
    check(t.paint() != none, "... and that shows");
    t.tap("x");
    check(t.text == "Nate", "a letter more than it has places does nothing");
    t.tap("DELETE");
    check(t.said() == "go ", "... a tap gives it");
    t.asked = 0;
    t.paint();
    t.tap("q");
    check(t.asked == 0 && t.answers.empty(), "then nothing of the screen's is called again");

    for (const bool ready : {false, true})
    {
        const std::string what = ready ? "the word is there, " : "nothing typed, ";
        auto again = [&] { t.frames(30); t.paint(); t.ask(); if (ready) t.write("Nate"); };
        again(); t.tap("KEEP IT");
        check(t.said() == "keep ", what + "KEEP IT keeps");
        again(); t.sheet.press({900, 100});
        check(t.said() == "keep ", what + "a tap above the sheet keeps");
        again(); t.sheet.key(Qt::Key_Back, "");
        check(t.said() == "keep ", what + "a phone's Back keeps");
        again(); t.sheet.key(Qt::Key_Return, "\r");
        check(t.said() == (ready ? "go " : ""), what + "Enter gives it only when it can");
        again(); t.button(DsButton::Start);
        check(t.said() == (ready ? "go " : ""), what + "Start too");
        again(); t.sheet.close();
        check(t.answers.empty() && !t.sheet.isOpen(), what + "the screen itself closes it: no answer");
    }

    // a controller goes up to them
    t.frames(30);
    t.paint();
    t.shell.controller = true;
    t.ask();
    check(t.picked() == "Q", "a controller begins on the keys");
    t.button(DsButton::Up);
    check(t.picked() == "KEEP IT", "up from the first row: the answers");
    t.button(DsButton::Right); t.button(DsButton::A);
    check(t.picked() == "DELETE" && t.said().empty(), "off, A on it does nothing");
    t.text = "Nate";
    const QImage on = t.paint();
    t.button(DsButton::Down);
    check(t.paint() != on, "it shows whether the controller is on it");
    t.button(DsButton::Up); t.button(DsButton::A);
    check(t.said() == "go ", "ready, A gives it: " + t.picked().toStdString());
    t.frames(30); t.paint(); t.ask();
    t.text = "Na";
    t.button(DsButton::B); t.button(DsButton::B);
    check(t.text.isEmpty() && t.said().empty(), "B erases");
    t.button(DsButton::B);
    check(t.said() == "keep ", "... and with nothing left keeps");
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
            t.paint(AppPicture::Shot);   // (as ui_audit does)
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
    // a phone that keeps some room free below: the sheet still goes all the way out
    g_below = 60;
    Typing t;
    t.open(UiKeySheet::Letters::Words, true, nullptr, 0, "Name:");
    check(t.paint().pixel(960, 1079), "its colour reaches the foot");
    t.sheet.close();
    t.frames(10);
    int last = 1080;
    for (int i = 0; i < 6 && t.sheet.visible(); i++, t.frames(1))
    {
        const QImage img = t.paint();
        int rows = 0;
        while (rows < 1080 && img.pixel(5, 1079 - rows)) rows++;
        check(rows < last || rows == 0, "it goes down frame by frame");
        last = rows;
    }
    check(last < 20, "to the very end, not a strip that stays: " + std::to_string(last));
    g_below = 0;
}

// Over a page of fewer rows the sheet is as large as that page, on a phone; without one, or on a computer, as ever
void overLowPages()
{
    for (const QSize& s : {QSize(780, 360), QSize(869, 400), QSize(960, 360), QSize(1920, 1080), QSize(800, 600)})
        for (const bool phone : {true, false})
        {
            g_phone = phone;
            const std::string what = std::to_string(s.width()) + " x " + std::to_string(s.height()) + (phone ? ", a phone: " : ", a computer: ");
            Typing t, over1080, plain;
            t.window = over1080.window = plain.window = s;
            const QRectF window(QPointF(0, 0), s), clear = TouchControls::ContentArea(s.width(), s.height());
            const UiRoom below = phone ? UiRoom::Phone(clear, UiPage::Low) : UiRoom(window), full = phone ? UiRoom::Phone(clear) : UiRoom(window);
            t.open(UiKeySheet::Letters::Name, true, nullptr, 0, "Name:", below);
            over1080.open(UiKeySheet::Letters::Name, true, nullptr, 0, "Name:", full);
            plain.open(UiKeySheet::Letters::Name, true, nullptr, 0, "Name:");
            QImage img(s, QImage::Format_ARGB32_Premultiplied);
            QPainter p(&img);
            const auto keyOf = [&](const UiRoom& room) { return 184 * UiPage(p, room, t.art, false).unit(); };   // (a key and its gap)
            const auto is = [](qreal a, qreal b) { return std::abs(a - b) < 0.01; };
            const qreal key = t.at("Q").width(), was = plain.at("Q").width();
            check(is(was, keyOf(window)), what + "over no page: as large as ever");
            check(is(key, keyOf(below)) && is(over1080.at("Q").width(), keyOf(full)), what + "as large as the page below, on fewer rows or not");
            check(phone || t.paint() == plain.paint(), what + "not one pixel else");
            check(!phone || s.width() * 9 <= s.height() * 16 || key > was * 1.05, what + "larger on a wide one");
            check(t.at("OK").bottom() <= s.height() && t.paint().pixel(s.width() / 2, s.height() - 1), what + "all of it in the window, down to its foot");
        }
    g_phone = true;
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    fingers();
    controller();
    letGo();
    gone();
    closedInside();
    fields();
    stays();
    emptyWord();
    questions();
    sizes();
    overLowPages();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES") && qEnvironmentVariableIsSet("DUO_ROM"))   // to look at
    {
        Typing t;
        t.open(UiKeySheet::Letters::Name);
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        check(t.paint().save(dir + "/keys.png"), "the picture is saved");
        t.tap("#+=");
        check(t.paint().save(dir + "/keys-signs.png"), "a name's signs");
        t.tap(QString::fromUtf16(u"\u2473\u2479"));
        check(t.paint().save(dir + "/keys-pictures.png"), "a name's pictures");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
