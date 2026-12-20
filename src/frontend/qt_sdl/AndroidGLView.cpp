/*
    Duotone Android build: see AndroidGLView.h.
*/

#include "AndroidGLView.h"
#include "IronFx.h"
#include "DeviceInfo.h"

#include <QCoreApplication>
#include <QLineF>
#include <QMetaObject>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <QPainter>
#include <QThread>

#include <atomic>
#include <string>

// glad (compiled as C in glad.c): declared here by hand, without glad.h, whose macros clash
// with Qt's OpenGL headers
extern "C" {
typedef void* (*IronGLADloadproc)(const char* name);
int gladLoadGLLoader(IronGLADloadproc);
extern void* glad_glTexStorage2D;
extern void* glad_glTexStorage3D;
extern void* glad_glProgramBinary;
extern void* glad_glGetProgramBinary;
extern void* glad_glProgramParameteri;
extern void* glad_glClearDepthf;
extern void* glad_glDepthRangef;
extern void* glad_glColorMaski;
extern void* glad_glMapBufferRange;
extern void* glad_glInvalidateFramebuffer;
}

#ifndef GL_SYNC_GPU_COMMANDS_COMPLETE   // OpenGL ES 3.0 (Qt's headers may stop at ES 2)
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#endif
#ifndef GL_TIMEOUT_IGNORED
#define GL_TIMEOUT_IGNORED 0xFFFFFFFFFFFFFFFFull
#endif

namespace AndroidGL
{
namespace
{
// end of the renderer's last frame: the view's GPU work waits for it (no CPU stall)
std::atomic<GLsync> frameFence {nullptr};

const char* kVS = R"(#version 300 es
in vec2 aPos;
in vec2 aUV;
out vec2 vUV;
void main() { vUV = aUV; gl_Position = vec4(aPos, 0.0, 1.0); }
)";
// the renderer's output is stored B, G, R (melonDS's screen shader swaps it too)
const char* kFS = R"(#version 300 es
precision mediump float;
uniform sampler2D uTex;
in vec2 vUV;
out vec4 oColor;
void main() { vec4 p = texture(uTex, vUV); oColor = vec4(p.bgr, 1.0); }
)";

class View : public QOpenGLWidget, protected QOpenGLExtraFunctions
{
public:
    View(QWidget* parent, Owner* owner) : QOpenGLWidget(parent), owner(owner)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);   // touches go to the screen panel
    }

