/*
    Duotone: a paint kept as steps and played later, the unit tests (PaintRecord.h; Duotone
    docs/EMULATOR_UI.md "Painting off the lock", card oufl5ya0):
      - played back, a record gives the same pixels as painting directly, for every kind of step
        the App screens use: antialiased paths and glows (wide round strokes), gradients, rounded
        rects, ellipses, polygons and polylines, int and float rects and lines, points, images and
        pixmaps (scaled, a source rect, smooth), tiled pixmaps, text (laid out in a rect, wrapped,
        elided, bold, accents and symbols, an underline), opacity, composition modes (Clear, Plus),
        clips (rect, path, intersected, saved and restored, switched off and on), absolute and
        turned transforms, a layer sized from p.device() (BattlePanel's buttons);
      - on a target already moved and scaled (Screen.cpp: a part of the window at an odd offset, a
        window at scale 2.625) and at device pixel ratios 1, 2 and 2.625;
      - the target's state is as it was after a replay; a record played twice draws the same;
      - the record's painter stands in for the target's device (size, pixel ratio, dots per inch);
      - a value changed after it was recorded (an image painted on, a path added to) doesn't change
        the record (copy on write: why playing without the shell's lock is safe);
      - a second record reuses the first's room (clear() keeps the vectors' capacity);
      - the shell's way across two threads (AppShell::paint): an "emulator" thread changes an
        image, a path and words under a ShellMutex while a "GUI" thread records under it and plays
        the record without it: every picture shows the state as it was recorded, and the meter
        counts the emulator's waits while the GUI holds the lock. Built with -fsanitize=thread
        (duotone-paintrecord-tests-tsan; Duotone: make emulator-paintrecord-test runs both) it also
        shows no data race in our code.

        cmake --build <build> --target duotone-paintrecord-tests && <build>/duotone-paintrecord-tests
        (duotone-paintrecord-tests-tsan: the same under ThreadSanitizer)
        (Duotone: make emulator-paintrecord-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <functional>

#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRadialGradient>
#include <QTransform>

#include <atomic>
#include <thread>

#include "PaintRecord.h"
#include "ShellLock.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (!ok) { g_failed++; printf("FAILED: %s\n", what); }
}

using Scene = std::function<void(QPainter&)>;

// the target: a picture of `size` logical pixels at pixel ratio `dpr`, a game-like background,
// the painter moved by `shift` and scaled by `scale` first (Screen.cpp's part repaints)
struct Target
{
    QSize size{160, 100};
    qreal dpr = 1, scale = 1;
    QPointF shift;
};

QImage Background(const Target& t)
{
    QImage img(QSize(int(std::ceil(t.size.width() * t.dpr)), int(std::ceil(t.size.height() * t.dpr))), QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(t.dpr);
    img.fill(QColor(30, 40, 50, 128));
    return img;
}

void Setup(QPainter& p, const Target& t)
{
    p.translate(-t.shift);
    p.scale(t.scale, t.scale);
}

QImage Direct(const Target& t, const Scene& scene)
{
    QImage img = Background(t);
    QPainter p(&img);
    Setup(p, t);
    scene(p);
    return img;
}

QImage Replayed(const Target& t, const Scene& scene, PaintRecord& rec, int times = 1)
{
    QImage img = Background(t);
    QPainter p(&img);
    Setup(p, t);
    scene(rec.begin(p));
    rec.end();
    for (int i = 0; i < times; i++) rec.replay(p);
    return img;
}

// how many pixels differ, and the largest difference of one channel (-1: not the same size)
struct Diff { int pixels = 0, worst = 0; };
Diff Compare(const QImage& a, const QImage& b)
{
    if (a.size() != b.size()) return {-1, -1};
    Diff d;
    for (int y = 0; y < a.height(); y++)
    {
        const QRgb* ra = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const QRgb* rb = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); x++)
        {
            if (ra[x] == rb[x]) continue;
            d.pixels++;
            d.worst = std::max({d.worst, std::abs(qRed(ra[x]) - qRed(rb[x])), std::abs(qGreen(ra[x]) - qGreen(rb[x])),
                                std::abs(qBlue(ra[x]) - qBlue(rb[x])), std::abs(qAlpha(ra[x]) - qAlpha(rb[x]))});
        }
    }
    return d;
}

// --- the scenes: what the App screens draw ---

void Shapes(QPainter& p)
{
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath pill;
    pill.addRoundedRect(QRectF(12.3, 10.6, 70.2, 22.4), 11.2, 11.2);
    for (int i = 4; i >= 1; i--)   // a glow (BattleDraw.h WGlow)
    {
        p.setPen(QPen(QColor(255, 107, 107, 40), 9.0 * i / 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(pill);
    }
    QLinearGradient g(0, 10, 0, 33);
    g.setColorAt(0, QColor(90, 140, 255));
    g.setColorAt(1, QColor(20, 30, 90));
    p.fillPath(pill, g);
    p.setPen(QPen(QColor(220, 230, 255), 1.5));
    p.drawPath(pill);
    QRadialGradient rg(QPointF(120, 30), 25);
    rg.setColorAt(0, QColor(255, 255, 255, 200));
    rg.setColorAt(1, Qt::transparent);
    p.setBrush(rg);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QRectF(95.5, 5.25, 50, 50));
    p.setPen(QPen(Qt::yellow, 2));
    p.drawPolyline(QPolygonF({QPointF(10, 90), QPointF(30, 60), QPointF(50, 85), QPointF(70, 55)}));
    p.setBrush(QColor(0, 200, 120, 160));
    p.drawPolygon(QPolygonF({QPointF(80, 90), QPointF(100, 50), QPointF(120, 90), QPointF(95, 70)}), Qt::WindingFill);
    p.drawConvexPolygon(QPolygonF({QPointF(130, 60), QPointF(150, 70), QPointF(140, 95)}));
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(Qt::white, 1));
    p.drawRect(QRect(5, 40, 20, 10));
    p.drawLine(QLine(5, 55, 60, 58));
    p.drawLine(QLineF(5.5, 60.25, 60.75, 66.5));
    p.fillRect(QRectF(30.5, 40.25, 10.5, 9.75), QColor(255, 0, 255, 128));
    p.drawPoint(QPoint(70, 45));
    p.drawPoint(QPointF(72.5, 45.5));
    p.drawEllipse(QRect(60, 38, 12, 8));
}

void Words(QPainter& p)
{
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = p.font();
    f.setPixelSize(13);
    f.setBold(true);
    p.setFont(f);
    p.setPen(QColor(240, 240, 255));
    p.drawText(QRectF(4, 4, 150, 20), Qt::AlignCenter, "Thunderbolt");
    f.setBold(false);
    f.setPixelSize(10);
    p.setFont(f);
    p.setPen(QColor(200, 255, 200));
    p.drawText(QRectF(4, 24, 90, 50), Qt::AlignLeft | Qt::TextWordWrap, "Pokémon ♂ ♀ é: the foe's Flamethrower hit! Wrapped over lines.");
    p.drawText(QRectF(96, 24, 60, 14), Qt::AlignRight | Qt::AlignVCenter,
               p.fontMetrics().elidedText("A very long move name", Qt::ElideRight, 60));
    f.setUnderline(true);
    p.setFont(f);
    p.drawText(QPointF(96, 60), "Run");
    f.setUnderline(false);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 1.5);
    p.setFont(f);
    p.drawText(QPointF(96, 80), "PP 15/15");
}

void Pictures(QPainter& p)
{
    QImage sprite(24, 18, QImage::Format_ARGB32_Premultiplied);
    sprite.fill(Qt::transparent);
    {
        QPainter q(&sprite);
        q.setRenderHint(QPainter::Antialiasing);
        q.setBrush(QColor(250, 120, 40));
        q.setPen(Qt::NoPen);
        q.drawEllipse(QRectF(2, 2, 20, 14));
    }
    p.drawImage(QRectF(5, 5, 48, 36), sprite);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(60.5, 5.5, 30, 22), sprite, QRectF(4, 2, 16, 12));
    const QPixmap pm = QPixmap::fromImage(sprite);
    p.drawPixmap(QRectF(100, 5, 36, 27), pm, QRectF(0, 0, 24, 18));
    p.drawTiledPixmap(QRectF(5, 50, 80, 40), pm, QPointF(3, 5));
}

void States(QPainter& p)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRectF(0, 0, 160, 100), QColor(10, 10, 30, 200));
    p.save();
    p.setClipRect(QRectF(10.5, 10.5, 60, 40));
    p.fillRect(QRectF(0, 0, 100, 100), QColor(255, 80, 80, 200));
    p.save();
    QPainterPath round;
    round.addEllipse(QRectF(30, 20, 50, 50));
    p.setClipPath(round, Qt::IntersectClip);
    p.fillRect(QRectF(0, 0, 100, 100), QColor(80, 255, 80, 200));
    p.restore();
    p.fillRect(QRectF(50, 30, 20, 30), QColor(80, 80, 255, 200));   // the rect's clip again
    p.setClipping(false);
    p.fillRect(QRectF(75, 5, 10, 10), Qt::white);
    p.setClipping(true);
    p.fillRect(QRectF(5, 5, 30, 30), QColor(255, 255, 0, 120));
    p.restore();
    p.setOpacity(0.45);
    p.fillRect(QRectF(90, 10, 60, 30), QColor(0, 200, 255));
    p.setOpacity(1);
    p.save();
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.fillRect(QRectF(100, 20, 20, 10), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    p.fillRect(QRectF(120, 15, 20, 20), QColor(60, 60, 60, 60));
    p.restore();
    p.save();
    p.translate(120, 70);
    p.rotate(23);
    p.fillRect(QRectF(-15, -8, 30, 16), QColor(255, 140, 0));
    p.restore();
    p.save();
    p.setWorldTransform(QTransform::fromTranslate(4, 80));   // absolute (BattlePanel's layer)
    p.fillRect(QRectF(0, 0, 14, 14), QColor(140, 0, 255));
    p.restore();
    QBrush pattern(QColor(255, 255, 255, 90), Qt::Dense4Pattern);
    p.setBrushOrigin(QPointF(3, 1));
    p.fillRect(QRectF(40, 75, 40, 20), pattern);
}

// BattlePanel's buttons through a layer: sized from p.device() and its pixel ratio, drawn at an
// absolute transform
void Layer(QPainter& p)
{
    const QRectF area(20, 15, 100, 60);
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const QRect dev = p.worldTransform().mapRect(area).toAlignedRect();
    QImage layer(QSize(int(std::ceil(dev.width() * dpr)), int(std::ceil(dev.height() * dpr))), QImage::Format_ARGB32_Premultiplied);
    layer.setDevicePixelRatio(dpr);
    layer.fill(Qt::transparent);
    {
        QPainter q(&layer);
        q.setRenderHints(p.renderHints() | QPainter::Antialiasing);
        q.setWorldTransform(p.worldTransform() * QTransform::fromTranslate(-dev.x(), -dev.y()));
        Shapes(q);
    }
    p.save();
    p.setWorldTransform(QTransform::fromTranslate(dev.x(), dev.y()));
    p.setOpacity(p.opacity() * 0.7);
    p.drawImage(QPointF(0, 0), layer);
    p.restore();
}

void Everything(QPainter& p)
{
    Shapes(p);
    Words(p);
    Pictures(p);
    States(p);
    Layer(p);
}

void testLooksTheSame()
{
    const struct { const char* name; Scene scene; } scenes[] = {
        {"shapes", Shapes}, {"words", Words}, {"pictures", Pictures}, {"states", States}, {"layer", Layer}, {"everything", Everything}};
    const Target targets[] = {
        {{160, 100}, 1, 1, {}},
        {{160, 100}, 2, 1, {}},
        {{160, 100}, 2.625, 1, {}},
        {{97, 63}, 1, 2.625, {37, 21}},     // a part of a window at scale 2.625, at an odd offset
        {{97, 63}, 2, 1.5, {13.5, 7.25}},
    };
    PaintRecord rec;
    for (const Target& t : targets)
        for (const auto& s : scenes)
        {
            const Diff d = Compare(Direct(t, s.scene), Replayed(t, s.scene, rec));
            char what[200];
            snprintf(what, sizeof what, "%s at ratio %.3f, scale %.3f, shift (%.2f, %.2f): replayed = direct (%d pixels differ, by up to %d)",
                     s.name, t.dpr, t.scale, t.shift.x(), t.shift.y(), d.pixels, d.worst);
            check(d.pixels == 0, what);
        }
}

void testStatePutBack()
{
    QImage img(64, 64, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    QPainter p(&img);
    p.translate(3, 4);
    p.setPen(QPen(Qt::red, 3));
    p.setOpacity(0.8);
    p.setClipRect(QRect(0, 0, 50, 50));
    const QTransform t = p.worldTransform();
    PaintRecord rec;
    States(rec.begin(p));
    rec.end();
    rec.replay(p);
    check(p.worldTransform() == t, "the target's transform is put back");
    check(p.pen() == QPen(Qt::red, 3), "the target's pen is put back");
    check(p.opacity() == 0.8, "the target's opacity is put back");
    check(p.hasClipping() && p.clipBoundingRect() == QRectF(0, 0, 50, 50), "the target's clip is put back");

    // played twice: the same as drawing twice from the same state
    const Target tg;
    const auto twice = [](QPainter& q) { for (int i = 0; i < 2; i++) { q.save(); Everything(q); q.restore(); } };
    check(Compare(Direct(tg, twice), Replayed(tg, Everything, rec, 2)).pixels == 0, "a record played twice = drawing twice");
}

void testDevice()
{
    QImage img(200, 120, QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(2.625);
    QPainter p(&img);
    PaintRecord rec;
    QPainter& r = rec.begin(p);
    check(r.device() && r.device()->width() == p.device()->width(), "the record's device is as wide as the target's");
    check(r.device()->height() == p.device()->height(), "as high");
    check(std::abs(r.device()->devicePixelRatioF() - 2.625) < 1e-9, "the same pixel ratio (2.625)");
    check(r.device()->logicalDpiX() == p.device()->logicalDpiX() && r.device()->logicalDpiY() == p.device()->logicalDpiY(), "the same dots per inch");
    check(r.fontMetrics().horizontalAdvance("Thunderbolt") == p.fontMetrics().horizontalAdvance("Thunderbolt"), "text measures the same");
    rec.end();
}

void testCopyOnWrite()
{
    QImage sprite(16, 16, QImage::Format_ARGB32_Premultiplied);
    sprite.fill(Qt::green);
    QPainterPath path;
    path.addRect(QRectF(20, 2, 10, 10));
    const Target t{{40, 20}, 1, 1, {}};
    QImage before = Background(t);
    {
        QPainter p(&before);
        p.drawImage(QPointF(0, 0), sprite);
        p.fillPath(path, Qt::blue);
    }
    QImage img = Background(t);
    QPainter p(&img);
    PaintRecord rec;
    QPainter& r = rec.begin(p);
    r.drawImage(QPointF(0, 0), sprite);
    r.fillPath(path, Qt::blue);
    rec.end();
    // the screen changes its values after the record (as the emulator thread may, under the lock)
    sprite.fill(Qt::red);
    path.addRect(QRectF(30, 2, 8, 8));
    rec.replay(p);
    p.end();
    check(Compare(before, img).pixels == 0, "a value changed after the record leaves the record as it was");
}

void testRoomKept()
{
    QImage img(160, 100, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    PaintRecord rec;
    Everything(rec.begin(p));
    rec.end();
    const int steps = rec.steps();
    check(steps > 50, "a record of everything has its steps");
    Everything(rec.begin(p));
    rec.end();
    check(rec.steps() == steps, "the same paint again: the same steps (the last ones dropped)");
    rec.clear();
    check(rec.steps() == 0, "clear drops the steps");
}

// One state an emulator thread changes and a GUI thread paints (AppShell's screens, small)
struct Shared
{
    ShellMutex mutex;
    QImage sprite{8, 8, QImage::Format_ARGB32_Premultiplied};
    QPainterPath path;
    QString words;
    int tick = 0;
};

QColor TickColour(int tick) { return QColor((tick * 37) & 255, (tick * 91) & 255, 128); }

void testThreads()
{
    Shared s;
    s.sprite.fill(TickColour(0));
    s.path.addRect(QRectF(0, 0, 4, 4));
    s.words = "0";
    std::atomic<bool> stop{false};
    std::thread emu([&] {
        ShellMutex::MeterThisThread();
        for (int i = 1; !stop.load(); i++)
        {
            std::lock_guard<ShellMutex> lock(s.mutex);
            s.tick = i;
            s.sprite.fill(TickColour(i));   // (in place when nobody else holds it: copy on write otherwise)
            s.path = QPainterPath();
            s.path.addRect(QRectF(i % 20, 0, 4, 4));
            s.words = QString::number(i);
        }
    });
    PaintRecord rec;
    int wrong = 0, paints = 0;
    QImage img(90, 20, QImage::Format_ARGB32_Premultiplied);   // (the words at the left, the image clear of them)
    for (; paints < 400; paints++)
    {
        img.fill(Qt::black);
        QPainter p(&img);
        int tick = 0;
        {
            std::lock_guard<ShellMutex> lock(s.mutex);
            QPainter& r = rec.begin(p);
            tick = s.tick;
            r.drawImage(QPointF(80, 10), s.sprite);
            r.fillPath(s.path, Qt::white);
            r.setPen(Qt::white);
            r.drawText(QPointF(0, 18), s.words);
            rec.end();
            std::this_thread::yield();   // (a while under the lock, as a paint takes: the emulator waits)
        }
        rec.replay(p);   // (without the lock: the emulator changes everything meanwhile)
        rec.clear();
        p.end();
        if (img.pixelColor(83, 13) != TickColour(tick) || img.pixelColor(tick % 20 + 1, 1) != QColor(Qt::white)) wrong++;
    }
    stop = true;
    emu.join();
    char what[120];
    snprintf(what, sizeof what, "two threads: every picture shows the state it recorded (%d of %d wrong)", wrong, paints);
    check(wrong == 0, what);
    check(s.mutex.meteredWaits().count > 0, "two threads: the emulator's waits for the lock are counted");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    testLooksTheSame();
    testStatePutBack();
    testDevice();
    testCopyOnWrite();
    testRoomKept();
    testThreads();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
