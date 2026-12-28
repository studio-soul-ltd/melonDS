/*
    Duotone: place names, dungeon titles, the season cards and the partner's message in the new look (PlaceLook.h;
    Duotone docs/UI_LOOK_BUILD.md), alone, without a map behind them.

        cmake --build <build> --target duotone-placelook-tests && [DUO_ROM=<ROM>] <build>/duotone-placelook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "PlaceLook.h"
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

KeyBindings::Hint keys(int action)
{
    KeyBindings::Hint h;
    h.name = action < KeyBindings::Buttons ? "X" : "P";
    return h;
}
KeyBindings::Hint nothing(int) { return {}; }

PlaceLook::Place route()
{
    return {"Route 20", "Route", PlaceLook::Tone::Land, {3, {}}, 21, {"Seen 16 of 16", "Caught 16"}};
}
PlaceLook::Dungeon woods()
{
    return {"Floccesy Woods", false, {3, {}}, {QString::fromUtf8("Wild Lv 15–18"), "Strong Lv 25"}, 3, "Rosa is here"};
}

QImage ground(const Glass& on)
{
    QImage out(on.pixels, QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(on.density);
    out.fill(0xFF4A8A4A);
    return out;
}

// Paints with `draw` on a glass; what it says it drew goes to `drawn`
template <typename Draw> QImage on(const Glass& glass, bool rosa, PlaceLook::Drawn* drawn, const Draw& draw)
{
    QImage out = ground(glass);
    QPainter p(&out);
    UiPage page(p, glass.room, art(), rosa);
    const PlaceLook::Drawn d = draw(p, page);
    if (drawn) *drawn = d;
    return out;
}
QImage place(const PlaceLook::Place& v, const Glass& glass, bool rosa = false, PlaceLook::Drawn* drawn = nullptr)
{
    return on(glass, rosa, drawn, [&](QPainter&, UiPage& page) { return PlaceLook::PaintPlace(page, art(), v, glass.room.phone ? nothing : keys, rosa); });
}
QImage dungeon(const PlaceLook::Dungeon& v, const Glass& glass, bool rosa = false)
{
    return on(glass, rosa, nullptr, [&](QPainter&, UiPage& page) { return PlaceLook::PaintDungeon(page, v, rosa); });
}
QImage season(int which, qreal seconds, const Glass& glass, PlaceLook::Drawn* drawn = nullptr)
{
    return on(glass, false, drawn, [&](QPainter& p, UiPage& page) { return PlaceLook::PaintSeason(p, page, {which, seconds, glass.window()}, glass.room.phone ? nothing : keys); });
}
QImage partner(const QString& name, const QString& where, const Glass& glass, bool under)
{
    return on(glass, false, nullptr, [&](QPainter&, UiPage& page) { PlaceLook::PaintPartner(page, name, where, false, under); return PlaceLook::Drawn(); });
}

const Glass Computer = WindowGlass({1920, 1080});

// Nothing is drawn on the row at `y`, a part of the height
bool untouched(const QImage& img, qreal y)
{
    const int row = int(y * img.height());
    for (int x = 0; x < img.width(); x++) if (img.pixel(x, row) != 0xFF4A8A4A) return false;
    return true;
}

void stands()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
    {
        PlaceLook::Drawn d;
        const QImage img = place(route(), glass, false, &d);
        check(glass.window().contains(d.band) && glass.window().contains(d.sky), glass.name + ": the name and the season are in the window");
        check(!d.band.intersects(d.sky), glass.name + ": the name ends before the season");
        check(d.band.adjusted(-1, -99, 1, 99).contains(d.dex), glass.name + ": the Route Pokedex is under the name");
        if (glass.room.phone)
        {
            check(untouched(img, 0.6) && untouched(img, 0.9), glass.name + ": the player and the buttons below stay free");
            QImage none = ground(glass);
            QPainter p(&none);
            const UiPage page(p, glass.room, art(), false);
            check(d.dex.height() >= page.finger() * page.unit() - 0.01, glass.name + ": a finger is sure of the Route Pokedex");
        }
        else check(untouched(img, 0.1) && untouched(img, 0.5), glass.name + ": only the foot is covered");
        // the band goes from edge to edge, past a phone's clear area too
        const int y = int(d.band.center().y() * glass.density);
        check(img.pixel(0, y) != 0xFF4A8A4A && img.pixel(img.width() - 1, y) != 0xFF4A8A4A, glass.name + ": the band reaches both edges");
    }
    PlaceLook::Place quiet = route();
    quiet.fresh = 0;
    quiet.stats.clear();
    PlaceLook::Drawn d;
    place(quiet, Computer, false, &d);
    check(d.dex.isEmpty(), "with nothing to tell there is nothing to tap");
}

void tells()
{
    const QImage usual = place(route(), Computer);
    const auto differs = [&](const char* what, void (*change)(PlaceLook::Place&)) {
        PlaceLook::Place v = route();
        change(v);
        check(place(v, Computer) != usual, what);
    };
    differs("the season shows", [](PlaceLook::Place& v) { v.sky.season = 0; });
    differs("the weather shows", [](PlaceLook::Place& v) { v.sky.weather = "Mist"; });
    differs("a town has its colour", [](PlaceLook::Place& v) { v.tone = PlaceLook::Tone::Town; });
    differs("the sea has its colour", [](PlaceLook::Place& v) { v.tone = PlaceLook::Tone::Sea; });
    if (art().whole()) differs("what was caught shows", [](PlaceLook::Place& v) { v.stats[1] = "Caught 15"; });
    check(place(route(), Computer, true) != usual, "NEW is in the player's colour");
    PlaceLook::Dungeon grotto = woods();
    grotto.pink = true;
    check(dungeon(grotto, Computer) != dungeon(woods(), Computer), "each dungeon has its colour");
    check(partner("Rosa", "Virbank City", PhoneGlasses(UiPage::Low).front(), false) != partner("Rosa", "Virbank City", PhoneGlasses(UiPage::Low).front(), true), "on a phone the message goes below a name");
}

void seasons()
{
    const int least[4] = {60, 30, 50, 140};
    for (int s = 0; s < 4; s++)
    {
        PlaceLook::Drawn d;
        const QImage now = season(s, 0, Computer, &d);
        const std::string name = "season " + std::to_string(s);
        check(d.bits >= least[s], name + ": enough of them, " + std::to_string(d.bits));
        const QImage later = season(s, 1.5, Computer);
        check(now != later, name + ": they move");
        const QRect words = d.band.toRect().adjusted(24, 24, -24, -15);
        check(now.copy(words) == later.copy(words), name + ": never over the words");
        check(season(s, 1.5, Computer) == later, name + ": the same at the same moment");
        MenuPictures::ClearThisThread();
        for (int i = 0; i < 30; i++) season(s, i / 60.0, Computer);
        check(MenuPictures::ThisThread().kept == 1, name + ": the card is one kept picture while they fall");
    }
}

void kept()
{
    for (const Glass& glass : {Computer, PhoneGlasses(UiPage::Low).front()})
    {
        MenuPictures::ClearThisThread();
        place(route(), glass);
        dungeon(woods(), glass);
        season(2, 0, glass);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              glass.name + ": what it keeps is within what a screen may");
    }
}

// All that can be as long as it gets; texts that don't fit are among the mistakes the end asks for
void longest(const QString& dir)
{
    const Glass phone = PhoneGlasses(UiPage::Low).front();
    PlaceLook::Place v = route();
    v.name = QString::fromUtf8("Pokémon World Tournament");
    v.kind.clear();
    v.sky.weather = "Sandstorm";
    v.fresh = 99;
    v.stats = {"Seen 99 of 99", "Caught 99"};
    PlaceLook::Dungeon w = woods();
    w.sky.weather = "Sandstorm";
    w.levels = {QString::fromUtf8("Wild Lv 88–99"), "Strong Lv 100"};
    w.fresh = 99;
    w.partner = "WWWWWWW is here";
    PlaceLook::Place unread = route();
    unread.kind = "Sea route";
    unread.tone = PlaceLook::Tone::Sea;
    unread.name = "Route 17";
    unread.stats = {QString::fromUtf8("16 kinds of Pokémon here")};
    const std::vector<std::pair<QString, QImage>> all = {
        {"place", place(route(), Computer)}, {"place-longest", place(v, Computer)}, {"place-unread", place(unread, Computer)},
        {"dungeon", dungeon(woods(), Computer)}, {"dungeon-rosa", dungeon(woods(), Computer, true)}, {"dungeon-longest", dungeon(w, Computer)},
        {"partner", partner("Rosa", "Virbank City", Computer, false)}, {"partner-longest", partner("WWWWWWW", v.name, Computer, false)},
        {"spring", season(0, 0, Computer)}, {"summer", season(1, 0, Computer)}, {"autumn", season(2, 0, Computer)}, {"winter", season(3, 0, Computer)},
        {"phone-place", place(route(), phone)}, {"phone-place-longest", place(v, phone)}, {"phone-place-unread", place(unread, phone)},
        {"phone-dungeon-longest", dungeon(w, phone)}, {"phone-autumn", season(2, 1, phone)}, {"phone-partner", partner("Rosa", "Virbank City", phone, false)}};
    if (!dir.isEmpty()) for (const auto& [name, img] : all) check(img.save(dir + "/places-" + name + ".png"), "saved: " + name.toStdString());
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    stands();
    tells();
    seasons();
    kept();
    longest(qEnvironmentVariable("DUO_LOOK_PICTURES"));
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part drawn is asked for as it can be, every text fits");
    if (art().whole()) for (const QJsonValue& m : mistakes) fprintf(stderr, "  %s\n", qPrintable(m.toString()));
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
