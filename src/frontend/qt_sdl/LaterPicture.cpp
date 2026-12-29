/*
    Duotone: a picture read back from the graphics chip one tick later (GPL-3.0, same as melonDS): LaterPicture.h.
*/
#include "LaterPicture.h"

#include <cstring>

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

namespace
{
// As a QImage has its pixels, so nothing is converted: OpenGL ES can only be relied on for RGBA
#ifdef __ANDROID__
constexpr GLenum Order = GL_RGBA, Type = GL_UNSIGNED_BYTE;
constexpr QImage::Format Format = QImage::Format_RGBA8888_Premultiplied;
#else
constexpr GLenum Order = GL_BGRA, Type = GL_UNSIGNED_INT_8_8_8_8_REV;
constexpr QImage::Format Format = QImage::Format_ARGB32_Premultiplied;
#endif

qsizetype Bytes(QSize s) { return qsizetype(s.width()) * s.height() * 4; }
}

bool LaterPicture::possible(QOpenGLContext* ctx) const
{
    const QSurfaceFormat f = ctx->format();
    return !broken && f.version() >= (ctx->isOpenGLES() ? qMakePair(3, 0) : qMakePair(3, 2));
}

bool LaterPicture::send(QOpenGLContext* ctx, QSize pixels)
{
    if (!possible(ctx)) return false;
    drop(ctx);
    QOpenGLExtraFunctions* f = ctx->extraFunctions();
    while (f->glGetError() != GL_NO_ERROR && ctx->isValid()) {}   // (only what happens in here counts)
    if (!buffer) f->glGenBuffers(1, &buffer);
    f->glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
    f->glBufferData(GL_PIXEL_PACK_BUFFER, Bytes(pixels), nullptr, GL_STREAM_READ);
    f->glPixelStorei(GL_PACK_ALIGNMENT, 4);
    f->glReadPixels(0, 0, pixels.width(), pixels.height(), Order, Type, nullptr);
    f->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    if (f->glGetError() == GL_NO_ERROR) fence = f->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!fence) { broken = true; return false; }
    f->glFlush();   // (or the chip might not start before the next tick)
    size = pixels;
    looks = 0;
    return true;
}

LaterPicture::Next LaterPicture::look(QOpenGLContext* ctx, QSize wanted)
{
    const GLenum said = ctx->extraFunctions()->glClientWaitSync(GLsync(fence), GL_SYNC_FLUSH_COMMANDS_BIT, 0);
    const Fence is = said == GL_TIMEOUT_EXPIRED ? Fence::Waiting : said == GL_WAIT_FAILED ? Fence::Broken : Fence::Passed;
    const Next next = NextFor(size, wanted, is, looks++);
    if (next == Next::GiveUp) broken = true;
    if (next == Next::GiveUp || next == Next::Drop) drop(ctx);
    return next;
}

QImage LaterPicture::take(QOpenGLContext* ctx)
{
    QOpenGLExtraFunctions* f = ctx->extraFunctions();
    QImage image(size, Format);
    f->glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
    const auto* from = static_cast<const uchar*>(f->glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, Bytes(size), GL_MAP_READ_BIT));
    if (from && !image.isNull())
    {
        // (OpenGL's first row is the lowest)
        const qsizetype row = qsizetype(size.width()) * 4;
        for (int y = 0; y < size.height(); y++) std::memcpy(image.scanLine(size.height() - 1 - y), from + y * row, size_t(row));
    }
    // (unmapping says whether the bytes were lost meanwhile)
    const bool whole = from && f->glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    f->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    drop(ctx);
    if (whole) return image;
    broken = true;
    return {};
}

void LaterPicture::drop(QOpenGLContext* ctx)
{
    if (fence) ctx->extraFunctions()->glDeleteSync(GLsync(fence));
    fence = nullptr;
}

void LaterPicture::free(QOpenGLContext* ctx)
{
    drop(ctx);
    if (buffer) ctx->extraFunctions()->glDeleteBuffers(1, &buffer);
    buffer = 0;
}
