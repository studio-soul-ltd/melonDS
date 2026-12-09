/*
    Duotone: the opening's picture, drawn off-screen. OpeningView.h says what and why.

    Only this file includes Qt's OpenGL headers (they can't meet the emulator's glad, which the
    App screens' includes bring in: KyuremView.h says the same).
*/
#include "OpeningView.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QTimer>

#include "Platform.h"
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

const void* Loader(const char* name, void* user)
{
    return reinterpret_cast<const void*>(static_cast<QOpenGLContext*>(user)->getProcAddress(name));
}

// The opening's renderer on the GUI thread: its own context, an off-screen surface, a
// framebuffer object, a 16 ms timer. Lives until the screen asks it to stop (or it fails).
class OpeningView : public QObject
{
public:
    explicit OpeningView(std::shared_ptr<Opening::Link> link);
    ~OpeningView() override;

private:
    void tick();
    bool makeContext();          // the context + surface (false: no OpenGL here)
    void dropContext();          // forget it (the library's GPU side as lost: no GL call)
    void fail(const QString& why);
    void adapt(QSize pixels);    // the sharpness (renderScale), as Kyurem's
    void readState(float t, QSize size, bool playing);

    std::shared_ptr<Opening::Link> link;
    DuoOpening* opening = nullptr;
    QOpenGLContext* ctx = nullptr;
    QOffscreenSurface* surface = nullptr;
    QOpenGLFramebufferObject* fbo = nullptr;
    bool glReady = false, loaded = false;
    QTimer ticker;
    QElapsedTimer wall, frameClock;
    double lastGame = 0;        // the game's clock at the last tick
    float t = 0;                // the timeline's moment
    float skipTo = 0, endAt = -1;
    bool picked = false;
    // the sharpness (Kyurem's rule, KyuremView::adapt): a phone starts at about a million pixels
    // and steps down (to ~300,000) while frames stay slower than ~45 fps; never back up
    float renderScale = 1.f;
    bool scaleChosen = false, scaleFixed = false;
    double frameAvg = 16.7, drawAvg = 0;
    int framesSeen = 0, slowFrames = 0, frames = 0, drawErrors = 0;
    QString lastDrawError;
};

OpeningView::OpeningView(std::shared_ptr<Opening::Link> l) : link(std::move(l))
{
    QByteArray json, shaders;
    {
        QMutexLocker g(&link->lock);
        json = link->json;
        shaders = link->shaderDir.toUtf8();
    }
    opening = duo_opening_load(link->rom, link->romLen, json.constData(), shaders.constData(), nullptr);
    if (!opening)
        fail("the timeline: " + LastError());
    else
        Log(LogLevel::Info, "Opening: loading %s\n", link->name.toUtf8().constData());
    connect(&ticker, &QTimer::timeout, this, [this]() { tick(); });
    ticker.start(16);
}

OpeningView::~OpeningView()
{
    ticker.stop();
    if (ctx && glReady && ctx->makeCurrent(surface))
    {
        delete fbo;
        duo_opening_gl_free(opening);
        ctx->doneCurrent();
    }
    else if (opening)
        duo_opening_gl_lost(opening);   // (no context to free it in: its objects go with the context)
    fbo = nullptr;
    // N3 of the capi review: the free waits for a loading thread (at most the stage it is in)
    QElapsedTimer freeing;
    freeing.start();
    duo_opening_free(opening);
    Log(LogLevel::Info, "Opening: %s freed (%lld ms)\n", link->name.toUtf8().constData(), (long long)freeing.elapsed());
    QMutexLocker g(&link->lock);
    link->gone = true;
}

void OpeningView::fail(const QString& why)
{
    Log(LogLevel::Error, "Opening: %s: %s\n", link->name.toUtf8().constData(), why.toUtf8().constData());
    QMutexLocker g(&link->lock);
    link->status = -1;
    link->error = why;
}

