/*
    Duotone: the quick start's loading screen, "Continuing..." (GPL-3.0, same as melonDS).
    LoadingScreen.h.
*/
#include "LoadingScreen.h"

#include <algorithm>

#include <QDateTime>
#include <QDir>

#include "EmuInstance.h"
#include "IronDebug.h"
#include "PanelStyle.h"

using namespace melonDS;

void LoadingScreen::frame(const AppFrame& f)
{
    if (!isUp) return;
    frameCount++;
    if (f.game.field) onMapFrames++;   // (field: on the map, its zone known, not in a battle)
    else onMapFrames = 0;
    if (onMapFrames > 20 || frameCount > 5400 || f.game.inBattle)
    {
        isUp = false;
        fadeClock.start();   // fade into the game: the cover fades out (paint), the sound fades in from silence
        if (f.inst) f.inst->ironFadeInStart = QDateTime::currentMSecsSinceEpoch();   // (real time: the sound plays in it)
        host.redraw();
        const char* why = onMapFrames > 20 ? "on the map" : "gave up";
        IronDebug::Event(f.instance, "panel", "quick start: %s after %d frames", why, frameCount);
        printf("Duotone: quick start %s after %d frames\n", why, frameCount);
    }
}

// No button at all, the player's own included (card gst1wl17, 2026-12-08). The A presses this used to
// make (every 12 frames until inField) date from the first quick start (2026-11-25), which pressed
// through the logos, the title and the main menu. Minutes later the ROM's boot hook
// (src/code/save/quick_continue.cpp, "Straight into the game") began queueing Continue's proc itself
// whenever quick start can run (SkipTitle on, so L + R is never held at boot), and Continue's proc
// goes on to the map with no input. The app check before it (AppSignal.cpp) is answered through its
// mailbox. So the presses only did harm: inField comes from a zone mailbox found by a RAM scan every
// 120 frames, so the map took input for up to ~2 s before they stopped, and an A there talked to
// whoever the player faced (the dev save's Gym cleaner said his after-battle line by itself).
// Anything that would wait for A under the cover (a save error message, say) is now shown to the
// player when the cover gives up (5400 frames) instead of being pressed through unseen.
// (LoadingScreen::buttons in the header: it takes them all.)

void LoadingScreen::paint(QPainter& p, const AppView& v)
{
    if (isUp) paintCover(p, v.winW, v.winH);
}

void LoadingScreen::paintFade(QPainter& p, int winW, int winH)
{
    if (isUp || !fadeClock.isValid()) return;
    const qreal t = fadeClock.elapsed() / 700.0;   // (0.7 s, eased)
    if (t >= 1) { fadeClock.invalidate(); return; }
    p.save();
    p.setOpacity(1 - t * t * (3 - 2 * t));
    paintCover(p, winW, winH);
    p.restore();
}

// The cover (the user liked it, 2026-11-25): everything sized by the window's shorter side, so it
// looks the same on a PC window, a phone held sideways or upright
void LoadingScreen::paintCover(QPainter& p, int winW, int winH)
{
    p.fillRect(QRect(0, 0, winW, winH), PanelStyle::Duo::Bg);
    if (!logoTried)
    {
        logoTried = true;
        QDir dir(QString::fromStdString(host.dataDir() + "/../assets/logos"));
        for (const QString& f : PanelStyle::LogoFiles(dir))
        {
            logo = QImage(dir.filePath(f)).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            if (!logo.isNull()) break;
        }
    }
    const int m = std::min(winW, winH);
    if (!logo.isNull())
    {
        const int lw = int(std::min(winW * 0.6, m * 0.9));
        if (logoScaled.width() != lw) logoScaled = logo.scaledToWidth(lw, Qt::SmoothTransformation);
        p.drawImage(QPoint((winW - logoScaled.width()) / 2, winH / 2 - logoScaled.height() / 2 - m / 12), logoScaled);
    }
    const qint64 now = host.clock().nowMs();
    PanelStyle::Spinner(p, QPointF(winW / 2.0, winH / 2.0 + m * 0.2), m * 0.035, now);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, std::max(12, m / 22));
    p.setFont(font);
    int dots = int(now / 350 % 4);
    PanelStyle::OutlinedText(p, QRect(0, winH / 2 + int(m * 0.26), winW, m / 10), Qt::AlignCenter,
                             QString("Continuing") + QString(".").repeated(dots), PanelStyle::Duo::Pastel, PanelStyle::Duo::Edge);
}

QJsonObject LoadingScreen::state() const
{
    return QJsonObject{{"name", "loading"}, {"up", isUp}, {"fading", fadeClock.isValid()}, {"frames", frameCount}, {"on_map", onMapFrames}};
}

QString LoadingScreen::act(const QJsonObject& args)
{
    return QString("the loading screen has no act '%1' (it ends on the map)").arg(args["act"].toString());
}
