/*
    Duotone: a place of the game's, drawn off-screen behind a page (GPL-3.0, same as melonDS): PlacePicture.h.
*/
#include "PlacePicture.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QOpenGLContext>
#include <QOpenGLFunctions>

#include "DuoStrings.h"
#include "LaterPicture.h"
#include "OffscreenView.h"
#include "PlaceSize.h"
#include "PlaceWorld.h"
#include "Platform.h"
#include "duo_engine.h"

namespace
{
using melonDS::Platform::Log;
using melonDS::Platform::LogLevel;

constexpr float Tile = 16;      // world units

class PlaceGlView : public OffscreenView
{
public:
    explicit PlaceGlView(std::shared_ptr<PlacePicture::Link> link) : OffscreenView("Place"), link(std::move(link)) {}
    ~PlaceGlView() override { releaseQuietly(); }

private:
    void tick() override;
    bool holds() const override { return place != nullptr; }
    void freeGpu() override { late.free(gl.context()); world.free(gl.context()); duo_place_gl_free(place); }
    void loseGpu() override { late.lose(); world.lose(); drawn = {}; duo_place_gl_lost(place); }
    void freeHandles() override { duo_place_free(place); place = nullptr; }
    void load();
    void fail(const QString& why);
    void publish();
    // the context current, all four
    bool takeLate(QSize wanted);
    void draw(const PlacePicture::Ask& ask);
    void addEffects(const PlacePicture::Ask& ask, QSize pixels);
    void show(const QImage& image);

    std::shared_ptr<PlacePicture::Link> link;
    DuoPlace* place = nullptr;
    PlacePicture::Answer answer;
    PlacePicture::Ask drawn;     // what the last picture drawn shows (it may still be on its way)
    std::optional<PlaceSize> size;   // from the first picture on
    LaterPicture late;
    PlaceWorld world;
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
    DuoPlaceMeeting meeting{};
    if (w.meeting) meeting = {w.meeting->x, w.meeting->z, w.meeting->facing, w.meeting->trainer, w.meeting->visitor, w.meeting->hour};
    const DuoPlaceAsk ask{w.zone, w.season, w.light.isEmpty() ? nullptr : w.light.constData(), w.flags.data(), int(w.flags.size()), w.meeting ? &meeting : nullptr};
    place = duo_place_load(link->rom, &ask, link->shaderDir.toUtf8().constData());
}

void PlaceGlView::show(const QImage& image)
{
    answer.image = image;
    answer.pictures++;
    answer.status = PlacePicture::Status::Ready;
    publish();
}

// The picture on its way, if it has come. False: it hasn't yet, and the one that is up stays
bool PlaceGlView::takeLate(QSize wanted)
{
    QElapsedTimer clock;
    clock.start();
    const LaterPicture::Next next = late.look(gl.context(), wanted);
    if (next == LaterPicture::Next::Keep) return false;
    const QImage image = next == LaterPicture::Next::Take ? late.take(gl.context()) : QImage();
    if (image.isNull())
    {
        drawn = {};   // (drawn once more, for the window as it is now)
        if (next != LaterPicture::Next::Drop) Log(LogLevel::Warn, "Place: a picture never came; the chip is waited for from now on\n");
        return true;
    }
    answer.readMs += double(clock.nsecsElapsed()) / 1.0e6;
    answer.drawMs = answer.callsMs + answer.readMs;
    answer.later++;
    show(image);
    return true;
}

// Over the picture just drawn. One that can't have them is shown without
void PlaceGlView::addEffects(const PlacePicture::Ask& ask, QSize pixels)
{
    if (!answer.effectsError.isEmpty()) return;
    DuoPlaceView seen;
    const PlaceWorld::Moment moment{ask.seconds, {ask.about[0] * Tile, ask.about[1] * Tile, ask.about[2] * Tile}};
    answer.effects = duo_place_view(place, &seen) == 0 && world.draw(gl.context(), *link->where.world, seen, moment, pixels);
    if (answer.effects) return;
    answer.effectsError = world.error().isEmpty() ? DuoLastError() : world.error();
    Log(LogLevel::Warn, "Place: no world effects: %s\n", qPrintable(answer.effectsError));
}

void PlaceGlView::draw(const PlacePicture::Ask& ask)
{
    // (a camera that rests while nothing has been shown yet: the size is found first, and nobody sees it change)
    if (!size) size.emplace(ask.finest);
    if (ask.rested && answer.pictures) size->fix();
    const bool judged = size->judging();
    const QSize pixels = size->of(ask.pixels);
    const DuoPlaceCamera camera{{ask.camera.eye[0], ask.camera.eye[1], ask.camera.eye[2]}, {ask.camera.look[0], ask.camera.look[1], ask.camera.look[2]}, ask.camera.fov};
    QElapsedTimer clock;
    clock.start();
    const auto now = [&clock] { return double(clock.nsecsElapsed()) / 1.0e6; };
    gl.bind(pixels);
    if (duo_place_draw(place, &camera, ask.seconds, pixels.width(), pixels.height()) != 0) { fail("drawing: " + DuoLastError()); return; }
    if (link->where.world) addEffects(ask, pixels);
    answer.callsMs = now();
    answer.drawn = pixels;
    answer.finer = size->finer(ask.pixels);
    drawn = ask;
    if (!judged && answer.pictures && late.possible(gl.context()))   // (the first one is waited for: no gap at the start)
    {
        gl.bringDown(ask.pixels);
        if (late.send(gl.context(), ask.pixels))
        {
            answer.readMs = now() - answer.callsMs;
            return;
        }
        gl.bind(pixels);
    }
    double finished = answer.callsMs;
    if (judged)
    {
        gl.context()->functions()->glFinish();   // (reading it back waits all the same: this only tells the two apart)
        finished = now();
        answer.chipMs = finished - answer.callsMs;
    }
    const QImage image = gl.readBack(ask.pixels);
    if (image.isNull()) { fail("reading the picture back"); return; }
    answer.drawMs = now();
    answer.readMs = answer.drawMs - finished;
    if (judged && size->took(ask.pixels, answer.drawMs))
        Log(LogLevel::Info, "Place: %.1f ms a picture (calls %.1f, chip %.1f, read %.1f) at %.2f times the window: less fine now\n",
            size->median, answer.callsMs, answer.chipMs, answer.readMs, answer.finer);
    answer.judgedMs = size->median;
    if (ask.rested && !answer.pictures && size->judging()) return;
    show(image);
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
    if (link->where.meeting && !answer.subject)
    {
        DuoPlaceSubject s{};
        if (duo_place_subject(place, &s) != 0) { fail("whom the player faces: " + DuoLastError()); return; }
        answer.subject = PlacePicture::Subject{s.x, s.z, s.floor, s.away, s.up, s.somebody != 0};
        publish();
    }
    if (ask.pixels.isEmpty()) return;
    // the last picture drawn is of this very moment (`drawn` is forgotten where that picture was lost)
    const auto same = [&] { return gpuReady && answer.pictures && ask.pixels == drawn.pixels && ask.camera == drawn.camera && ask.seconds == drawn.seconds; };
    if (!late.pending() && same()) return;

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
    if ((!late.pending() || takeLate(ask.pixels)) && !same()) draw(ask);
    gl.done();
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
