/*
    Duotone: the new look's prompts (UiPrompts.h; Duotone docs/UI_LOOK_BUILD.md):
      - the player's own key or button, of their kind of controller; a changed one changes the key();
      - an action with nothing on it is left out, a prompt with none left goes, a phone shows none;
      - inside its rectangle at the left, the right and on the map; every default key and button, and
        every letter a keyboard has, comes out as a picture.

        cmake --build <build> --target duotone-uiprompts-tests && [DUO_ROM=<ROM>] <build>/duotone-uiprompts-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <set>
#include <string>

#include <QGuiApplication>
#include <QImage>

#include "UiPrompts.h"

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
    static const RomArt a(qEnvironmentVariable("DUO_ROM", "/no/such.nds"), "/no/such");
    return a;
}

using KeyBindings::Bindings;

UiPrompts prompts(const Bindings& b, bool pad, KeyBindings::PadStyle style, const std::vector<UiPrompt>& list)
{
    KeyBindings::PadFacts facts;
    facts.there = pad;
    facts.style = style;
    return UiPrompts([&](int action) { return KeyBindings::HintFor(b, facts, pad, action); }, list);
}

const QRect Room(40, 40, 900, UiPrompts::High);

QImage drawn(const UiPrompts& p, UiPainter::Align align = UiPainter::Left, bool onMap = false)
{
    QImage img(1000, 140, QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    QPainter g(&img);
    UiPainter ui(g, art(), false);
    p.draw(ui, Room, align, onMap);
    return img;
}

QRect used(const QImage& img)
{
    QRect r;
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
            if (img.pixel(x, y)) r |= QRect(x, y, 1, 1);
    return r;
}

KeyBindings::Hint keyHint(const QString& name) { KeyBindings::Hint h; h.name = name; return h; }
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    using KeyBindings::PadStyle;
    const std::vector<UiPrompt> list = {{{UiButton::Up, UiButton::Down}, "CHOOSE"}, {{UiButton::A}, "OPEN"}, {{UiButton::B}, "CLOSE"}};
    Bindings b = Bindings::Defaults();

    // the actions are KeyBindings' own
    check(std::string(KeyBindings::Info(UiButton::A).name) == "A" && std::string(KeyBindings::Info(UiButton::Y).name) == "Y"
              && std::string(KeyBindings::Info(UiButton::Up).config).find("Up") != std::string::npos,
          "UiButton counts as KeyBindings does");

    const UiPrompts keys = prompts(b, false, PadStyle::Xbox, list), xbox = prompts(b, true, PadStyle::Xbox, list), ps = prompts(b, true, PadStyle::PlayStation, list);
    check(!keys.empty() && keys.key() != xbox.key() && xbox.key() != ps.key(), "keys, an Xbox and a PlayStation controller: three pictures");
    check(drawn(keys) != drawn(xbox) && drawn(xbox) != drawn(ps), "... that look different");
    const QString before = keys.key();
    b.codes[KeyBindings::Keyboard][UiButton::A] = Qt::Key_F5;
    check(prompts(b, false, PadStyle::Xbox, list).key() != before, "a changed key is another picture");

    b.codes[KeyBindings::Keyboard][UiButton::Up] = KeyBindings::None;
    check(!prompts(b, false, PadStyle::Xbox, list).empty(), "one of two without a key: the other stays");
    check(prompts(b, false, PadStyle::Xbox, {{{UiButton::Up}, "CHOOSE"}}).empty(), "nothing on it: no prompt");
    const UiPrompts phone([](int) { return KeyBindings::Hint(); }, list);
    check(phone.empty() && used(drawn(phone)).isNull(), "a phone: none, nothing drawn");

    for (bool onMap : {false, true})
        for (UiPainter::Align align : {UiPainter::Left, UiPainter::Centre, UiPainter::Right})
        {
            const QRect r = used(drawn(xbox, align, onMap));
            check(!r.isNull() && Room.contains(r), "inside its rectangle");
            if (align == UiPainter::Left) check(r.x() == Room.x(), "from its left edge");
        }
    check(used(drawn(prompts(b, true, PadStyle::Xbox, {{{UiButton::A}, ""}}), UiPainter::Right)).right() == Room.right(), "a button alone ends at the right");

    // every default of every action, on every kind of controller
    b = Bindings::Defaults();
    int none = 0;
    for (int action = 0; action < KeyBindings::Actions; action++)
        for (int style = 0; style < KeyBindings::PadStyles; style++)
            for (bool pad : {false, true})
            {
                const UiPrompts p = prompts(b, pad, PadStyle(style), {{{action}, ""}});
                if (!p.empty() && !Room.contains(used(drawn(p)))) none++;
            }
    check(none == 0, "every default key and button has its picture");
    std::set<std::string> pictures;
    const QString letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-=,./\\;'[]`";
    for (QChar c : letters)
    {
        const QImage img = drawn(UiPrompts([c](int) { return keyHint(QString(c)); }, {{{0}, ""}}));
        pictures.insert(std::string(reinterpret_cast<const char*>(img.constBits()), size_t(img.sizeInBytes())));
    }
    check(int(pictures.size()) == letters.size(), "every key's own picture: " + std::to_string(pictures.size()));
    for (const char* name : {"Right Shift", "Numpad 4", "Backspace", "Up arrow", "Ctrl+F", "Space", "Button 5", "\xC3\x84"})
        check(Room.contains(used(drawn(UiPrompts([name](int) { return keyHint(QString::fromUtf8(name)); }, {{{0}, ""}})))), std::string(name) + " is drawn");

    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at: keys, the three controllers, on the map, other keys
    {
        QImage img(1000, 7 * 70, QImage::Format_ARGB32_Premultiplied);
        img.fill(0xFF4A8A4A);
        QPainter g(&img);
        UiPainter ui(g, art(), false);
        const std::vector<UiPrompt> all = {{{UiButton::Up, UiButton::Down}, "CHOOSE"}, {{UiButton::A}, "OPEN"}, {{UiButton::B}, "CLOSE"}, {{UiButton::L, UiButton::R}, "TABS"}, {{UiButton::Select}, "SORT"}, {{UiButton::Start}, "OK"}};
        int y = 6;
        for (int style = 0; style < 3; style++, y += 70) prompts(b, true, PadStyle(style), all).draw(ui, QRect(10, y, 980, UiPrompts::High), UiPainter::Left, true);
        prompts(b, false, PadStyle::Xbox, all).draw(ui, QRect(10, y, 980, UiPrompts::High), UiPainter::Left, true);
        y += 70;
        for (const auto& names : {std::vector<const char*>{"Right Shift", "Numpad 4", "Up arrow", "Ctrl+F", "Page Down"}, std::vector<const char*>{"Space", "F12", "[", "\xC3\x84", "Button 5"}, std::vector<const char*>{"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM", "0123456789"}})
        {
            std::vector<UiPrompt> each;
            for (int i = 0; i < int(names.size()); i++) each.push_back({{i}, "GO"});
            UiPrompts([&](int i) { return keyHint(QString::fromUtf8(names[i])); }, each).draw(ui, QRect(10, y, 980, UiPrompts::High));
            y += 70;
        }
        g.end();
        check(img.save(qEnvironmentVariable("DUO_LOOK_PICTURES") + "/prompts.png"), "the picture is saved");
    }

    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
