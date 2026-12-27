#include "DeviceFacts.h"

#include <mutex>

#include <QElapsedTimer>
#include <QLocale>
#ifdef __ANDROID__
#include <QCoreApplication>
#include <QJniObject>
#else
#include <SDL2/SDL.h>
#endif

namespace
{
DeviceFacts::Battery ask()
{
    DeviceFacts::Battery b;
#ifdef __ANDROID__
    // (our small stand-in for SDL there can't say: DuotoneDevice.java asks Android)
    const QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    const int said = QJniObject::callStaticMethod<jint>("com/duotone/melonds/DuotoneDevice", "battery", "(Landroid/content/Context;)I", ctx.object());
    if (said < 0) return b;
    b.percent = said % 1000;
    b.charging = said >= 1000;
#else
    int percent = -1;
    const SDL_PowerState state = SDL_GetPowerInfo(nullptr, &percent);
    if (state == SDL_POWERSTATE_UNKNOWN || state == SDL_POWERSTATE_NO_BATTERY) return b;
    b.percent = percent;
    b.charging = state != SDL_POWERSTATE_ON_BATTERY;
#endif
    return b;
}
}

namespace DeviceFacts
{
Battery ReadBattery()
{
    static std::mutex lock;   // (each window's game has a thread of its own)
    static QElapsedTimer since;
    static Battery last;
    const std::lock_guard<std::mutex> hold(lock);
    if (since.isValid() && since.elapsed() < 20000) return last;
    since.start();
    return last = ask();
}

QString Clock()
{
    static const bool twelve = QLocale::system().timeFormat(QLocale::ShortFormat).contains("ap", Qt::CaseInsensitive);
    return Written(QTime::currentTime(), twelve);
}
}
