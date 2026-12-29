/*
    Duotone: the page to type a name on, with all the keys (UiNamePage.h; Duotone docs/UI_LOOK_BUILD.md):
      - every key by a finger or the mouse: letters, Shift, the page of signs, space, DELETE, OK; every sign of the
        game's own name keyboard is on it; a computer's own keys;
      - a controller: from key to key, round the ends, every key reached; A, B, L, R, Y, Start; held on; hidden by a finger;
      - a key acts where the finger is lifted, and not when the touch is taken away; the one under it is lit;
      - how many signs it takes, and which: the others do nothing;
      - every key inside the window at every size, none too near another; the ground goes to the window's edges,
        a phone's cutout too; without its keys there is nothing to tap;
      - a paint asks the field for nothing but `may`.

        cmake --build <build> --target duotone-uinamepage-tests && [DUO_ROM=<ROM>] <build>/duotone-uinamepage-tests
        (Duotone: make emulator-look-test)

    DUO_MOCKUPS=<the mock-ups' art folder> and DUO_LOOK_PICTURES=<folder>: the approved pictures' own content is drawn
    and saved, to be laid beside them. Prints each failure and "N checks, M failed"; exit 1 when any failed.
    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <set>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>

#include "GameData.h"
#include "MenuPictures.h"
#include "NameSigns.h"
#include "TouchControls.h"
#include "UiKeys.h"
#include "UiNamePage.h"

char16_t GameData::GlyphCode(char32_t c) { return c == U'\u2605' ? 0x2473 : c == U'\u2642' ? 0x246D : char16_t(c); }   // (a few of GameData.cpp's)
bool TouchControls::PhoneLayout() { return false; }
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

const RomArt& art()
{
    static const RomArt a(qEnvironmentVariable("DUO_ROM", "/no/such.nds"));
    return a;
}

QImage plain(QSize size, QColor colour)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(colour);
    return img;
}

QImage mockup(const QString& name, QSize size)
{
    const QImage img(qEnvironmentVariable("DUO_MOCKUPS") + "/" + name);
    return img.isNull() ? plain(size, QColor(200, 120, 60)) : img;
}

// a window or a phone: its screen's pixels, how many a window unit is, where the page may be
struct Glass { std::string name; QSize pixels; qreal density = 1; QRectF room = {}; };
const Glass Sizes[] = {{"1080p", {1920, 1080}}, {"720p", {1280, 720}}, {"a MacBook", {2560, 1600}, 2}, {"4:3", {1440, 1080}}, {"ultra wide", {2560, 1080}},
                       {"a phone", {2340, 1080}, 3, QRectF(54, 17.2, 702.9, 325.6)}};

struct Typing
{
    UiNamePage page;
    UiNamePage::Field field;
    UiNamePage::View view;
    QString text;
    int done = 0, asked = 0;                           // asked: how often the page called the screen
    std::vector<UiPrompt> tips = {{{UiButton::B}, "DELETE"}, {{UiButton::Start}, "OK"}};

    explicit Typing(int most = 7)
    {
        field.text = [this] { asked++; return text; };
        field.type = [this](const QString& s) { asked++; text += s; };
        field.erase = [this] { asked++; text.chop(1); };
        field.done = [this] { asked++; done++; };
        field.letters = UiKeySheet::Letters::Name;
        field.most = most;
        view.question = "What's your name?";
        page.begin(field);
    }
    QImage paint(const Glass& on = Sizes[0])
    {
        QImage img(on.pixels, QImage::Format_ARGB32_Premultiplied);
        img.setDevicePixelRatio(on.density);
        img.fill(0xFFFF00FF);
        QPainter p(&img);
        const QRectF window(QPointF(), QSizeF(on.pixels) / on.density);
        // (all the keys are a computer's, and need every row; a phone has the band alone, over the sheet)
        UiPage ui(p, on.room.isEmpty() ? UiRoom(window) : UiRoom::Phone(on.room, view.keys ? PixelCanvas::High : UiPage::Low), art(), field.rosa.value_or(false), page.targets, true);
        view.text = text;
        const UiPrompts shown([](int action) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), {}, false, action); }, tips);
        page.paint(ui, window, view, field, shown);
        return img;
    }
    QPoint at(const QString& key) const { return page.targets.rect("name." + key).center().toPoint(); }
    void tap(const QString& key)
    {
        paint();
        const QPoint p = at(key);
        check(!page.targets.rect("name." + key).isEmpty(), "there is a key " + key.toStdString());
        page.press(p);
        page.release(p, false, field);
    }
    std::vector<QString> keys() const
    {
        std::vector<QString> all;
        for (const QJsonValue& k : page.state()["keys"].toArray()) all.push_back(k.toObject()["key"].toString());
        return all;
    }
    bool can(const QString& key) const
    {
        for (const QJsonValue& k : page.state()["keys"].toArray()) if (k.toObject()["key"] == key) return k.toObject()["can"].toBool();
        return false;
    }
};

void fingers()
{
    Typing t;
    for (const char* key : {"D", "u", "o", "Space", "2"}) t.tap(key);
    check(t.text == "Duo 2", "a capital first, then small ones: " + t.text.toStdString());
    t.tap("DELETE");
    t.tap("Shift");
    t.tap("X");
    check(t.text == "Duo X", "DELETE and Shift: " + t.text.toStdString());
    t.tap("#+=");
    t.tap(QChar(0x2473));
    t.tap("ABC");
    t.tap("z");
    check(t.text == QString("Duo X") + QChar(0x2473) + "z", "a picture of the game's, as its code, and back to the letters");
    t.paint();
    check(!t.can("a") && !t.can("Space") && t.can("DELETE") && t.can("OK"), "full: only what isn't a sign can be used");
    t.tap("a");
    check(t.text.size() == 7, "full: a letter does nothing");
    t.tap("OK");
    check(t.done == 1, "OK");
    for (int i = 0; i < 7; i++) t.tap("DELETE");
    t.paint();
    check(t.text.isEmpty() && t.page.state()["capitals"].toBool() && t.can("A"), "nothing typed: a capital again");

    // lifted somewhere else, taken away, between two keys
    const QPoint q = t.at("Q"), w = t.at("W");
    t.page.press(q);
    check(t.page.state()["pressed"] == "name.Q", "the key under the finger is known");
    check(t.page.drag(w) && t.page.state()["pressed"] == "name.W", "it slides on to the next one");
    t.page.release(w, false, t.field);
    check(t.text == "W", "and types the one it is lifted on");
    t.paint();
    t.page.press(t.at("e"));
    t.page.release({-1, -1}, true, t.field);
    check(t.text == "W" && t.page.state()["pressed"] == "", "a touch that is taken away types nothing");
    check(!t.page.press({960, 160}), "the band isn't a key");
}

void lit()
{
    for (bool rosa : {false, true})
    {
        Typing t;
        t.field.rosa = rosa;
        const QImage before = t.paint();
        const QRect key(104 + 2 * 156, 264 + 152, 148, 144);   // E, of the approved picture
        t.page.press(t.at("E"));
        const QImage after = t.paint();
        check(after.pixel(key.x() + 40, key.y() + 2) == (rosa ? 0xFFFFB8C8 : 0xFFA8D8FF), "the key under the finger is in the player's colour");
        QImage a = before, b = after;
        for (QImage* img : {&a, &b}) { QPainter p(img); p.fillRect(key, Qt::black); }
        check(a == b, "and nothing else changes");
    }
}

void everySign()
{
    Typing t;
    std::set<char16_t> on;
    auto read = [&] { t.paint(); for (const QString& k : t.keys()) if (k.size() == 1) on.insert(k[0].unicode()); };
    read();
    t.tap("Shift");
    read();
    t.tap("#+=");
    read();
    std::string missing;
    for (const auto& page : NameSigns::GameKeys)
        for (const char16_t* row : page)
            for (; *row; row++)
                if (*row != ' ' && !on.count(*row)) missing += QString(QChar(*row)).toStdString();
    check(missing.empty(), "every sign of the game's own keyboard: " + missing);
    for (char16_t c : on) check(NameSigns::Has(c), "no other: " + QString(QChar(c)).toStdString());
}

void ownKeys()
{
    Typing t;
    check(t.page.key(Qt::Key_N, "N", t.field) && t.page.key(Qt::Key_A, "a", t.field), "a computer's own letters");
    check(t.page.key(0, QString::fromUtf16(u"\u2605"), t.field) && t.text == QString("Na") + QChar(0x2473), "a star is the game's");
    check(t.page.key(0, QString::fromUtf8("é"), t.field) && t.text.size() == 3, "one the game's names haven't is left out");
    check(!t.page.state()["capitals"].toBool(), "the first letter was typed");
    check(t.page.key(Qt::Key_Backspace, "\b", t.field) && t.page.key(Qt::Key_Delete, "\x7f", t.field) && t.text == "N", "Backspace, Delete");
    check(t.page.key(Qt::Key_Return, "\r", t.field) && t.page.key(Qt::Key_Enter, "\r", t.field) && t.done == 2, "Enter");
    check(!t.page.key(Qt::Key_F12, "", t.field) && !t.page.key(Qt::Key_Escape, "\x1b", t.field), "F12 and Esc aren't its");
    // a box's name: any sign its screen takes, and small letters stay as they were
    Typing box(8);
    box.field.letters = UiKeySheet::Letters::Words;
    box.field.may = [](QChar c) { return c.isLetterOrNumber() || c == ' '; };
    box.page.begin(box.field);
    box.paint();
    check(box.can("a") && !box.can("-") && box.can("Space"), "only what its screen takes");
    box.tap("a");
    box.tap("-");
    check(box.text == "a", "a sign it doesn't take does nothing");
}

void pad()
{
    using namespace DsButton;
    Typing t;
    auto down = [&](melonDS::u32 b) { const bool did = t.page.buttons({b, b}, t.field); t.page.buttons({0, 0}, t.field); t.paint(); return did; };
    auto on = [&] { return t.page.state()["picked"].toString(); };
    t.paint();
    check(on().isEmpty(), "no controller: no key is picked");
    check(down(Right) && on() == "1", "its first press shows which key it is on");
    down(Right);
    down(Down);
    check(on() == "W", "right, down: " + on().toStdString());
    down(A);
    check(t.text == "W" && on() == "w", "A types it, and small letters come under it");
    down(Left);
    down(Left);
    check(on() == "'", "round the end of a row");
    for (int i = 0; i < 3; i++) down(Down);
    check(on() == "OK", "a wide key below: " + on().toStdString());
    down(Down);
    check(on() == "-", "round the foot, in the same column: " + on().toStdString());
    std::set<QString> seen;
    for (int row = 0; row < 5; row++, down(Down))
        for (int i = 0; i < 11; i++, down(Right)) seen.insert(on());
    check(seen.size() == t.keys().size(), "every key is reached: " + std::to_string(seen.size()));
    down(L);
    check(t.page.state()["capitals"].toBool(), "L is Shift");
    down(R);
    check(t.page.state()["signs"].toBool() && t.page.onSigns(), "R shows the signs");
    down(L);
    check(t.page.state()["capitals"].toBool(), "... where there is no Shift");
    down(R);
    check(!t.page.onSigns(), "... and the letters again");
    down(Y);
    check(t.text == "W ", "Y is a space");
    down(B);
    down(B);
    check(t.text.isEmpty() && !down(B), "B deletes; with nothing typed it is the screen's");
    // held: on after a moment
    const QString from = on();
    t.page.buttons({Right, Right}, t.field);
    const QString one = on();
    for (int i = 0; i < 19; i++) t.page.buttons({0, Right}, t.field);
    check(from != one && on() == one, "a held direction waits");
    for (int i = 0; i < 10; i++) t.page.buttons({0, Right}, t.field);
    check(on() != one, "then goes on");
    down(Start);
    check(t.done == 1, "Start is OK");
    t.page.press(t.at("Q"));
    check(on().isEmpty(), "a finger: no key is the controller's");
    t.page.release({-1, -1}, true, t.field);
    down(A);
    check(t.text.isEmpty() && !on().isEmpty(), "A only shows it again");
    t.page.key(Qt::Key_N, "N", t.field);
    check(on().isEmpty(), "a computer's own key hides it too");
    t.page.begin(t.field, true);
    check((t.paint(), on() == "1"), "a controller in use when it opens: shown at once");
    // the picked key alone is lit, a dim one too
    const QImage lit = t.paint();
    check(lit.pixel(104 + 40, 264 + 2) == 0xFFA8D8FF, "it is in the player's colour");
}

// the last letter that fits: on to OK, as in the game
void padFull()
{
    using namespace DsButton;
    Typing t(3);
    auto down = [&](melonDS::u32 b) { t.page.buttons({b, b}, t.field); t.page.buttons({0, 0}, t.field); t.paint(); };
    auto on = [&] { return t.page.state()["picked"].toString(); };
    t.page.begin(t.field, true);
    down(A);
    down(A);
    check(t.text == "11" && on() == "1", "room for one more: the key stays");
    down(A);
    check(t.text == "111" && on() == "OK", "full: on to OK, not " + on().toStdString());
    down(Down);
    check(on() != "OK", "it can still go elsewhere");
    down(A);
    check(t.text == "111" && on() == "OK" && !t.done, "A on a sign that doesn't fit: OK again, and it isn't given");
    for (const melonDS::u32 last : {A, Y})
    {
        down(B);
        down(Up);
        check(t.text == "11" && on() == "⑭", "room again, the key above OK: " + on().toStdString());
        down(last);
        check(t.text == (last == Y ? "11 " : "11⑭") && on() == "OK", "the last that fits, a sign or Y's space: on to OK, not " + on().toStdString());
    }
    down(Start);
    check(t.done == 1, "Start is OK");
}

void sizes()
{
    for (const Glass& on : Sizes)
        for (bool signs : {false, true})
        {
            Typing t(16);
            t.text = "0123456789012345";
            if (signs) t.tap("#+=");
            const QImage seen = t.paint(on);
            const std::string where = on.name + (signs ? ", the signs: " : ": ");
            const QRectF window = on.room.isEmpty() ? QRectF(QPointF(), QSizeF(on.pixels) / on.density) : on.room;
            for (const QString& k : t.keys()) check(window.contains(t.page.targets.rect("name." + k)), where + k.toStdString() + " is inside");
            check(t.page.targets.crowded().isEmpty(), where + "none too near another: " + t.page.targets.crowded().join(" ").toStdString());
            int left = 0;
            for (int y = 0; y < seen.height(); y++) for (int x : {0, seen.width() - 1}) left += seen.pixel(x, y) == 0xFFFF00FF;
            for (int x = 0; x < seen.width(); x++) for (int y : {0, seen.height() - 1}) left += seen.pixel(x, y) == 0xFFFF00FF;
            check(!left, where + "the ground goes to the window's edges");
        }
}

// what the OK key says while nothing is typed: another word for a field that has one, "OK" for every other
void emptyWord()
{
    Typing plain;
    plain.paint();
    check(plain.text.isEmpty() && plain.can("OK") && plain.page.targets.rect("name.KEEP NAME").isEmpty(), "a field without a word for nothing typed says OK");
    Typing t(10);
    t.field.empty = "KEEP NAME";
    t.paint();
    const QRectF at = t.page.targets.rect("name.KEEP NAME");
    check(!at.isEmpty() && t.can("KEEP NAME") && t.page.targets.rect("name.OK").isEmpty(), "with one, that word while nothing is typed");
    t.tap("N");
    t.paint();
    check(t.page.targets.rect("name.OK") == at && t.page.targets.rect("name.KEEP NAME").isEmpty(), "OK once something is, in the same place");
    t.tap("DELETE");
    t.tap("KEEP NAME");
    check(t.done == 1 && t.text.isEmpty(), "the key ends it with nothing typed");
}

void band()
{
    Typing t;
    t.view.who = plain({22, 28}, QColor(1, 2, 3));
    t.text = "Nat";
    t.view.keys = false;
    const QImage seen = t.paint();
    check(t.keys().empty() && !t.page.press({400, 600}), "without its keys there is nothing to tap");
    check(seen.pixel(960, 900) == KeyColours::Behind, "and nothing below");
    check(seen.pixel(101, 57) == qRgb(1, 2, 3) && seen.pixel(187, 167) == qRgb(1, 2, 3) && seen.pixel(98, 57) != qRgb(1, 2, 3), "who is named stands on the banner");
    check(seen.pixel(364 + 3 * 64 + 28, 193) == 0xFF79CBE3 && seen.pixel(364 + 4 * 64 + 28, 193) == 0xFF51B2CB, "the next letter's line is the lighter one");
    const int before = t.asked;
    t.view.keys = true;
    t.paint();
    check(t.asked == before, "a paint asks the screen nothing");
    MenuPictures::ClearThisThread();
    t.paint();
    const qreal screens = qreal(MenuPictures::ThisThread().bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
    check(screens <= PixelCanvas::MostCovered, "its pieces cover " + std::to_string(screens) + " screens");
}

void pictures(const QString& dir)
{
    using namespace UiButton;
    using DsButton::Down;
    using DsButton::Right;
    auto save = [&](Typing& t, const char* name, const Glass& on = Sizes[0]) { check(t.paint(on).save(dir + "/name-" + name + ".png"), std::string("saved: ") + name); };
    Typing t;
    t.tips = {{{A}, "TYPE"}, {{B}, "DELETE"}, {{L}, "SHIFT"}, {{R}, "SIGNS"}, {{Start}, "OK"}};
    t.view.who = mockup("a2/load-nate.png", {22, 28});
    save(t, "start");
    for (const char* key : {"N", "a", "t"}) t.tap(key);
    auto walk = [](Typing& on, int right) {   // from the first key to one in the second row
        on.page.begin(on.field, true);
        on.page.buttons({Down, Down}, on.field);
        for (int i = 0; i < right; i++) on.page.buttons({Right, Right}, on.field);
    };
    walk(t, 2);
    save(t, "nate");
    t.view.keys = false;
    save(t, "band");
    t.view.keys = true;
    t.tap("e");
    walk(t, 4);
    t.page.buttons({DsButton::R, DsButton::R}, t.field);
    t.tips = {{{A}, "TYPE"}, {{B}, "DELETE"}, {{R}, "LETTERS"}, {{Start}, "OK"}};
    save(t, "symbols");
    save(t, "phone", Sizes[5]);
    Typing mon(10);
    mon.view.question = "What do you want to name Tepig?";
    mon.view.who = mockup("c-pi-tepig.png", {32, 32}).copy(0, 0, 32, 32);
    mon.view.foot = {140, 168};
    for (const char* key : {"O", "i", "n", "k"}) mon.tap(key);
    save(mon, "nickname");
    save(mon, "nickname-wide", Sizes[4]);
    mon.text.clear();
    mon.field.empty = "KEEP NAME";
    mon.page.begin(mon.field, true);
    mon.tips = {{{A}, "TYPE"}, {{L}, "SHIFT"}, {{R}, "SIGNS"}, {{Start}, "KEEP NAME"}};
    save(mon, "nickname-keep");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    fingers();
    lit();
    pad();
    padFull();
    everySign();
    ownKeys();
    sizes();
    emptyWord();
    band();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES") && art().whole()) pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));
    if (art().whole())
    {
        const QJsonArray mistakes = art().report()["mistakes"].toArray();
        check(mistakes.isEmpty(), "every part drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
