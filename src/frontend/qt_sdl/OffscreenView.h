/*
    Duotone: a 3D view the engine library draws off-screen, on the GUI thread (GPL-3.0, same as
    melonDS). The opening (OpeningView.cpp) and the PC's island (IslandView.cpp) are each one; the
    save screen's Kyurem (KyuremView.cpp) still has its own (written before this file).

    What every such view does the same way lives here: its own context (OffscreenGl.h), a 16 ms
    timer calling tick(), the sharpness (Sharpness.h: the size to draw at, lowered when frames are
    slow), a lost context (Android drops it with its surface, a Windows driver reset: the GPU side
    forgotten, a new context next tick), and the end (a stop or a failure: release(), then the
    view deletes itself; the app quitting releases it too, as the destructor would never run).
    The subclass says what it holds through four hooks: holds() (something to free), freeGpu()
    (the context current: the library's GPU side), loseGpu() (the context gone: forget it, no GL
    call) and freeHandles() (the library's handles: each free waits for its loading thread).
*/
#ifndef OFFSCREENVIEW_H
#define OFFSCREENVIEW_H

#include <QElapsedTimer>
#include <QObject>
#include <QSize>
#include <QString>
#include <QTimer>

#include "OffscreenGl.h"
#include "Sharpness.h"

class OffscreenView : public QObject
{
public:
    OffscreenView(const OffscreenView&) = delete;
    OffscreenView& operator=(const OffscreenView&) = delete;

protected:
    // `name`: the log's prefix ("Island", "Opening")
    explicit OffscreenView(const char* name);
    ~OffscreenView() override = default;

    // once a timer tick
    virtual void tick() = 0;
    // the hooks (above)
    virtual bool holds() const = 0;
    virtual void freeGpu() = 0;
    virtual void loseGpu() = 0;
    virtual void freeHandles() = 0;

    // The GPU side and the handles freed (once: later calls do nothing). The subclass's destructor
    // calls it (a base destructor can't reach the hooks), through releaseQuietly().
    void release();
    void releaseQuietly();
    // the end: release(), then deleted once back in the event loop
    void finish();

    // The context, made and current. False: none yet and none to be had (`noGl`: no OpenGL here),
    // or the old one was lost (`noGl` false: the GPU side is forgotten; try again next tick).
    // `glName`: the renderer and version, once made.
    bool contextReady(QString& glName, bool& noGl);
    // the size to draw at for `pixels`: the sharpness (`fixedScale` > 0: a test's), lowered when
    // frames are slow (logged)
    QSize drawSize(QSize pixels, float fixedScale);
    // the same for a view that doesn't draw every tick, whose pauses aren't slow frames: `frameMs` is
    // what its last frame took to draw
    QSize drawSize(QSize pixels, float fixedScale, double frameMs);

    const char* const name;
    OffscreenGl gl;
    bool gpuReady = false;   // the library's GPU side is uploaded (the subclass sets it)
    Sharpness sharp;

private:
    QTimer ticker;
    QElapsedTimer frameClock;
    bool scaleChosen = false;
};

#endif
