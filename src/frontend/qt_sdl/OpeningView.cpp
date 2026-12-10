/*
    Duotone: the opening's picture, drawn off-screen. OpeningView.h says what and why.

    Only this file includes Qt's OpenGL headers (they can't meet the emulator's glad, which the
    App screens' includes bring in: KyuremView.h says the same).
*/
#include "OpeningView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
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

Opening::Phase PhaseOf(const QString& s)
{
    if (s == "playing") return Opening::Phase::Playing;
    if (s == "choosing") return Opening::Phase::Choosing;
    if (s.startsWith("after_")) return Opening::Phase::After;
    if (s == "done") return Opening::Phase::Done;
    return Opening::Phase::Loading;
}

Opening::Role RoleOf(const QString& s)
{
    if (s == "boy") return Opening::Role::Boy;
    if (s == "girl") return Opening::Role::Girl;
    if (s == "pokemon") return Opening::Role::Pokemon;
    if (s == "extra") return Opening::Role::Extra;
    return Opening::Role::None;
}

Opening::CardKind KindOf(const QString& s)
{
    if (s == "based_on") return Opening::CardKind::BasedOn;
    if (s == "logo") return Opening::CardKind::Logo;
    return Opening::CardKind::Presents;
}

const void* Loader(const char* name, void* user)
{
    return reinterpret_cast<const void*>(static_cast<QOpenGLContext*>(user)->getProcAddress(name));
}

// The opening's renderer on the GUI thread: its own context, an off-screen surface, a
// framebuffer object, a 16 ms timer. Lives until the screen asks it to stop (or it fails); the
// app quitting frees it too (release()).
class OpeningView : public QObject
{
public:
    explicit OpeningView(std::shared_ptr<Opening::Link> link);
    ~OpeningView() override;

private:
    void tick();
    void release();              // the GPU side and the library's opening (once; the destructor, the app quitting)
    bool makeContext();          // the context + surface (false: no OpenGL here)
    void dropContext();          // forget it (the library's GPU side as lost: no GL call)
    void fail(const QString& why);
    void adapt(QSize pixels);    // the sharpness (Sharpness.h, as Kyurem's)
    void readState(float t, QSize size, bool playing);
    void publish();              // `answer` into the link, whole

    std::shared_ptr<Opening::Link> link;
    Opening::Answer answer;      // what this view shows (published each tick)
    DuoOpening* opening = nullptr;
    QOpenGLContext* ctx = nullptr;
    QOffscreenSurface* surface = nullptr;
    QOpenGLFramebufferObject* fbo = nullptr;
    bool glReady = false, loaded = false;
    QTimer ticker;
    QElapsedTimer wall, frameClock, loadClock;
    double lastGame = 0;        // the game's clock at the last tick
    float t = 0;                // the timeline's moment
    float skipTo = 0;
    bool picked = false;
    // a held moment's music: the library hands each cue over once; while held the latest is
    // kept and played on release (so `hold t` then `hold -1` hears what t had)
    std::optional<Opening::Cue> heldCue;
    Sharpness sharp;
    bool scaleChosen = false;
    double drawAvg = 0;
    QString lastDrawError;
};

// The heroes' overworld models (their walking sprites, numbered as the timelines' `model` and
// src/overworld_sprites.json): "you" wear your own look in an opening
const uint16_t NateModel = 231, RosaModel = 240;

OpeningView::OpeningView(std::shared_ptr<Opening::Link> l) : link(std::move(l))
{
    // a solo timeline (the flight to Mom: one character) casts you as its character (duo_engine.h)
    const bool girl = link->you == Opening::Role::Girl;
    const DuoOpeningWho who{girl ? 2 : 1, girl ? RosaModel : NateModel, 0};
    const bool cast = link->you == Opening::Role::Boy || girl;
    opening = duo_opening_load_at(link->rom, link->romLen, link->json.constData(), link->shaderDir.toUtf8().constData(), cast ? &who : nullptr, link->month, link->hour);
    if (!opening)
        fail("the timeline: " + LastError());
    else
        Log(LogLevel::Info, "Opening: loading %s\n", link->name.toUtf8().constData());
    loadClock.start();
    connect(&ticker, &QTimer::timeout, this, [this]() { tick(); });
    // (the app quitting: the destructor would never run, the library's loading thread may still read the cart)
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { release(); });
    ticker.start(16);
}

OpeningView::~OpeningView()
{
    try
    {
        release();
    }
    catch (...)   // (a destructor must not throw: only the log's strings could; nothing is left to undo)
    {
        std::fputs("Opening: an exception while freeing the opening\n", stderr);
    }
}

void OpeningView::release()
{
    ticker.stop();
    if (!opening) return;
    if (ctx && glReady && ctx->isValid() && ctx->makeCurrent(surface))
    {
        delete fbo;
        fbo = nullptr;
        duo_opening_gl_free(opening);
        glReady = false;
        ctx->doneCurrent();
    }
    dropContext();   // (a lost context: gl_lost, no GL call; else only Qt's records)
    // N3 of the capi review: the free waits for a loading thread (at most the stage it is in)
    QElapsedTimer freeing;
    freeing.start();
    duo_opening_free(opening);
    opening = nullptr;
    Log(LogLevel::Info, "Opening: %s freed (%lld ms)\n", link->name.toUtf8().constData(), (long long)freeing.elapsed());
    answer.gone = true;
    publish();
}

