#include "KyuremStage.h"

#include <mutex>

#include <QCoreApplication>
#include <QMetaObject>
#include <QObject>

#include "KyuremView.h"

namespace
{
// Developers: the other answer to TitleScreen's TitleCamera, for its picture
bool StandsForATest()
{
#ifndef IRON_RELEASE
    return qEnvironmentVariableIsSet("IRON_KYUREM_STANDS");
#else
    return false;
#endif
}
}

struct KyuremStage::Shared
{
    explicit Shared(Camera camera) : camera(camera) {}
    const Camera camera;
    mutable std::mutex lock;   // everything but `view`
    bool wanted = false;
    State state = State::Away;
    QSize size{1280, 720};     // (until the window's paint has said)
    QImage frame;
    QObject* view = nullptr;   // the GUI thread's alone

    // On the GUI thread: he is made or goes, as is wanted by now
    static void Settle(const std::shared_ptr<Shared>& s, const QString& dir)
    {
        bool on;
        QSize size;
        {
            std::lock_guard<std::mutex> held(s->lock);
            on = s->wanted;
            size = s->size;
        }
        if (!on && s->view) { s->view->deleteLater(); s->view = nullptr; }
        if (on && !s->view)
        {
            s->view = Kyurem::Available(dir) && !qEnvironmentVariableIsSet("IRON_NO_KYUREM") ? Kyurem::Create(dir, qApp, [s]() { Drew(s); }) : nullptr;
            if (s->view && !Kyurem::Works(s->view)) { delete s->view; s->view = nullptr; }
            if (s->view)
            {
                Kyurem::SetSize(s->view, size);
                if (s->camera == Camera::Stands || StandsForATest()) Kyurem::Stand(s->view);
                QObject::connect(qApp, &QCoreApplication::aboutToQuit, s->view, &QObject::deleteLater);   // (before OpenGL goes)
            }
        }
        std::lock_guard<std::mutex> held(s->lock);
        if (!s->view) { s->frame = QImage(); s->state = on ? State::Cannot : State::Away; }
    }

    static void Drew(const std::shared_ptr<Shared>& s)
    {
        if (!s->view) return;   // (his last frame, already on his way out)
        QSize size;
        {
            std::lock_guard<std::mutex> held(s->lock);
            s->frame = Kyurem::Frame(s->view);
            s->state = State::Here;
            size = s->size;
        }
        Kyurem::SetSize(s->view, size);
    }
};

KyuremStage::KyuremStage(Camera camera) : shared(std::make_shared<Shared>(camera)) {}
KyuremStage::~KyuremStage() { want(QString(), false); }

void KyuremStage::want(const QString& dir, bool on)
{
    {
        std::lock_guard<std::mutex> held(shared->lock);
        if (shared->wanted == on) return;
        shared->wanted = on;
        shared->state = on ? State::Coming : State::Away;
    }
    if (qApp) QMetaObject::invokeMethod(qApp, [s = shared, dir]() { Shared::Settle(s, dir); }, Qt::QueuedConnection);
}

void KyuremStage::size(QSize pixels)
{
    std::lock_guard<std::mutex> held(shared->lock);
    shared->size = pixels;
}

KyuremStage::State KyuremStage::state() const
{
    std::lock_guard<std::mutex> held(shared->lock);
    return shared->state;
}

QImage KyuremStage::frame() const
{
    std::lock_guard<std::mutex> held(shared->lock);
    return shared->state == State::Here ? shared->frame : QImage();
}
