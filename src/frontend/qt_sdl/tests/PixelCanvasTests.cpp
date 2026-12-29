/*
    Duotone: the new look's pixel grid, its switch and what ui_audit hears of it (PixelCanvas.h, UiLook.h,
    TextAudit.h; Duotone docs/UI_LOOK_BUILD.md):
      - the scale at each window size: sharp, soft, a bigger grid, under one screen pixel a grid pixel;
      - a page that needs fewer rows, on a phone: as wide as the clear area, or as those rows leave it;
      - a piece lands on whole screen pixels, the same directly drawn and from its kept picture, moved
        and on a painter shifted by a part of the window; a still screen makes no new picture;
      - a changed key draws anew;
      - no screen on: For() is null and the ROM isn't read; on with a ROM that can't be read: null too;
        one set of parts for the program; a wrong name is refused; many threads may ask;
      - ui_audit gets a text's place in window units, through a kept picture too.

        cmake --build <build> --target duotone-pixelcanvas-tests && <build>/duotone-pixelcanvas-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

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

struct Size { qreal w, h; qreal density; bool soft; int gridW, gridH; const char* what; };

void scales()
{
    const Size sizes[] = {
        {1920, 1080, 1, false, 1920, 1080, "the design's own size"},
        {1920, 1080, 2, false, 1920, 1080, "4K"},
        {2100, 1181, 1, false, 2100, 1181, "9% over: sharp, a wider grid"},
        {1280, 720, 2, true, 1920, 1080, "2560 x 1440"},
        {1280, 800, 2, true, 1920, 1200, "a MacBook's full screen: limited by its width"},
        {1280, 720, 1, true, 1920, 1080, "under one screen pixel a grid pixel"},
        // a phone's clear area (TouchControls::ContentArea: at least 6 units off each side)
        {2390, 1100, 1, false, 2390, 1100, "a phone with 1100 clear rows"},
        {768, 348, 3, true, 2383, 1080, "a 2340 x 1080 phone, density 3: 1044 clear rows"},
        {2400 / 2.625 - 12, 1080 / 2.625 - 12, 2.625, true, 2439, 1080, "a 2400 x 1080 phone, density 2.625"},
        {768, 348, 4, true, 2383, 1080, "a 3120 x 1440 phone, density 4: 1392 clear rows"},
        // a window's size in whole units is a fraction of a screen pixel short: still the design's grid
        {1097, 617, 1.75, false, 1920, 1080, "a 1920 x 1080 screen at 175%: 1079.75 rows"},
        {2194, 1234, 1.75, false, 1920, 1080, "4K at 175%: 2159.5 rows"},
        {1512, 945, 2, true, 1920, 1200, "a 14-inch MacBook Pro"},
    };
    for (const Size& s : sizes)
    {
        const PixelCanvas c(QRectF(0, 0, s.w, s.h), s.density);
        check(c.soft() == s.soft, std::string(s.what) + ": sharp or soft");
        check(c.size() == QSize(s.gridW, s.gridH),
              std::string(s.what) + ": a grid of " + std::to_string(c.size().width()) + " x " + std::to_string(c.size().height()));
        const QRectF all = c.toWindow(QRect(QPoint(0, 0), c.size()));
        check(all.x() >= 0 && all.y() >= 0 && all.right() <= s.w + 0.6 / s.density && all.bottom() <= s.h + 0.6 / s.density, std::string(s.what) + ": inside the window");
    }
    const QRectF r = PixelCanvas(QRectF(100, 50, 960, 540), 2).toWindow(QRect(10, 20, 30, 40));
    check(near(r.x(), 105) && near(r.y(), 60) && near(r.width(), 15) && near(r.height(), 20), "a rectangle in window units");
}

// A page that can be laid out on fewer rows (`low`): larger where the room is wider than 16:9, else as ever
void lowPages()
{
    struct Phone { qreal w, h, density; int low, gridW, gridH; qreal larger; const char* what; };
    // clear areas (TouchControls::ContentArea) of a phone with a cutout of 48 units and corners of 57, or none
    const Phone phones[] = {
        {702.9, 325.58, 3, 840, 1920, 888, 1.21, "2340 x 1080"},
        {768, 348, 3, 840, 1920, 868, 1.24, "2340 x 1080, no cutout"},
        {792, 365.58, 2.75, 840, 1920, 884, 1.21, "2390 x 1100"},
        {722.9, 325.58, 4, 840, 1920, 864, 1.24, "3200 x 1440"},
        {762.9, 325.58, 3, 840, 1968, 840, 1.28, "2520 x 1080: wider than any row needs"},
        {702.9, 325.58, 3, 920, 1986, 920, 1.17, "2340 x 1080, a page that needs more rows"},
        {562.9, 325.58, 3, 840, 1920, 1110, 1, "1920 x 1080: the cutout leaves it narrow"},
        {628, 348, 3, 840, 1948, 1080, 1, "1920 x 1080, no cutout: a little wider than 16:9, not worth another layout"},
        {628, 348, 4, 840, 1948, 1080, 1, "2560 x 1440, no cutout"},
        {699, 388, 3, 840, 2097, 1164, 1, "2133 x 1200, no cutout: sharp, and stays so"},
        {947, 733.5, 2, 840, 1920, 1487, 1, "a tablet, 4:3"},
        {1012, 756, 2, 840, 2024, 1512, 1, "a tablet, 4:3, sharp as ever"},
    };
    for (const Phone& a : phones)
    {
        const QRectF room(54, 17, a.w, a.h);
        const PixelCanvas c(room, a.density, a.low), today(room, a.density);
        const std::string what = std::string(a.what) + ": ";
        check(std::abs(c.size().width() - a.gridW) <= 1 && std::abs(c.size().height() - a.gridH) <= 1,
              what + "a grid of " + std::to_string(c.size().width()) + " x " + std::to_string(c.size().height()));
        const auto unit = [](const PixelCanvas& on) { return on.toWindow(QRect(0, 0, 1000, 1)).width(); };
        check(std::fabs(unit(c) / unit(today) - a.larger) < 0.02, what + std::to_string(unit(c) / unit(today)) + " times as large");
        if (a.larger == 1) check(c.size() == today.size() && c.soft() == today.soft() && c.toWindow(QRect(3, 5, 7, 9)) == today.toWindow(QRect(3, 5, 7, 9)), what + "nothing changes");
        check(a.larger == 1 || c.size().height() % PixelCanvas::LowStep == 0, what + "rows in the look's own steps");
        const QRectF all = c.toWindow(QRect(QPoint(0, 0), c.size()));
        check(room.adjusted(-0.6 / a.density, -0.6 / a.density, 0.6 / a.density, 0.6 / a.density).contains(all), what + "inside its room");
    }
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
        const auto kept = MenuPictures::ThisThread().made;
        for (int i = 1; i < 20; i++) painted(soft, size, s.density, {}, QPointF(i * 3.7, 0));
        painted(soft, size, s.density, QPoint(17, 9));
        check(MenuPictures::ThisThread().made == kept, "soft: sliding, or a part of the window: the same picture");
        check(first.pixelColor(corner) != Qt::red && first.pixelColor(corner - QPoint(1, 0)) == Qt::red, "soft: a whole edge");
    }

    QImage img(1920, 1080, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    int drawn = 0;
    const PixelCanvas one(QRectF(0, 0, 1920, 1080), 1);
    for (const char* name : {"Snivy", "Snivy", "Snivy", "Servine"})
        one.paint(p, QRect(0, 0, 10, 10), PictureKey("a name") << QString(name) << true, [&](QPainter&) { drawn++; });
    check(drawn == 2, "drawn and kept at first sight, and anew for another name");
    p.setOpacity(0.5);
    one.paint(p, QRect(0, 0, 10, 10), PictureKey("a name") << QString("Servine") << true, [&](QPainter&) { drawn++; });
    check(drawn == 2, "a fade uses the kept picture");
}

// Paints ask while games load: nothing while none can be used; then, though the newest still can't be,
// the one set of the game that can, whoever asks. (Once whole it is so for good: this is the first read)
void threads(const QString& rom)
{
    std::atomic<bool> stop{false};
    std::atomic<const RomArt*> first{nullptr};
    std::atomic<int> answers{0}, others{0};
    std::vector<std::thread> paints;
    for (int i = 0; i < 3; i++)
        paints.emplace_back([&]() {
            while (!stop)
                if (const RomArt* art = UiLook::For(UiLook::Screen::XMenu, false))
                {
                    const RomArt* none = nullptr;
                    if (!first.compare_exchange_strong(none, art) && none != art) others++;
                    if (!art->whole()) others++;
                    answers++;
                }
        });
    for (int i = 0; i < 20; i++) UiLook::SetGame(QString("/no/such%1.nds").arg(i % 3));
    check(answers == 0, "no game that can be used: every thread gets today's look");
    UiLook::SetGame(rom);
    for (int i = 0; i < 3; i++) UiLook::SetGame(QString("/no/such%1.nds").arg(i));
    const RomArt* art = UiLook::For(UiLook::Screen::XMenu, false);
    while (art && answers < 100) std::this_thread::yield();
    stop = true;
    for (std::thread& t : paints) t.join();
    check(art && art == first && others == 0, "a good game, then bad ones in other windows: one set, the same for every thread");
    check(UiLook::State()["rom"].toString() == rom, "... and the state says whose");
}

void theSwitch()
{
    UiLook::Switch({"none"});
    UiLook::SetGame("/no/such.nds");
    check(!UiLook::For(UiLook::Screen::XMenu, false), "nothing on: today's look");
    check(UiLook::State()["reads"].toInt() == 0, "nothing on: the ROM isn't read");
    check(UiLook::Switch({"xmenu", "bag:phone"}).isEmpty(), "two known screens");
    check(!UiLook::For(UiLook::Screen::Bag, false) && !UiLook::For(UiLook::Screen::XMenu, true), "each screen and kind of device is its own");
    check(UiLook::State()["reads"].toInt() == 0, "another screen is on: still not read");
    check(!UiLook::For(UiLook::Screen::XMenu, false), "a ROM that can't be read: today's look");
    check(UiLook::State()["reads"].toInt() == 1 && !UiLook::State()["missing"].toObject().isEmpty(), "... and the state says what is missing");
    for (int i = 0; i < 3; i++) UiLook::For(UiLook::Screen::XMenu, false);
    check(UiLook::State()["reads"].toInt() == 1, "... and isn't read again at every paint");
    UiLook::SetGame("/no/such.nds");
    UiLook::For(UiLook::Screen::XMenu, false);
    check(UiLook::State()["reads"].toInt() == 2, "... but when a game is loaded");
    if (qEnvironmentVariableIsSet("DUO_ROM"))
    {
        const QString rom = qEnvironmentVariable("DUO_ROM");
        threads(rom);
        const RomArt* art = UiLook::For(UiLook::Screen::XMenu, false);
        const int reads = UiLook::State()["reads"].toInt();
        check(art && UiLook::For(UiLook::Screen::Bag, true) == art, "the ROM: one set of parts for every screen that is on");
        UiLook::Sideways page(UiLook::Screen::XMenu);
        const QSizeF wide(1280, 720), tall(720, 1280), square(900, 900);
        check(page.now(false) == art && page.at(wide, false, true) == art && page.at(square, false, true) == art, "a page for sideways windows: its look there");
        check(!page.at(tall, false, false) && page.now(false) == art, "... a picture of an upright shape has today's; the window's input keeps its own");
        check(!page.at(tall, false, true) && !page.now(false), "... an upright window: today's, for its input and state too");
        check(page.at(wide, false, false) == art && !page.now(false), "... and a sideways picture of it changes nothing for the window");
        check(page.at(wide, false, true) == art && page.now(false) == art && !page.now(true), "... turned back: the new look, on the device it is on for");
        for (const QString& next : {rom, QString("/no/such.nds")})
        {
            UiLook::SetGame(next);
            check(UiLook::For(UiLook::Screen::XMenu, false) == art && UiLook::State()["reads"].toInt() == reads, "another game loaded: the same parts, not read again");
        }
    }
    else printf("no DUO_ROM: the parts of a real ROM aren't tested\n");
    for (const QStringList& wrong : {QStringList{"xmenu", "bga"}, QStringList{""}, QStringList{"xmenu:tablet"}})
        check(!UiLook::Switch(wrong).isEmpty() && UiLook::State()["on"].toArray().size() == 2, "a name that isn't a screen's is refused, nothing changes");
    check(UiLook::Switch({" xmenu", "bag", "-xmenu"}).isEmpty() && UiLook::State()["on"].toArray() == QJsonArray{"bag"}, "-: today's look for one screen");
    UiLook::Switch({});
    check(!UiLook::For(UiLook::Screen::XMenu, false), "off again");
}

void audit()
{
    QJsonArray texts, targets;
    const PixelCanvas c(QRectF(0, 0, 1920, 1080), 2);
    QImage img(3840, 2160, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(2);
    QPainter p(&img);
    auto write = [&]() {
        c.paint(p, QRect(100, 60, 400, 60), PictureKey("words"), [](QPainter& g) {
            TextAudit::Wrote(g, "Seen 12", QRectF(110, 70, 90, 45), 45);
            TextAudit::Wrote(g, "half outside", QRectF(450, 70, 100, 45), 45);
            TextAudit::Wrote(g, "outside", QRectF(500, 70, 100, 45), 45);
        });
    };
    for (int i = 0; i < 3; i++) write();
    check(texts.isEmpty(), "nobody listens: nothing is written down");
    {
        const TextAudit listen(texts, targets);
        write();
    }
    write();
    check(texts.size() == 2, "every paint says its texts, kept picture or not");
    const QJsonObject t = texts[0].toObject();
    const QJsonArray r = t["r"].toArray();
    check(t["t"] == "Seen 12" && near(r[0].toDouble(), 110) && near(r[1].toDouble(), 70) && near(r[2].toDouble(), 90) && near(t["px"].toDouble(), 45),
          "where it is and how big, in window units");
    check(near(texts[1].toObject()["r"].toArray()[2].toDouble(), 50), "cut where the piece ends, as its picture is; one all outside isn't there");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qunsetenv("IRON_UI_LOOK");
    QGuiApplication app(argc, argv);
    scales();
    lowPages();
    pictures();
    theSwitch();
    audit();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