bool OpeningView::makeContext()
{
    QSurfaceFormat f = QSurfaceFormat::defaultFormat();
    f.setDepthBufferSize(24);
#if defined(__APPLE__)
    // the renderer's desktop shaders are GLSL 3.30: macOS gives that only in a core profile
    f.setVersion(4, 1);
    f.setProfile(QSurfaceFormat::CoreProfile);
#elif !defined(__ANDROID__)
    // (Windows and Linux: 3.3; the spike's Windows run got 4.6 this way, with AA_UseDesktopOpenGL)
    f.setVersion(3, 3);
    f.setProfile(QSurfaceFormat::CompatibilityProfile);
#endif
    ctx = new QOpenGLContext(this);
    ctx->setFormat(f);
    surface = new QOffscreenSurface(nullptr, this);
    if (!ctx->create())
    {
        dropContext();
        return false;
    }
    surface->setFormat(ctx->format());
    surface->create();
    if (!ctx->makeCurrent(surface))
    {
        dropContext();
        return false;
    }
    QOpenGLFunctions* fn = ctx->functions();
    const auto* r = fn->glGetString(GL_RENDERER);
    const auto* v = fn->glGetString(GL_VERSION);
    const QString gl = QString("%1 | %2").arg(r ? (const char*)r : "?", v ? (const char*)v : "?");
    const bool ok = duo_opening_gl_init(opening, Loader, ctx) == 0;
    const QString why = ok ? QString() : LastError();
    ctx->doneCurrent();
    Log(LogLevel::Info, "Opening: OpenGL %s (asked %d.%d), %s\n", gl.toUtf8().constData(), f.majorVersion(),
        f.minorVersion(), ok ? "ready" : why.toUtf8().constData());
    {
        QMutexLocker g(&link->lock);
        link->gl = gl;
    }
    if (!ok)
    {
        dropContext();
        fail("the town's upload: " + why);
        return false;
    }
    glReady = true;
    return true;
}

void OpeningView::dropContext()
{
    if (glReady && opening) duo_opening_gl_lost(opening);
    glReady = false;
    delete fbo;   // (its GL objects went with the context; Qt frees only its own record)
    fbo = nullptr;
    delete surface;
    surface = nullptr;
    delete ctx;
    ctx = nullptr;
}

void OpeningView::adapt(QSize pixels)
{
    const double px = double(pixels.width()) * pixels.height();
    if (!scaleChosen)
    {
        scaleChosen = true;
        float fixed = 0;
        {
            QMutexLocker g(&link->lock);
            fixed = link->fixedScale;
        }
        if (fixed > 0.f) { renderScale = std::clamp(fixed, 0.1f, 1.f); scaleFixed = true; }
#ifdef __ANDROID__
        else renderScale = float(std::min(1.0, std::sqrt(1.0e6 / std::max(1.0, px))));
#endif
        Log(LogLevel::Info, "Opening: screen %dx%d, drawn at %.0f%%\n", pixels.width(), pixels.height(), renderScale * 100.0);
    }
    if (!frameClock.isValid()) { frameClock.start(); return; }
    const double ms = double(frameClock.restart());
    if (ms > 250.0) return;   // a pause (the app in the background), not a slow frame
    frameAvg += (ms - frameAvg) * 0.1;
    if (++framesSeen < 30 || scaleFixed) return;   // the first frames compile shaders
    slowFrames = frameAvg > 22.0 ? slowFrames + 1 : 0;
    if (slowFrames < 30 || px * renderScale * renderScale <= 3.0e5 * 1.2) return;
    slowFrames = 0;
    framesSeen = 10;
    renderScale *= 0.8f;
    Log(LogLevel::Info, "Opening: %.1f ms a frame, drawn at %.0f%% now\n", frameAvg, renderScale * 100.0);
}