protected:
    void initializeGL() override
    {
        initializeOpenGLFunctions();
        prog.addShaderFromSourceCode(QOpenGLShader::Vertex, kVS);
        prog.addShaderFromSourceCode(QOpenGLShader::Fragment, kFS);
        prog.bindAttributeLocation("aPos", 0);
        prog.bindAttributeLocation("aUV", 1);
        prog.link();
    }

    void paintGL() override
    {
        QPainter p(this);
        Frame f;
        bool drawn = false;
        if (owner->androidFrame(f) && f.texture && prog.isLinked())
        {
            p.beginNativePainting();
            if (GLsync fence = frameFence.exchange(nullptr))
            {
                glWaitSync(fence, 0, GL_TIMEOUT_IGNORED);   // GPU-side: the frame is finished
                glDeleteSync(fence);
            }
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            glDisable(GL_BLEND);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_SCISSOR_TEST);
            glDisable(GL_STENCIL_TEST);
            prog.bind();
            prog.setUniformValue("uTex", 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, f.texture);
            GLint filt = f.filter ? GL_LINEAR : GL_NEAREST;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
            const float pad = 1.f / (192 * 2 + 2);   // the output holds both screens, 2 rows apart
            float w = width(), h = height();
            for (int i = 0; i < f.count && i < 2; i++)
            {
                float v0 = f.kind[i] == 0 ? 0.f : 0.5f + pad, v1 = f.kind[i] == 0 ? 0.5f - pad : 1.f;
                QPointF c[4] = {f.trans[i].map(QPointF(0, 0)), f.trans[i].map(QPointF(256, 0)),
                                f.trans[i].map(QPointF(0, 192)), f.trans[i].map(QPointF(256, 192))};
                float pos[8], uv[8] = {0, v0, 1, v0, 0, v1, 1, v1};
                for (int k = 0; k < 4; k++)
                {
                    pos[k * 2] = float(c[k].x() / w * 2 - 1);
                    pos[k * 2 + 1] = float(1 - c[k].y() / h * 2);
                }
                // Duotone: a screen effect running (IronFx.h): the top screen through its program
                IronFx::Params fx;
                const float qw = float(QLineF(c[0], c[1]).length()), qh = float(QLineF(c[0], c[2]).length());
                QOpenGLShaderProgram* use = &prog;
                if (f.kind[i] == 0 && qh > 0 && IronFx::Current(qw / qh, fx) && fxReady())
                {
                    use = &fxProg;
                    const float dpr = float(devicePixelRatioF());
                    fxProg.bind();
                    fxProg.setUniformValue("uTex", 0);
                    fxProg.setUniformValue("ScreenTex", 0);
                    fxProg.setUniformValue("duo_time", fx.time);
                    fxProg.setUniformValue("duo_resolution", qw * dpr, qh * dpr);
                    fxProg.setUniformValue("duo_scene_size", qw * dpr, qh * dpr);
                    fxProg.setUniformValue("duo_progress", fx.progress);
                    fxProg.setUniformValue("duo_focus", fx.focusX, fx.focusY);
                    fxProg.setUniformValue("duo_color", fx.color[0], fx.color[1], fx.color[2], fx.color[3]);
                    fxProg.setUniformValue("duo_strength", fx.strength);
                    fxProg.setUniformValue("duo_effect", fx.effect);
                    fxProg.setUniformValueArray("duo_spots", &fx.spots[0][0], IronFx::MaxSpots, 4);
                    fxProg.setUniformValueArray("duo_spot_info", &fx.spotInfo[0][0], IronFx::MaxSpots, 4);
                }
                use->enableAttributeArray(0);
                use->enableAttributeArray(1);
                use->setAttributeArray(0, GL_FLOAT, pos, 2);
                use->setAttributeArray(1, GL_FLOAT, uv, 2);
                glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                if (use != &prog) prog.bind();
            }
            prog.disableAttributeArray(0);
            prog.disableAttributeArray(1);
            prog.release();
            glBindTexture(GL_TEXTURE_2D, 0);
            p.endNativePainting();
            drawn = true;
        }
        owner->paintContent(p, rect(), drawn);
    }

private:
    Owner* owner;
    QOpenGLShaderProgram prog;
    // Duotone: the screen effect's program (IronFx.h), built on first use and again when the
    // shader files change (checked every ~30 frames while an effect runs)
    QOpenGLShaderProgram fxProg;
    long long fxStamp = -1;
    int fxPoll = 0;
    bool fxOk = false;
    bool fxReady()
    {
        if (fxOk && --fxPoll > 0) return true;
        fxPoll = 30;
        long long stamp = IronFx::FilesStamp();
        if (stamp == fxStamp) return fxOk;
        fxStamp = stamp;
        std::string error;
        std::string fs = IronFx::BuildFragment(true, "vUV", error);
        if (fs.empty()) { IronFx::ReportError(error); return fxOk; }
        fxProg.removeAllShaders();
        bool ok = fxProg.addShaderFromSourceCode(QOpenGLShader::Vertex, kVS)
                  && fxProg.addShaderFromSourceCode(QOpenGLShader::Fragment, QByteArray::fromStdString(fs));
        fxProg.bindAttributeLocation("aPos", 0);
        fxProg.bindAttributeLocation("aUV", 1);
        ok = ok && fxProg.link();
        if (!ok) IronFx::ReportError("effect shaders: " + fxProg.log().toStdString());
        fxOk = ok;
        return fxOk;
    }
};

