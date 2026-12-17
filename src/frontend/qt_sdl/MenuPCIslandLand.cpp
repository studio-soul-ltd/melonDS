/*
    Duotone: the island's land card (GPL-3.0, same as melonDS): MenuPCIslandLand.h.
*/
#include "MenuPCIslandLand.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>
#include <QStringList>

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
}  // namespace

QString Duration(int seconds)
{
    const int m = seconds / 60, s = seconds % 60;
    if (m == 0) return QString("%1 s").arg(s);
    return s ? QString("%1 min %2 s").arg(m).arg(s) : QString("%1 min").arg(m);
}

QString Stars(int n, int most)
{
    return QString(n, QChar(0x2605)) + QString(std::max(0, most - n), QChar(0x2606));
}

QString ThingName(const QJsonObject& a)
{
    const QString thing = a["thing"].toString();
    if (thing == "item") return PcDb::itemName(a["id"].toInt());
    return thing == "group" ? QString("%1 (any)").arg(a["name"].toString()) : a["name"].toString();
}

QString NamedCount(const QString& name, int count) { return QString("%1 ×%2").arg(name).arg(count); }

QString AmountCount(const QJsonObject& amount, int count) { return NamedCount(ThingName(amount), count); }

QString AmountCounts(const QJsonArray& amounts)
{
    QStringList parts;
    for (const auto& v : amounts) parts << AmountCount(v.toObject(), v.toObject()["count"].toInt());
    return parts.join(", ");
}

QString NameCounts(const QJsonArray& named)
{
    QStringList parts;
    for (const auto& v : named) parts << NamedCount(v.toObject()["name"].toString(), v.toObject()["count"].toInt());
    return parts.join(", ");
}

QString Drops(const QJsonArray& drops)
{
    QStringList parts;
    for (const auto& d : drops)
    {
        const QJsonObject drop = d.toObject();
        const int least = drop["count"].toInt(), most = std::max(least, drop["most"].toInt());
        const QString count = most > least ? QString("%1–%2").arg(least).arg(most) : QString::number(least);
        parts << QString("%1 %2").arg(count, ThingName(drop));
    }
    return parts.join(", ");
}

QString SizeWord(const QJsonValue& size)
{
    const QString s = size.toString();
    return s.isEmpty() ? QString() : s.left(1).toUpper() + s.mid(1);
}

void LandCard::openAt(QPoint tileAt, QPointF at)
{
    close();
    tile = tileAt;
    anchor = at;
}

bool LandCard::openOn(const PocketIsland::Under& under, QPointF at, PcView&)
{
    if (under.onObstacle()) openAt(under.obstacle, at);
    else if (under.onNode()) openAt(under.node, at);   // (an ore stone not reached yet)
    else return false;
    return true;
}

IslandCard::Went LandCard::back()
{
    if (!open()) return {};
    if (fit.back()) return {Went::Is::Page};
    close();
    return {Went::Is::Closed};
}

void LandCard::tick(const Tick& k)
{
    if (!open()) return;
    fit.tick(k.host, k.storeRevision);
    if (askedRevision == k.storeRevision && ++ticks < RefreshTicks) return;
    askedRevision = k.storeRevision;
    ticks = 0;
    info = k.host.storeObstacle(tile);
    if (info.isEmpty()) close();   // (cleared meanwhile: nothing to say)
}

FitPages::Offer LandCard::offer() const
{
    const FitPages::Task task{QJsonObject{{"tile", QJsonArray{tile.x(), tile.y()}}}, "clearing", info["name"].toString(),
                              info["types"].toArray()};
    // (each row says its time too)
    return {task, info["takes_workers"].toBool(), info["who"].toArray(),
            info["stars_max"].toInt(), [](const QJsonObject& who) { return Duration(who["seconds"].toInt()); }};
}

FitPages::SetWorking LandCard::setWorking()
{
    const QPoint at = tile;
    const QString kind = info["kind"].toString();
    return [this, at, kind](PcView& v, qint64 member) {
        v.clearTile(PcStore::memberKey(quint32(member)), at, kind);
        if (tile == at) close();   // (the Pokemon is on its way)
    };
}

