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
// (units, as the island's Pokemon card); the Pokemon its main page offers (More Pokemon: all the
// store offers, up to RowsMax)
constexpr int RefreshTicks = 30;
constexpr qreal CardW = 300, Gap = 12, Pad = 14, Line = 20;
constexpr int BestMain = 3;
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

void LandCard::openAt(QPoint tileAt, QPointF at)
{
    close();
    tile = tileAt;
    anchor = at;
}

void LandCard::close()
{
    FitPages kept = std::move(fit);
    kept.close();
    *this = LandCard{};
    fit = std::move(kept);
}

bool LandCard::back()
{
    if (!open()) return false;
    if (fit.back()) return true;
    if (page != Page::Main) { page = Page::Main; return true; }
    close();
    return true;
}

void LandCard::tick(MenuHost& host, int storeRevision)
{
    fit.tick(host, storeRevision);   // (also closed: a heads-up's count is still sent)
    if (!open()) return;
    if (askedRevision == storeRevision && ++ticks < RefreshTicks) return;
    askedRevision = storeRevision;
    ticks = 0;
    info = host.storeObstacle(tile);
    if (info.isEmpty()) close();   // (cleared meanwhile: nothing to say)
}

std::vector<LandCard::Entry> LandCard::entries() const
{
    std::vector<Entry> out;
    if (info.isEmpty() || info["locked"].toBool() || !info["reached"].toBool()) return out;
    const QJsonArray who = info["who"].toArray();
    const int shown = std::min<int>(page == Page::Main ? BestMain : RowsMax, who.size());
    for (int i = 0; i < shown; i++) out.push_back({Entry::Does::Member, who[i].toObject()});
    if (page != Page::Main) return out;
    if (who.size() > BestMain) out.push_back({Entry::Does::More, {}});
    out.push_back({Entry::Does::Recommend, {}});
    return out;
}

QString LandCard::label(const Entry& e, const PcView& view) const
{
    if (e.does == Entry::Does::More) return QString("More Pokemon (%1)").arg(std::min<int>(RowsMax, info["who"].toArray().size()));
    if (e.does == Entry::Does::Recommend) return "Recommend";
    const Mon* m = view.monAt(PcStore::memberKey(quint32(e.who["id"].toDouble())));
    const int stars = e.who["stars"].toInt();
    QString s = QString("%1  %2  %3").arg(m ? monName(*m) : QString("?"), Stars(stars, info["stars_max"].toInt()),
                                         Duration(e.who["seconds"].toInt()));
    if (stars == 0) s += " · not a good fit";
    if (e.who["busy"].toBool()) s += " · leaves its job";
    return s;
}

