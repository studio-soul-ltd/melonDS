/*
    Duotone: co-op as the C-Gear in the new look (CoopGearLook.h; Duotone docs/UI_LOOK_BUILD.md): its pages and
    the wait alone, without a game or a room behind them:
      - what can be tapped has its place, inside the window at every size, none too near another for a finger;
      - the D-pad's spots are the finger's, and this game's addresses are only tapped while they are shown;
      - what a paint keeps is within what a screen may;
      - the cursor's move draws what it left and where it went, and nothing else;
      - today's look: a join's long failure wraps, whole, and the buttons start under it;
      - long names and a sign the font lacks don't break anything; our own words all fit.

        cmake --build <build> --target duotone-coopgear-tests && [DUO_ROM=<ROM>] <build>/duotone-coopgear-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <functional>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "CoopGearLook.h"
#include "CoopInfoLine.h"
#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return false; }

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

UiPrompts prompts(const std::vector<UiPrompt>& list)
{
    return UiPrompts([](int action) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), {}, false, action); }, list);
}

struct Drawn { QImage picture; UiTargets targets; };
using Paints = std::function<void(UiPage&)>;

Drawn paint(const Paints& what, const Glass& on)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), false, d.targets, true);
    what(page);
    return d;
}
Drawn paint(const Paints& what, QSize size = {1920, 1080}) { return paint(what, WindowGlass(size)); }

QRect changed(const QImage& a, const QImage& b)
{
    QRect r;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
    return r;
}

// Every one of `names` has its place at every size, and a finger is sure of each
void taps(const std::string& what, const Paints& paints, const QStringList& names)
{
    for (const Glass& glass : AllGlasses(CoopGearLook::PhoneRows))
    {
        const UiTargets at = paint(paints, glass).targets;
        const std::string where = what + ", " + glass.name + ": ";
        for (const QString& name : names)
        {
            const QRectF r = at.rect(name);
            check(!r.isEmpty() && glass.room.at.contains(r) && at.at(r.center()) == name, where + name.toStdString());
        }
        check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
        check(at.at(QPointF(2, 2)).isEmpty(), where + "beside the page is nothing");
        check(at.rect("coop.page").isEmpty() || glass.room.at.contains(at.rect("coop.page")), where + "the device is whole");
    }
}

void kept(const std::string& what, const Paints& paints)
{
    MenuPictures::ClearThisThread();
    paint(paints);
    const MenuPictures::Counts c = MenuPictures::ThisThread();
    const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
    check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, what + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
    printf("%s: %d pieces cover %.2f screens\n", what.c_str(), c.kept, screens);
}

void save(const char* name, const Paints& paints)
{
    if (!qEnvironmentVariableIsSet("DUO_LOOK_PICTURES")) return;   // to look at beside the approved ones
    const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
    check(paint(paints).picture.save(QString("%1/%2.png").arg(dir, name)), std::string(name) + ": the picture is saved");
    check(paint(paints, PhoneGlasses(CoopGearLook::PhoneRows).front()).picture.save(QString("%1/%2-phone.png").arg(dir, name)), std::string(name) + ": a phone's is saved");
}

using namespace CoopGearLook;

Line soft(const char* words) { return {{words, Tint::Soft}}; }
Paints shown(const View& v)
{
    return [v](UiPage& page) { Paint(page, art(), v, prompts({{{UiButton::A}, "CHOOSE"}, {{UiButton::B}, "CLOSE"}})); };
}
QStringList spotNames(const View& v)
{
    QStringList out;
    for (const Spot& s : Spots(v))
        if (v.addresses || !s.name.startsWith("coop.copy.")) out << s.name;
    return out;
}

View base(Page p, const char* power)
{
    View v;
    v.page = p;
    v.clock = "14:36";
    v.power = power;
    v.you = {Who::Nate, "YOU", QString()};
    return v;
}
View ways(bool relay)
{
    View v = base(Page::Ways, "CLOSE");
    v.relay = relay;
    v.lit = "coop.host";
    v.caption = "Play together";
    v.bar = {{"HOST A GAME"}, {soft("Your friend finds you"), soft("under Games nearby.")}};
    return v;
}
View link()
{
    View v = base(Page::Link, "CANCEL");
    v.close = "CLOSE";
    v.other = {Who::None, QString(), QString(), false};
    v.bar = {{"Starting a game on this Wi-Fi..."}, {soft("This takes a few seconds.")}};
    return v;
}
View room()
{
    View v = base(Page::Room, "STOP");
    v.close = "CLOSE";
    v.here = 2;
    v.strength = 4;
    v.you = {Who::Nate, "NATE, HOST", "Route 19"};
    v.other = {Who::Rosa, "ROSA", "Floccesy Ranch"};
    v.bar = {{"ROOM NDSB"}, {{{"Wild battles together"}}, soft("Wild Pokémon battle you both."), {{"Choose it to turn it off.", Tint::Cue}}}};
    v.settings = {{"coop.wild", "WILD", "Together", "ON", Plate::Green}, {"coop.roller", "STARTS", "Wild ones", "PARTNER", Plate::Amber},
                  {"coop.trainers", "TRAINERS", "Together", "ON", Plate::Green}, {"coop.speed", "SPEED", "The host’s", QString(), Plate::Grey, true},
                  {"coop.vs", "VS", "Lv. 50", "WAITING", Plate::Pink}};
    v.copies = {{"coop.copy.wifi", "Wi-Fi", "192.168.100.120:17777"}, {"coop.copy.tail", "Tailscale", "198.51.100.103:17777"}};   // (made up: one of the addresses kept for examples)
    v.lit = "coop.wild";
    return v;
}
View alone()
{
    View v = room();
    v.here = 1;
    v.other = {Who::None, "NOBODY YET", QString(), false};
    v.settings[4] = {QString(), "VS", "Lv. 50", QString(), Plate::Grey, true};
    v.addresses = true;
    v.lit = "coop.copy.wifi";
    v.bar.lines = {{{"Port 7777 is in use, so it’s 17778.", Tint::Set}}};
    return v;
}
View asked()
{
    View v = room();
    v.page = Page::Asked;
    v.lit.clear();
    v.bar.lines = {{{"Rosa wants a VS battle!", Tint::Plain, true}}, soft("Against each other,"), soft("everyone at Lv. 50.")};
    return v;
}
View typed(Page p, const char* what)
{
    View v = base(p, "BACK");
    v.typed = what;
    v.go = p == Page::Code ? "CREATE" : "NEXT";
    v.goes = v.typing = v.deletes = true;
    v.lit = p == Page::Code ? "coop.key.B" : "coop.key.0";
    v.caption = "At 192.168.100.100:17777: its code comes by itself if the game answers. Or create a room there.";
    return v;
}
View games(int n)
{
    View v = base(Page::Games, "BACK");
    const Game some[MostGames] = {{"Rosa", "1/2"}, {"Mia", "FULL", false}, {"Tom", "OTHER VERSION", false}, {"Alex", "1/2"}, {"Kit", "1/2"}};
    for (int i = 0; i < n; i++) v.games.push_back(some[i]);
    v.bar = n ? Bar{{"Join Rosa’s game?", Tint::Plain, true}, {soft("Room NDSB    192.168.1.24")}} : Bar{{"Looking for games..."}, {soft("Your friend picks Host a game.")}};
    v.lit = n ? "coop.game.0" : "coop.address";
    v.joins = n > 0;
    return v;
}
View help(bool relay)
{
    View v = base(Page::Help, "BACK");
    v.relay = relay;
    v.caption = "Two players, two ways to meet";
    return v;
}

// what a Mac says when it finds no way to the host (Duotone's coop/client/src/ffi.rs)
const char* const MacFailure = "Couldn't join: can't reach that game. Check that Duotone is allowed in System Settings > Privacy & Security > Local Network.";

void pages()
{
    struct Case { std::string name; View v; };
    std::vector<Case> all = {{"ways", ways(true)}, {"ways-no-relay", ways(false)}, {"link", link()}, {"room", room()}, {"room-alone", alone()}, {"room-asked", asked()},
                             {"code", typed(Page::Code, "NDS")}, {"address", typed(Page::Address, "192.168.1.2")}, {"help", help(true)}, {"help-no-relay", help(false)}};
    for (int n = 0; n <= MostGames; n++) all.push_back({"games-" + std::to_string(n), games(n)});
    for (const Case& c : all)
    {
        taps(c.name, shown(c.v), spotNames(c.v));
        kept(c.name, shown(c.v));
        save(c.name.c_str(), shown(c.v));
    }
    // a failure in the ways, as long as they come
    View failed = ways(true);
    failed.warns = true;
    failed.caption = "Couldn't join: no game or relay answers at 192.168.100.120:17777. Is the host's game still open, and are you both on the same Wi-Fi?";
    save("ways-failed", shown(failed));
    paint(shown(failed));
    // ... and the Mac's own (Duotone's coop/client/src/ffi.rs), whole: another last word is another picture
    failed.caption = MacFailure;
    save("ways-failed-mac", shown(failed));
    View otherEnd = failed;
    otherEnd.caption.replace("Network.", "Netwurk.");
    check(!changed(paint(shown(failed)).picture, paint(shown(otherEnd)).picture).isEmpty(), "ways-failed-mac: its last line is drawn");
}

void spots()
{
    const auto at = [](const View& v) { return paint(shown(v)).targets; };
    check(at(room()).rect("coop.copy.wifi").isEmpty(), "while the bar says something else, no finger copies an address");
    const std::vector<Spot> s = Spots(room());
    check(std::any_of(s.begin(), s.end(), [](const Spot& x) { return x.name == "coop.copy.wifi"; }), "... and the cursor still finds it");
    check(!at(alone()).rect("coop.copy.wifi").isEmpty() && at(alone()).rect("coop.vs").isEmpty(), "alone: the addresses are there, and nobody to battle");
    View unpicked = games(2);
    unpicked.joins = false;
    check(!at(games(2)).rect("coop.bar").isEmpty() && at(unpicked).rect("coop.bar").isEmpty(), "the bar joins the game picked, and nothing while none is");
    check(at(ways(false)).rect("coop.create").isEmpty(), "without a relay there is no room to create");
}

// today's look (CoopPagePaint.cpp): the line under the title
void todaysLine()
{
    qputenv("IRON_PHONE_LAYOUT", "1");   // a phone's smallest text; a desk's is larger anyway
    PanelStyle::LoadGameFont(qEnvironmentVariable("DUO_FONT_DIR"));
    const QSize desk(1280, 720), phone(915, 412), small(640, 360);
    struct Case { const char* name; QSize window; QRect card; bool wraps; };
    for (const Case& c : {Case{"desk", desk, QRect(desk.width() * 0.18, desk.height() * 0.08, desk.width() * 0.64, desk.height() * 0.84), true},
                          Case{"phone", phone, PanelStyle::PhoneCard(QRect(QPoint(0, 0), phone)), false},
                          Case{"small-phone", small, PanelStyle::PhoneCard(QRect(QPoint(0, 0), small)), true}})
    {
        const std::string where = std::string("today's line, ") + c.name + ": ";
        const int unit = c.window.height() / 22;
        QImage empty(c.window, QImage::Format_ARGB32_Premultiplied);
        empty.fill(0xFF14151E);
        CoopInfoLine::Painted at{};
        const auto drawn = [&](const QString& words) {
            QImage on = empty;
            QPainter p(&on);
            at = CoopInfoLine::Paint(p, c.card, unit, words);
            return on;
        };
        const QRect one = changed(empty, drawn("Tap a game to join it"));
        check(at.more == 0 && !one.isEmpty(), where + "a short text is one line");
        const QImage failed = drawn(MacFailure);
        const QRect ink = changed(empty, failed);
        const int buttons = c.card.y() + int(at.more + unit * CoopInfoLine::ButtonsAt);
        check((ink.height() > one.height() * 3 / 2) == c.wraps, where + "the Mac's failure takes more lines only where one is too short");
        check(ink.left() >= c.card.left() && ink.right() <= c.card.right(), where + "... inside the card");
        check(ink.bottom() < buttons, where + "... and the buttons start under it");
        const QRect last = changed(failed, drawn(QString(MacFailure).replace("Network.", "Netwurk.")));
        check(!last.isEmpty() && (last.top() > ink.center().y()) == c.wraps, where + "... its last word is drawn, on the last line");
        if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))
            check(failed.save(QString("%1/todays-line-%2.png").arg(qEnvironmentVariable("DUO_LOOK_PICTURES"), c.name)), where + "the picture is saved");
    }
    qunsetenv("IRON_PHONE_LAYOUT");
}

void moves()
{
    const auto differs = [](const View& a, const View& b) { return changed(paint(shown(a)).picture, paint(shown(b)).picture); };
    const auto where = [](const View& v, const char* a, const char* b) {
        QRect r;
        for (const Spot& s : Spots(v))
            if (s.name == a || s.name == b) r |= s.at;
        return r.adjusted(-60, -60, 60, 60);
    };
    View to = room();
    to.lit = "coop.roller";
    check(where(room(), "coop.wild", "coop.roller").contains(differs(room(), to)), "the cursor from one cell to the next: only these two");
    View key = typed(Page::Code, "NDS"), next = key;
    next.lit = "coop.key.C";
    const QRect r = differs(key, next);
    check(!r.isEmpty() && where(key, "coop.key.B", "coop.key.C").contains(r), "from a key to the next: only these two");
    const QRect none = differs(room(), room());
    check(none.isEmpty(), "the same twice is the same picture");
}

void longNames()
{
    View v = room();
    v.you.name = "A VERY LONG NAME FOR A PLAYER, HOST";
    v.other = {Who::None, QString::fromUtf8("\xE5\x90\x8D\xE5\x89\x8D"), "Somewhere with a very long name indeed"};
    v.bar.title = {"ROOM NDSB", Tint::Plain, true};
    taps("long names", shown(v), spotNames(v));
    View g = games(5);
    for (Game& one : g.games) one.name = "A very long name";
    taps("long names nearby", shown(g), spotNames(g));
}

void waits()
{
    const auto wait = [](const Wait& w) -> Paints { return [w](UiPage& page) { PaintWait(page, art(), w); }; };
    const Wait some{{Who::Nate, "YOU", QString()}, {Who::Rosa, "ROSA", QString()}, "Rosa is learning how picking works…", 3};
    kept("the wait", wait(some));
    save("wait", wait(some));
    Wait next = some;
    next.moved = 4;
    const QRect r = changed(paint(wait(some)).picture, paint(wait(next)).picture);
    check(!r.isEmpty() && QRect(880, 360, 160, 160).contains(r), "only the ring of points turns");
    check(StepAt(0) == 0 && StepAt(StepMs * Turn) == 0 && StepAt(StepMs * 5) == 5, "a step every StepMs");
}

void figures()
{
    Figure f;
    f.see("Rosa", 0);
    check(f.who == Who::None, "a model nobody knows says nothing");
    f.see("Rosa", 240);
    f.see("Rosa", 77);
    check(f.who == Who::Rosa, "on a bike the partner is who they were on foot");
    f.see("Kit", 77);
    check(f.who == Who::None, "another partner isn't");
    f.see("Kit", 231);
    check(f.who == Who::Nate, "... until they walk");
    if (!art().whole()) return;

    // what of a figure stands clear of the name's plate, at a room's two places
    const auto stands = [](const QImage& picture, const char* part, QPoint corner) {
        const QImage strip = art().part(part);
        int seen = 0;
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 32; x++)
            {
                const QRgb c = strip.pixel(32 + x, y);
                if (qAlpha(c) == 0) continue;
                if (picture.pixel(corner + QPoint(6 * x + 3, 6 * y + 3)) != c) return false;
                seen++;
            }
        return seen > 50;
    };
    const QPoint you(256, 232), other(1472, 232);
    View v = room();
    const QImage both = paint(shown(v)).picture;
    check(stands(both, "figure.nate", you) && stands(both, "figure.rosa", other), "the two stand over their names");
    v.other.who = Who::None;
    const QImage alone = paint(shown(v)).picture;
    check(stands(alone, "figure.nate", you) && !stands(alone, "figure.rosa", other) && !stands(alone, "figure.nate", other),
          "a partner nobody has seen on foot has no figure");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    pages();
    spots();
    moves();
    longNames();
    waits();
    figures();
    todaysLine();
    if (art().whole())
        for (const QJsonValue& m : art().report()["mistakes"].toArray()) check(false, "asked for as it can't be: " + m.toString().toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
