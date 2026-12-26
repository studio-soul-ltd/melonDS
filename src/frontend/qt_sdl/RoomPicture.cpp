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
#ifdef __ANDROID__
const double MostPixels = 4.2e6;
#else
const double MostPixels = 8.4e6;
#endif

QSize SizeAtRest(QSize pixels)
{
    const double finer = std::clamp(std::sqrt(MostPixels / (double(pixels.width()) * pixels.height())), 1.0, FinerAtRest);
    return QSize(int(pixels.width() * finer), int(pixels.height() * finer));
}

class RoomGlView : public OffscreenView
{
public:
    explicit RoomGlView(std::shared_ptr<RoomPicture::Link> link) : OffscreenView("Dressing room"), link(std::move(link)) {}
    ~RoomGlView() override { releaseQuietly(); }

private:
    void tick() override;
    bool holds() const override { return room != nullptr; }
    void freeGpu() override { duo_room_gl_free(room); }
    void loseGpu() override { duo_room_gl_lost(room); }
    void freeHandles() override { duo_room_free(room); room = nullptr; }
    void fail(const QString& why);
    void publish();
    bool draw(const RoomPicture::Ask& ask, QSize size, bool atRest);

    std::shared_ptr<RoomPicture::Link> link;
    RoomPicture::Answer answer;
    RoomPicture::Ask drawn;      // what the picture shows
    bool rested = false;         // ... drawn at its finest
    DuoRoom* room = nullptr;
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
    publish();
}

bool RoomGlView::draw(const RoomPicture::Ask& ask, QSize size, bool atRest)
{
    const DuoRoomCamera camera{ask.turned, float(ask.feet.x()), float(ask.feet.y()), ask.zoom};
    DuoRoomView where;
    QElapsedTimer clock;
    clock.start();
    gl.bind(size);
    const bool ok = duo_room_view(room, &camera, size.width(), size.height(), &where) == 0
                 && duo_room_draw(room, &camera, size.width(), size.height()) == 0;
    QImage image = gl.readBack();
    if (!ok) return false;
    answer.drawMs = double(clock.nsecsElapsed()) / 1.0e6;
    if (atRest && size != ask.pixels) image = image.scaled(ask.pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    answer.image = image;
    answer.feet = QPointF(where.feet[0] / size.width(), where.feet[1] / size.height());
    answer.glass.clear();
    for (int i = 0; i < 4; i++) answer.glass << QPointF(where.glass[2 * i] / size.width(), where.glass[2 * i + 1] / size.height());
    answer.mirroredFeet = QPointF(where.mirrored_feet[0] / size.width(), where.mirrored_feet[1] / size.height());
    answer.mirroredSize = where.mirrored_unit / where.unit;
    answer.turned = ask.turned;
    answer.pictures++;
    drawn = ask;
    rested = atRest;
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
    if (!room && answer.status == RoomPicture::Status::Loading)
    {
        room = duo_room_load(link->rom, link->shaderDir.toUtf8().constData());
        if (!room) { fail(DuoLastError()); return; }
    }
    if (const int status = duo_room_status(room); status <= 0)
    {
        if (status < 0) fail("loading: " + QString::fromUtf8(DuoTake(duo_room_error(room))));
        return;
    }
    if (ask.pixels.isEmpty()) return;
    // a new view: at the sharpness kept for moving, at once; the same one still: once more, at its finest
    const bool moved = answer.pictures == 0 || !ask.sameView(drawn);
    if (!moved && rested && gpuReady) return;

    bool noGl = false;
    if (!contextReady(answer.gl, noGl))
    {
        if (noGl) fail("no OpenGL context");
        return;
    }
    if (!gpuReady)
    {
        if (duo_room_gl_init(room, OffscreenGl::Loader, gl.context()) != 0)
        {
            gl.done();
            fail("the upload: " + DuoLastError());
            return;
        }
        gpuReady = true;
        Log(LogLevel::Info, "Dressing room: OpenGL %s, ready\n", answer.gl.toUtf8().constData());
    }
    const bool atRest = !moved;
    const bool ok = draw(ask, atRest ? SizeAtRest(ask.pixels) : drawSize(ask.pixels, 0), atRest);
    gl.done();
    if (!ok) { fail("drawing: " + DuoLastError()); return; }
    answer.status = RoomPicture::Status::Ready;
    publish();
}
}

namespace RoomPicture
{
Link::~Link() { duo_rom_lease_drop(rom); }   // (any thread: the room keeps its own share while it builds)

const char* Name(Status s) { return s == Status::Ready ? "ready" : s == Status::Failed ? "failed" : "loading"; }

void Start(const std::shared_ptr<Link>& link)
{
    // (made on the GUI thread: a context belongs to the thread that made it)
    QMetaObject::invokeMethod(qApp, [link]() { new RoomGlView(link); }, Qt::QueuedConnection);
}
}