void OpeningView::publish()
{
    QMutexLocker g(&link->lock);
    link->answer = answer;
}

void OpeningView::fail(const QString& why)
{
    Log(LogLevel::Error, "Opening: %s: %s\n", link->name.toUtf8().constData(), why.toUtf8().constData());
    answer.status = Opening::Status::Failed;
    answer.error = why;
    publish();
}

bool OpeningView::makeContext()
{
    QSurfaceFormat f = QSurfaceFormat::defaultFormat();
    f.setDepthBufferSize(24);
#if defined(__APPLE__)
    // the renderer's desktop shaders are GLSL 3.30: macOS gives that only in a core profile
    f.setVersion(4, 1);
    f.setProfile(QSurfaceFormat::CoreProfile);
#elif defined(_WIN32)
    // 3.3 compatibility: the spike's Windows run got 4.6 this way, with AA_UseDesktopOpenGL
    f.setVersion(3, 3);
    f.setProfile(QSurfaceFormat::CompatibilityProfile);
#elif !defined(__ANDROID__)
    // Linux: 3.3 core (Mesa gives a compatibility profile only up to 3.0)
    f.setVersion(3, 3);
    f.setProfile(QSurfaceFormat::CoreProfile);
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
    answer.gl = QString("%1 | %2").arg(r ? (const char*)r : "?", v ? (const char*)v : "?");
    QElapsedTimer upload;
    upload.start();
    const bool ok = duo_opening_gl_init(opening, Loader, ctx) == 0;
    const QString why = ok ? QString() : LastError();
    ctx->doneCurrent();
    Log(LogLevel::Info, "Opening: OpenGL %s (asked %d.%d), %s (upload %lld ms)\n", answer.gl.toUtf8().constData(),
        f.majorVersion(), f.minorVersion(), ok ? "ready" : why.toUtf8().constData(), (long long)upload.elapsed());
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
#ifdef __ANDROID__
        sharp.begin(px, link->fixedScale, true);
#else
        sharp.begin(px, link->fixedScale, false);
#endif
        Log(LogLevel::Info, "Opening: screen %dx%d, drawn at %.0f%%\n", pixels.width(), pixels.height(), sharp.scale * 100.0);
    }
    if (!frameClock.isValid()) { frameClock.start(); return; }
    if (!sharp.slow(double(frameClock.restart())) || !sharp.canLower(px)) return;
    sharp.lower();
    Log(LogLevel::Info, "Opening: %.1f ms a frame, drawn at %.0f%% now\n", sharp.frameAvg, sharp.scale * 100.0);
}

void OpeningView::tick()
{
    Opening::Ask ask;
    {
        QMutexLocker g(&link->lock);
        ask = link->ask;
        link->ask.skip = false;
        link->ask.pick = Opening::Role::None;
    }
    if (ask.stop || answer.status == Opening::Status::Failed)
    {
        release();
        deleteLater();
        return;
    }
    if (!loaded)
    {
        const int status = duo_opening_status(opening);
        if (status == 0)
        {
            answer.progress = duo_opening_progress(opening);
            publish();
            return;
        }
        if (status < 0) { fail("loading: " + QString::fromUtf8(Take(duo_opening_error(opening)))); return; }
        loaded = true;
        const QByteArray info = Take(duo_opening_info(opening));
        skipTo = float(QJsonDocument::fromJson(info).object()["skip"].toDouble());
        Log(LogLevel::Info, "Opening: %s loaded in %lld ms: %s\n", link->name.toUtf8().constData(),
            (long long)loadClock.elapsed(), info.constData());
        answer.progress = 100;
    }
    if (ask.pixels.isEmpty()) { publish(); return; }   // nothing painted yet: no size to draw at
    if (!glReady && !makeContext())
    {
        if (answer.status != Opening::Status::Failed) fail("no OpenGL context for the opening");
        return;
    }

    // the moment: the wall clock, or the game's frames (a recording plays at the game's speed)
    if (!wall.isValid()) { wall.start(); lastGame = ask.gameSeconds; }
    const double dt = ask.gameClock ? ask.gameSeconds - lastGame : wall.restart() / 1000.0;
    if (ask.gameClock) wall.restart();
    lastGame = ask.gameSeconds;
    const bool held = ask.holdAt >= 0;
    t = held ? ask.holdAt : t + float(std::clamp(dt, 0.0, 0.25));
    if (ask.skip && t < skipTo && !held) t = skipTo;   // Start: to the choice (the opener: its end)
    if (ask.pick != Opening::Role::None && !picked)
    {
        const int who = ask.pick == Opening::Role::Boy ? 1 : 2;
        picked = duo_opening_pick(opening, who, t) == 0;
        if (!picked) Log(LogLevel::Warn, "Opening: pick %d refused: %s\n", who, LastError().toUtf8().constData());
    }

    // a lost context (Android drops it with its surface; a Windows driver reset): forget the GPU
    // side, make a new one next tick
    if (!ctx->isValid() || !ctx->makeCurrent(surface))
    {
        Log(LogLevel::Warn, "Opening: the context was lost; making a new one\n");
        dropContext();
        return;
    }
    QElapsedTimer draw;
    draw.start();
    adapt(ask.pixels);
    const QSize want(std::max(64, int(std::lround(ask.pixels.width() * sharp.scale))),
                     std::max(36, int(std::lround(ask.pixels.height() * sharp.scale))));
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
        answer.drawErrors++;
        const QString e = LastError();
        if (e != lastDrawError || answer.drawErrors % 600 == 1)
            Log(LogLevel::Warn, "Opening: draw at %.2f s (%d so far): %s\n", t, answer.drawErrors, e.toUtf8().constData());
        lastDrawError = e;
    }
    answer.image = fbo->toImage(true);   // the read-back
    fbo->release();
    ctx->doneCurrent();
    const double ms = draw.nsecsElapsed() / 1.0e6;
    drawAvg = answer.frames ? drawAvg + (ms - drawAvg) * 0.1 : ms;
    answer.frames++;
    answer.status = Opening::Status::Playing;
    answer.drawMs = drawAvg;
    answer.everyMs = sharp.frameAvg;
    answer.scale = sharp.scale;
    readState(t, want, !held);
    if (answer.frames % 600 == 1)
        Log(LogLevel::Info, "Opening: frame %d at %dx%d, t %.2f, draw + read %.2f ms, every %.1f ms\n", answer.frames,
            want.width(), want.height(), t, drawAvg, sharp.frameAvg);
}

