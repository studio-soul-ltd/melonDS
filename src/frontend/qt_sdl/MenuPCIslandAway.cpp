/*
    Duotone: the island's "While you were away" card (GPL-3.0, same as melonDS): MenuPCIslandAway.h.
*/
#include "MenuPCIslandAway.h"

#include <algorithm>

#include <QJsonArray>

#include "MenuGadgets.h"
#include "MenuPCIslandCrates.h"
#include "MenuPCIslandFit.h"
#include "MenuPCIslandLand.h"
#include "MenuPCWindow.h"

using namespace MenuStyle;

namespace PcPage
{
namespace
{
// the store asked again this often while open (ticks: the Crates' items move); the card's size
// and spacing (units, as the island's other cards)
constexpr int RefreshTicks = 30;
constexpr qreal CardW = 380, Pad = 16, Line = 22, ButtonGap = 10;

// "Tree ×8, Rock ×3" (duo_pocket_away's named counts, or amounts)
QString Counted(const QJsonArray& list)
{
    QStringList parts;
    for (const auto& v : list)
    {
        const QJsonObject o = v.toObject();
        const QString name = o.contains("thing") ? ThingName(o) : o["name"].toString();
        parts << QString("%1 ×%2").arg(name).arg(o["count"].toInt());
    }
    return parts.join(", ");
}
}  // namespace

QString AwayCard::AwayTime(qint64 seconds)
{
    const qint64 h = seconds / 3600, m = seconds % 3600 / 60;
    if (h == 0) return QString("%1 min").arg(m);
    return m ? QString("%1 h %2 min").arg(h).arg(m) : QString("%1 h").arg(h);
}

void AwayCard::tick(MenuHost& host, bool ready)
{
    if (!asked)
    {
        if (!ready) return;
        asked = true;
        info = host.storeAway();
        shows = info["due"].toBool();
        ticks = 0;
    }
    if (!shows)
    {
        host.storeAwaySeen();   // (the player is looking: nothing on screen is news)
        return;
    }
    if (++ticks < RefreshTicks) return;
    ticks = 0;
    const QJsonObject now = host.storeAway();
    if (!now.isEmpty()) info = now;   // (still shown as it was asked: the store's due holds till closed)
}

std::vector<AwayCard::ButtonShown> AwayCard::buttons(const PcView& view) const
{
    const bool items = CratePages::AnyItem(info["in_crates"].toArray());
    return {{CollectAll, "Collect all", view.cratesHere() && items}, {Done, "OK", true}};
}

bool AwayCard::act(int id, PcView& view)
{
    if (!shows || id == Panel) return false;
    if (id == Done)
    {
        close();
        return true;
    }
    if (id != CollectAll) return false;
    const std::vector<ButtonShown> bs = buttons(view);
    if (!bs.front().enabled) return false;
    view.bagMoves(CratePages::CollectAll(info["in_crates"].toArray()));
    close();
    return true;
}

QStringList AwayCard::words(const PcView& view) const
{
    QStringList out;
    out << QString("%1 on the island").arg(AwayTime(qint64(info["seconds"].toDouble())));
    const QString cleared = Counted(info["cleared"].toArray()), picked = Counted(info["picked"].toArray());
    if (!cleared.isEmpty()) out << QString("Cleared: %1").arg(cleared);
    if (!picked.isEmpty()) out << QString("Picked: %1").arg(picked);
    for (const auto& v : info["batches"].toArray())
    {
        const QJsonObject b = v.toObject();
        const int n = b["count"].toInt();
        out << QString("%1: %2 batch%3").arg(b["name"].toString()).arg(n).arg(n == 1 ? "" : "es");
    }
    const QJsonArray items = info["in_crates"].toArray();
    if (!items.isEmpty()) out << QString("In your Crates: %1").arg(Counted(items));
    if (info["crates_full"].toBool()) out << "Your Crates are full: a load waited for room.";
    if (!items.isEmpty() && !view.cratesHere()) out << "Use the Pocket Key to collect them.";
    return out;
}

void AwayCard::paint(QPainter& p, const Canvas& c, const Theme& t, const PcView& view, QRectF safe, QRectF clear, int focusedId,
                     bool keep, const Tappable& tappable)
{
    if (keep) { shownRect = QRectF(); buttonRects.clear(); }
    if (!shows) return;
    const qreal pad = c.u(Pad), w = std::min(c.u(CardW), safe.width()), line = c.u(Line);
    const qreal bh = c.u(c.phone ? 44 : 36), title = c.phone ? 20 : 18, body = c.phone ? 14 : 13;
    const QStringList lines = words(view);
    // measured first (a long line wraps), then painted
    const qreal inW = w - 2 * pad;
    int rows = 0;
    for (const QString& s : lines) rows += WrappedLines(c, body, inW, s);
    const qreal h = 2 * pad + line * 1.4 + rows * line + c.u(12) + bh;
    const QRectF r(std::clamp(clear.center().x() - w / 2, safe.left(), safe.right() - w),
                   std::clamp(clear.center().y() - h / 2, clear.top(), std::max(clear.top(), clear.bottom() - h)), w, h);
    if (keep) shownRect = r;
    MenuStyle::Panel(p, c, r, t);
    tappable(Panel, r);
    const QRectF in = r.adjusted(pad, pad, -pad, -pad);
    qreal y = in.top();
    Font(p, c, title);
    Text(p, QRectF(in.left(), y, in.width(), line * 1.4), Qt::AlignLeft | Qt::AlignVCenter, "While you were away", t.title);
    y += line * 1.4;
    for (int i = 0; i < lines.size(); i++)
    {
        const int n = WrappedLines(c, body, inW, lines[i]);
        Font(p, c, body);
        // (the time away dim, the lines plain, the full Crates and the Pocket Key's word marked)
        const bool marked = lines[i].startsWith("Your Crates are full") || lines[i].startsWith("Use the Pocket Key");
        Text(p, QRectF(in.left(), y, in.width(), line * n), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, lines[i],
             i == 0 ? t.textDim : marked ? t.selection : t.text);
        y += line * n;
    }
    const std::vector<ButtonShown> bs = buttons(view);
    const qreal gap = c.u(ButtonGap), bw = (in.width() - gap) / 2;
    for (size_t i = 0; i < bs.size(); i++)
    {
        const QRectF b(in.left() + qreal(i) * (bw + gap), in.bottom() - bh, bw, bh);
        MenuGadgets::Button(p, c, b, t, bs[i].label, bs[i].enabled, focusedId == bs[i].hit, bs[i].hit == CollectAll && bs[i].enabled,
                            c.phone ? 15 : 13);
        if (bs[i].enabled) tappable(bs[i].hit, b);
        if (keep) buttonRects.push_back(b);
    }
}

QJsonObject AwayCard::state(const PcView& view) const
{
    QJsonArray bs;
    const std::vector<ButtonShown> shown = buttons(view);
    for (size_t i = 0; i < shown.size(); i++)
        bs.append(QJsonObject{{"hit", shown[i].hit}, {"label", shown[i].label}, {"enabled", shown[i].enabled},
                              {"rect", MenuGadgets::RectJson(i < buttonRects.size() ? buttonRects[i] : QRectF())}});
    return {{"shown", shows}, {"asked", asked}, {"info", info}, {"lines", shows ? QJsonArray::fromStringList(words(view)) : QJsonArray()},
            {"buttons", bs}, {"rect", MenuGadgets::RectJson(shownRect)}};
}
}  // namespace PcPage
