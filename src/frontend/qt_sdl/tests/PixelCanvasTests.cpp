/*
    Duotone: the new look's pixel grid, its switch and what ui_audit hears of it (PixelCanvas.h, UiLook.h,
    TextAudit.h; Duotone docs/UI_LOOK_BUILD.md):
      - the scale at each window size: sharp, soft, a margin, under one screen pixel a grid pixel;
      - a piece lands on whole screen pixels, the same directly drawn and from its kept picture, moved
        and on a painter shifted by a part of the window; a still screen makes no new picture;
      - a changed key draws anew;
      - no screen on: For() is null and the ROM isn't read; on with a ROM that can't be read: null too;
      - ui_audit gets a text's place in window units, through a kept picture too.

        cmake --build <build> --target duotone-pixelcanvas-tests && <build>/duotone-pixelcanvas-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>

#include "MenuPictures.h"
#include "PixelCanvas.h"
#include "TextAudit.h"
#include "UiLook.h"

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

bool near(qreal a, qreal b) { return std::fabs(a - b) < 0.001; }

struct Size { int w, h; qreal density; bool soft; int gridW, gridH; const char* what; };

void scales()
{
    const Size sizes[] = {
        {1920, 1080, 1, false, 1920, 1080, "the design's own size"},
        {1920, 1080, 2, false, 1920, 1080, "4K"},
        {2100, 1181, 1, false, 2100, 1181, "9% over: sharp, a wider grid"},
        {1280, 720, 2, true, 1920, 1080, "2560 x 1440"},
        {1280, 800, 2, true, 1920, 1200, "a MacBook's full screen: limited by its width"},
        {1280, 720, 1, true, 1920, 1080, "under one screen pixel a grid pixel"},
        {2390, 1100, 1, false, 2390, 1100, "a phone's screen"},
        {1512, 945, 2, true, 1920, 1200, "a 14-inch MacBook Pro"},
    };
    for (const Size& s : sizes)
    {
        const PixelCanvas c(QRectF(0, 0, s.w, s.h), s.density);
        check(c.soft() == s.soft, std::string(s.what) + ": sharp or soft");
        check(c.size() == QSize(s.gridW, s.gridH),
              std::string(s.what) + ": a grid of " + std::to_string(c.size().width()) + " x " + std::to_string(c.size().height()));
        const QRectF all = c.toWindow(QRect(QPoint(0, 0), c.size()));
        check(all.x() >= 0 && all.y() >= 0 && all.right() <= s.w + 0.001 && all.bottom() <= s.h + 0.001, std::string(s.what) + ": inside the window");
    }
    const PixelCanvas sharp(QRectF(0, 0, 2560, 1440), 1, PixelCanvas::Odd::Sharp);
    check(!sharp.soft() && sharp.size() == QSize(2560, 1440), "an odd size kept sharp: smaller on a bigger grid");
    const QRectF r = PixelCanvas(QRectF(100, 50, 960, 540), 2).toWindow(QRect(10, 20, 30, 40));
    check(near(r.x(), 105) && near(r.y(), 60) && near(r.width(), 15) && near(r.height(), 20), "a rectangle in window units");
}

// stripes of one grid pixel: any smoothing or half pixel shows
void stripes(QPainter& p)
{
    for (int x = 100; x < 140; x++) p.fillRect(QRect(x, 60, 1, 20), x % 2 ? Qt::white : Qt::black);
}

QImage painted(const PixelCanvas& c, QSize pixels, qreal density, QPoint part = {}, QPointF shift = {})
{
    QImage img(pixels, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(density);
    img.fill(Qt::red);
    QPainter p(&img);
    p.translate(-QPointF(part) / density);
    c.paint(p, QRect(100, 60, 40, 20), PictureKey("stripes"), stripes, shift);
    return img;
}

void pictures()
{
    MenuPictures::ClearThisThread();
    const PixelCanvas c(QRectF(0, 0, 1920, 1080), 2);
    const QSize pixels(3840, 2160);
    const QImage direct = painted(c, pixels, 2);
    check(direct.pixelColor(200, 120) == Qt::black && direct.pixelColor(201, 121) == Qt::black && direct.pixelColor(202, 120) == Qt::white,
          "a grid pixel is 2 x 2 screen pixels");
    check(direct.pixelColor(199, 120) == Qt::red && direct.pixelColor(280, 120) == Qt::red && direct.pixelColor(200, 119) == Qt::red, "nothing outside the piece");
    painted(c, pixels, 2);
    const auto made = MenuPictures::ThisThread().made;
    check(painted(c, pixels, 2) == direct, "from its kept picture: the same");
    check(MenuPictures::ThisThread().made == made && MenuPictures::ThisThread().copied >= 1, "a still screen makes no picture");
    const QImage part = painted(c, QSize(300, 200), 2, QPoint(150, 101));
    check(part == direct.copy(150, 101, 300, 200), "a part of the window");
    const QImage moved = painted(c, pixels, 2, {}, QPointF(10.2, 0));
    check(moved.copy(220, 120, 80, 40) == direct.copy(200, 120, 80, 40), "moved: on whole screen pixels");
    check(MenuPictures::ThisThread().made == made, "neither made another");

    // soft: every screen size's piece has whole edges, and both ways look the same
    for (const Size s : {Size{1280, 720, 1, true, 0, 0, ""}, Size{1280, 720, 2, true, 0, 0, ""}, Size{869, 489, 2.625, true, 0, 0, ""}})
    {
        const PixelCanvas soft(QRectF(0, 0, s.w, s.h), s.density);
        const QSize size(int(std::ceil(s.w * s.density)), int(std::ceil(s.h * s.density)));
        const QImage first = painted(soft, size, s.density);
        painted(soft, size, s.density);
        check(painted(soft, size, s.density) == first, "soft: the kept picture is the drawing");
        const QRectF at = soft.toWindow(QRect(100, 60, 40, 20));
        const QPoint corner(qRound(at.x() * s.density), qRound(at.y() * s.density));
        check(first.pixelColor(corner) != Qt::red && first.pixelColor(corner - QPoint(1, 0)) == Qt::red, "soft: a whole edge");
    }

    QImage img(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    int drawn = 0;
    const PixelCanvas one(QRectF(0, 0, 1920, 1080), 1);
    for (const char* name : {"Snivy", "Snivy", "Snivy", "Servine"})
        one.paint(p, QRect(0, 0, 10, 10), PictureKey("a name") << QString(name) << true, [&](QPainter&) { drawn++; });
    check(drawn == 3, "drawn at first sight, kept at the second, and anew for another name");
}

void theSwitch()
{
    UiLook::SetGame("/no/such.nds");
    check(!UiLook::For("xmenu", false), "nothing on: today's look");
    check(UiLook::State()["reads"].toInt() == 0, "nothing on: the ROM isn't read");
    UiLook::Switch({"xmenu", "bag:phone"});
    check(!UiLook::For("bag", false) && !UiLook::For("xmenu", true), "each screen and kind of device is its own");
    check(UiLook::State()["reads"].toInt() == 0, "another screen is on: still not read");
    check(!UiLook::For("xmenu", false), "a ROM that can't be read: today's look");
    check(UiLook::State()["reads"].toInt() == 1 && !UiLook::State()["missing"].toObject().isEmpty(), "... and the state says what is missing");
    for (int i = 0; i < 3; i++) UiLook::For("xmenu", false);
    check(UiLook::State()["reads"].toInt() == 1, "... and isn't read again at every paint");
    UiLook::SetGame("/no/such.nds");
    UiLook::For("xmenu", false);
    check(UiLook::State()["reads"].toInt() == 2, "... but when a game is loaded");
    if (qEnvironmentVariableIsSet("DUO_ROM"))
    {
        UiLook::SetGame(qEnvironmentVariable("DUO_ROM"));
        const RomArt* art = UiLook::For("xmenu", false);
        check(art && UiLook::For("bag", true) == art, "the ROM: one set of parts for every screen that is on");
        UiLook::SetGame(qEnvironmentVariable("DUO_ROM"));
        check(UiLook::For("xmenu", false) == art && UiLook::State()["reads"].toInt() == 3, "loaded again: the same parts, not read again");
    }
    UiLook::Switch({});
    check(!UiLook::For("xmenu", false), "off again");
}

void audit()
{
    QJsonArray texts, targets;
    const PixelCanvas c(QRectF(0, 0, 1920, 1080), 2);
    QImage img(3840, 2160, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(2);
    QPainter p(&img);
    auto write = [&]() {
        c.paint(p, QRect(100, 60, 400, 60), PictureKey("words"), [](QPainter& g) { TextAudit::Wrote(g, "Seen 12", QRectF(110, 70, 90, 45), 45); });
    };
    for (int i = 0; i < 3; i++) write();
    check(texts.isEmpty(), "nobody listens: nothing is written down");
    {
        const TextAudit listen(texts, targets);
        write();
    }
    write();
    check(texts.size() == 1, "every paint says its texts, kept picture or not");
    const QJsonObject t = texts[0].toObject();
    const QJsonArray r = t["r"].toArray();
    check(t["t"] == "Seen 12" && near(r[0].toDouble(), 110) && near(r[1].toDouble(), 70) && near(r[2].toDouble(), 90) && near(t["px"].toDouble(), 45),
          "where it is and how big, in window units");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qunsetenv("IRON_UI_LOOK");
    QGuiApplication app(argc, argv);
    scales();
    pictures();
    theSwitch();
    audit();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
