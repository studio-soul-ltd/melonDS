/*
    Duotone: an off-screen OpenGL context and framebuffer (GPL-3.0, same as melonDS): OffscreenGl.h.
*/
#include "OffscreenGl.h"

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>

bool OffscreenGl::make(QObject* parent, QString& gl)
{
    QSurfaceFormat f = QSurfaceFormat::defaultFormat();
    f.setDepthBufferSize(24);
#if defined(__APPLE__)
    // the renderer's desktop shaders are GLSL 3.30: macOS gives that only in a core profile
    f.setVersion(4, 1);
    f.setProfile(QSurfaceFormat::CoreProfile);
#elif defined(_WIN32)
    // 3.3 compatibility (with AA_UseDesktopOpenGL, as the opening's)
    f.setVersion(3, 3);
    f.setProfile(QSurfaceFormat::CompatibilityProfile);
#elif !defined(__ANDROID__)
    // Linux: 3.3 core (Mesa gives a compatibility profile only up to 3.0)
    f.setVersion(3, 3);
    f.setProfile(QSurfaceFormat::CoreProfile);
#endif
    ctx = new QOpenGLContext(parent);
    ctx->setFormat(f);
    surface = new QOffscreenSurface(nullptr, parent);
    if (!ctx->create()) { drop(); return false; }
    surface->setFormat(ctx->format());
    surface->create();
    if (!ctx->makeCurrent(surface)) { drop(); return false; }
    QOpenGLFunctions* fn = ctx->functions();
    const auto* r = fn->glGetString(GL_RENDERER);
    const auto* v = fn->glGetString(GL_VERSION);
    gl = QString("%1 | %2 (asked %3.%4)").arg(r ? (const char*)r : "?", v ? (const char*)v : "?").arg(f.majorVersion()).arg(f.minorVersion());
    return true;
}

bool OffscreenGl::current()
{
    return ctx && ctx->isValid() && ctx->makeCurrent(surface);
}

void OffscreenGl::done()
{
    if (ctx) ctx->doneCurrent();
}

void OffscreenGl::bind(QSize size)
{
    if (!fbo || fbo->size() != size)
    {
        delete fbo;
        fbo = new QOpenGLFramebufferObject(size, QOpenGLFramebufferObject::Depth);
    }
    fbo->bind();
}

QImage OffscreenGl::readBack()
{
    if (!fbo) return {};
    QImage img = fbo->toImage(true);
    fbo->release();
    return img;
}

void OffscreenGl::bringDown(QSize size)
{
    if (!fbo || fbo->size() == size) return;   // (the framebuffer drawn into is still bound)
    if (!smaller || smaller->size() != size)
    {
        delete smaller;
        smaller = new QOpenGLFramebufferObject(size);
    }
    QOpenGLFramebufferObject::blitFramebuffer(smaller, QRect(QPoint(), size), fbo, QRect(QPoint(), fbo->size()), GL_COLOR_BUFFER_BIT, GL_LINEAR);
    smaller->bind();
}

QImage OffscreenGl::readBack(QSize size)
{
    if (!fbo || fbo->size() == size) return readBack();
    bringDown(size);
    QImage img = smaller->toImage(true);
    smaller->release();
    return img;
}

void OffscreenGl::drop()
{
    // the framebuffer freed with its context current (a lost context: its GL objects went with it,
    // Qt frees only its own record)
    if (fbo && ctx && ctx->isValid()) ctx->makeCurrent(surface);
    delete smaller;
    smaller = nullptr;
    delete fbo;
    fbo = nullptr;
    if (ctx && ctx->isValid()) ctx->doneCurrent();
    delete surface;
    surface = nullptr;
    delete ctx;
    ctx = nullptr;
}

const void* OffscreenGl::Loader(const char* name, void* user)
{
    return reinterpret_cast<const void*>(static_cast<QOpenGLContext*>(user)->getProcAddress(name));
}

GlFunctions OffscreenGl::OfTheCurrent()
{
    QOpenGLContext* context = QOpenGLContext::currentContext();
    return context ? GlFunctions {Loader, context} : GlFunctions();
}
