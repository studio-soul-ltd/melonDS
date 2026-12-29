/*
    Duotone: "Waiting for <partner>..." over a shared battle's white opening. See CoopWait.h.
*/
#include "CoopWait.h"

#include <algorithm>

#include <QFontMetricsF>

#include "PanelStyle.h"
#include "UiLook.h"

bool CoopWait::step(bool loaded, bool inBattle, bool white)
{
    if (!loaded) phase = Phase::None;
    else if (inBattle) phase = Phase::Drawn;   // (the menu is up: drawn whatever the white did)
    else if (phase == Phase::None || phase == Phase::Before) phase = white ? Phase::White : Phase::Before;
    else if (phase == Phase::White && !white) phase = Phase::Drawn;
    return opening();
}

void CoopWait::update(const QString& waitLine)
{
    const bool was = isShown;
    if (!opening())   // gone at once
    {
        isShown = false;
        opened.invalidate();
        waited.invalidate();
    }
    else
    {
        if (!opened.isValid()) opened.start();
        if (waitLine.isEmpty()) waited.invalidate();
        else if (!waited.isValid()) waited.start();
        // once up it stays until the first frame: the wait's end and that frame are a few frames
        // apart, and the bare white screen in between would look frozen again
        if (!isShown && !waitLine.isEmpty() && opened.elapsed() >= ShowAfterMs)
        {
            line = waitLine;
            isShown = true;
        }
    }
    if (isShown != was) shownVersion++;
}

// A dark Duotone card in the middle of the white screen: the spinner on its left, the line on its
// right (the battle's message box's words). Everything is sized by the area's shorter side, so it
// looks the same on a PC window, a phone held sideways or upright.
void CoopWait::paint(QPainter& p, const AppView& v)
{
    const QRectF window(0, 0, v.winW, v.winH);
    const QRectF area = v.topScreenShown ? v.topScreen.mapRect(QRectF(0, 0, 256, 192)) & window : window;
    const RomArt* art = UiLook::For(UiLook::Screen::Coop, v.phone);
    inNewLook = art != nullptr;
    if (art)
    {
        using namespace CoopGearLook;
        UiPage page(p, area, *art, v.game.rosa);
        PaintWait(page, *art, {{v.game.rosa ? Who::Rosa : Who::Nate, "YOU", QString()}, {partner.who, partner.whose.toUpper(), QString()}, line, StepAt(clock.nowMs())});
        return;
    }
    const qreal m = std::min(area.width(), area.height());
    QFont font = p.font();
    PanelStyle::SetGameFont(font, std::max(12, int(m / 20)));
    p.setFont(font);
    const qreal textW = QFontMetricsF(font).horizontalAdvance(line), pad = m * 0.045, spin = m * 0.035;
    const qreal cardW = std::min(area.width() * 0.92, pad * 3 + spin * 2 + textW), cardH = m * 0.16;
    const QRectF card(area.center().x() - cardW / 2, area.center().y() - cardH / 2, cardW, cardH);
    PanelStyle::DuoCard(p, card, m * 0.025);
    PanelStyle::Spinner(p, QPointF(card.x() + pad + spin, card.center().y()), spin, clock.nowMs());
    const QRectF text = card.adjusted(pad * 2 + spin * 2, 0, -pad, 0);
    PanelStyle::OutlinedText(p, text.toRect(), Qt::AlignLeft | Qt::AlignVCenter, line,
                             PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
}

QJsonObject CoopWait::state() const
{
    return QJsonObject{{"shown", isShown}, {"text", isShown ? line : QString()}, {"look", isShown && inNewLook}, {"opening_ms", opened.isValid() ? double(opened.elapsed()) : 0.0},
                       {"waiting_ms", waited.isValid() ? double(waited.elapsed()) : 0.0}};
}
