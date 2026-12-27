#include "DeviceFacts.h"

#include <QElapsedTimer>
#include <QLocale>
#include <QTime>
#include <SDL2/SDL.h>

namespace DeviceFacts
{
Battery ReadBattery()
{
#ifdef __ANDROID__
    return {};   // (Android's SDL is our small stand-in, without this: it needs Android's own BatteryManager)
#else
    static QElapsedTimer since;
    static Battery last;
    if (since.isValid() && since.elapsed() < 20000) return last;
    since.start();
    int percent = -1;
    const SDL_PowerState state = SDL_GetPowerInfo(nullptr, &percent);
    last = Battery();
    if (state != SDL_POWERSTATE_UNKNOWN && state != SDL_POWERSTATE_NO_BATTERY)
    {
        last.percent = percent;
        last.charging = state != SDL_POWERSTATE_ON_BATTERY;
    }
    return last;
#endif
}

QString Clock()
{
    static const bool twelve = QLocale::system().timeFormat(QLocale::ShortFormat).contains("ap", Qt::CaseInsensitive);
    const QTime now = QTime::currentTime();
    if (!twelve) return now.toString("H:mm");
    return QString("%1:%2").arg((now.hour() + 11) % 12 + 1).arg(now.minute(), 2, 10, QChar('0'));
}
}
