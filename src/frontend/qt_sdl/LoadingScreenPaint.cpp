/*
    Duotone: the loading cover's painting (GPL-3.0, same as melonDS).
    LoadingScreen.h.
*/
#include "LoadingScreen.h"

#include <algorithm>

#include <QDir>

#include "LoadingLook.h"
#include "PanelStyle.h"

void LoadingScreen::loadLogo()
{
    if (logoTried) return;
    logoTried = true;
    QDir dir(QString::fromStdString(host.dataDir() + "/../assets/logos"));
    for (const QString& f : PanelStyle::LogoFiles(dir))
    {
        logo = QImage(dir.filePath(f)).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (!logo.isNull()) break;
    }
}

void LoadingScreen::paintCover(QPainter& p, int winW, int winH)
{
    loadLogo();
    if (art) LoadingLook::Paint(p, QRectF(0, 0, winW, winH), *art, {logo, runs, stepNow(), rosa, !isUp});
    else paintToday(p, winW, winH);
}

// Today's cover (the user liked it, 2026-11-25): everything sized by the window's shorter side, so it
// looks the same on a PC window, a phone held sideways or upright
void LoadingScreen::paintToday(QPainter& p, int winW, int winH)
{
    p.fillRect(QRect(0, 0, winW, winH), PanelStyle::Duo::Bg);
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
