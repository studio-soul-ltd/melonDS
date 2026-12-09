/*
    Duotone SPIKE (branch work/opening-spike, never merged; Duotone docs/OPENING_SCENE_SPIKE.md).
    GPL-3.0, same as melonDS.

    Does Map Studio's renderer (Rust, glow; libduo_engine_c's duo_spike_*) draw inside the app, in
    its own off-screen OpenGL context (KyuremView's pattern), while the emulator runs? And how fast?

    IRON_OPENING_SPIKE=<dump>        a scene written by `DUO_SPIKE_DUMP=<dump> mapstudio --flythrough`
    IRON_OPENING_SPIKE_MODE=cover|pip  cover: over the whole window (covers the game);
                                     pip (default): a box in the top right, the game visible
    IRON_OPENING_SPIKE_SCALE=<0.1..1>  render size = window pixels x this (default 1; a phone 1 M px)
    IRON_OPENING_SPIKE_OFF_AFTER=<s>   stop drawing after s seconds (to compare the emulator's speed)
    IRON_OPENING_SPIKE_SIZE=<w>x<h>    draw at this size whatever the window (a headless test window paints nothing)
    IRON_OPENING_SPIKE_SHOT=<dir>      write a PNG of the frame read back every 5 s there

    Control port state.opening_spike: up, frames, draw_ms (avg / p95 of draw + read-back), interval_ms,
    emu_fps, rss_mb (before / after load / now), gl, gl_errors, info.
*/
#ifndef OPENINGSPIKE_H
#define OPENINGSPIKE_H

#include <QElapsedTimer>
#include <QImage>
#include <QJsonObject>
#include <QMutex>
#include <QObject>
#include <QSize>
#include <QTimer>
#include <vector>

#include "AppScreen.h"

class QOpenGLContext;
class QOffscreenSurface;
class QOpenGLFramebufferObject;
struct Spike;

class OpeningSpikeView : public QObject
{
    Q_OBJECT
public:
    OpeningSpikeView(const QString& dump, QObject* parent = nullptr);
    ~OpeningSpikeView() override;
    void setSize(QSize px) { QMutexLocker l(&lock); if (!fixedSize) pixelSize = px; }
    QImage frame() { QMutexLocker l(&lock); return image; }
    QJsonObject stats();

private:
    void renderFrame();
    QOpenGLContext* ctx = nullptr;
    QOffscreenSurface* surface = nullptr;
    QOpenGLFramebufferObject* fbo = nullptr;
    Spike* spike = nullptr;
    QTimer ticker;
    QElapsedTimer clock, interval;
    QMutex lock;
    QSize pixelSize, renderSize;
    QImage image;
    QString glName, shotDir;
    bool ready = false, stopped = false, fixedSize = false;
    float scale = 1.f, offAfter = 0.f;
    int frames = 0, glErrors = 0, shots = 0;
    double rssBefore = 0, rssLoaded = 0;
    std::vector<double> drawMs, gpuMs, intervalMs;   // the last 120 frames
};

class OpeningSpikeScreen : public AppScreen
{
public:
    OpeningSpikeScreen();
    const char* name() const override { return "opening_spike"; }
    void frame(const AppFrame& f) override;   // counts emulated frames (emu_fps)
    bool visible() const override { return on; }
    bool covers() const override { return on && cover; }
    bool animating() override { return on; }
    void paint(QPainter& p, const AppView& v) override;
    QJsonObject state() const override;

private:
    bool on = false, cover = false;
    QString dump;
    OpeningSpikeView* view = nullptr;   // GUI thread's (made there on the first paint's request)
    bool asked = false;
    // emulated frames a second, measured on the emulator thread
    mutable QMutex fpsLock;
    QElapsedTimer fpsClock;
    int fpsFrames = 0;
    double emuFps = 0;
};

#endif
