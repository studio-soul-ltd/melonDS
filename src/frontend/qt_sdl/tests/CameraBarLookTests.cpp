/*
    Duotone: the bar where a phone's camera is (CameraBarLook.h; Duotone docs/UI_LOOK_BUILD.md), alone, without a
    game behind it:
      - it stands on the camera's band, at whichever end that is, as high as the glass, and nowhere else;
      - held upright, without a camera at an end, or on too narrow a band there is no bar;
      - each thing it says shows, in its own place, and nothing is written over the edge to the game;
      - a long name of a friend's is cut, not written past the band;
      - what a phone must keep in memory for it is within what a screen may.

        cmake --build <build> --target duotone-camerabarlook-tests && [DUO_ROM=<ROM>] <build>/duotone-camerabarlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>
#include <vector>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "CameraBarLook.h"
#include "MenuPictures.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return true; }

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

// A phone held sideways: its glass, and what its camera needs at each end (window units)
struct Phone
{
    std::string name;
    QSize pixels;
    qreal density, left, right;
    QSizeF window() const { return QSizeF(pixels) / density; }
};
const std::vector<Phone>& phones()
{
    static const std::vector<Phone> all = {{"camera left", {2340, 1080}, 3, 48, 0}, {"camera right", {2340, 1080}, 3, 0, 48},
                                           {"a narrow band", {2400, 1080}, 3, 30, 0}, {"a small phone", {1520, 720}, 2, 34, 0}};
    return all;
}

constexpr QRgb Game = 0xFF4A8A4A;

struct Drawn
{
    QImage picture;
    QRect bar;      // the picture's pixels
};

Drawn paint(const CameraBarView& v, const Phone& on)
{
    Drawn d;
    d.picture = QImage(on.pixels, QImage::Format_ARGB32_Premultiplied);
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(Game);
    QPainter p(&d.picture);
    UiPage page(p, UiRoom(QRectF(QPointF(), on.window())), art(), false);
    const auto place = CameraBarLook::PlaceOf(on.window(), on.left, on.right);
    if (!place) return d;
    const QRectF at = CameraBarLook::Paint(page, v, *place);
    d.bar = QRectF(at.topLeft() * on.density, at.size() * on.density).toAlignedRect();
    return d;
}

CameraBarView view()
{
    CameraBarView v;
    v.clock = "14:36";
    v.battery = 82;
    return v;
}

struct Named { std::string name; CameraBarView view; };
std::vector<Named> states()
{
    std::vector<Named> all;
    const auto add = [&](const char* name, auto change) { CameraBarView v = view(); change(v); all.push_back({name, v}); };
    add("full", [](CameraBarView&) {});
    add("half", [](CameraBarView& v) { v.battery = 48; });
    add("charging", [](CameraBarView& v) { v.battery = 100; v.charging = true; });
    add("low", [](CameraBarView& v) { v.battery = 14; });
    add("no-battery", [](CameraBarView& v) { v.battery = -1; });
    add("coop", [](CameraBarView& v) { v.coop = true; v.with = "Rosa"; });
    add("fast", [](CameraBarView& v) { v.speed = "4x"; });
    add("all", [](CameraBarView& v) { v.clock = "23:58"; v.battery = 100; v.coop = true; v.with = "WWWWWWWWWWWW"; v.speed = "MAX"; });
    return all;
}

// The box round all that differs between two pictures
QRect changed(const QImage& a, const QImage& b)
{
    QRect box;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) box |= QRect(x, y, 1, 1);
    return box;
}

void places()
{
    using CameraBarLook::PlaceOf;
    const QSizeF wide(780, 360);
    check(PlaceOf(wide, 48, 0) && !PlaceOf(wide, 48, 0)->right, "a camera on the left: the bar is there");
    check(PlaceOf(wide, 0, 48) && PlaceOf(wide, 0, 48)->right, "a camera on the right: the bar is there");
    check(!PlaceOf(wide, 0, 0), "no camera at an end: no bar");
    check(!PlaceOf(wide, 20, 0), "a band too narrow for the words: no bar");
    check(!PlaceOf(QSizeF(360, 780), 48, 0), "held upright: no bar");
    for (const Phone& phone : phones())
    {
        const Drawn d = paint(view(), phone);
        const int want = qRound((phone.left + phone.right) * phone.density);
        check(std::abs(d.bar.width() - want) <= 3, phone.name + ": as wide as the band");
        check(d.bar.top() <= 0 && d.bar.bottom() >= phone.pixels.height() - 1, phone.name + ": as high as the glass");
        check(phone.right > 0 ? d.bar.right() >= phone.pixels.width() - 1 : d.bar.left() <= 0, phone.name + ": at the glass's end");
        QImage game(phone.pixels, QImage::Format_ARGB32_Premultiplied);
        game.setDevicePixelRatio(phone.density);
        game.fill(Game);
        check(d.bar.adjusted(-1, -1, 1, 1).contains(changed(game, d.picture)), phone.name + ": nothing is drawn beside it");
    }
}

void says()
{
    for (const Phone& phone : phones())
    {
        CameraBarView nothing;
        const QImage empty = paint(nothing, phone).picture;
        const QRect bar = paint(nothing, phone).bar;
        const int edge = bar.width() * 9 / 144;
        const QRect inside = phone.right > 0 ? bar.adjusted(edge, 0, 0, 0) : bar.adjusted(0, 0, -edge, 0);
        for (const Named& s : states())
        {
            const QRect words = changed(empty, paint(s.view, phone).picture);
            check(!words.isEmpty() && inside.contains(words), phone.name + ", " + s.name + ": all it says stands inside the edge");
        }
        // each fact alone changes its own rows
        int last = -1;
        for (const char* name : {"clock", "battery", "coop", "speed"})
        {
            CameraBarView one;
            const std::string n = name;
            if (n == "clock") one.clock = "14:36";
            if (n == "battery") one.battery = 82;
            if (n == "coop") { one.coop = true; one.with = "Rosa"; }
            if (n == "speed") one.speed = "4x";
            const QRect at = changed(empty, paint(one, phone).picture);
            check(!at.isEmpty() && at.top() > last, phone.name + ": " + n + " shows, under what stands above it");
            last = at.bottom();
        }
    }
    CameraBarView v = view(), low = view(), charging = view();
    low.battery = 20;
    charging.battery = 20;
    charging.charging = true;
    check(low.low() && !charging.low() && !v.low(), "a battery is low from 20 percent, not while it charges");
    v.battery = 51;
    CameraBarView half = v;
    half.battery = 50;
    check(paint(v, phones()[0]).picture != paint(half, phones()[0]).picture, "half a battery has one bar less");
}

void kept()
{
    for (const Phone& phone : phones())
    {
        MenuPictures::ClearThisThread();
        paint(states().back().view, phone);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              phone.name + ": what it keeps is within what a screen may");
    }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    places();
    says();
    kept();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved ones: each state's bar, side by side
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        for (const Phone& phone : phones())
        {
            const int step = 200;
            QImage sheet(step * int(states().size()), phone.pixels.height(), QImage::Format_ARGB32_Premultiplied);
            sheet.fill(Game);
            QPainter p(&sheet);
            int x = 0;
            for (const Named& s : states())
            {
                Drawn d = paint(s.view, phone);
                d.picture.setDevicePixelRatio(1);
                p.drawImage(QPoint(x, 0), d.picture, d.bar);
                x += step;
            }
            p.end();
            check(sheet.save(dir + "/camerabar-" + QString::fromStdString(phone.name).replace(' ', '-') + ".png"), phone.name + ": the picture is saved");
        }
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
