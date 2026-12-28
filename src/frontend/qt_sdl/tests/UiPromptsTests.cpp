/*
    Duotone: the new look's prompts (UiPrompts.h; Duotone docs/UI_LOOK_BUILD.md):
      - the player's own key or button, of their kind of controller; a changed one changes the key();
      - an action with nothing on it is left out, a prompt with none left goes, a phone shows none;
      - inside its rectangle at the left, the right and on the map; every default key and button, and
        every letter a keyboard has, comes out as a picture;
      - a button's own art by its kind, a stick's way, a controller nobody knows; too many: whole ones go.

        cmake --build <build> --target duotone-uiprompts-tests && [DUO_ROM=<ROM>] <build>/duotone-uiprompts-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <set>
#include <string>

#include <QGuiApplication>
#include <QImage>

#include "TouchControls.h"
#include "UiPrompts.h"

namespace { bool g_phone = false; }
bool TouchControls::PhoneLayout() { return g_phone; }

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

using KeyBindings::Bindings;

struct Measuring   // a painter to ask for widths
{
    QImage img{1, 1, QImage::Format_ARGB32_Premultiplied};
    QPainter g{&img};
    UiPainter ui{g, art(), false};
};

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

// What stands on a button alone at the left, `wide` pictures' pixels after its first `from`: '#' and '.'
std::string art(const UiPrompts& p, int from = 4, int wide = 5)
{
    const QImage img = drawn(p);
    const QRect r = used(img);
    std::string rows;
    for (int y = 0; y < 5; y++)
    {
        for (int x = 0; x < wide; x++) rows += img.pixel(r.x() + (from + x) * 3 + 1, r.y() + (r.height() / 3 - 5) / 2 * 3 + y * 3 + 1) == UiInks::White.letter ? '#' : '.';
        rows += '/';
    }
    return rows;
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
    const UiPrompts nothing([](int) { return KeyBindings::Hint(); }, list);
    check(nothing.empty() && used(drawn(nothing)).isNull() && nothing.width(Measuring().ui) == 0, "nothing bound: none, nothing drawn");
    g_phone = true;
    check(prompts(Bindings::Defaults(), false, PadStyle::Xbox, {{{KeyBindings::Buttons + HK_RouteDex}, "ROUTES"}, {{UiButton::A}, "OPEN"}}).empty(), "a phone: no keycap, nor for a page's own letter");
    g_phone = false;

    for (bool onMap : {false, true})
        for (UiPainter::Align align : {UiPainter::Left, UiPainter::Centre, UiPainter::Right})
        {
            const QRect r = used(drawn(xbox, align, onMap));
            check(!r.isNull() && Room.contains(r), "inside its rectangle");
            if (align == UiPainter::Left) check(r.x() == Room.x(), "from its left edge");
        }
    check(used(drawn(prompts(b, true, PadStyle::Xbox, {{{UiButton::A}, ""}}), UiPainter::Right)).right() == Room.right(), "a button alone ends at the right");

    // by its kind: the letter or shape on it, not another's
    b = Bindings::Defaults();
    const std::string A = "..#../.#.#./.#.#./#####/#...#/", B = "####./#...#/####./#...#/####./", X = "#...#/.#.#./..#../.#.#./#...#/", Y = "#...#/.#.#./..#../..#../..#../",
                      circle = ".###./#...#/#...#/#...#/.###./", square = "#####/#...#/#...#/#...#/#####/", triangle = "..#../.#.#./.#.#./#...#/#####/",
                      up = "..#../.###./#####/..#../..#../", down = "..#../..#../#####/.###./..#../";
    auto one = [](int action) { return std::vector<UiPrompt>{{{action}, ""}}; };
    auto pad = [&](int code, PadStyle style = PadStyle::Xbox) {
        return UiPrompts([=](int) { return KeyBindings::Hint{KeyBindings::Controller, KeyBindings::PadName(code, style), KeyBindings::PadPictureNames(code), style, code}; }, {{{0}, ""}});
    };
    const struct { PadStyle style; const char* name; std::string on[4]; } kinds[] = {
        {PadStyle::Xbox, "Xbox", {A, B, X, Y}}, {PadStyle::PlayStation, "PlayStation", {X, circle, square, triangle}}, {PadStyle::Nintendo, "Switch", {A, B, X, Y}}};
    for (const auto& kind : kinds)
        for (int i = 0; i < 4; i++) check(art(pad(KeyBindings::ByLayout | i, kind.style)) == kind.on[i], std::string(kind.name) + "'s button " + std::to_string(i) + ": " + art(pad(KeyBindings::ByLayout | i, kind.style)));
    check(art(prompts(b, true, PadStyle::Xbox, one(UiButton::Up))) == up && art(prompts(b, true, PadStyle::Xbox, one(UiButton::Down))) == down, "the D-pad's ways");
    // every name the controllers' pictures have is a button of ours: no two alike, none written out by its name
    // (what a name without a row comes out as; A to Y read the same either way, and are above)
    std::vector<int> buttons;
    for (int code = 0; code < 16; code++) buttons.push_back(KeyBindings::ByLayout | code);
    for (int trigger : {4, 5}) buttons.push_back(KeyBindings::ByLayout | KeyBindings::Axis | KeyBindings::NoButton | trigger << 24);
    std::set<std::string> known;
    for (int code : buttons)
    {
        known.insert(art(pad(code), 0, 20));
        const QString name = KeyBindings::PadName(code, PadStyle::Xbox);
        const UiPrompts written([=](int) { return KeyBindings::Hint{KeyBindings::Controller, name, {}, PadStyle::Xbox, code}; }, {{{0}, ""}});
        if ((code & 0xFFFF) > 3) check(drawn(pad(code)) != drawn(written), name.toStdString() + " has a button of its own");
    }
    check(known.size() == buttons.size(), "eighteen buttons, eighteen pictures: " + std::to_string(known.size()));

    // a stick alone: which one and its way, not the press of it
    auto stick = [](int axis, int way) { return KeyBindings::ByLayout | KeyBindings::Axis | KeyBindings::NoButton | axis << 24 | way << 20; };
    std::set<std::string> sticks;
    for (int axis = 0; axis < 4; axis++) for (int way = 0; way < 2; way++) sticks.insert(art(pad(stick(axis, way)), 0, 20));
    sticks.insert(art(pad(KeyBindings::ByLayout | 7), 0, 20));
    sticks.insert(art(pad(KeyBindings::ByLayout | 8), 0, 20));
    check(sticks.size() == 10 && art(pad(stick(1, 1)), 9) == up && art(pad(stick(3, 0)), 9) == down, "each stick's ways and its press are ten pictures: " + std::to_string(sticks.size()));
    // ... which with the D-pad's is the D-pad's arrow
    check(art(pad(KeyBindings::Bindings::Defaults().at(KeyBindings::Controller, UiButton::Up))) == up, "the D-pad and the stick: one arrow");

    // a controller nobody knows: short round buttons with its numbers, for every default that has one
    KeyBindings::PadFacts facts;
    facts.there = true;
    const KeyBindings::PadLayout unknown{KeyBindings::PadLayout::Unknown, {}};
    for (int action = 0; action < KeyBindings::Buttons; action++)
        if (int& code = b.codes[KeyBindings::Controller][action]; code != KeyBindings::None) code = KeyBindings::AsRead(code, unknown);
    const UiPrompts strange([&](int a) { return KeyBindings::HintFor(b, facts, true, a); }, list);
    const Measuring m;
    const int width = strange.width(m.ui, true);
    check(!strange.empty() && width <= 744 && width <= xbox.width(m.ui, true) + 60, "an unknown controller's row is as short as the others': " + std::to_string(width));
    check(Room.contains(used(drawn(strange))), "... and is drawn");
    const std::string first = ".#./##./.#./.#./###/";
    check(art(UiPrompts([&](int a) { return KeyBindings::HintFor(b, facts, true, a); }, one(UiButton::A)), 5, 3) == first, "... with its numbers: A is its first button, 1");

    // too many for the room: whole prompts go, the last first
    b = Bindings::Defaults();
    const std::vector<UiPrompt> three = {{{UiButton::A}, ""}, {{UiButton::B}, ""}, {{UiButton::L}, ""}}, two(three.begin(), three.begin() + 2);
    const UiPrompts all3 = prompts(b, true, PadStyle::Xbox, three), only2 = prompts(b, true, PadStyle::Xbox, two);
    auto within = [&](const UiPrompts& p, int wide) {
        QImage img(1000, 140, QImage::Format_ARGB32_Premultiplied);
        img.fill(0);
        QPainter g(&img);
        UiPainter ui(g, art(), false);
        p.draw(ui, QRect(40, 40, wide, UiPrompts::High), UiPainter::Right);
        return img;
    };
    const int full = all3.width(m.ui);
    check(within(all3, full - 1) == within(only2, full - 1) && within(all3, full) != within(only2, full) && used(within(all3, full)).width() == full, "a prompt that doesn't fit goes as a whole");
    check(used(within(all3, 20)).isNull(), "no room for any: nothing");

    // in a page's own colour: the same shapes in it
    {
        const UiPrompts open = prompts(b, true, PadStyle::Xbox, {{{UiButton::A}, "INFO"}});
        QImage gold(1000, 140, QImage::Format_ARGB32_Premultiplied);
        gold.fill(0);
        {
            QPainter g(&gold);
            UiPainter ui(g, art(), false);
            open.draw(ui, Room, UiPainter::Left, UiInk{0xFFFBCB38, 0xFF826118});
        }
        const QImage white = drawn(open);
        bool same = true, tinted = false;
        for (int y = 0; y < gold.height(); y++)
            for (int x = 0; x < gold.width(); x++)
            {
                same = same && !gold.pixel(x, y) == !white.pixel(x, y);
                tinted = tinted || gold.pixel(x, y) == 0xFFFBCB38;
            }
        check(same && tinted, "a prompt in a page's own colour");
    }

    // words alone, what no button does
    const std::vector<UiPrompt> says = {{{}, "TYPE THE NAME"}, {{UiButton::B}, "KEEP IT"}};
    const UiPrompts typed = prompts(b, false, PadStyle::Xbox, says), back = prompts(b, false, PadStyle::Xbox, {says[1]});
    check(!prompts(b, false, PadStyle::Xbox, {says[0]}).empty() && typed.width(m.ui) > back.width(m.ui) + m.ui.width("TYPE THE NAME", UiType::Note), "words without a button stand beside the prompts");

    // a controller pulled out, a button it hasn't got: the key
    facts = {};
    check(KeyBindings::HintFor(b, facts, true, UiButton::A).device == KeyBindings::Keyboard, "a controller that is gone: the keys");
    facts.there = true;
    facts.buttons = ~2u;
    const UiPrompts part([&](int a) { return KeyBindings::HintFor(b, facts, true, a); }, list);
    check(part.key().count("\n") == keys.key().count("\n") && art(UiPrompts([&](int) { return KeyBindings::HintFor(b, facts, true, UiButton::B); }, one(0)))
              == art(prompts(b, false, PadStyle::Xbox, one(UiButton::B))), "a button it hasn't got: its key");

    // every default of every action, on every kind of controller
    int skipped = 0, wrong = 0;
    for (int action = 0; action < KeyBindings::Actions; action++)
        for (int style = 0; style < KeyBindings::PadStyles; style++)
            for (bool pad : {false, true})
            {
                const UiPrompts p = prompts(b, pad, PadStyle(style), {{{action}, ""}});
                if (p.empty()) { skipped++; if (b.at(KeyBindings::Keyboard, action) != KeyBindings::None) wrong++; }
                else if (!Room.contains(used(drawn(p)))) wrong++;
            }
    check(wrong == 0 && skipped > 0 && skipped < KeyBindings::Actions * 6, "every default key and button has its picture; without one: " + std::to_string(skipped));
    std::set<std::string> pictures;
    const QString letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-=,./\\;'[]`";
    for (QChar c : letters)
    {
        const QImage img = drawn(UiPrompts([c](int) { return keyHint(QString(c)); }, {{{0}, ""}}));
        pictures.insert(std::string(reinterpret_cast<const char*>(img.constBits()), size_t(img.sizeInBytes())));
    }
    check(int(pictures.size()) == letters.size(), "every key's own picture: " + std::to_string(pictures.size()));
    const auto cap = [](const char* name) { return drawn(UiPrompts([name](int) { return keyHint(QString::fromUtf8(name)); }, {{{0}, ""}})); };
    check(cap("Ctrl+Right arrow") != cap("Ctrl+Left arrow") && used(cap("Ctrl+Right arrow")).width() < used(cap("Ctrl+R Arrow")).width(), "an arrow with a key held is an arrow");
    check(cap("Ctrl++") != cap("Ctrl+-"), "Ctrl and +");
    if (art().whole()) check(used(cap("\xD0\x96")).isNull() && !used(cap("\xC3\x84")).isNull(), "a letter the game hasn't got is left out");
    for (const char* name : {"Right Shift", "Numpad 4", "Backspace", "Up arrow", "Ctrl+F", "Space", "Button 5", "\xC3\x84"})
        check(Room.contains(used(drawn(UiPrompts([name](int) { return keyHint(QString::fromUtf8(name)); }, {{{0}, ""}})))), std::string(name) + " is drawn");

    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at: the three controllers, one nobody knows, sticks, keys, other keys
    {
        QImage img(1300, 9 * 70, QImage::Format_ARGB32_Premultiplied);
        img.fill(0xFF4A8A4A);
        QPainter g(&img);
        UiPainter ui(g, art(), false);
        int y = 6;
        auto draw = [&](const UiPrompts& p, bool onMap) { p.draw(ui, QRect(10, y, 1280, UiPrompts::High), UiPainter::Left, onMap); y += 70; };
        const std::vector<UiPrompt> most = {{{UiButton::Up, UiButton::Down}, "CHOOSE"}, {{UiButton::A}, "OPEN"}, {{UiButton::B}, "CLOSE"}, {{UiButton::L, UiButton::R}, "TABS"}, {{UiButton::Select}, "SORT"}, {{UiButton::Start}, "OK"}};
        for (int style = 0; style < 3; style++) draw(prompts(b, true, PadStyle(style), most), true);
        KeyBindings::PadFacts there;
        there.there = true;
        Bindings raw = b;
        for (int action = 0; action < KeyBindings::Buttons; action++) raw.codes[KeyBindings::Controller][action] = KeyBindings::AsRead(raw.codes[KeyBindings::Controller][action], unknown);
        draw(UiPrompts([&](int i) { return KeyBindings::HintFor(raw, there, true, i); }, most), true);
        Bindings ways = b;
        for (int i = 0; i < 4; i++) ways.codes[KeyBindings::Controller][i] = stick(i < 2 ? 1 : 3, i % 2);
        draw(prompts(ways, true, PadStyle::Xbox, {{{0, 1}, "LEFT STICK"}, {{2, 3}, "RIGHT STICK"}}), true);
        draw(prompts(b, false, PadStyle::Xbox, most), true);
        for (const auto& names : {std::vector<const char*>{"Right Shift", "Numpad 4", "Up arrow", "Ctrl+Right arrow", "Page Down"}, std::vector<const char*>{"Space", "F12", "[", "\xC3\x84", "Ctrl++"}, std::vector<const char*>{"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM", "0123456789"}})
        {
            std::vector<UiPrompt> each;
            for (int i = 0; i < int(names.size()); i++) each.push_back({{i}, "GO"});
            draw(UiPrompts([&](int i) { return keyHint(QString::fromUtf8(names[i])); }, each), false);
        }
        g.end();
        check(img.save(qEnvironmentVariable("DUO_LOOK_PICTURES") + "/prompts.png"), "the picture is saved");
    }

    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