IslandCard::Then LandCard::act(int id, bool, PcView& view)
{
    if (!open() || info.isEmpty()) return {};
    if (id == Back)
    {
        back();
        return {};
    }
    if (id == Stop)
    {
        if (fit.shown() || info["worker"].isNull()) return {};
        view.stopClearing(tile);
        askedRevision = -2;   // (asked again next tick)
        return {};
    }
    const int row = id - Rows;
    if (row < 0 || row >= RowsMax) return {};
    const std::vector<FitPages::Row> rows = fit.rows(view, offer(), setWorking());
    if (row >= int(rows.size()) || !rows[size_t(row)].enabled) return {};
    rows[size_t(row)].choose(view);
    return {};
}

qreal LandCard::lay(QPainter* p, const Canvas& c, const Theme& t, const PcView& view, QRectF in, int focusedId, bool keep,
                    const Tappable& tappable)
{
    const qreal bh = c.u(c.phone ? 44 : 36), line = c.u(Line), gapRow = c.u(6);
    qreal y = in.top();
    auto text = [&](qreal px, const QColor& colour, const QString& s, bool wrap = false) {
        const int lines = wrap ? WrappedLines(c, px, in.width(), s) : 1;
        if (p)
        {
            Font(*p, c, px);
            Text(*p, QRectF(in.left(), y, in.width(), line * lines), Qt::AlignLeft | Qt::AlignVCenter | (wrap ? Qt::TextWordWrap : 0), s,
                 colour);
        }
        y += line * lines;
    };
    auto button = [&](int hit, const QRectF& r, const QString& s, bool enabled, qreal px) {
        if (!p) return;
        MenuGadgets::Button(*p, c, r, t, s, enabled, focusedId == hit, false, px);
        if (enabled) tappable(hit, r);
    };
    // the page's rows (the offer, More Pokemon's, the fit pages': FitPages)
    auto rowsOf = [&] {
        const std::vector<FitPages::Row> rows = fit.rows(view, offer(), setWorking());
        for (size_t i = 0; i < rows.size(); i++)
        {
            const QRectF b(in.left(), y, in.width(), bh);
            button(Rows + int(i), b, rows[i].label, rows[i].enabled, c.phone ? 14 : 12);
            if (p && keep) rowRects.push_back(b);
            y += bh + gapRow;
        }
    };
    auto backButton = [&] {
        button(Back, QRectF(in.left(), y, in.width() * 0.4, bh), "Back", true, c.phone ? 15 : 13);
        y += bh;
    };
    text(c.phone ? 18 : 16, t.title, info["name"].toString());

    // the fit pages (More Pokemon, the heads-up, Recommend): their words and rows, Back
    if (fit.shown())
    {
        text(c.phone ? 13 : 12, t.text, fit.words(view), true);
        y += c.u(4);
        rowsOf();
        backButton();
        return y;
    }

    // what it is
    const QString leaves = Drops(info["drops"].toArray());
    if (isNode())
    {
        // (an ore stone not reached yet: its size, what a batch gives, and the way to it; an
        // Apricorn tree, 4c-3b: how often a fruit ripens)
        const QString size = SizeWord(info["size"]);
        if (info["ripens"].isDouble() && !info["drops"].toArray().isEmpty())
            text(c.phone ? 13 : 12, t.textDim, QString("One %1 ripens every %2").arg(ThingName(info["drops"].toArray().first().toObject()), Duration(info["ripens"].toInt())));
        else
            text(c.phone ? 13 : 12, t.textDim, QString("%1%2 a batch").arg(size.isEmpty() ? QString() : size + " · ", leaves));
        text(c.phone ? 14 : 13, t.selection, "Clear a way to it first.");
        return y;
    }
    const bool locked = info["locked"].toBool();
    text(c.phone ? 13 : 12, t.textDim, QString("%1 types clear it best").arg(TypesOr(info["types"].toArray())));
    const int badges = info["badges"].toInt();
    text(c.phone ? 13 : 12, locked ? t.selection : t.textDim,
         locked ? QString("Needs %1 badge%2 first").arg(badges).arg(badges == 1 ? "" : "s")
                : QString("%1 with one star · leaves %2").arg(Duration(info["seconds"].toInt())).arg(leaves));
    // who is clearing it, how far
    if (!info["worker"].isNull())
    {
        const Mon* w = view.monAt(PcStore::memberKey(quint32(info["worker"].toDouble())));
        text(c.phone ? 14 : 13, t.text, QString("%1 is clearing it").arg(w ? monName(*w) : QString("A Pokemon")));
        if (p)
        {
            const qreal k = std::clamp(info["progress"].toDouble(), 0.0, 1.0);
            const QRectF bar(in.left(), y + c.u(2), in.width() * 0.55, c.u(10));
            p->save();
            p->setPen(Qt::NoPen);
            p->setBrush(t.surfaceBand);
            p->drawRoundedRect(bar, bar.height() / 2, bar.height() / 2);
            p->setBrush(t.primary);
            p->drawRoundedRect(QRectF(bar.topLeft(), QSizeF(bar.width() * k, bar.height())), bar.height() / 2, bar.height() / 2);
            p->restore();
        }
        const QRectF stop(in.right() - in.width() * 0.38, y - c.u(10), in.width() * 0.38, bh);
        button(Stop, stop, "Stop", true, c.phone ? 15 : 13);
        if (p && keep) stopRect = stop;
        y += bh + c.u(8);
    }
    if (locked) return y;
    // who could: none before a way is cleared to it
    if (!info["reached"].toBool())
    {
        text(c.phone ? 14 : 13, t.text, "Clear a way to it first.");
        return y;
    }
    text(c.phone ? 14 : 13, t.text, info["who"].toArray().isEmpty() ? "No Pokemon on the island yet." : "Clear with");
    rowsOf();
    return y;
}

