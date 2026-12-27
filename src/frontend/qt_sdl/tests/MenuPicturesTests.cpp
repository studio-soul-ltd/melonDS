/*
    Duotone: the menus' kept pictures, the unit tests (MenuPictures.h; Duotone docs/MENUS.md
    "Menus at 60 fps", card fnv34toe):
      - a copy looks like drawing directly: at the window's scale 1, 2 and 2.625, the whole window
        and a part of it at an odd offset (Screen.cpp's part repaints: the same paint shifted);
      - the counts: the first miss draws directly, the second makes the picture, then copies; a
        part of the window finds the window's picture;
      - a painter a copy can't stand in for (turned, half see-through, another composition mode)
        draws directly and makes nothing;
      - at most MaxKept pictures and MaxBytes, the least recently used going first;
      - Keep::AtOnce keeps at first sight, fades, and stays within the same limits;
      - Expire drops what wasn't drawn for UnusedFor seconds;
      - check mode counts a copy whose key misses what the drawing read.

        cmake --build <build> --target duotone-pictures-tests && <build>/duotone-pictures-tests
        (Duotone: make emulator-pictures-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QTransform>

#include "MenuPictures.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (!ok) { g_failed++; printf("FAILED: %s\n", what); }
}

// a menu-like drawing: an antialiased shadow, a gradient tile, a rim, at fractional places
void Scene(QPainter& p, const QRectF& r, const QColor& colour)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 4; i >= 1; i--)
    {
        QPainterPath sh;
        sh.addRoundedRect(r.adjusted(-3.3 * i, -1.7 * i, 1.1 * i, 1.7 * i), 9 + i, 9 + i);
        p.fillPath(sh, QColor(0, 0, 0, 20));
    }
    QPainterPath path;
    path.addRoundedRect(r, 9, 9);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, colour);
    g.setColorAt(1, colour.darker(180));
    p.fillPath(path, g);
    p.setPen(QPen(QColor(200, 210, 255, 220), 1.5));
    p.drawPath(path);
    p.restore();
}

const QRectF Tile(20.25, 14.5, 61.3, 37.75);
const QRectF Bounds = Tile.adjusted(-16, -10, 8, 10);

// the window at `factor` (Screen.cpp: a scale on a picture of whole pixels), drawn directly or
// through MenuPictures, over the same game-like background
QImage Window(qreal factor, bool kept, QPoint part = QPoint(), QSize partSize = QSize(), const QColor& colour = QColor(70, 120, 200))
{
    const QSize size(int(std::ceil(120 * factor)), int(std::ceil(80 * factor)));
    QImage img(partSize.isValid() ? partSize : size, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(30, 40, 50, 128));
    QPainter p(&img);
    p.translate(-part);
    p.scale(factor, factor);
    if (kept) MenuPictures::Draw(p, Bounds, {Tile.x(), Tile.y(), qreal(colour.rgba())}, [&](QPainter& q) { Scene(q, Tile, colour); });
    else Scene(p, Tile, colour);
    return img;
}

// the largest difference of one channel between two pictures (-1: not the same size)
int MaxDiff(const QImage& a, const QImage& b)
{
    if (a.size() != b.size()) return -1;
    int worst = 0;
    for (int y = 0; y < a.height(); y++)
    {
        const QRgb* ra = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const QRgb* rb = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); x++)
        {
            worst = std::max({worst, std::abs(qRed(ra[x]) - qRed(rb[x])), std::abs(qGreen(ra[x]) - qGreen(rb[x])),
                              std::abs(qBlue(ra[x]) - qBlue(rb[x])), std::abs(qAlpha(ra[x]) - qAlpha(rb[x]))});
        }
    }
    return worst;
}

void testLooksTheSame()
{
    for (qreal factor : {1.0, 2.0, 2.625})
    {
        MenuPictures::ClearThisThread();
        const QImage direct = Window(factor, false);
        Window(factor, true);   // the first miss: direct
        Window(factor, true);   // the second: the picture made
        const QImage copied = Window(factor, true);
        char what[120];
        snprintf(what, sizeof what, "scale %.3f: the copy looks like drawing directly (difference %d)", factor, MaxDiff(direct, copied));
        check(MaxDiff(direct, copied) >= 0 && MaxDiff(direct, copied) <= 2, what);
        check(MenuPictures::ThisThread().made == 1 && MenuPictures::ThisThread().copied == 2, "one picture made, copied twice");

        // a part at an odd offset: the window's picture, shifted
        const QPoint at(int(17 * factor) | 1, int(9 * factor) | 1);
        const QSize partSize(int(40 * factor) | 1, int(30 * factor) | 1);
        const QImage part = Window(factor, true, at, partSize);
        snprintf(what, sizeof what, "scale %.3f: a part at an odd offset is the window's own pixels (difference %d)", factor,
                 MaxDiff(direct.copy(QRect(at, partSize)), part));
        check(MaxDiff(direct.copy(QRect(at, partSize)), part) >= 0 && MaxDiff(direct.copy(QRect(at, partSize)), part) <= 2, what);
        check(MenuPictures::ThisThread().made == 1 && MenuPictures::ThisThread().copied == 3, "the part found the window's picture");
    }
}

void testCounts()
{
    MenuPictures::ClearThisThread();
    Window(2, true);
    MenuPictures::Counts c = MenuPictures::ThisThread();
    check(c.direct == 1 && c.made == 0 && c.kept == 0, "the first miss draws directly, nothing made");
    Window(2, true);
    c = MenuPictures::ThisThread();
    check(c.made == 1 && c.copied == 1 && c.kept == 1, "the second miss makes the picture and copies it");
    const QRect px = QTransform::fromScale(2, 2).mapRect(Bounds).toAlignedRect();
    check(c.bytes == 4LL * px.width() * px.height(), "its bytes counted");
    Window(2, true, QPoint(), QSize(), QColor(200, 60, 60));
    c = MenuPictures::ThisThread();
    check(c.direct == 2 && c.made == 1, "another key: a miss again");
}

void testFallbacks()
{
    MenuPictures::ClearThisThread();
    const auto draw = [](QPainter& p) {
        for (int i = 0; i < 3; i++)
            MenuPictures::Draw(p, Bounds, {1, 2, 3}, [&](QPainter& q) { Scene(q, Tile, QColor(70, 120, 200)); });
    };
    QImage img(240, 160, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.rotate(10);
        draw(p);
    }
    {
        QPainter p(&img);
        p.setOpacity(0.5);
        draw(p);
    }
    {
        QPainter p(&img);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        draw(p);
    }
    const MenuPictures::Counts c = MenuPictures::ThisThread();
    check(c.direct == 9 && c.made == 0 && c.copied == 0 && c.kept == 0, "turned / half see-through / Source: drawn directly, nothing kept");
}

void testLimits()
{
    MenuPictures::ClearThisThread();
    QImage img(64, 64, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    const auto draw = [&](qreal id, const QRectF& bounds) {
        MenuPictures::Draw(p, bounds, {id}, [](QPainter& q) { q.fillRect(QRectF(0, 0, 4, 4), Qt::red); });
    };
    const QRectF small(0, 0, 8, 8);
    for (int i = 0; i <= int(MenuPictures::MaxKept); i++) { draw(i, small); draw(i, small); }
    MenuPictures::Counts c = MenuPictures::ThisThread();
    check(c.made == long(MenuPictures::MaxKept) + 1 && c.kept == int(MenuPictures::MaxKept), "at most MaxKept pictures kept");
    draw(MenuPictures::MaxKept, small);   // the newest: still kept
    check(MenuPictures::ThisThread().copied == c.copied + 1, "the newest picture kept");
    draw(0, small);                       // the least recently used: gone (and no longer a remembered miss)
    check(MenuPictures::ThisThread().copied == c.copied + 1 && MenuPictures::ThisThread().direct == c.direct + 1, "the least recently used went first");

    MenuPictures::ClearThisThread();
    // pictures a quarter of MaxBytes each (+ a bit): only three fit
    const qreal side = std::ceil(std::sqrt(MenuPictures::MaxBytes / 4.0 / 4.0)) + 1;
    for (int i = 0; i < 5; i++) { draw(100 + i, QRectF(0, 0, side, side)); draw(100 + i, QRectF(0, 0, side, side)); }
    c = MenuPictures::ThisThread();
    check(c.made == 5 && c.kept == 3 && c.bytes <= MenuPictures::MaxBytes, "at most MaxBytes kept");
    // bigger than MaxBytes: never kept
    const qreal huge = std::ceil(std::sqrt(MenuPictures::MaxBytes / 4.0)) + 1;
    draw(200, QRectF(0, 0, huge, huge));
    draw(200, QRectF(0, 0, huge, huge));
    check(MenuPictures::ThisThread().made == 5, "a picture bigger than MaxBytes is never made");
}

// Keep::AtOnce: a drawing that is a picture itself
void testAtOnce()
{
    MenuPictures::ClearThisThread();
    QImage img(64, 64, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    QPainter p(&img);
    int drawn = 0;
    const auto draw = [&](qreal id, const QRectF& bounds) {
        MenuPictures::Draw(p, bounds, {id}, [&](QPainter& q) { drawn++; q.fillRect(QRectF(0, 0, 4, 4), Qt::white); }, MenuPictures::Keep::AtOnce);
    };
    const QRectF small(0, 0, 8, 8);
    draw(1, small);
    draw(1, small);
    check(drawn == 1 && MenuPictures::ThisThread().made == 1 && MenuPictures::ThisThread().direct == 0, "at once: kept at first sight");
    img.fill(Qt::black);
    p.setOpacity(0.5);
    draw(1, small);
    check(drawn == 1 && std::abs(img.pixelColor(1, 1).red() - 128) <= 1, "at once: a fade is the kept picture, see-through");
    p.setOpacity(1);
    // one piece changes at every paint (a tenth of MaxBytes each time), one stays as it is
    const qreal side = std::floor(std::sqrt(MenuPictures::MaxBytes / 4.0 / 10));
    for (int i = 0; i < 100; i++) { draw(1, small); draw(100 + i, QRectF(0, 0, side, side)); }
    const MenuPictures::Counts c = MenuPictures::ThisThread();
    check(c.bytes <= MenuPictures::MaxBytes && c.kept <= 11, "at once: what changes at every paint stays under MaxBytes");
    check(c.made == 101, "... and never pushes out what is drawn beside it");
}

double g_now = 0;
double TestClock() { return g_now; }

void testExpire()
{
    MenuPictures::ClearThisThread();
    MenuPictures::SetClock(TestClock);
    g_now = 10;
    Window(1, true);
    Window(1, true);
    g_now = 10 + MenuPictures::UnusedFor * 0.9;
    MenuPictures::Expire();
    check(MenuPictures::ThisThread().kept == 1, "drawn lately: kept");
    Window(1, true);   // drawn again: its time starts again
    g_now += MenuPictures::UnusedFor * 0.9;
    MenuPictures::Expire();
    check(MenuPictures::ThisThread().kept == 1, "drawn again: kept again");
    g_now += MenuPictures::UnusedFor * 1.1;
    MenuPictures::Expire();
    check(MenuPictures::ThisThread().kept == 0 && MenuPictures::ThisThread().bytes == 0, "not drawn for UnusedFor: dropped, its bytes too");
    MenuPictures::SetClock(nullptr);
}

void testCheckMode()
{
    MenuPictures::ClearThisThread();
    MenuPictures::SetCheck(true);
    QImage img(240, 160, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    QColor colour(70, 120, 200);
    const auto draw = [&] { MenuPictures::Draw(p, Bounds, {7}, [&](QPainter& q) { Scene(q, Tile, colour); }); };
    draw();
    draw();
    draw();
    check(MenuPictures::ThisThread().stale == 0, "check mode: a complete key, no stale copy");
    colour = QColor(200, 60, 60);   // the drawing reads something its key doesn't have
    draw();
    check(MenuPictures::ThisThread().stale == 1, "check mode: a key missing what the drawing read is caught");
    MenuPictures::SetCheck(false);
}
}  // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);   // (QPainter on a QImage: no window)
    testLooksTheSame();
    testCounts();
    testFallbacks();
    testLimits();
    testAtOnce();
    testExpire();
    testCheckMode();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
