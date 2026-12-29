/*
    Duotone: the place behind the team preview, how it is sized and read back, the unit tests (PlaceSize.h,
    LaterPicture.h; Duotone docs/EMULATOR_BATTLE_UI.md "The place behind the team preview"):
      - the size: a computer starts finer than the window and a phone at its own size; the first pictures don't
        count and one slow picture among quick ones changes nothing; too slow is a step down, to the window's own
        size before anything softer, and never under the fewest pixels; once found or fixed it never changes, and
        it follows a resized window without going over the most pixels;
      - a picture on its way: kept while it isn't there, taken when it is, dropped after a resize, given up when it
        never comes or its fence fails;
      - on a real context without a window, where this machine has one: the same picture both ways, the same way up,
        with the same colours, at its own size and brought down; a resize drops one on its way; after the context
        is lost a new one works.

        cmake --build <build> --target duotone-placepicture-tests && <build>/duotone-placepicture-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOpenGLFunctions>

#include "LaterPicture.h"
#include "OffscreenGl.h"
#include "PlaceSize.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what.c_str());
}

const QSize Desk(1920, 1080), Phone(2340, 1080);

// `n` pictures of `ms` each; whether one of them was the step down
bool Took(PlaceSize& size, QSize window, double ms, int n = PlaceSize::Warming + PlaceSize::Judged)
{
    bool stepped = false;
    for (int i = 0; i < n; i++) stepped |= size.took(window, ms);
    return stepped;
}

void Sizes()
{
    PlaceSize desk(2), phone(1);
    check(desk.of(Desk) == Desk * 2, "a computer starts at twice the window");
    check(phone.of(Phone) == Phone, "a phone starts at the window's own size");
    check(PlaceSize(2).of({3840, 2160}) == QSize(3840, 2160), "a window with nearly the most pixels: its own size, not a smear");

    check(!Took(desk, Desk, 3) && !desk.judging() && desk.of(Desk) == Desk * 2, "quick enough: it stays");
    check(!Took(desk, Desk, 50, 100) && desk.of(Desk) == Desk * 2, "found: slow pictures later change nothing");

    PlaceSize spiky(2);
    for (double ms : {90.0, 60.0, 3.0, 40.0, 3.0, 3.0, 35.0, 3.0, 28.0}) check(!spiky.took(Desk, ms), "no step from slow ones among quick ones");
    check(!spiky.judging() && spiky.median == 3, "the median settles it");

    PlaceSize slow(2);
    double last = slow.finer(Desk);
    bool own = false;
    while (slow.judging())
    {
        const bool stepped = Took(slow, Desk, 30);
        const double now = slow.finer(Desk);
        check(stepped ? now < last : now == last, "each step is down");
        own |= now == 1;
        check(now <= 1 || now >= PlaceSize::FinerAtLeast, "never a little finer than the window");
        last = now;
    }
    const QSize least = slow.of(Desk);
    check(own, "the window's own size comes before anything softer");
    check(double(least.width()) * least.height() >= PlaceSize::FewestPixels * 0.99, "never under the fewest pixels");

    PlaceSize middling(2);
    while (middling.judging()) Took(middling, Desk, 8);
    check(middling.finer(Desk) == 1, "8 ms: too slow for finer than the window, fine for its own size");

    PlaceSize rested(2);
    Took(rested, Desk, 30);
    const QSize then = rested.of(Desk);
    rested.fix();
    check(!Took(rested, Desk, 90, 50) && rested.of(Desk) == then, "the camera rests: slow pictures change nothing any more");
    check(!Took(rested, Desk, 1, 50) && rested.of(Desk) == then, "... and quick ones don't bring it back up");

    check(desk.of({960, 540}) == QSize(1920, 1080), "a smaller window: still twice it");
    const QSize wide = desk.of({3000, 1500});
    check(double(wide.width()) * wide.height() <= PlaceSize::MostPixels, "a larger window: never over the most pixels");
}

void OnItsWay()
{
    using L = LaterPicture;
    check(L::NextFor(Desk, Desk, L::Fence::Waiting, 0) == L::Next::Keep, "not there yet: the picture that is up stays");
    check(L::NextFor(Desk, Desk, L::Fence::Passed, 3) == L::Next::Take, "there: taken");
    check(L::NextFor(Desk, Desk, L::Fence::Passed, L::MostLooks + 5) == L::Next::Take, "there at last: taken all the same");
    check(L::NextFor(Desk, Phone, L::Fence::Passed, 1) == L::Next::Drop, "resized meanwhile: dropped");
    check(L::NextFor(Desk, Phone, L::Fence::Waiting, 1) == L::Next::Drop, "resized, not there yet: dropped");
    check(L::NextFor(Desk, Desk, L::Fence::Waiting, L::MostLooks) == L::Next::GiveUp, "it never comes: given up");
    check(L::NextFor(Desk, Desk, L::Fence::Broken, 0) == L::Next::GiveUp, "the fence fails: given up");
}

// Something with no two corners alike, not see-through (as a place is drawn)
void Paint(OffscreenGl& gl, QSize size)
{
    gl.bind(size);
    QOpenGLFunctions* f = gl.context()->functions();
    f->glDisable(GL_SCISSOR_TEST);
    f->glClearColor(1, 0.5f, 0, 1);
    f->glClear(GL_COLOR_BUFFER_BIT);
    f->glEnable(GL_SCISSOR_TEST);
    f->glScissor(0, 0, size.width() / 2, size.height() / 4);   // (from the bottom left)
    f->glClearColor(0, 0.25f, 1, 1);
    f->glClear(GL_COLOR_BUFFER_BIT);
    f->glDisable(GL_SCISSOR_TEST);
}

// Looks until the chip is done (the page has its ticks for that)
LaterPicture::Next Wait(LaterPicture& late, OffscreenGl& gl, QSize wanted)
{
    LaterPicture::Next next = LaterPicture::Next::Keep;
    QElapsedTimer t;
    t.start();
    while (next == LaterPicture::Next::Keep && t.elapsed() < 5000)
    {
        gl.context()->functions()->glFinish();
        next = late.look(gl.context(), wanted);
    }
    return next;
}

void OnTheChip()
{
    OffscreenGl gl;
    LaterPicture late;
    QString name;
    if (!gl.make(qApp, name)) { printf("no OpenGL here: the pictures aren't compared\n"); return; }
    printf("OpenGL: %s\n", name.toUtf8().constData());
    check(late.possible(gl.context()), "this context has fences");
    const QSize size(300, 170);
    for (const QSize drawn : {size, size * 2})
    {
        const std::string how = drawn == size ? "at its own size" : "brought down";
        Paint(gl, drawn);
        const QImage now = gl.readBack(size);
        Paint(gl, drawn);
        gl.bringDown(size);
        check(late.send(gl.context(), size) && late.pending(), how + ": it is on its way");
        check(Wait(late, gl, size) == LaterPicture::Next::Take, how + ": it comes");
        const QImage then = late.take(gl.context());
        check(!late.pending(), how + ": taken once");
        check(then.size() == size && then == now, how + ": the same picture both ways");
        check(then.pixel(5, size.height() - 5) == qRgb(0, 64, 255) && then.pixel(5, 5) == qRgb(255, 128, 0), how + ": the right way up, the right colours");
    }
    Paint(gl, size);
    check(late.send(gl.context(), size), "another one");
    check(late.look(gl.context(), size * 2) == LaterPicture::Next::Drop && !late.pending(), "resized meanwhile: dropped");
    Paint(gl, size * 2);
    check(late.send(gl.context(), size * 2) && Wait(late, gl, size * 2) == LaterPicture::Next::Take, "the next one, at the new size, comes");
    check(late.take(gl.context()).size() == size * 2, "... with the new size");
    // the context goes with one on its way
    Paint(gl, size);
    check(late.send(gl.context(), size), "one more");
    late.lose();
    gl.drop();
    check(!late.pending(), "the context lost: nothing is on its way");
    if (!gl.make(qApp, name)) { check(false, "a second context"); return; }
    Paint(gl, size);
    check(late.send(gl.context(), size) && Wait(late, gl, size) == LaterPicture::Next::Take && !late.take(gl.context()).isNull(), "a new context: it works again");
    check(gl.context()->functions()->glGetError() == GL_NO_ERROR, "OpenGL has nothing to complain about");
    late.free(gl.context());
}
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    Sizes();
    OnItsWay();
    OnTheChip();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
