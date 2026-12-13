/*
    Duotone: the Pocket Dimension's island, drawn off-screen (GPL-3.0, same as melonDS):
    IslandView.h.
*/
#include "IslandView.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include "OffscreenGl.h"
#include "Platform.h"
#include "Sharpness.h"
#include "duo_engine.h"

namespace
{
using melonDS::Platform::Log;
using melonDS::Platform::LogLevel;

// the library's string (freed here); empty for NULL
QByteArray Take(char* s)
{
    if (!s) return QByteArray();
    QByteArray b(s);
    duo_string_free(s);
    return b;
}

QString LastError()
{
    const char* e = duo_last_error();
    return e ? QString::fromUtf8(e) : QString("unknown");
}

// Where the camera was (duo_island_state's "camera"), to put it back on an island built again
struct Look
{
    float x = 0, z = 0, zoom = 0;
};

// The island's renderer on the GUI thread: its own context (OffscreenGl), a 16 ms timer. Lives
// until the page asks it to stop (or it fails); the app quitting frees it too (release()).
class IslandGlView : public QObject
{
public:
    explicit IslandGlView(std::shared_ptr<PocketIsland::Link> link);
    ~IslandGlView() override;

private:
    void tick();
    void release();
    void fail(const QString& why);
    void publish();
    // the island built from a new layout: loading, then in place of the old one (its camera kept)
    void loadNext(const PocketIsland::Ask& ask);
    bool takeNext();
    // the picture's size: the page's pixels at the sharpness (Sharpness.h, as the opening's)
    QSize drawSize(QSize pixels);
    void readState(float t, QSize size);

    std::shared_ptr<PocketIsland::Link> link;
    PocketIsland::Answer answer;
    DuoIsland* island = nullptr;    // the one drawn
    DuoIsland* next = nullptr;      // one loading from a newer layout
    int nextNumber = 0;
    std::optional<Look> look;       // the camera to put on the island just taken
    OffscreenGl gl;
    bool glReady = false;           // the drawn island's GPU side is uploaded
    QTimer ticker;
    QElapsedTimer clock, frameClock;
    Sharpness sharp;
    bool scaleChosen = false;
    QString lastDrawError;
};

IslandGlView::IslandGlView(std::shared_ptr<PocketIsland::Link> l) : link(std::move(l))
{
    clock.start();
    connect(&ticker, &QTimer::timeout, this, [this]() { tick(); });
    // (the app quitting: the destructor would never run, the library's loading thread may still read the cart)
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { release(); });
    ticker.start(16);
}

IslandGlView::~IslandGlView()
{
    try
    {
        release();
    }
    catch (...)   // (a destructor must not throw: only the log's strings could; nothing is left to undo)
    {
        std::fputs("Island: an exception while freeing the island\n", stderr);
    }
}

void IslandGlView::release()
{
    ticker.stop();
    if (!island && !next) return;
    if (glReady && gl.current())
    {
        duo_island_gl_free(island);
        gl.done();
    }
    else if (glReady) duo_island_gl_lost(island);   // (a lost context: no GL call)
    glReady = false;
    gl.drop();
    // (each free waits for its loading thread: at most the stage it is in)
    duo_island_free(next);
    duo_island_free(island);
    next = island = nullptr;
    Log(LogLevel::Info, "Island: freed\n");
    answer.gone = true;
    publish();
}

void IslandGlView::publish()
{
    QMutexLocker g(&link->lock);
    link->answer = answer;
}

void IslandGlView::fail(const QString& why)
{
    Log(LogLevel::Error, "Island: %s\n", why.toUtf8().constData());
    answer.status = PocketIsland::Status::Failed;
    answer.error = why;
    publish();
}