QOpenGLContext* emuContext = nullptr;
QOffscreenSurface* emuSurface = nullptr;
}

QWidget* CreateView(QWidget* parent, Owner* owner) { return new View(parent, owner); }

void RequestPaint(QWidget* view)
{
    if (view) QMetaObject::invokeMethod(view, "update", Qt::QueuedConnection);
}

void PrepareSurface()
{
    // GUI thread (surfaces belong to it); the format of Qt's global share context, which every
    // OpenGL widget shares with (Qt::AA_ShareOpenGLContexts, set in main.cpp)
    if (emuSurface) return;
    QOpenGLContext* share = QOpenGLContext::globalShareContext();
    emuSurface = new QOffscreenSurface();
    if (share) emuSurface->setFormat(share->format());
    emuSurface->create();
}

bool InitEmuContext(QWidget*)
{
    QOpenGLContext* share = QOpenGLContext::globalShareContext();
    if (!share || !emuSurface) return false;
    if (!emuContext)
    {
        emuContext = new QOpenGLContext();
        emuContext->setFormat(share->format());
        emuContext->setShareContext(share);
        if (!emuContext->create()) { delete emuContext; emuContext = nullptr; return false; }
    }
    if (!emuContext->makeCurrent(emuSurface)) return false;

    static QOpenGLContext* loading;
    loading = emuContext;
    if (!gladLoadGLLoader([](const char* n) -> void* { return (void*)loading->getProcAddress(n); }))
        return false;
    // glad loads by the version string (OpenGL ES 3.x reads as 3.x): the renderer also uses
    // functions desktop GL only got later; ES has them
    struct { void** ptr; const char* name; } extra[] = {
        {&glad_glTexStorage2D, "glTexStorage2D"}, {&glad_glTexStorage3D, "glTexStorage3D"},
        {&glad_glProgramBinary, "glProgramBinary"}, {&glad_glGetProgramBinary, "glGetProgramBinary"},
        {&glad_glProgramParameteri, "glProgramParameteri"}, {&glad_glClearDepthf, "glClearDepthf"},
        {&glad_glDepthRangef, "glDepthRangef"}, {&glad_glColorMaski, "glColorMaski"},
        {&glad_glMapBufferRange, "glMapBufferRange"}, {&glad_glInvalidateFramebuffer, "glInvalidateFramebuffer"}};
    for (auto& e : extra)
    {
        if (!*e.ptr) *e.ptr = (void*)emuContext->getProcAddress(e.name);
        if (!*e.ptr && std::string(e.name) == "glColorMaski")
            *e.ptr = (void*)emuContext->getProcAddress("glColorMaskiEXT");
    }
    // crash reports' device.txt: the GPU and its driver (DeviceInfo.h)
    DeviceInfo::NoteGpu(reinterpret_cast<const char*>(emuContext->functions()->glGetString(GL_RENDERER)),
                        reinterpret_cast<const char*>(emuContext->functions()->glGetString(GL_VERSION)));
    return true;
}

void DeinitEmuContext()
{
    if (emuContext) emuContext->doneCurrent();
}

void MakeCurrent()
{
    if (emuContext && emuSurface) emuContext->makeCurrent(emuSurface);
}

void Release()
{
    if (emuContext) emuContext->doneCurrent();
}

void FrameDone()
{
    // the view samples the renderer's texture from its own context: a fence marks the end of
    // this frame's GL work, and the view's GPU commands wait for it (glFinish stalled the
    // emulator thread every frame). Every emulated frame, drawn or not: the view may paint
    // any frame's texture (EmuThread::frontBuffer moves on every frame; PresentPacer.h)
    if (emuContext && QOpenGLContext::currentContext() == emuContext)
    {
        QOpenGLExtraFunctions* f = emuContext->extraFunctions();
        GLsync fence = f->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        f->glFlush();
        if (GLsync old = frameFence.exchange(fence)) f->glDeleteSync(old);   // not shown: skipped
    }
}
}
