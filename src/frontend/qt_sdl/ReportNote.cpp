/*
    Duotone: the debug report's note by the round button (GPL-3.0, same as melonDS). ReportNote.h.
*/
#include "ReportNote.h"

#include <algorithm>

#include <QDateTime>
#include <QFontMetrics>
#include <QJsonArray>

#include "PanelStyle.h"
#include "RoundMenu.h"

void ReportNote::show(const QString& t, bool good, int ms)
{
    ok = good;
    text = t;
    drawn = QRect();
    until = QDateTime::currentMSecsSinceEpoch() + ms;
}

void ReportNote::frame(const AppFrame&)
{
    if (!until || QDateTime::currentMSecsSinceEpoch() <= until) return;
    until = 0;
    host.redraw();
}

bool ReportNote::visible() const
{
    return up() && round.visible();
}

void ReportNote::paint(QPainter& p, const AppView& v)
{
    if (!until) return;
    p.setRenderHint(QPainter::Antialiasing);
    const QRect button = round.button(v, PanelStyle::DeviceScale(p));
    const int buttonD = round.buttonSize();   // (not the square one's height: the note stays as large in both looks)
    QFont font = p.font();
    const int ph = std::max(12, int(buttonD * 0.36));
    PanelStyle::SetGameFont(font, ph);
    p.setFont(font);
    const int nw = QFontMetrics(font).horizontalAdvance(text) + ph * 2, nh = ph * 2;
    // on the button's inner side: a button at the window's left (in battle, over a box at the foot) has no room left of it
    const bool rightOf = button.center().x() < v.winW / 2;
    const QRect r(rightOf ? button.right() + 1 + ph / 2 : button.x() - nw - ph / 2, button.center().y() - nh / 2, nw, nh);
    if (v.keeps()) drawn = r;
    PanelStyle::GameButton(p, r, ok ? QColor(52, 168, 112) : QColor(200, 70, 60), nh * 0.3);
    PanelStyle::OutlinedText(p, r, Qt::AlignCenter, text);
}

QJsonObject ReportNote::state() const
{
    return QJsonObject{{"up", up()}, {"ok", ok}, {"text", text}, {"rect", QJsonArray{drawn.x(), drawn.y(), drawn.width(), drawn.height()}}};
}

QString ReportNote::act(const QJsonObject& args)
{
    return QString("the report note has no act '%1'").arg(args["act"].toString());
}