void IslandGlView::loadNext(const PocketIsland::Ask& ask)
{
    duo_island_free(next);   // (a newer layout came before it finished: that one is out of date)
    next = duo_island_load(link->rom, link->romLen, ask.layout.constData(), nullptr, link->shaderDir.toUtf8().constData());
    nextNumber = ask.layoutNumber;
    if (!next) Log(LogLevel::Error, "Island: layout %d refused: %s\n", nextNumber, LastError().toUtf8().constData());
    else Log(LogLevel::Info, "Island: building layout %d\n", nextNumber);
}

// The island loading from a newer layout, once it has loaded, in place of the one drawn (the GL
// context current: the old one's GPU side is freed). False while there is nothing to draw yet.
bool IslandGlView::takeNext()
{
    if (next)
    {
        const int status = duo_island_status(next);
        if (status == 0)
        {
            if (!island) answer.progress = duo_island_progress(next);
        }
        else if (status < 0)
        {
            const QString why = QString::fromUtf8(Take(duo_island_error(next)));
            duo_island_free(next);
            next = nullptr;
            if (!island) { fail("loading: " + why); return false; }
            Log(LogLevel::Error, "Island: layout %d didn't build (the last one stays): %s\n", nextNumber, why.toUtf8().constData());
        }
        else
        {
            Log(LogLevel::Info, "Island: layout %d built: %s\n", nextNumber, Take(duo_island_info(next)).constData());
            if (island)
            {
                if (glReady) duo_island_gl_free(island);
                duo_island_free(island);
            }
            island = next;
            next = nullptr;
            glReady = false;
            answer.layoutNumber = nextNumber;
            answer.status = PocketIsland::Status::Ready;
            answer.progress = 100;
        }
    }
    return island != nullptr;
}

QSize IslandGlView::drawSize(QSize pixels)
{
    const double px = double(pixels.width()) * pixels.height();
    if (!scaleChosen)
    {
        scaleChosen = true;
#ifdef __ANDROID__
        sharp.begin(px, 0, true);
#else
        sharp.begin(px, 0, false);
#endif
    }
    else if (frameClock.isValid() && sharp.slow(double(frameClock.restart())) && sharp.canLower(px))
    {
        sharp.lower();
        Log(LogLevel::Info, "Island: %.1f ms a frame, drawn at %.0f%% now\n", sharp.frameAvg, sharp.scale * 100.0);
    }
    if (!frameClock.isValid()) frameClock.start();
    return {std::max(64, int(std::lround(pixels.width() * sharp.scale))), std::max(36, int(std::lround(pixels.height() * sharp.scale)))};
}

