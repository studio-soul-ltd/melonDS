/*
    Duotone Android build: OpenGL ES for the screen and the 3D renderer (GPL-3.0, as melonDS).

    - The screen panel is drawn by a QOpenGLWidget (QPainter on the GPU): the 3D renderer's
      output texture when the OpenGL renderer is used, then the overlays.
    - The emulator thread gets its own OpenGL ES context, shared with that view, for melonDS's
      OpenGL renderer (its desktop-GL calls are ported under MELONDS_GLES); glad is loaded from it.
    Kept apart from Screen.cpp because glad's macros (glXxx -> glad_glXxx) clash with Qt's GL headers.
*/

#ifndef ANDROIDGLVIEW_H
#define ANDROIDGLVIEW_H

#include <QRect>
#include <QTransform>

class QPainter;
class QWidget;

namespace AndroidGL
{
// What the view needs from the screen panel each paint (GUI thread)
struct Frame
{
    unsigned texture = 0;       // the renderer's output texture (0: not using the GL renderer)
    int count = 0;              // screens shown
    QTransform trans[2];        // 256x192 screen -> window (logical pixels)
    int kind[2] = {0, 1};       // 0 top, 1 bottom
    bool filter = true;
};

struct Owner
{
    virtual bool androidFrame(Frame& f) = 0;
    virtual void paintContent(QPainter& painter, const QRect& rect, bool screensDrawn) = 0;
    virtual ~Owner() = default;
};

QWidget* CreateView(QWidget* parent, Owner* owner);   // GUI thread
void RequestPaint(QWidget* view);                      // any thread

void PrepareSurface();                 // GUI thread, before the emulator thread needs it

// emulator thread
bool InitEmuContext(QWidget* view);   // context shared with Qt's global one; glad loaded from it
void DeinitEmuContext();
void MakeCurrent();
void Release();
void FrameDone(QWidget* view);        // finish this frame's GL work, then repaint the view
}

#endif
