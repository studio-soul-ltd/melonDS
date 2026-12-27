/*
    Duotone: the title screen's overlay (GPL-3.0, same as melonDS). TitleScreen.h.
*/
#include "TitleScreen.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include <QDir>
#include <QFontMetricsF>

#include "NDS.h"
#include "PanelStyle.h"
#include "TitleLook.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "UiPage.h"

using namespace melonDS;

// The title screen's code (overlays 162, 264 and 331, at their load addresses; the field's
// overlay 36 loads over all three) with its 3D on the bottom screen (POWCNT1 bit 15 clear,
// engine A's DISPCNT BG0 = 3D on). Found from a title screen save state, 2026-11-21.
bool TitleScreen::read(const MenuReader& r)
{
    NDS* nds = r.nds;
    return r.rd32(0x0219CE80) == 0x2212B538 && r.rd32(0x021998C0) == 0x1C15B5F8 && r.rd32(0x021BEA20) == 0xB08DB5F0
        && !(nds->PowerControl9 & (1 << 15)) && (nds->GPU.GPU2D_A.DispCnt & 8);
}

// Moved from AppShell::frame (Refactor 6b step 6), where it ran right after Bianca's starter scene:
// not in a battle or its intro, not in her scene (GameScene::StarterScene, set from the same check).
void TitleScreen::frame(const AppFrame& f)
{
    const bool title = !f.game.inBattle && !f.game.battleLoaded && f.game.scene != GameScene::StarterScene
                       && read(MenuReader(f.nds, nullptr));
    if (title && !isUp) { host.showGameScreen(+2); isUp = true; host.redraw(); }
    else if (!title && isUp) { host.showGameScreen(-1); isUp = false; host.redraw(); }
    const RomArt* was = art;
    art = isUp ? UiLook::For(UiLook::Screen::Title, TouchControls::PhoneLayout()) : nullptr;
    if (art != was) kyurem.want(QString::fromStdString(host.dataDir() + "/kyurem/gltf"), art);
    if (isUp) host.redraw();   // "PRESS START" pulses
}

void TitleScreen::loadLogo()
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

int TitleScreen::pulse() const { return int(150 + 105 * (0.5 + 0.5 * std::sin(host.clock().nowMs() / 1000.0 * 3.2))); }

void TitleScreen::paint(QPainter& p, const AppView& v)
{
    loadLogo();
    alphaShown = pulse();
    if (art) paintLook(p, v);
    else paintToday(p, v);
}

void TitleScreen::paintLook(QPainter& p, const AppView& v)
{
    if (v.keeps()) kyurem.size((QSizeF(v.winW, v.winH) * PanelStyle::DeviceScale(p)).toSize());
    const TitleView view{logo, kyurem.state() != KyuremStage::State::Cannot, kyurem.frame(), alphaShown / 255.0};
    const UiPrompts start([this](int action) { return host.controlHint(action); }, {{{UiButton::Start}, ""}});
    TitleLook::Paint(p, QRectF(0, 0, v.winW, v.winH), TouchControls::PageRoom(v.winW, v.winH, UiPage::Low), *art, view, start);
}

void TitleScreen::paintToday(QPainter& p, const AppView& v)
{
    const int winW = v.winW, winH = v.winH;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
#ifdef __ANDROID__
    const QRectF safe = TouchControls::SafeArea(winW, winH);
#else
    const QRectF safe(0, 0, winW, winH);
#endif
    // the logo, top left (scaled once per size, smoothly)
    if (!logo.isNull())
    {
        // (left of Black Kyurem's raised claw)
        const int lw = int(std::min(safe.width() * 0.27, safe.height() * 0.30 * logo.width() / logo.height()));
        if (logoScaled.width() != lw)
            logoScaled = logo.scaledToWidth(lw, Qt::SmoothTransformation);
        const qreal m = safe.height() * 0.04;
        p.drawImage(QPointF(safe.left() + m, safe.top() + m), logoScaled);
    }
    // "PRESS START", bottom right (clear of the "Developed by GAME FREAK" line bottom left),
    // pulsing slowly like the game's
    const qreal unit = std::max(1.0, std::floor(winH / 192.0 * 0.8));
    QFont f = p.font();
    PanelStyle::SetGameFont(f, int(16 * unit));
    p.setFont(f);
    const int alpha = alphaShown;
    const QString txt = "PRESS START";
    QFontMetricsF fm(f);
    const qreal tw = fm.horizontalAdvance(txt), m = safe.height() * 0.05;
    QRectF tr(safe.right() - tw - m * 1.6, safe.bottom() - m - fm.height() * 1.6, tw, fm.height());
    const QPointF base(tr.left(), tr.top() + fm.ascent());
    // a dark outline (one font pixel all round) and a drop shadow, so it reads over the bright ice
    p.setPen(QColor(8, 16, 40, alpha));
    for (int dx = -1; dx <= 1; dx++)
        for (int dy = -1; dy <= 2; dy++)
            if (dx || dy) p.drawText(base + QPointF(dx * unit, dy * unit), txt);
    p.setPen(QColor(255, 255, 255, alpha));
    p.drawText(base, txt);
    p.restore();
}

QJsonObject TitleScreen::state() const
{
    constexpr const char* Kyurems[] = {"away", "coming", "here", "cannot"};
    return QJsonObject{{"name", "title"}, {"up", isUp}, {"logo", !logo.isNull()}, {"press_start", alphaShown}, {"look", art ? "new" : "today"}, {"kyurem", Kyurems[int(kyurem.state())]}};
}

QString TitleScreen::act(const QJsonObject& args)
{
    return QString("the title screen has no act '%1' (Start is the game's)").arg(args["act"].toString());
}
