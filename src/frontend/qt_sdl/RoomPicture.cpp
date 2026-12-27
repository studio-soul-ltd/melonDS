/*
    Duotone: the dressing room's picture, drawn off-screen (GPL-3.0, same as melonDS): RoomPicture.h.
*/
#include "RoomPicture.h"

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

// The picture at rest is drawn up to this much finer than the window, then brought down smoothly (no
// jagged edges), as far as that stays within the most pixels a picture may have.
const double FinerAtRest = 2.0;
const double FinerAtLeast = 1.25;   // less than this only smears it: then at the window's own size
#ifdef __ANDROID__
const double MostPixels = 4.2e6;
#else
const double MostPixels = 8.4e6;
#endif

QSize SizeAtRest(QSize pixels)
{
    const double finer = std::min(std::sqrt(MostPixels / (double(pixels.width()) * pixels.height())), FinerAtRest);
    if (finer < FinerAtLeast) return pixels;
    return QSize(int(pixels.width() * finer), int(pixels.height() * finer));
}

class RoomGlView : public OffscreenView
{
public:
    explicit RoomGlView(std::shared_ptr<RoomPicture::Link> link) : OffscreenView("Dressing room"), link(std::move(link)), built(*this->link->built) {}
    ~RoomGlView() override { releaseQuietly(); }

private:
    void tick() override;
    bool holds() const override { return built.user == this; }
    void freeGpu() override { duo_room_gl_free(built.room); }
    void loseGpu() override { duo_room_gl_lost(built.room); }
    void freeHandles() override { built.user = nullptr; }   // (the room itself is the page's to keep)
    void fail(const QString& why);
    void publish();
    bool draw(const RoomPicture::Ask& ask, QSize size);

    std::shared_ptr<RoomPicture::Link> link;
    RoomPicture::Built& built;   // the link's
    RoomPicture::Answer answer;
    RoomPicture::Ask drawn;      // what the picture shows
    double movingMs = 0;         // what the last picture on the way took
};

void RoomGlView::publish()
{
    QMutexLocker g(&link->lock);
    link->answer = answer;
}

void RoomGlView::fail(const QString& why)
{
    Log(LogLevel::Error, "Dressing room: %s\n", why.toUtf8().constData());
    answer.status = RoomPicture::Status::Failed;
    answer.error = why;
    answer.image = QImage();   // (no picture of a moment that has passed: the page has its plain floor)
    publish();
}

bool RoomGlView::draw(const RoomPicture::Ask& ask, QSize size)
{
    const DuoRoomCamera camera{ask.turned, float(ask.feet.x()), float(ask.feet.y()), ask.zoom};
    DuoRoomView where;
    QElapsedTimer clock;
    clock.start();
    gl.bind(size);
    const bool ok = duo_room_view(built.room, &camera, size.width(), size.height(), &where) == 0
                 && duo_room_draw(built.room, &camera, size.width(), size.height()) == 0;
    QImage image = gl.readBack();
    if (!ok) return false;
    answer.drawMs = double(clock.nsecsElapsed()) / 1.0e6;
    if (!ask.moving && size != ask.pixels) image = image.scaled(ask.pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    answer.image = image;
    answer.feet = QPointF(where.feet[0] / size.width(), where.feet[1] / size.height());
    answer.glass.clear();
    for (int i = 0; i < 4; i++) answer.glass << QPointF(where.glass[2 * i] / size.width(), where.glass[2 * i + 1] / size.height());
    answer.mirroredFeet = QPointF(where.mirrored_feet[0] / size.width(), where.mirrored_feet[1] / size.height());
    answer.mirroredSize = where.mirrored_unit / where.unit;
    answer.turned = ask.turned;
    answer.drawn = size;
    answer.pictures++;
    if (ask.moving) movingMs = answer.drawMs;
    else answer.finest++;
    drawn = ask;
    return true;
}

void RoomGlView::tick()
{
    RoomPicture::Ask ask;
    {
        QMutexLocker g(&link->lock);
        ask = link->ask;
    }
    if (ask.stop || answer.status == RoomPicture::Status::Failed) { finish(); return; }
    if (built.user && built.user != this) return;   // (the visit before is just letting go of it)
    built.user = this;
    if (!built.room) built.room = duo_room_load(built.rom, link->shaderDir.toUtf8().constData());
    if (!built.room) { fail(DuoLastError()); return; }
    if (const int status = duo_room_status(built.room); status <= 0)
    {
        if (status < 0) fail("loading: " + QString::fromUtf8(DuoTake(duo_room_error(built.room))));
        return;
    }
    if (ask.pixels.isEmpty()) return;
    // (the last picture on the way is drawn again when it ends there: finer)
    if (gpuReady && answer.pictures && ask.sameView(drawn) && ask.moving == drawn.moving) return;

    bool noGl = false;
    if (!contextReady(answer.gl, noGl))
    {
        if (noGl) fail("no OpenGL context");
        return;
    }
    if (!gpuReady)
    {
        if (duo_room_gl_init(built.room, OffscreenGl::Loader, gl.context()) != 0)
        {
            gl.done();
            fail("the upload: " + DuoLastError());
            return;
        }
        gpuReady = true;
        Log(LogLevel::Info, "Dressing room: OpenGL %s, ready\n", answer.gl.toUtf8().constData());
    }
    const bool ok = draw(ask, ask.moving ? drawSize(ask.pixels, 0, movingMs) : SizeAtRest(ask.pixels));
    gl.done();
    if (!ok) { fail("drawing: " + DuoLastError()); return; }
    answer.status = RoomPicture::Status::Ready;
    publish();
}
}

namespace RoomPicture
{
Built::~Built()
{
    duo_room_free(room);
    duo_rom_lease_drop(rom);   // (the room keeps its own share while it builds)
}

const char* Name(Status s) { return s == Status::Ready ? "ready" : s == Status::Failed ? "failed" : "loading"; }

void Start(const std::shared_ptr<Link>& link)
{
    // (made on the GUI thread: a context belongs to the thread that made it)
    QMetaObject::invokeMethod(qApp, [link]() { new RoomGlView(link); }, Qt::QueuedConnection);
}
}
