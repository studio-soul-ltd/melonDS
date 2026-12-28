/*
    Duotone: a place of the game's, drawn off-screen behind a page (GPL-3.0, same as melonDS): PlacePicture.h.
*/
#include "PlacePicture.h"

#include <algorithm>
#include <cmath>

#include <QCoreApplication>
#include <QElapsedTimer>

#include "DuoStrings.h"
#include "OffscreenView.h"
#include "Platform.h"
#include "duo_engine.h"

namespace
{
using melonDS::Platform::Log;
using melonDS::Platform::LogLevel;

// A computer draws it up to this much finer than the window and brings it down on the graphics chip (no jagged
// edges), as far as that stays within MostPixels and a picture takes no longer than SlowMs
#ifdef __ANDROID__
const double Finer = 1.0;
#else
const double Finer = 2.0;
#endif
const double FinerAtLeast = 1.25;   // less than this only smears it
const double MostPixels = 8.4e6, SlowMs = 12;
const int SlowPictures = 20;        // so many slow ones in a row: at the window's own size from then on

class PlaceGlView : public OffscreenView
{
public:
    explicit PlaceGlView(std::shared_ptr<PlacePicture::Link> link) : OffscreenView("Place"), link(std::move(link)) {}
    ~PlaceGlView() override { releaseQuietly(); }

private:
    void tick() override;
    bool holds() const override { return place != nullptr; }
    void freeGpu() override { duo_place_gl_free(place); }
    void loseGpu() override { duo_place_gl_lost(place); }
    void freeHandles() override { duo_place_free(place); place = nullptr; }
    void load();
    void fail(const QString& why);
    void publish();
    QSize finer(QSize size);

    std::shared_ptr<PlacePicture::Link> link;
    DuoPlace* place = nullptr;
    PlacePicture::Answer answer;
    PlacePicture::Ask drawn;     // what the picture shows
    int slow = 0;
};

void PlaceGlView::publish()
{
    QMutexLocker g(&link->lock);
    link->answer = answer;
}

void PlaceGlView::fail(const QString& why)
{
    Log(LogLevel::Error, "Place: %s\n", why.toUtf8().constData());
    answer.status = PlacePicture::Status::Failed;
    answer.error = why;
    answer.image = QImage();   // (the page has its drawn ground)
    publish();
}

void PlaceGlView::load()
{
    const PlacePicture::Where& w = link->where;
    const DuoPlaceAsk ask{w.zone, w.season, w.light.isEmpty() ? nullptr : w.light.constData(), w.flags.data(), int(w.flags.size())};
    place = duo_place_load(link->rom, &ask, link->shaderDir.toUtf8().constData());
}

QSize PlaceGlView::finer(QSize size)
{
    if (slow >= SlowPictures) return size;
    slow = answer.drawMs > SlowMs ? slow + 1 : 0;
    const double by = std::min(std::sqrt(MostPixels / (double(size.width()) * size.height())), Finer);
    return by < FinerAtLeast ? size : QSize(int(size.width() * by), int(size.height() * by));
}

void PlaceGlView::tick()
{
    PlacePicture::Ask ask;
    {
        QMutexLocker g(&link->lock);
        ask = link->ask;
    }
    if (ask.stop || answer.status == PlacePicture::Status::Failed) { finish(); return; }
    if (!place) load();
    if (!place) { fail(DuoLastError()); return; }
    if (const int status = duo_place_status(place); status <= 0)
    {
        if (status < 0) fail("loading: " + QString::fromUtf8(DuoTake(duo_place_error(place))));
        return;
    }
    if (ask.pixels.isEmpty()) return;
    if (gpuReady && answer.pictures && ask.pixels == drawn.pixels && ask.camera == drawn.camera && ask.seconds == drawn.seconds) return;

    bool noGl = false;
    if (!contextReady(answer.gl, noGl))
    {
        if (noGl) fail("no OpenGL context");
        return;
    }
    if (!gpuReady)
    {
        if (duo_place_gl_init(place, OffscreenGl::Loader, gl.context()) != 0)
        {
            gl.done();
            fail("the upload: " + DuoLastError());
            return;
        }
        gpuReady = true;
        Log(LogLevel::Info, "Place: OpenGL %s, ready\n", answer.gl.toUtf8().constData());
    }
    const QSize shown = drawSize(ask.pixels, 0, answer.drawMs), size = finer(shown);
    const DuoPlaceCamera camera{{ask.camera.eye[0], ask.camera.eye[1], ask.camera.eye[2]}, {ask.camera.look[0], ask.camera.look[1], ask.camera.look[2]}, ask.camera.fov};
    QElapsedTimer clock;
    clock.start();
    gl.bind(size);
    const bool ok = duo_place_draw(place, &camera, ask.seconds, size.width(), size.height()) == 0;
    const QImage image = gl.readBack(shown);
    gl.done();
    if (!ok || image.isNull()) { fail("drawing: " + DuoLastError()); return; }
    answer.drawMs = double(clock.nsecsElapsed()) / 1.0e6;
    answer.image = image;
    answer.drawn = size;
    answer.pictures++;
    answer.status = PlacePicture::Status::Ready;
    drawn = ask;
    publish();
}
}

namespace PlacePicture
{
Link::~Link() { duo_rom_lease_drop(rom); }   // (the place keeps its own share while it builds)

const char* Name(Status s) { return s == Status::Ready ? "ready" : s == Status::Failed ? "failed" : "loading"; }

void Start(const std::shared_ptr<Link>& link)
{
    // (made on the GUI thread: a context belongs to the thread that made it)
    QMetaObject::invokeMethod(qApp, [link]() { new PlaceGlView(link); }, Qt::QueuedConnection);
}
}
