/*
    Duotone: the island's land card (GPL-3.0, same as melonDS): MenuPCIslandLand.h.
*/
#include "MenuPCIslandLand.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>

#include "MenuGadgets.h"
#include "MenuPCDraw.h"
#include "MenuPCGame.h"
#include "MenuPCStore.h"
#include "MenuPCWindow.h"

using namespace MenuStyle;

namespace PcPage
{
namespace
{
// the store asked again this often while open (ticks: the bar moves); its size and spacing
// (units, as the island's Pokemon card)
constexpr int RefreshTicks = 30;
constexpr qreal CardW = 300, Gap = 12, Pad = 14, Line = 20;

QString Capitalised(QString s)
{
    if (!s.isEmpty()) s[0] = s[0].toUpper();
    return s;
}

// "3 min", "1 min 30 s", "45 s"
QString Duration(int seconds)
{
    const int m = seconds / 60, s = seconds % 60;
    if (m == 0) return QString("%1 s").arg(s);
    return s ? QString("%1 min %2 s").arg(m).arg(s) : QString("%1 min").arg(m);
}

// "Grass, Bug, Fire or Fighting"
QString OrList(const QJsonArray& types)
{
    QStringList names;
    for (const QJsonValue& t : types) names << PcDb::typeNamed(t.toInt());
    if (names.size() < 2) return names.join("");
    const QString last = names.takeLast();
    return names.join(", ") + " or " + last;
}

QString Stars(int n)
{
    return QString(n, QChar(0x2605)) + QString(std::max(0, 4 - n), QChar(0x2606));
}
}  // namespace

void LandCard::openAt(QPoint tileAt, QPointF at)
{
    close();
    tile = tileAt;
    anchor = at;
}

void LandCard::tick(MenuHost& host, int storeRevision)
{
    if (!open()) return;
    if (askedRevision == storeRevision && ++ticks < RefreshTicks) return;
    askedRevision = storeRevision;
    ticks = 0;
    info = host.storeObstacle(tile);
    if (info.isEmpty()) close();   // (cleared meanwhile: nothing to say)
}

bool LandCard::act(int id, PcView& view)
{
    if (!open() || info.isEmpty()) return false;
    if (id == Stop)
    {
        if (info["worker"].isNull()) return false;
        view.stopClearing(tile);
        askedRevision = -2;   // (asked again next tick)
        return true;
    }
    const QJsonArray who = info["who"].toArray();
    const int row = id - Rows;
    if (row < 0 || row >= std::min<int>(RowsMax, who.size()) || info["locked"].toBool()) return false;
    const quint32 member = quint32(who[row].toObject()["id"].toDouble());
    view.clearTile(PcStore::memberKey(member), tile, info["kind"].toString());
    close();
    return true;
}

void LandCard::paint(QPainter& p, const Canvas& c, const Theme& t, const PcView& view, QRectF safe, QRectF clear,
                     int focusedId, bool keep, const Tappable& tappable)
{
    if (keep) { shownRect = stopRect = QRectF(); rowRects.clear(); }
    if (!open() || info.isEmpty()) return;
    const QJsonArray who = info["who"].toArray();
    const bool locked = info["locked"].toBool();
    const bool clearing = !info["worker"].isNull();
    const int rows = locked ? 0 : std::min<int>(RowsMax, who.size());
    const qreal bh = c.u(c.phone ? 44 : 36), line = c.u(Line), pad = c.u(Pad);
    // the facts (3 lines), the bar and Stop (clearing), "Clear with" and its rows (or why none)
    const qreal h = 2 * pad + 3 * line + (clearing ? line + bh + c.u(8) : 0) + line + std::max(rows, 1) * (bh + c.u(6));
    const QSizeF size(c.u(CardW), h);
    const qreal gap = c.u(Gap);
    const qreal x = anchor.x() + gap + size.width() <= safe.right() ? anchor.x() + gap : anchor.x() - gap - size.width();
    const QRectF r(std::clamp(x, safe.left(), safe.right() - size.width()),
                   std::clamp(anchor.y() - size.height() / 2, clear.top(), std::max(clear.top(), clear.bottom() - size.height())),
                   size.width(), size.height());
    if (keep) shownRect = r;
    MenuStyle::Panel(p, c, r, t);
    tappable(Panel, r);
    const QRectF in = r.adjusted(pad, pad, -pad, -pad);
    qreal y = in.top();
    auto text = [&](qreal px, const QColor& colour, const QString& s) {
        Font(p, c, px);
        Text(p, QRectF(in.left(), y, in.width(), line), Qt::AlignLeft | Qt::AlignVCenter, s, colour);
        y += line;
    };
    // what it is
    QString leaves;
    for (const QJsonValue& d : info["drops"].toArray())
        leaves += QString(leaves.isEmpty() ? "%1 %2" : ", %1 %2").arg(d["count"].toInt()).arg(d["name"].toString());
    text(c.phone ? 18 : 16, t.title, Capitalised(info["kind"].toString()));
    text(c.phone ? 13 : 12, t.textDim, QString("%1 types can clear it").arg(OrList(info["types"].toArray())));
    const int badges = info["badges"].toInt();
    text(c.phone ? 13 : 12, locked ? t.selection : t.textDim,
         locked ? QString("Needs %1 badge%2 first").arg(badges).arg(badges == 1 ? "" : "s")
                : QString("%1 with one star · leaves %2").arg(Duration(info["seconds"].toInt())).arg(leaves));
    // who is clearing it, how far
    if (clearing)
    {
        const Mon* w = view.monAt(PcStore::memberKey(quint32(info["worker"].toDouble())));
        text(c.phone ? 14 : 13, t.text, QString("%1 is clearing it").arg(w ? monName(*w) : QString("A Pokemon")));
        const qreal k = std::clamp(info["progress"].toDouble(), 0.0, 1.0);
        const QRectF bar(in.left(), y + c.u(2), in.width() * 0.55, c.u(10));
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(t.surfaceBand);
        p.drawRoundedRect(bar, bar.height() / 2, bar.height() / 2);
        p.setBrush(t.primary);
        p.drawRoundedRect(QRectF(bar.topLeft(), QSizeF(bar.width() * k, bar.height())), bar.height() / 2, bar.height() / 2);
        p.restore();
        const QRectF stop(in.right() - in.width() * 0.38, y - c.u(10), in.width() * 0.38, bh);
        MenuGadgets::Button(p, c, stop, t, "Stop", true, focusedId == Stop, false, c.phone ? 15 : 13);
        if (keep) stopRect = stop;
        tappable(Stop, stop);
        y += bh + c.u(8);
    }
    // who can
    if (locked) return;
    text(c.phone ? 14 : 13, t.text, who.isEmpty() ? "No Pokemon here can clear it." : "Clear with");
    for (int i = 0; i < rows; i++)
    {
        const QJsonObject w = who[i].toObject();
        const Mon* m = view.monAt(PcStore::memberKey(quint32(w["id"].toDouble())));
        const QRectF b(in.left(), y, in.width(), bh);
        QString label = QString("%1  %2  %3").arg(m ? monName(*m) : QString("?"), Stars(w["stars"].toInt()), Duration(w["seconds"].toInt()));
        if (w["busy"].toBool()) label += " · leaves its job";
        MenuGadgets::Button(p, c, b, t, label, true, focusedId == Rows + i, false, c.phone ? 14 : 12);
        if (keep) rowRects.push_back(b);
        tappable(Rows + i, b);
        y += bh + c.u(6);
    }
}

QJsonObject LandCard::state() const
{
    if (!open()) return {};
    auto rect = [](const QRectF& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    // (the rows the card shows, as the store said them; their rects once painted: a headless
    // window paints only for pictures and taps)
    QJsonArray rows;
    const QJsonArray who = info["who"].toArray();
    const int shown = info["locked"].toBool() ? 0 : std::min<int>(RowsMax, who.size());
    for (int i = 0; i < shown; i++)
    {
        const QJsonObject w = who[i].toObject();
        const QRectF r = i < int(rowRects.size()) ? rowRects[size_t(i)] : QRectF();
        rows.append(QJsonObject{{"id", w["id"]}, {"key", PcStore::memberKey(quint32(w["id"].toDouble()))}, {"stars", w["stars"]},
                                {"seconds", w["seconds"]}, {"busy", w["busy"]}, {"rect", rect(r)}, {"hit", Rows + i}});
    }
    return {{"tile", QJsonArray{tile.x(), tile.y()}}, {"kind", info["kind"]}, {"locked", info["locked"]}, {"worker", info["worker"]},
            {"progress", info["progress"]}, {"rows", rows}, {"stop_rect", rect(stopRect)}, {"rect", rect(shownRect)}};
}
}  // namespace PcPage
