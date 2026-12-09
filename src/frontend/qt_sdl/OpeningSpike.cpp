/*
    Duotone SPIKE (work/opening-spike, never merged). OpeningSpike.h says what and why.
*/
#include "OpeningSpike.h"

#include <algorithm>
#include <atomic>
#include <cstdio>

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QStringList>

#if defined(__APPLE__)
#include <mach/mach.h>
#elif defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#endif

#include "Platform.h"

extern "C" {
Spike* duo_spike_load(const char* path);
int duo_spike_gl_init(Spike* s, const void* (*loader)(const char*, void*), void* user);
unsigned duo_spike_draw(Spike* s, float t, int w, int h);
const char* duo_spike_info(Spike* s);
void duo_spike_free(Spike* s);
}

namespace
{
// resident memory of the whole app, MB
double RssMb()
{
#if defined(__APPLE__)
    mach_task_basic_info info;
    mach_msg_type_number_t n = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &n) != KERN_SUCCESS) return 0;
    return info.resident_size / 1.0e6;
#elif defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc;
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return 0;
    return pmc.WorkingSetSize / 1.0e6;
#else
    long pages = 0, rss = 0;
    FILE* f = fopen("/proc/self/statm", "r");
    if (!f) return 0;
    if (fscanf(f, "%ld %ld", &pages, &rss) != 2) rss = 0;
    fclose(f);
    return rss * double(sysconf(_SC_PAGESIZE)) / 1.0e6;
#endif
}

const void* Loader(const char* name, void* user)
{
    return reinterpret_cast<const void*>(static_cast<QOpenGLContext*>(user)->getProcAddress(name));
}

double Avg(const std::vector<double>& v)
{
    if (v.empty()) return 0;
    double s = 0;
    for (double x : v) s += x;
    return s / v.size();
}

double P95(std::vector<double> v)
{
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, size_t(v.size() * 0.95))];
}

std::atomic<OpeningSpikeView*> TheView{nullptr};
// emulated frames since the spike started (IRON_OPENING_SPIKE_GAMECLOCK=1: the flight's clock is
// the game's, as the recorder's is, so a recording plays at the real speed on a slow machine)
std::atomic<long> GameFrames{0};
const bool GameClock = qEnvironmentVariableIntValue("IRON_OPENING_SPIKE_GAMECLOCK") != 0;
}

