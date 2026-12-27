/*
    Duotone: the gadgets in the new look (MenuPalPadLook.h; Duotone docs/UI_LOOK_BUILD.md): their pages alone,
    without a game behind them:
      - what can be tapped has its place, inside the window at every size, none too near another for a finger;
      - what a paint keeps is within what a screen may;
      - a move draws what it is about and nothing else;
      - long names and a sign the font lacks don't break anything; our own words all fit.

        cmake --build <build> --target duotone-gadgetslook-tests && [DUO_ROM=<ROM>] <build>/duotone-gadgetslook-tests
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

#include "MenuPalPadLook.h"
#include "MenuPictures.h"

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
struct Glass { QSize pixels; qreal density; QRectF room; };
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
Drawn paint(const Paints& what, QSize size = {1920, 1080}) { return paint(what, Glass{size, 1, QRectF(QPointF(), size)}); }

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
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
    {
        const UiTargets at = paint(paints, size).targets;
        const std::string where = what + ", " + std::to_string(size.width()) + " x " + std::to_string(size.height()) + ": ";
        for (const QString& name : names)
        {
            const QRectF r = at.rect(name);
            check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name.toStdString());
        }
        check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
        check(at.at(QPointF(2, 2)).isEmpty(), where + "beside the page is nothing");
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
    check(paint(paints, Glass{{2340, 1080}, 3, QRectF(54, 17.2, 702.9, 325.6)}).picture.save(QString("%1/%2-phone.png").arg(dir, name)), std::string(name) + ": a phone's is saved");
}

// ---- the Pal Pad ---------------------------------------------------------------------------------
namespace pal
{
using namespace PalPadLook;

View some()
{
    View v;
    v.partners = {{"Alex", "Today", "3", "2"}, {"Kit", "3 days ago", "1", "0"}, {"Robin", "9 Dec 2026", "6", "4"}, {}, {}, {}};
    v.picked = 0;
    v.name = "Nate";
    v.id = "17386";
    v.count = "3";
    v.sessions = "10";
    v.battles = "6";
    v.says = "Friend Codes were for Nintendo WFC, which is gone. They stay in the save: see the game’s Pal Pad.";
    return v;
}
View full()
{
    View v = some();
    for (Partner& w : v.partners) w = {"Partner", "59 days ago", "1,204", "999"};
    v.partners[1].here = true;
    v.partners[1].last = "With you now";
    v.pages = 4;
    v.page = 1;
    v.picked = -1;
    v.now = true;
    v.with = "with Partner";
    v.coop = UiState::Picked;
    v.says = "Host on this Wi-Fi, join a game nearby, or use a room code.";
    return v;
}
View nobody()
{
    View v = some();
    for (Partner& w : v.partners) w = {};
    v.picked = -1;
    v.count = v.sessions = v.battles = "0";
    v.coop = UiState::LockedPicked;
    v.none = "Nobody yet. People you play co-op with are listed here.";
    v.says = "Co-op isn't in this build.";
    v.warns = true;
    return v;
}
Paints of(const View& v)
{
    return [v](UiPage& page) { Paint(page, v, prompts({{{UiButton::A}, "OPEN"}, {{UiButton::L, UiButton::R}, "PAGE"}, {{UiButton::B}, "BACK"}})); };
}

void all()
{
    const QStringList always{"palpad.coop", "palpad.game", "palpad.close", "palpad.back"};
    taps("pal pad", of(some()), always);
    taps("pal pad, four pages", of(full()), always + QStringList{"palpad.key.1", "palpad.key.2", "palpad.key.3", "palpad.key.4"});
    check(paint(of(some())).targets.rect("palpad.key.1").isEmpty(), "pal pad: one page has no keys to tap");
    View two = full();
    two.pages = 2;
    check(paint(of(two)).targets.rect("palpad.key.3").isEmpty(), "pal pad: nor has a page that isn't there");
    kept("pal pad", of(full()));

    const Drawn a = paint(of(some()));
    View next = some();
    next.picked = 1;
    const QRect moved = changed(a.picture, paint(of(next)).picture);
    check(moved.isNull() ? !art().whole() : QRect(112, 184, 1096, 228).contains(moved), "pal pad: a move changes the two rows alone");
    next = some();
    next.coop = UiState::Picked;
    const QRect button = changed(a.picture, paint(of(next)).picture);
    check(button.isNull() ? !art().whole() : a.targets.rect("palpad.coop").toAlignedRect().contains(button), "pal pad: a picked button changes it alone");
    next = full();
    next.first = 40;
    paint(of(next));   // (between two rows)

    View odd = full();
    odd.name = odd.partners[0].name = QString("a very long name ").repeated(4);
    odd.partners[2].name = "\u0416\u4E2D";   // (the font has neither)
    odd.with = "with " + QString("somebody and ").repeated(6);
    paint(of(odd));
    paint(of(nobody()));
    save("palpad", of(some()));
    save("palpad-coop", of(full()));
    save("palpad-none", of(nobody()));
}
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    pal::all();
    if (art().whole())
        for (const QJsonValue& m : art().report()["mistakes"].toArray()) check(false, "asked for as it can't be: " + m.toString().toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
