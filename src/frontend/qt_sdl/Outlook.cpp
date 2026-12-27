/*
    Duotone: what lies behind a room's open ways out (Outlook.h).
*/
#include "Outlook.h"

#include <algorithm>

#include <QCoreApplication>
#include <QElapsedTimer>

#include "DuoStrings.h"
#include "OffscreenView.h"
#include "Platform.h"

using melonDS::Platform::Log;
using melonDS::Platform::LogLevel;
using View = melonDS::WorldLook::View;

namespace
{
// Makes one, then deletes itself. Holds nobody's Ask alive: when the room is left it stops.
class OutlookView : public OffscreenView
{
public:
    OutlookView(DuoRomLease* rom, const Outlook::Door& door, std::weak_ptr<Outlook::Ask> ask);
    ~OutlookView() override { releaseQuietly(); }

private:
    void tick() override;
    bool holds() const override { return outlook != nullptr; }
    void freeGpu() override {}      // (duo_outlook_draw leaves nothing there)
    void loseGpu() override {}
    void freeHandles() override { duo_outlook_free(outlook); outlook = nullptr; }
    void draw(Outlook::Ask& to);

    std::weak_ptr<Outlook::Ask> ask;
    DuoOutlook* outlook = nullptr;
    int zone;
    QElapsedTimer clock;
};

OutlookView::OutlookView(DuoRomLease* rom, const Outlook::Door& door, std::weak_ptr<Outlook::Ask> ask)
    : OffscreenView("Outlook"), ask(std::move(ask)), zone(door.zone)
{
    clock.start();
    const DuoOutlookDoor way {door.zone, door.season, {door.at[0], door.at[1], door.at[2]}, {door.out[0], door.out[1]}};
    outlook = duo_outlook_load(rom, &way);
    duo_rom_lease_drop(rom);
    if (!outlook) Log(LogLevel::Error, "Outlook: zone %d: %s\n", zone, DuoLastError().toUtf8().constData());
}

void OutlookView::tick()
{
    const std::shared_ptr<Outlook::Ask> to = ask.lock();
    const int status = to && outlook ? duo_outlook_status(outlook) : -1;
    if (status == 0) return;
    if (status > 0) draw(*to);
    else if (to && outlook) Log(LogLevel::Warn, "Outlook: zone %d: %s\n", zone, DuoTake(duo_outlook_error(outlook)).constData());
    finish();
}

void OutlookView::draw(Outlook::Ask& to)
{
    QString glName;
    bool noGl = false;
    const qint64 read = clock.elapsed();
    if (!contextReady(glName, noGl)) { Log(LogLevel::Warn, "Outlook: no OpenGL context\n"); return; }
    const qint64 ready = clock.elapsed();
    auto view = std::make_shared<View>();
    view->Picture.resize(size_t(View::Width) * View::Height * 8);
    DuoOutlookView camera {};
    const int drawn = duo_outlook_draw(outlook, OffscreenGl::Loader, gl.context(), view->Picture.data(), View::Width, View::Height, &camera);
    gl.done();
    if (drawn != 0) { Log(LogLevel::Warn, "Outlook: zone %d: %s\n", zone, DuoLastError().toUtf8().constData()); return; }
    for (int i = 0; i < 3; i++)
    {
        view->Eye[i] = camera.eye[i];
        for (int a = 0; a < 3; a++) view->Axes[a][i] = camera.axes[a][i];
    }
    for (int i = 0; i < 2; i++) { view->Scale[i] = camera.scale[i]; view->Range[i] = camera.range[i]; }
    for (int k = 0; k < 4; k++)
    {
        std::copy(camera.blown[k], camera.blown[k] + 4, view->Blown[k]);
        std::copy(camera.tints[k], camera.tints[k] + 3, view->Tints[k]);
    }
    view->Plenty = camera.plenty;
    view->Zone = camera.zone;
    to.put(std::move(view));
    Log(LogLevel::Info, "Outlook: zone %d looks out on zone %d (read %lld ms, context %lld ms, drawn %lld ms)\n", zone, camera.zone,
        (long long)read, (long long)(ready - read), (long long)(clock.elapsed() - ready));
}
}

namespace Outlook
{
std::shared_ptr<Ask> Look(DuoRomLease* rom, const Door& door)
{
    if (!rom) return nullptr;
    auto ask = std::make_shared<Ask>();
    // (a context belongs to the thread that made it: the GUI's)
    QMetaObject::invokeMethod(qApp, [rom, door, weak = std::weak_ptr<Ask>(ask)]() { new OutlookView(rom, door, weak); }, Qt::QueuedConnection);
    return ask;
}
}