FitPages::Task LandCard::task() const
{
    return {QJsonObject{{"tile", QJsonArray{tile.x(), tile.y()}}}, "clearing", info["name"].toString(), info["types"].toArray()};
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

bool LandCard::act(int id, PcView& view)
{
    if (!open() || info.isEmpty()) return false;
    if (id == Back) return back();
    if (id == Stop)
    {
        if (fit.shown() || page != Page::Main || info["worker"].isNull()) return false;
        view.stopClearing(tile);
        askedRevision = -2;   // (asked again next tick)
        return true;
    }
    const int row = id - Rows;
    if (row < 0 || row >= RowsMax) return false;
    if (fit.shown())
    {
        const std::vector<FitPages::Row> rows = fit.rows(view);
        if (row >= int(rows.size()) || !rows[size_t(row)].enabled) return false;
        rows[size_t(row)].choose(view);
        return true;
    }
    const std::vector<Entry> list = entries();
    if (row >= int(list.size())) return false;
    const Entry& e = list[size_t(row)];
    switch (e.does)
    {
    case Entry::Does::More: page = Page::Workers; return true;
    case Entry::Does::Recommend: fit.openRecommend(task(), setWorking()); return true;
    case Entry::Does::Member: break;
    }
    const qint64 member = qint64(e.who["id"].toDouble());
    if (fit.holdBack(task(), member, e.who["stars"].toInt(), setWorking())) return true;   // (the heads-up asks first)
    setWorking()(view, member);
    return true;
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
    auto rowsOf = [&](const std::vector<QString>& labels, const std::vector<bool>& enabled) {
        for (size_t i = 0; i < labels.size(); i++)
        {
            const QRectF b(in.left(), y, in.width(), bh);
            button(Rows + int(i), b, labels[i], enabled[i], c.phone ? 14 : 12);
            if (p && keep) rowRects.push_back(b);
            y += bh + gapRow;
        }
    };
    auto backButton = [&] {
        button(Back, QRectF(in.left(), y, in.width() * 0.4, bh), "Back", true, c.phone ? 15 : 13);
        y += bh;
    };
    text(c.phone ? 18 : 16, t.title, info["name"].toString());

    // the fit pages: their words and rows, Back
    if (fit.shown())
    {
        text(c.phone ? 13 : 12, t.text, fit.words(view), true);
        y += c.u(4);
        std::vector<QString> labels;
        std::vector<bool> enabled;
        for (const FitPages::Row& r : fit.rows(view)) { labels.push_back(r.label); enabled.push_back(r.enabled); }
        rowsOf(labels, enabled);
        backButton();
        return y;
    }

    const bool locked = info["locked"].toBool();
    if (page == Page::Main)
    {
        // what it is
        QString leaves;
        for (const auto& d : info["drops"].toArray())
        {
            const QJsonObject drop = d.toObject();
            leaves += QString(leaves.isEmpty() ? "%1 %2" : ", %1 %2").arg(drop["count"].toInt()).arg(drop["name"].toString());
        }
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
    }
    text(c.phone ? 14 : 13, t.text, info["who"].toArray().isEmpty() ? "No Pokemon on the island yet." : "Clear with");
    std::vector<QString> labels;
    std::vector<bool> enabled;
    for (const Entry& e : entries()) { labels.push_back(label(e, view)); enabled.push_back(true); }
    rowsOf(labels, enabled);
    if (page != Page::Main) backButton();
    return y;
}

void LandCard::paint(QPainter& p, const Canvas& c, const Theme& t, const PcView& view, QRectF safe, QRectF clear,
                     int focusedId, bool keep, const Tappable& tappable)
{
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

QJsonObject LandCard::state() const
{
    if (!open()) return {};
    auto rect = [](const QRectF& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    // (the rows the page shows, as the store said them; their rects once painted: a headless
    // window paints only for pictures and taps)
    QJsonArray rows;
    if (!fit.shown())
    {
        const std::vector<Entry> list = entries();
        for (size_t i = 0; i < list.size(); i++)
        {
            const Entry& e = list[i];
            const QRectF r = i < rowRects.size() ? rowRects[i] : QRectF();
            QJsonObject row{{"hit", Rows + int(i)}, {"rect", rect(r)}};
            if (e.does == Entry::Does::More) row["does"] = "more";
            else if (e.does == Entry::Does::Recommend) row["does"] = "recommend";
            else
            {
                const quint32 id = quint32(e.who["id"].toDouble());
                row["does"] = "member";
                row["id"] = e.who["id"];
                row["key"] = PcStore::memberKey(id);
                row["stars"] = e.who["stars"];
                row["seconds"] = e.who["seconds"];
                row["busy"] = e.who["busy"];
            }
            rows.append(row);
        }
    }
    const QJsonObject fitState = fit.state();
    return {{"tile", QJsonArray{tile.x(), tile.y()}}, {"kind", info["kind"]}, {"locked", info["locked"]}, {"reached", info["reached"]},
            {"worker", info["worker"]}, {"progress", info["progress"]}, {"page", page == Page::Main ? "main" : "workers"},
            {"rows", rows}, {"fit", fitState.isEmpty() ? QJsonValue() : QJsonValue(fitState)}, {"stop_rect", rect(stopRect)},
            {"rect", rect(shownRect)}};
}
}  // namespace PcPage