void IslandGlView::tick()
{
    PocketIsland::Ask ask;
    {
        QMutexLocker g(&link->lock);
        ask = link->ask;
        link->ask.pan = QPointF();
        link->ask.zooms.clear();
        link->ask.whole = false;
        link->ask.pick = false;
    }
    if (ask.stop || answer.status == PocketIsland::Status::Failed)
    {
        release();
        deleteLater();
        return;
    }
    if (!ask.layout.isEmpty() && ask.layoutNumber != answer.layoutNumber && ask.layoutNumber != nextNumber) loadNext(ask);
    if (ask.pixels.isEmpty() || (!island && !next)) { publish(); return; }   // nothing painted yet, or nothing to draw
    if (!gl.made() && !gl.make(this, answer.gl))
    {
        fail("no OpenGL context for the island");
        return;
    }
    // a lost context (Android drops it with its surface; a Windows driver reset): forget the GPU
    // side, make a new one next tick
    if (!gl.current())
    {
        Log(LogLevel::Warn, "Island: the context was lost; making a new one\n");
        if (glReady) duo_island_gl_lost(island);
        glReady = false;
        gl.drop();
        return;
    }
    const bool had = island != nullptr;
    const QSize want = drawSize(ask.pixels);
    if (had && next && duo_island_status(next) > 0)
    {
        // the camera as it is, for the island about to replace this one
        const QJsonObject cam = QJsonDocument::fromJson(Take(duo_island_state(island, 0, want.width(), want.height()))).object()["camera"].toObject();
        const QJsonArray at = cam["target"].toArray();
        if (at.size() == 2) look = Look{float(at[0].toDouble()), float(at[1].toDouble()), float(cam["zoom"].toDouble())};
    }
    if (!takeNext()) { gl.done(); publish(); return; }
    if (!glReady)
    {
        if (duo_island_gl_init(island, OffscreenGl::Loader, gl.context()) != 0)
        {
            gl.done();
            fail("the island's upload: " + LastError());
            return;
        }
        glReady = true;
        Log(LogLevel::Info, "Island: OpenGL %s, ready\n", answer.gl.toUtf8().constData());
    }

    // the camera: put back (a new island), then the gestures, in the picture's pixels
    const float s = sharp.scale;
    if (look) { duo_island_look(island, want.width(), want.height(), look->x, look->z, look->zoom); look.reset(); }
    if (ask.whole) duo_island_whole(island, want.width(), want.height());
    if (!ask.pan.isNull()) duo_island_pan(island, want.width(), want.height(), float(ask.pan.x()) * s, float(ask.pan.y()) * s);
    for (const PocketIsland::Zoom& z : ask.zooms)
        duo_island_zoom(island, want.width(), want.height(), z.factor, float(z.at.x()) * s, float(z.at.y()) * s);

    const float t = float(clock.elapsed()) / 1000.f;
    if (ask.pick)
    {
        const QJsonObject p = QJsonDocument::fromJson(Take(duo_island_pick(island, t, want.width(), want.height(), float(ask.pickAt.x()) * s,
                                                                           float(ask.pickAt.y()) * s))).object();
        answer.picked = p["member"].isDouble() ? qint64(p["member"].toDouble()) : -1;
        answer.pickNumber++;
    }

    QElapsedTimer draw;
    draw.start();
    gl.bind(want);
    if (duo_island_draw(island, t, want.width(), want.height()) != 0)
    {
        const QString e = LastError();
        if (e != lastDrawError) Log(LogLevel::Warn, "Island: draw: %s\n", e.toUtf8().constData());
        lastDrawError = e;
    }
    answer.image = gl.readBack();
    gl.done();
    const double ms = draw.nsecsElapsed() / 1.0e6;
    answer.drawMs = answer.frames ? answer.drawMs + (ms - answer.drawMs) * 0.1 : ms;
    answer.frames++;
    readState(t, want);
    publish();
}

// The Pokemon on the picture and the camera (duo_engine.h's state JSON), in the page's pixels
void IslandGlView::readState(float t, QSize size)
{
    const QJsonObject o = QJsonDocument::fromJson(Take(duo_island_state(island, t, size.width(), size.height()))).object();
    const QJsonObject cam = o["camera"].toObject();
    answer.zoom = float(cam["zoom"].toDouble());
    answer.zoomMin = float(cam["zoom_min"].toDouble());
    answer.zoomMax = float(cam["zoom_max"].toDouble());
    const double s = sharp.scale;
    answer.members.clear();
    const QJsonArray onScreen = o["members"].toArray();
    for (const auto& v : onScreen)
    {
        const QJsonObject m = v.toObject();
        const QJsonArray r = m["rect"].toArray();
        if (r.size() != 4) continue;
        answer.members.push_back({quint32(m["id"].toDouble()), QRectF(r[0].toDouble() / s, r[1].toDouble() / s, r[2].toDouble() / s, r[3].toDouble() / s)});
    }
}
}

namespace PocketIsland
{
const char* Name(Status s)
{
    return s == Status::Ready ? "ready" : s == Status::Failed ? "failed" : "loading";
}

void Start(const std::shared_ptr<Link>& link)
{
    // made on the GUI thread (a context belongs to the thread that made it)
    QMetaObject::invokeMethod(qApp, [link]() { new IslandGlView(link); }, Qt::QueuedConnection);
}
}