OpeningSpikeView::OpeningSpikeView(const QString& dump, QObject* parent) : QObject(parent)
{
    bool ok = false;
    const float s = qEnvironmentVariable("IRON_OPENING_SPIKE_SCALE").toFloat(&ok);
    if (ok && s > 0) scale = std::clamp(s, 0.1f, 1.f);
    offAfter = qEnvironmentVariable("IRON_OPENING_SPIKE_OFF_AFTER").toFloat();
    shotDir = qEnvironmentVariable("IRON_OPENING_SPIKE_SHOT");
    const QStringList sz = qEnvironmentVariable("IRON_OPENING_SPIKE_SIZE").split('x');
    if (sz.size() == 2 && sz[0].toInt() > 0 && sz[1].toInt() > 0)
    {
        pixelSize = QSize(sz[0].toInt(), sz[1].toInt());
        fixedSize = true;
    }
    rssBefore = RssMb();
    QSurfaceFormat f = QSurfaceFormat::defaultFormat();
    f.setDepthBufferSize(24);
#if defined(__APPLE__)
    // the renderer's desktop shaders are GLSL 3.30: macOS gives that only in a core profile
    f.setVersion(4, 1);
    f.setProfile(QSurfaceFormat::CoreProfile);
#elif !defined(__ANDROID__)
    f.setVersion(3, 3);
    f.setProfile(QSurfaceFormat::CompatibilityProfile);
#endif
    ctx = new QOpenGLContext(this);
    ctx->setFormat(f);
    surface = new QOffscreenSurface(nullptr, this);
    const QByteArray path = dump.toUtf8();
    spike = duo_spike_load(path.constData());
    bool created = spike && ctx->create();
    melonDS::Platform::Log(melonDS::Platform::LogLevel::Info, "OpeningSpike: context %d.%d profile %d: %s\n",
        f.majorVersion(), f.minorVersion(), int(f.profile()), created ? "made" : "NOT made");
#if defined(_WIN32)
    if (spike && !created)
    {
        // (Windows, spike: try what Qt gives by default, then plain desktop GL)
        for (int attempt = 0; attempt < 2 && !created; attempt++)
        {
            QSurfaceFormat g = attempt == 0 ? QSurfaceFormat::defaultFormat() : QSurfaceFormat();
            g.setDepthBufferSize(24);
            if (attempt == 1) g.setRenderableType(QSurfaceFormat::OpenGL);
            delete ctx;
            ctx = new QOpenGLContext(this);
            ctx->setFormat(g);
            created = ctx->create();
            melonDS::Platform::Log(melonDS::Platform::LogLevel::Info, "OpeningSpike: retry %d (%d.%d): %s\n", attempt,
                g.majorVersion(), g.minorVersion(), created ? "made" : "NOT made");
        }
    }
#endif
    if (created)
    {
        surface->setFormat(ctx->format());
        surface->create();
        const bool current = ctx->makeCurrent(surface);
        melonDS::Platform::Log(melonDS::Platform::LogLevel::Info, "OpeningSpike: got %d.%d profile %d, surface %s, current %s\n",
            ctx->format().majorVersion(), ctx->format().minorVersion(), int(ctx->format().profile()),
            surface->isValid() ? "valid" : "INVALID", current ? "yes" : "NO");
        if (current)
        {
            const GLubyte* r = ctx->functions()->glGetString(GL_RENDERER);
            const GLubyte* v = ctx->functions()->glGetString(GL_VERSION);
            glName = QString("%1 | %2").arg(r ? (const char*)r : "?", v ? (const char*)v : "?");
            ready = duo_spike_gl_init(spike, Loader, ctx) == 0;
            ctx->doneCurrent();
        }
    }
    rssLoaded = RssMb();
    melonDS::Platform::Log(melonDS::Platform::LogLevel::Info,
        "OpeningSpike: dump %s, GL %s, %s; rss %.0f -> %.0f MB\n", path.constData(), glName.toUtf8().constData(),
        ready ? "ready" : "NOT ready", rssBefore, rssLoaded);
    clock.start();
    connect(&ticker, &QTimer::timeout, this, [this]() { renderFrame(); });
    ticker.start(16);
}

OpeningSpikeView::~OpeningSpikeView()
{
    ticker.stop();
    if (ctx && ctx->makeCurrent(surface))
    {
        delete fbo;
        duo_spike_free(spike);
        ctx->doneCurrent();
    }
}

void OpeningSpikeView::renderFrame()
{
    QSize px;
    { QMutexLocker l(&lock); px = pixelSize; }
    if (!ready || stopped || px.isEmpty()) return;
    const float t = GameClock ? GameFrames.load() / 60.f : clock.elapsed() / 1000.f;
    if (offAfter > 0 && t > offAfter)
    {
        stopped = true;
        melonDS::Platform::Log(melonDS::Platform::LogLevel::Info, "OpeningSpike: stopped drawing at %.1f s\n", t);
        return;
    }
    if (!ctx->makeCurrent(surface)) return;
    QElapsedTimer draw;
    draw.start();
    const QSize want(std::max(64, int(px.width() * scale + 0.5f)), std::max(36, int(px.height() * scale + 0.5f)));
    if (!fbo || fbo->size() != want)
    {
        delete fbo;
        fbo = new QOpenGLFramebufferObject(want, QOpenGLFramebufferObject::Depth);
        renderSize = want;
    }
    fbo->bind();
    const unsigned err = duo_spike_draw(spike, t, want.width(), want.height());
    if (err) glErrors++;
    ctx->functions()->glFinish();   // (spike: the drawing alone, then the read-back alone)
    const double gpu = draw.nsecsElapsed() / 1.0e6;
    QImage img = fbo->toImage(true);   // the read-back (glReadPixels + flip into a QImage)
    fbo->release();
    ctx->doneCurrent();
    const double ms = draw.nsecsElapsed() / 1.0e6;
    {
        QMutexLocker l(&lock);
        image = img;
        drawMs.push_back(ms);
        if (drawMs.size() > 120) drawMs.erase(drawMs.begin());
        gpuMs.push_back(gpu);
        if (gpuMs.size() > 120) gpuMs.erase(gpuMs.begin());
        if (interval.isValid())
        {
            intervalMs.push_back(interval.nsecsElapsed() / 1.0e6);
            if (intervalMs.size() > 120) intervalMs.erase(intervalMs.begin());
        }
        interval.start();
        frames++;
    }
    if (frames % 300 == 1 || (frames < 300 && frames % 60 == 1))
    {
        const QJsonObject s = stats();
        melonDS::Platform::Log(melonDS::Platform::LogLevel::Info,
            "OpeningSpike: frame %d at %dx%d, draw %.2f ms (p95 %.2f), every %.1f ms, rss %.0f MB, gl errors %d | %s\n",
            frames, want.width(), want.height(), s["draw_ms"].toDouble(), s["draw_ms_p95"].toDouble(),
            s["interval_ms"].toDouble(), s["rss_mb"].toDouble(), glErrors, duo_spike_info(spike));
    }
    if (!shotDir.isEmpty() && t > (shots + 1) * 5.f)
    {
        shots++;
        QDir().mkpath(shotDir);
        img.save(QDir(shotDir).filePath(QString("spike_%1.png").arg(shots)));
    }
}

