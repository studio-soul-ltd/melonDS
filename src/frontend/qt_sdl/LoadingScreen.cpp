/*
    Duotone: the quick start's loading screen, "Continuing..." (GPL-3.0, same as melonDS).
    LoadingScreen.h.
*/
#include "LoadingScreen.h"

#include <algorithm>

#include <QDateTime>
#include <QDir>

#include "PanelStyle.h"

using namespace melonDS;

bool LoadingScreen::step(bool onMap, bool battle)
{
    if (!isUp) return false;
    frameCount++;
    if (onMap) onMapFrames++;
    else onMapFrames = 0;
    if (onMapFrames > 20 || frameCount > 5400 || battle)
    {
        isUp = false;
        fadeClock.start();   // fade into the game: the cover fades out (paint)
        return true;
    }
    return false;
}

void LoadingScreen::drive(u32& mask, bool inField) const
{
    const u32 BtnA = 1 << 0;
    mask = 0xFFF;
    if (!inField && frameCount % 12 < 4) mask &= ~BtnA;
}

void LoadingScreen::paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool)
{
    const int winW = int(c.screen.width()), winH = int(c.screen.height());
    if (isUp) { paintCover(p, winW, winH, host); return; }
    if (!fadeClock.isValid()) return;
    const qreal t = fadeClock.elapsed() / 700.0;   // (0.7 s, eased)
    if (t >= 1) { fadeClock.invalidate(); return; }
    p.save();
    p.setOpacity(1 - t * t * (3 - 2 * t));
    paintCover(p, winW, winH, host);
    p.restore();
}

// The cover (the user liked it, 2026-11-25): everything sized by the window's shorter side, so it
// looks the same on a PC window, a phone held sideways or upright
void LoadingScreen::paintCover(QPainter& p, int winW, int winH, MenuHost& host)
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
    PanelStyle::Spinner(p, QPointF(winW / 2.0, winH / 2.0 + m * 0.2), m * 0.035);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, std::max(12, m / 22));
    p.setFont(font);
    int dots = int(QDateTime::currentMSecsSinceEpoch() / 350 % 4);
    PanelStyle::OutlinedText(p, QRect(0, winH / 2 + int(m * 0.26), winW, m / 10), Qt::AlignCenter,
                             QString("Continuing") + QString(".").repeated(dots), PanelStyle::Duo::Pastel, PanelStyle::Duo::Edge);
}

QJsonObject LoadingScreen::state() const
{
    return QJsonObject{{"name", "loading"}, {"up", isUp}, {"fading", fadeClock.isValid()}, {"frames", frameCount}, {"on_map", onMapFrames}};
}

QString LoadingScreen::act(MenuHost&, const QJsonObject& args)
{
    return QString("the loading screen has no act '%1' (it ends on the map)").arg(args["act"].toString());
}
