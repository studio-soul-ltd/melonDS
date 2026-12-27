/*
    Duotone: a 3D view the engine library draws off-screen (GPL-3.0, same as melonDS):
    OffscreenView.h.
*/
#include "OffscreenView.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <QCoreApplication>

#include "Platform.h"

using melonDS::Platform::Log;
using melonDS::Platform::LogLevel;

OffscreenView::OffscreenView(const char* name) : name(name)
{
    connect(&ticker, &QTimer::timeout, this, [this]() { tick(); });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { release(); });
    ticker.start(16);
}

void OffscreenView::release()
{
    ticker.stop();
    if (!holds()) return;
    if (gpuReady && gl.current()) freeGpu();   // (gl.drop() below frees the framebuffer, still current)
    else if (gpuReady) loseGpu();               // (a lost context: no GL call)
    gpuReady = false;
    gl.drop();
    freeHandles();
}

void OffscreenView::releaseQuietly()
{
    try
    {
        release();
    }
    catch (...)   // (a destructor must not throw: only the log's strings could; nothing is left to undo)
    {
        std::fprintf(stderr, "%s: an exception while freeing it\n", name);
    }
}

void OffscreenView::finish()
{
    release();
    deleteLater();
}

bool OffscreenView::contextReady(QString& glName, bool& noGl)
{
    noGl = false;
    if (!gl.made() && !gl.make(this, glName))
    {
        noGl = true;
        return false;
    }
    if (gl.current()) return true;
    Log(LogLevel::Warn, "%s: the context was lost; making a new one\n", name);
    if (gpuReady) loseGpu();
    gpuReady = false;
    gl.drop();
    return false;
}

QSize OffscreenView::drawSize(QSize pixels, float fixedScale)
{
    const double since = frameClock.isValid() ? double(frameClock.restart()) : 0;
    if (!frameClock.isValid()) frameClock.start();
    return drawSize(pixels, fixedScale, since);
}

QSize OffscreenView::drawSize(QSize pixels, float fixedScale, double frameMs)
{
    const double px = double(pixels.width()) * pixels.height();
    if (!scaleChosen)
    {
        scaleChosen = true;
#ifdef __ANDROID__
        sharp.begin(px, fixedScale, true);
#else
        sharp.begin(px, fixedScale, false);
#endif
        Log(LogLevel::Info, "%s: screen %dx%d, drawn at %.0f%%\n", name, pixels.width(), pixels.height(), sharp.scale * 100.0);
    }
    else if (sharp.slow(frameMs) && sharp.canLower(px))
    {
        sharp.lower();
        Log(LogLevel::Info, "%s: %.1f ms a frame, drawn at %.0f%% now\n", name, sharp.frameAvg, sharp.scale * 100.0);
    }
    return {std::max(64, int(std::lround(pixels.width() * sharp.scale))), std::max(36, int(std::lround(pixels.height() * sharp.scale)))};
}
