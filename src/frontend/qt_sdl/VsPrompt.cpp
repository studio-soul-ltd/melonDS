/*
    Duotone: the partner's VS challenge on the field (GPL-3.0, same as melonDS). VsPrompt.h.
*/
#include "VsPrompt.h"

#include <algorithm>

#include <QJsonArray>

#include "PanelStyle.h"

bool VsPrompt::set(bool show, const QString& t)
{
    if (show == isShown && t == text) return false;
    isShown = show;
    text = t;
    return true;
}

void VsPrompt::paint(QPainter& p, const AppView& v)
{
    const int winW = v.winW, winH = v.winH;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal u = std::max<qreal>(1.0, std::min(winW / 640.0, winH / 360.0));
    const QRectF card(winW / 2.0 - 190 * u, 14 * u, 380 * u, 92 * u);
    PanelStyle::DuoCard(p, card, 10 * u);
    QFont f = p.font();
    PanelStyle::SetGameFont(f, int(16 * u));
    p.setFont(f);
    PanelStyle::OutlinedText(p, QRect(int(card.x()), int(card.y() + 10 * u), int(card.width()), int(26 * u)), Qt::AlignCenter,
                             text, PanelStyle::Duo::Text);
    const QRect accept(int(card.x() + 30 * u), int(card.y() + 46 * u), int(150 * u), int(34 * u));
    const QRect decline(int(card.right() - 180 * u), int(card.y() + 46 * u), int(150 * u), int(34 * u));
    PanelStyle::GameButton(p, accept, PanelStyle::Duo::Green, 8 * u);
    PanelStyle::GameButton(p, decline, PanelStyle::Duo::Pink, 8 * u);
    PanelStyle::OutlinedText(p, accept, Qt::AlignCenter, "Accept", PanelStyle::Duo::Text);
    PanelStyle::OutlinedText(p, decline, Qt::AlignCenter, "Decline", PanelStyle::Duo::Text);
    if (v.keeps()) { hits.accept = accept; hits.decline = decline; }
    p.restore();
}

bool VsPrompt::press(QPoint at)
{
    if (!hits.accept.contains(at) && !hits.decline.contains(at)) return false;
    answer(hits.accept.contains(at));
    isShown = false;
    host.redraw();
    return true;
}

QJsonObject VsPrompt::state() const
{
    auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    return QJsonObject{{"shown", isShown}, {"text", text}, {"accept", rect(hits.accept)}, {"decline", rect(hits.decline)}};
}

QString VsPrompt::act(const QJsonObject& args)
{
    return QString("the VS prompt has no act '%1' (control coop vs_answer answers it)").arg(args["act"].toString());
}