void LandCard::paint(const Paint& k)
{
    QPainter& p = k.p;
    const Canvas& c = k.c;
    const Theme& t = k.t;
    const PcView& view = k.view;
    const QRectF safe = k.safe, clear = k.clear;
    const int focusedId = k.focusedId;
    const bool keep = k.keep;
    const Tappable& tappable = k.tappable;
    if (keep) { shownRect = stopRect = QRectF(); rowRects.clear(); }
    if (!open() || info.isEmpty()) return;
    const qreal pad = c.u(Pad), w = c.u(CardW);
    const qreal h = lay(nullptr, c, t, view, QRectF(0, 0, w - 2 * pad, 0), -1, false, tappable) + 2 * pad;
    const QSizeF size(w, h);
    const qreal gap = c.u(Gap);
    const qreal x = anchor.x() + gap + size.width() <= safe.right() ? anchor.x() + gap : anchor.x() - gap - size.width();
    const QRectF r(std::clamp(x, safe.left(), safe.right() - size.width()),
                   std::clamp(anchor.y() - size.height() / 2, clear.top(), std::max(clear.top(), clear.bottom() - size.height())),
                   size.width(), size.height());
    if (keep) shownRect = r;
    MenuStyle::Panel(p, c, r, t);
    tappable(Panel, r);
    lay(&p, c, t, view, r.adjusted(pad, pad, -pad, -pad), focusedId, keep, tappable);
}

QJsonObject LandCard::state(const PcView& view) const
{
    if (!open()) return {};
    auto rect = [](const QRectF& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    // (the offer's rows, as the store said them; their rects once painted: a headless window
    // paints only for pictures and taps)
    QJsonArray rows;
    const QJsonArray offered = fit.offerState(offer());
    for (int i = 0; i < offered.size(); i++)
    {
        QJsonObject row = offered[i].toObject();
        row["hit"] = Rows + i;
        row["rect"] = rect(size_t(i) < rowRects.size() ? rowRects[size_t(i)] : QRectF());
        if (row["does"] == "member") row["key"] = PcStore::memberKey(quint32(row["id"].toDouble()));
        rows.append(row);
    }
    return {{"tile", QJsonArray{tile.x(), tile.y()}}, {"what", info["what"]}, {"kind", info["kind"]}, {"size", info["size"]},
            {"drops", info["drops"]}, {"ripens", info["ripens"]}, {"locked", info["locked"]}, {"reached", info["reached"]},
            {"worker", info["worker"]}, {"progress", info["progress"]}, {"page", fit.allShown() ? "workers" : "main"},
            {"rows", rows}, {"fit", fit.state(view)}, {"stop_rect", rect(stopRect)}, {"rect", rect(shownRect)}};
}

void LandCard::stateInto(QJsonObject& into, const PcView& view) const
{
    into["land_card"] = open() ? QJsonValue(state(view)) : QJsonValue();
}
}  // namespace PcPage