QJsonObject OpeningSpikeView::stats()
{
    QMutexLocker l(&lock);
    return QJsonObject{{"ready", ready}, {"frames", frames}, {"stopped", stopped},
                       {"draw_ms", Avg(drawMs)}, {"gpu_ms", Avg(gpuMs)}, {"gpu_ms_p95", P95(gpuMs)}, {"draw_ms_p95", P95(drawMs)}, {"interval_ms", Avg(intervalMs)},
                       {"w", renderSize.width()}, {"h", renderSize.height()},
                       {"rss_before_mb", rssBefore}, {"rss_loaded_mb", rssLoaded}, {"rss_mb", RssMb()},
                       {"gl", glName}, {"gl_errors", glErrors}};
}

OpeningSpikeScreen::OpeningSpikeScreen()
{
    dump = qEnvironmentVariable("IRON_OPENING_SPIKE");
    on = !dump.isEmpty();
    cover = qEnvironmentVariable("IRON_OPENING_SPIKE_MODE") == "cover";
}

void OpeningSpikeScreen::frame(const AppFrame&)
{
    if (on && !asked && !qEnvironmentVariableIsEmpty("IRON_OPENING_SPIKE_SIZE"))
    {
        asked = true;   // (a headless window never paints: start drawing from the first frame)
        const QString d = dump;
        QMetaObject::invokeMethod(qApp, [d]() { TheView = new OpeningSpikeView(d); }, Qt::QueuedConnection);
    }
    QMutexLocker l(&fpsLock);
    if (!fpsClock.isValid()) fpsClock.start();
    fpsFrames++;
    if (TheView.load()) GameFrames++;
    if (fpsClock.elapsed() >= 1000)
    {
        emuFps = fpsFrames * 1000.0 / fpsClock.elapsed();
        fpsFrames = 0;
        fpsClock.restart();
    }
}

void OpeningSpikeScreen::paint(QPainter& p, const AppView& v)
{
    if (!on) return;
    if (!asked)
    {
        asked = true;
        const QString d = dump;
        // made on the GUI thread (a context lives on the thread that made it; on a phone paint()
        // runs on the GL view's thread)
        QMetaObject::invokeMethod(qApp, [d]() { TheView = new OpeningSpikeView(d); }, Qt::QueuedConnection);
    }
    OpeningSpikeView* view = TheView.load();
    if (!view) return;
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    QSize px(int(v.winW * dpr), int(v.winH * dpr));
#ifdef __ANDROID__
    // as Kyurem: a phone starts at about a million pixels
    if (qEnvironmentVariableIsEmpty("IRON_OPENING_SPIKE_SCALE"))
    {
        const double k = std::min(1.0, std::sqrt(1.0e6 / std::max(1.0, double(px.width()) * px.height())));
        px = QSize(int(px.width() * k), int(px.height() * k));
    }
#endif
    view->setSize(px);
    const QImage img = view->frame();
    if (img.isNull()) return;
    QRectF r(0, 0, v.winW, v.winH);
    if (!cover) r = QRectF(v.winW * 0.55, v.winH * 0.03, v.winW * 0.42, v.winH * 0.42);
    p.drawImage(r, img);
}

QJsonObject OpeningSpikeScreen::state() const
{
    OpeningSpikeView* view = TheView.load();
    QJsonObject o = view ? view->stats() : QJsonObject{};
    o["up"] = on;
    o["view"] = view != nullptr;
    QMutexLocker l(&fpsLock);
    o["emu_fps"] = emuFps;
    o["game_t"] = GameFrames.load() / 60.0;
    return o;
}
