/*
    Duotone: an OpenGL context of its own on an off-screen surface, with a framebuffer object to
    draw into and read back (GPL-3.0, same as melonDS). The off-screen views (OffscreenView.h: the
    island, the opening) use it; Kyurem (KyuremView.cpp) still makes its own (the same rules,
    written before this file).

    The context: macOS gives GLSL 3.30 (the renderer's desktop shaders) only in a 4.1 core
    profile; Windows asks for desktop OpenGL 3.3 compatibility (main.cpp sets
    Qt::AA_UseDesktopOpenGL); Linux 3.3 core (Mesa's compatibility profile stops at 3.0); Android
    takes the default format main.cpp sets (GLES 3). Made on the GUI thread (a context belongs to
    the thread that made it). A lost context (Android drops it with its surface, a Windows driver
    reset) shows as `current()` failing: the caller forgets its GPU side and makes a new one.
*/
#ifndef OFFSCREENGL_H
#define OFFSCREENGL_H

#include <QImage>
#include <QSize>
#include <QString>

#include "GlFunctions.h"

class QObject;
class QOffscreenSurface;
class QOpenGLContext;
class QOpenGLFramebufferObject;

class OffscreenGl
{
public:
    OffscreenGl() = default;
    ~OffscreenGl() { drop(); }
    OffscreenGl(const OffscreenGl&) = delete;
    OffscreenGl& operator=(const OffscreenGl&) = delete;

    // the context and its surface, made current (false: no OpenGL here); `gl`: its renderer and
    // version, and the version asked for, for the log
    bool make(QObject* parent, QString& gl);
    bool made() const { return ctx != nullptr; }
    // made current again (false: the context was lost: drop() it, make a new one)
    bool current();
    void done();
    // the framebuffer at `size` (made again when the size changes), bound
    void bind(QSize size);
    // what was drawn into it, then unbound
    QImage readBack();
    // the same brought down to `size` on the graphics chip first: smooth when it was drawn finer
    QImage readBack(QSize size);
    // only brought down to `size`, and that framebuffer bound, for a caller that reads it itself (LaterPicture.h)
    void bringDown(QSize size);
    // everything freed: the framebuffer with the context current while it is valid (a lost
    // context: only Qt's records)
    void drop();
    // the library's GL loader's `user` (Loader below)
    QOpenGLContext* context() const { return ctx; }
    static const void* Loader(const char* name, void* user);
    // ... and both for whichever of Qt's contexts is current on this thread (the emulator's own on Android), for a file
    // that includes glad and so can't include Qt's OpenGL headers
    static GlFunctions OfTheCurrent();

private:
    QOpenGLContext* ctx = nullptr;
    QOffscreenSurface* surface = nullptr;
    QOpenGLFramebufferObject* fbo = nullptr;
    QOpenGLFramebufferObject* smaller = nullptr;   // readBack(size)'s
};

#endif