void OpeningView::tick()
{
    QSize pixels;
    bool skip = false, gameClock = false;
    int pickNow = 0;
    double game = 0;
    float holdAt = -1;
    {
        QMutexLocker g(&link->lock);
        if (link->stop || link->status < 0)
        {
            g.unlock();
            ticker.stop();
            deleteLater();
            return;
        }
        pixels = link->pixels;
        skip = std::exchange(link->skipAsked, false);
        pickNow = std::exchange(link->pickAsked, 0);
        gameClock = link->gameClock;
        game = link->gameSeconds;
        holdAt = link->holdAt;
    }
    if (!loaded)
    {
        const int status = duo_opening_status(opening);
        if (status == 0)
        {
            QMutexLocker g(&link->lock);
            link->progress = duo_opening_progress(opening);
            return;
        }
        if (status < 0) { fail("loading: " + QString::fromUtf8(Take(duo_opening_error(opening)))); return; }
        loaded = true;
        const QByteArray info = Take(duo_opening_info(opening));
        const QJsonObject o = QJsonDocument::fromJson(info).object();
        skipTo = float(o["skip"].toDouble());
        Log(LogLevel::Info, "Opening: %s loaded: %s\n", link->name.toUtf8().constData(), info.constData());
        QMutexLocker g(&link->lock);
        link->info = QString::fromUtf8(info);
        link->progress = 100;
    }
    if (pixels.isEmpty()) return;   // nothing painted yet: no size to draw at
    if (!glReady && !makeContext())
    {
        QMutexLocker g(&link->lock);
        if (link->status >= 0) { g.unlock(); fail("no OpenGL context for the opening"); }
        return;
    }

    // the moment: the wall clock, or the game's frames (a recording plays at the game's speed)
    if (!wall.isValid()) { wall.start(); lastGame = game; }
    const double dt = gameClock ? game - lastGame : wall.restart() / 1000.0;
    if (gameClock) wall.restart();
    lastGame = game;
    t = holdAt >= 0 ? holdAt : t + float(std::clamp(dt, 0.0, 0.25));
    if (skip && t < skipTo && holdAt < 0) t = skipTo;   // Start: to the choice (the opener: its end)
    if (pickNow && !picked)
    {
        picked = duo_opening_pick(opening, pickNow, t) == 0;
        if (!picked) Log(LogLevel::Warn, "Opening: pick %d refused: %s\n", pickNow, LastError().toUtf8().constData());
    }

    if (!ctx->makeCurrent(surface))
    {
        // a lost context (Android drops it with its surface): forget the GPU side, make a new one next tick
        Log(LogLevel::Warn, "Opening: the context was lost; making a new one\n");
        dropContext();
        return;
    }
    QElapsedTimer draw;
    draw.start();
    adapt(pixels);
    const QSize want(std::max(64, int(pixels.width() * renderScale + 0.5f)), std::max(36, int(pixels.height() * renderScale + 0.5f)));
    if (!fbo || fbo->size() != want)
    {
        delete fbo;
        fbo = new QOpenGLFramebufferObject(want, QOpenGLFramebufferObject::Depth);
    }
    fbo->bind();
    // N2 of the capi review: -1 is this call's errors (a custom shader that fell back to the
    // built-in one reports on every call), the frame may still be drawn: log it, keep drawing
    if (duo_opening_draw(opening, t, want.width(), want.height()) != 0)
    {
        drawErrors++;
        const QString e = LastError();
        if (e != lastDrawError || drawErrors % 600 == 1)
            Log(LogLevel::Warn, "Opening: draw at %.2f s (%d so far): %s\n", t, drawErrors, e.toUtf8().constData());
        lastDrawError = e;
    }
    QImage img = fbo->toImage(true);   // the read-back
    fbo->release();
    ctx->doneCurrent();
    const double ms = draw.nsecsElapsed() / 1.0e6;
    drawAvg = frames ? drawAvg + (ms - drawAvg) * 0.1 : ms;
    frames++;
    {
        QMutexLocker g(&link->lock);
        link->image = std::move(img);
        link->status = 1;
        link->drawMs = drawAvg;
        link->everyMs = frameAvg;
        link->scale = renderScale;
        link->frames = frames;
        link->drawErrors = drawErrors;
    }
    readState(t, want, holdAt < 0);
    if (frames % 600 == 1)
        Log(LogLevel::Info, "Opening: frame %d at %dx%d, t %.2f, draw + read %.2f ms, every %.1f ms\n", frames,
            want.width(), want.height(), t, drawAvg, frameAvg);
}

// The moment's cards, actors, phase and music cues (duo_engine.h's state JSON) into the link
void OpeningView::readState(float at, QSize size, bool playing)
{
    const QByteArray s = Take(duo_opening_state(opening, at, size.width(), size.height()));
    if (s.isEmpty()) return;
    const QJsonObject o = QJsonDocument::fromJson(s).object();
    std::vector<Opening::Card> cards;
    for (const QJsonValue& v : o["cards"].toArray())
    {
        const QJsonObject c = v.toObject();
        cards.push_back({c["kind"].toString(), float(c["opacity"].toDouble()), c["line"].toString(), c["small"].toString()});
    }
    std::vector<Opening::Actor> actors;
    for (const QJsonValue& v : o["actors"].toArray())
    {
        const QJsonObject a = v.toObject();
        const QJsonArray r = a["rect"].toArray();
        actors.push_back({a["id"].toString(), a["role"].toString(), a["who"].toString(),
                          QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble())});
    }
    std::vector<Opening::Cue> cues;
    if (playing)   // (a held moment plays no music)
        for (const QJsonValue& v : o["music"].toArray())
        {
            const QJsonObject c = v.toObject();
            const bool play = c["cue"].toString() == "play";
            cues.push_back({play, c["seq"].toString(), float(play ? c["fade_in"].toDouble() : c["secs"].toDouble())});
        }
    endAt = o["end"].isNull() ? -1.f : float(o["end"].toDouble());
    QMutexLocker g(&link->lock);
    link->t = at;
    link->phase = o["phase"].toString();
    link->pick = o["pick"].toString();
    link->skip = float(o["skip"].toDouble());
    link->duration = float(o["duration"].toDouble());
    link->end = endAt;
    link->cards = std::move(cards);
    link->actors = std::move(actors);
    link->cues.insert(link->cues.end(), cues.begin(), cues.end());
}
}

namespace Opening
{
void Start(const std::shared_ptr<Link>& link)
{
    // made on the GUI thread (a context belongs to the thread that made it; on a phone the
    // screen's paint() runs on the GL view's thread, the emulator's frame() on its own)
    QMetaObject::invokeMethod(qApp, [link]() { new OpeningView(link); }, Qt::QueuedConnection);
}
}
