/*
    Duotone: the quick start's loading screen, "Continuing..." (GPL-3.0, same as melonDS).
    LoadingScreen.h.
*/
#include "LoadingScreen.h"

#include <algorithm>

#include <QDateTime>
#include <QDir>

#include "DsRam.h"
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

// Whether the game's proc chain holds Continue's proc. GFL proc manager at *0x02141858 (Duotone's
// src/code/save/quick_continue.cpp): +8 the first proc; a proc: +0 its functions, +4 its overlay,
// +0x1C its child. Continue = overlay 162's functions 0x021A1920 (the proc the boot queues for a save
// with a game). Traced 2026-12-08 on the dev save: boot proc 0x02092BF4 (child: the app check), then
// Continue (frames 303-499), then the game itself (0x02090010) takes Continue's place.
static bool ContinueRunning(NDS* nds)
{
    constexpr u32 ProcMgr = 0x02141858, ContinueFuncs = 0x021A1920, ContinueOverlay = 162;
    auto inRam = [](u32 a) { return a >= 0x02000000 && a < 0x02400000; };
    u32 proc = Rd32(nds, ProcMgr);
    if (!inRam(proc)) return false;
    proc = Rd32(nds, proc + 8);
    for (int depth = 0; depth < 8 && inRam(proc); depth++, proc = Rd32(nds, proc + 0x1C))
        if (Rd32(nds, proc) == ContinueFuncs && Rd32(nds, proc + 4) == ContinueOverlay) return true;
    return false;
}

// No press may ever reach the map (card gst1wl17): an A on the map talks to whoever the player
// faces, so a save made facing a person, a sign or an item ball ran its script by itself. Stopping at
// inField alone left a gap: the zone mailbox is found by a RAM scan only every 120 frames, so the map
// took input for up to ~2 s before inField. The map can only follow Continue's proc (it takes its
// place), so once Continue has run and gone, A stops for good; the game's map proc starts with A
// already up, so nothing pressed earlier counts as a new press on the map. Until Continue shows, A
// goes on as before (anything the game shows first); inField stays as a second stop.
void LoadingScreen::drive(NDS* nds, u32& mask, bool inField)
{
    const u32 BtnA = 1 << 0;
    const bool continueNow = ContinueRunning(nds);
    if (continueNow) continueSeen = true;
    else if (continueSeen) continueGone = true;
    mask = 0xFFF;
    if (!continueGone && !inField && frameCount % 12 < 4) mask &= ~BtnA;
}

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

QString LoadingScreen::act(const QJsonObject& args)
{
    return QString("the loading screen has no act '%1' (it ends on the map)").arg(args["act"].toString());
}