// The moment's cards, actors, phase and music cues (duo_engine.h's state JSON): parsed into
// enums here, once; then the whole answer published, the cues queued
void OpeningView::readState(float at, QSize size, bool playing)
{
    const QByteArray s = Take(duo_opening_state(opening, at, size.width(), size.height()));
    if (s.isEmpty()) { publish(); return; }
    const QJsonObject o = QJsonDocument::fromJson(s).object();
    answer.cards.clear();
    for (const auto& v : o["cards"].toArray())
    {
        const QJsonObject c = v.toObject();
        answer.cards.push_back({KindOf(c["kind"].toString()), float(c["opacity"].toDouble()), c["line"].toString(), c["small"].toString()});
    }
    answer.actors.clear();
    for (const auto& v : o["actors"].toArray())
    {
        const QJsonObject a = v.toObject();
        const QJsonArray r = a["rect"].toArray();
        answer.actors.push_back({a["id"].toString(), RoleOf(a["role"].toString()), a["who"].toString(),
                                 QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble())});
    }
    std::vector<Opening::Cue> cues;
    for (const auto& v : o["music"].toArray())
    {
        const QJsonObject c = v.toObject();
        const bool play = c["cue"].toString() == "play";
        cues.push_back({play, c["seq"].toString(), float(play ? c["fade_in"].toDouble() : c["secs"].toDouble())});
    }
    if (!playing)
    {
        // (a held moment plays no music: its latest cue waits for the release)
        if (!cues.empty()) heldCue = cues.back();
        cues.clear();
    }
    else if (heldCue)
    {
        cues.insert(cues.begin(), *heldCue);
        heldCue.reset();
    }
    answer.t = at;
    answer.phase = PhaseOf(o["phase"].toString());
    answer.pick = RoleOf(o["pick"].toString());
    answer.skip = float(o["skip"].toDouble());
    answer.duration = float(o["duration"].toDouble());
    answer.end = o["end"].isNull() ? -1.f : float(o["end"].toDouble());
    QMutexLocker g(&link->lock);
    link->answer = answer;
    link->cues.insert(link->cues.end(), cues.begin(), cues.end());
}
}

namespace Opening
{
const char* Name(Phase p)
{
    // (After's own name is "after_" + the pick's: OpeningScreen::state writes it)
    return p == Phase::Playing ? "playing" : p == Phase::Choosing ? "choosing" : p == Phase::After ? "after"
         : p == Phase::Done ? "done" : "loading";
}

const char* Name(Role r)
{
    return r == Role::Boy ? "boy" : r == Role::Girl ? "girl" : r == Role::Pokemon ? "pokemon" : r == Role::Extra ? "extra" : "";
}

const char* Name(CardKind k)
{
    return k == CardKind::BasedOn ? "based_on" : k == CardKind::Logo ? "logo" : "presents";
}

const char* Name(Status s)
{
    return s == Status::Playing ? "playing" : s == Status::Failed ? "failed" : "loading";
}

void Start(const std::shared_ptr<Link>& link)
{
    // made on the GUI thread (a context belongs to the thread that made it; on a phone the
    // screen's paint() runs on the GL view's thread, the emulator's frame() on its own)
    QMetaObject::invokeMethod(qApp, [link]() { new OpeningView(link); }, Qt::QueuedConnection);
}
}
