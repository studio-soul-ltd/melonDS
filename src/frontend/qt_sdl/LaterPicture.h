/*
    Duotone: a picture read back from the graphics chip one tick later (GPL-3.0, same as melonDS). PlacePicture.cpp's;
    Duotone's docs/EMULATOR_BATTLE_UI.md "The place behind the team preview".

    Reading a picture back at once makes the GUI thread wait until the chip has drawn it. Here the chip copies it
    into a buffer of its own and a fence says when that is done: send() after drawing, look() on the next ticks,
    take() once it is Ready. Nothing in here waits.

    A picture that comes too late for its window (resized meanwhile) is dropped, and one whose fence never comes is
    given up. The caller then reads as it always did (OffscreenGl::readBack), as it does where there are no fences.
*/
#ifndef LATERPICTURE_H
#define LATERPICTURE_H

#include <QImage>
#include <QSize>

class QOpenGLContext;

class LaterPicture
{
public:
    enum class Fence { Waiting, Passed, Broken };
    enum class Next { Keep, Take, Drop, GiveUp };
    static constexpr int MostLooks = 30;   // half a second of ticks
    // What to do with a picture of `size`, looked at `looks` times before, for a page that is `wanted` now
    static Next NextFor(QSize size, QSize wanted, Fence fence, int looks)
    {
        if (fence == Fence::Broken) return Next::GiveUp;
        if (size != wanted) return Next::Drop;
        if (fence == Fence::Passed) return Next::Take;
        return looks >= MostLooks ? Next::GiveUp : Next::Keep;
    }

    LaterPicture() = default;
    LaterPicture(const LaterPicture&) = delete;
    LaterPicture& operator=(const LaterPicture&) = delete;

    // Everything below but lose() needs the context current.

    // This context has buffers and fences, and none has failed
    bool possible(QOpenGLContext* ctx) const;
    // The bound framebuffer's picture, `size` pixels, is on its way. False: it isn't (read it the old way)
    bool send(QOpenGLContext* ctx, QSize size);
    bool pending() const { return fence != nullptr; }
    // Drop and GiveUp have dropped it already
    Next look(QOpenGLContext* ctx, QSize wanted);
    // The picture (after look() said Take); null: it couldn't be read, and is given up
    QImage take(QOpenGLContext* ctx);
    void free(QOpenGLContext* ctx);
    // The context is gone and everything in it: forgotten without a call into OpenGL
    void lose() { fence = nullptr; buffer = 0; }

private:
    void drop(QOpenGLContext* ctx);

    void* fence = nullptr;    // a GLsync
    unsigned buffer = 0;
    QSize size;
    int looks = 0;
    bool broken = false;      // a fence or a buffer failed here: not tried again
};

#endif
