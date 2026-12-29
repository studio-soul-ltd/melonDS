/*
    Duotone: the world effects on a place the engine library drew, the unit tests (PlaceWorld.h; Duotone
    docs/EMULATOR_BATTLE_UI.md "The place behind the team preview"). On a real context without a window, where this
    machine has one, with a picture, a depth and a look of the tests' own (no ROM, not the shipped shader):
      - the look gets the picture the right way up with its colours in order, and what it gives back lands in the same
        place; the glow too;
      - each pixel's distance and its place in the world are the camera's; where nothing was drawn is sky;
      - the numbers that run on move with the seconds, the others don't; whom the camera is on arrives;
      - another size works; after the context is lost a new one works;
      - a look that doesn't compile: the picture is as it was, error() says why, and it isn't tried again.

        cmake --build <build> --target duotone-placeworld-tests && <build>/duotone-placeworld-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include <QGuiApplication>
#include <QMatrix4x4>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

#include "OffscreenGl.h"
#include "PlaceWorld.h"
#include "duo_engine.h"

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

// What the tests' look shows, in duo_values[0].x
enum Shows { Colours, Distance, Where, Running, About, Glow };
constexpr float Reach = 200;        // `Distance`: full green
constexpr float Across = 64;        // `Where`: world units from black to full, about duo_values[1]

const char* const Look = R"(
vec3 duo_world(DuoPixel p)
{
    float shows = duo_values[0].x;
    if (shows < 0.5) return p.color;
    if (shows < 1.5) return p.sky ? vec3(1.0, 0.0, 0.0) : vec3(0.0, p.distance / 200.0, 0.0);
    if (shows < 2.5) return (p.world - duo_values[1].xyz) / 64.0 + 0.5;
    if (shows < 3.5) return duo_values[2].xyz;
    if (shows < 4.5) return duo_camera_target / 10.0;
    return texture(DuoGlowTex0, p.uv).rgb;
}
vec3 duo_glow_source(vec2 uv) { return texture(DuoSceneTex, uv).bgr; }
)";

PlaceLook Showing(Shows shows)
{
    PlaceLook look;
    look.source = Look;
    look.look.On = true;
    look.look.Glow = shows == Glow;
    look.look.Values[0][0] = float(shows);
    look.look.Values[2][1] = 0.6f;
    look.runs = {{2, 0, 0.1f}};
    return look;
}

// A picture with its depth and camera, as the library leaves them: orange with a blue corner at the bottom left; the
// left half something `Far` away, the right half nothing
class Place
{
public:
    static constexpr float Far = 80;

    Place(OffscreenGl& gl, QSize size) : f(gl.context()->extraFunctions()), size(size)
    {
        f->glGenFramebuffers(1, &fbo);
        f->glGenRenderbuffers(1, &depth);
        f->glBindRenderbuffer(GL_RENDERBUFFER, depth);
        f->glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size.width(), size.height());
        f->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        f->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);

        proj.perspective(40, float(size.width()) / float(size.height()), 1, 1000);
        view.lookAt(eye, {24, 0, -30}, {0, 1, 0});
        const QVector4D clip = proj * QVector4D(0, 0, -Far, 1);
        f->glDisable(GL_SCISSOR_TEST);
        f->glDepthMask(GL_TRUE);
        f->glClearDepthf(1);
        f->glClear(GL_DEPTH_BUFFER_BIT);
        f->glEnable(GL_SCISSOR_TEST);
        f->glScissor(0, 0, size.width() / 2, size.height());
        f->glClearDepthf(clip.z() / clip.w() * 0.5f + 0.5f);
        f->glClear(GL_DEPTH_BUFFER_BIT);

        gl.bind(size);
        f->glDisable(GL_SCISSOR_TEST);
        f->glClearColor(1, 0.5f, 0, 1);
        f->glClear(GL_COLOR_BUFFER_BIT);
        f->glEnable(GL_SCISSOR_TEST);
        f->glScissor(0, 0, size.width() / 2, size.height() / 4);    // (from the bottom left)
        f->glClearColor(0, 0.25f, 1, 1);
        f->glClear(GL_COLOR_BUFFER_BIT);
        f->glDisable(GL_SCISSOR_TEST);
    }
    ~Place()
    {
        f->glDeleteFramebuffers(1, &fbo);
        f->glDeleteRenderbuffers(1, &depth);
    }

    DuoPlaceView seen() const
    {
        DuoPlaceView v {};
        memcpy(v.view, view.constData(), sizeof v.view);
        memcpy(v.proj, proj.constData(), sizeof v.proj);
        for (int i = 0; i < 3; i++) v.eye[i] = eye[i];
        v.framebuffer = fbo;
        v.w = size.width();
        v.h = size.height();
        return v;
    }
    // The world's place under a pixel of the left half (y from the top)
    QVector3D under(QPoint at) const
    {
        const float x = (float(at.x()) + 0.5f) / float(size.width()) * 2 - 1, y = 1 - (float(at.y()) + 0.5f) / float(size.height()) * 2;
        return view.inverted().map(QVector3D(x * Far / proj(0, 0), y * Far / proj(1, 1), -Far));
    }

private:
    QOpenGLExtraFunctions* f;
    QSize size;
    GLuint fbo = 0, depth = 0;
    QMatrix4x4 view, proj;
    const QVector3D eye {10, 40, 60};
};

bool Near(QColor is, float r, float g, float b, float off = 0.012f)
{
    return std::fabs(is.redF() - r) < off && std::fabs(is.greenF() - g) < off && std::fabs(is.blueF() - b) < off;
}

std::string Said(QColor c) { return " (" + c.name().toStdString() + ")"; }

// One picture by a PlaceWorld of its own
QImage Shown(OffscreenGl& gl, QSize size, const PlaceLook& look, PlaceWorld::Moment moment = {})
{
    PlaceWorld world;
    const Place place(gl, size);
    check(world.draw(gl.context(), look, place.seen(), moment, size), "it draws: " + world.error().toStdString());
    const QImage picture = gl.readBack();
    world.free(gl.context());
    return picture;
}

void Pictures(OffscreenGl& gl, QSize size)
{
    const int w = size.width(), h = size.height();
    const std::string at = " at " + std::to_string(w) + " x " + std::to_string(h);
    const QPoint left(w / 4, h / 4), right(w * 3 / 4, h / 4), corner(w / 4, h - h / 8), foot(w * 3 / 4, h - h / 8);

    const QImage same = Shown(gl, size, Showing(Colours));
    check(same.size() == size, "its own size" + at);
    check(Near(same.pixelColor(left), 1, 0.5f, 0) && Near(same.pixelColor(foot), 1, 0.5f, 0), "the picture's colours, in order" + at + Said(same.pixelColor(left)));
    check(Near(same.pixelColor(corner), 0, 0.25f, 1), "the right way up" + at + Said(same.pixelColor(corner)));

    const QImage far = Shown(gl, size, Showing(Distance));
    check(Near(far.pixelColor(left), 0, Place::Far / Reach, 0) && Near(far.pixelColor(corner), 0, Place::Far / Reach, 0), "how far it is" + at + Said(far.pixelColor(left)));
    check(Near(far.pixelColor(right), 1, 0, 0), "nothing there: sky" + at + Said(far.pixelColor(right)));

    const QImage glow = Shown(gl, size, Showing(Glow));
    check(Near(glow.pixelColor(right), 1, 0.5f, 0, 0.03f) && glow.pixelColor(w / 8, h - 2).blueF() > 0.8f, "the glow, the right way up" + at + Said(glow.pixelColor(w / 8, h - 2)));

    const Place asked(gl, size);
    for (const QPoint p : {left, corner, QPoint(3, 3)})
    {
        PlaceLook look = Showing(Where);
        const QVector3D is = asked.under(p);
        // (a little off the middle, so each axis has its own colour)
        const QVector3D off(8, -12, 20);
        for (int i = 0; i < 3; i++) look.look.Values[1][i] = is[i] - off[i];
        const QColor c = Shown(gl, size, look).pixelColor(p);
        check(Near(c, 0.5f + off.x() / Across, 0.5f + off.y() / Across, 0.5f + off.z() / Across), "its place in the world" + at + Said(c));
    }
}

void Moments(OffscreenGl& gl, QSize size)
{
    const PlaceLook runs = Showing(Running);
    PlaceWorld world;
    const Place place(gl, size);
    check(world.draw(gl.context(), runs, place.seen(), {2, {}}, size) && Near(gl.readBack().pixelColor(5, 5), 0.2f, 0.6f, 0), "after two seconds");
    gl.bind(size);
    check(world.draw(gl.context(), runs, place.seen(), {7, {}}, size) && Near(gl.readBack().pixelColor(5, 5), 0.7f, 0.6f, 0), "after seven: only what runs has moved");
    world.free(gl.context());
    check(Near(Shown(gl, size, Showing(About), {0, {2, 5, 8}}).pixelColor(5, 5), 0.2f, 0.5f, 0.8f), "whom the camera is on");
}

void Wrong(OffscreenGl& gl, QSize size)
{
    PlaceLook bad = Showing(Colours);
    bad.source = "vec3 duo_world(DuoPixel p) { return nothing_of_the_kind; }\nvec3 duo_glow_source(vec2 uv) { return vec3(0.0); }\n";
    PlaceWorld world;
    const Place place(gl, size);
    check(!world.draw(gl.context(), bad, place.seen(), {}, size) && world.error().startsWith("the world shader: "), "a look that doesn't compile says so");
    check(!world.draw(gl.context(), Showing(Distance), place.seen(), {}, size), "... and isn't tried again");
    const QImage picture = gl.readBack();
    check(Near(picture.pixelColor(size.width() - 5, 5), 1, 0.5f, 0) && Near(picture.pixelColor(5, size.height() - 5), 0, 0.25f, 1), "... the picture is as it was");
    world.free(gl.context());
}

void Everything()
{
    OffscreenGl gl;
    QString name;
    if (!gl.make(qApp, name)) { printf("no OpenGL here: nothing drawn, nothing checked\n"); return; }
    printf("OpenGL: %s\n", name.toUtf8().constData());
    const QSize size(320, 180);
    Pictures(gl, size);
    Pictures(gl, {234, 108});
    Moments(gl, size);
    Wrong(gl, size);

    // one of them through a resize, then a lost context
    PlaceWorld world;
    const PlaceLook look = Showing(Distance);
    for (const QSize s : {size, size * 2})
    {
        const Place place(gl, s);
        check(world.draw(gl.context(), look, place.seen(), {}, s) && Near(gl.readBack().pixelColor(s.width() / 4, s.height() - 3), 0, Place::Far / Reach, 0), "the same one at " + std::to_string(s.width()));
    }
    check(gl.context()->functions()->glGetError() == GL_NO_ERROR, "OpenGL has nothing to complain about");
    world.lose();
    gl.drop();
    if (!gl.make(qApp, name)) { check(false, "a second context"); return; }
    {
        const Place place(gl, size);
        check(world.draw(gl.context(), look, place.seen(), {}, size) && Near(gl.readBack().pixelColor(5, 5), 0, Place::Far / Reach, 0), "a new context: it works again");
        check(gl.context()->functions()->glGetError() == GL_NO_ERROR, "... without a complaint");
    }
    world.free(gl.context());
}
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    Everything();
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
