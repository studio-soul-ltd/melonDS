/*
    Duotone: who fits an island task (GPL-3.0, same as melonDS): MenuPCIslandFit.h.
*/
#include "MenuPCIslandFit.h"

#include <algorithm>
#include <cmath>

#include <QFont>
#include <QFontMetricsF>
#include <QStringList>

#include "GameData.h"
#include "MenuPCGame.h"
#include "MenuPCIslandLand.h"
#include "MenuPCStore.h"
#include "MenuPCWindow.h"
#include "PanelStyle.h"

namespace PcPage
{
namespace
{
QString NameOf(const PcView& view, qint64 member)
{
    const Mon* m = member >= 0 ? view.monAt(PcStore::memberKey(quint32(member))) : nullptr;
    return m ? monName(*m) : QString("A Pokemon");
}

// "A, B or C"
QString OrList(QStringList names)
{
    if (names.size() < 2) return names.join("");
    const QString last = names.takeLast();
    return names.join(", ") + " or " + last;
}

// "Cut or Strength" (the game's move numbers)
QString MovesOr(const QJsonArray& moves)
{
    QStringList names;
    for (const auto& m : moves) names << GameData::MoveNamed(m.toInt());
    return OrList(names);
}
}  // namespace

QString TypesOr(const QJsonArray& types)
{
    QStringList names;
    for (const auto& t : types) names << PcDb::typeNamed(t.toInt());
    return OrList(names);
}

int WrappedLines(const MenuStyle::Canvas& c, qreal px, qreal width, const QString& s)
{
    QFont f;
    PanelStyle::SetGameFont(f, MenuStyle::FontPx(c, px));
    const QFontMetricsF metrics(f);
    const QRectF r = metrics.boundingRect(QRectF(0, 0, width, 1e6), Qt::AlignLeft | Qt::TextWordWrap, s);
    return std::max(1, int(std::ceil(r.height() / std::max<qreal>(1, metrics.lineSpacing()) - 0.01)));
}

void FitPages::close()
{
    const bool keepTip = tip;
    const std::optional<bool> keepSeen = sendSeen;
    *this = FitPages{};
    tip = keepTip;
    sendSeen = keepSeen;
}

bool FitPages::back()
{
    if (!shown()) return false;
    close();
    return true;
}

void FitPages::tick(MenuHost& host, int storeRevision)
{
    if (sendSeen)
    {
        host.storeFitTipSeen(*sendSeen);
        sendSeen.reset();
        askedRevision = -2;
    }
    if (askedRevision == storeRevision) return;
    askedRevision = storeRevision;
    tip = host.storeFitTip();
    if (page == Page::Recommend) recommend = host.storeRecommend(task.asked);
}

bool FitPages::holdBack(Task t, qint64 who, int stars, SetWorking setWorking)
{
    if (stars > 0 || !tip) return false;
    close();
    page = Page::HeadsUp;
    task = std::move(t);
    member = who;
    set = std::move(setWorking);
    sendSeen = false;   // (counted as shown: three times at most)
    tip = false;        // (asked again at the next tick)
    return true;
}

void FitPages::openRecommend(Task t, SetWorking setWorking)
{
    close();
    page = Page::Recommend;
    task = std::move(t);
    set = std::move(setWorking);
    askedRevision = -2;
}

QString FitPages::words(const PcView& view) const
{
    if (page == Page::HeadsUp)
    {
        // D1's words; F1's for the land (a clearing takes twice as long), a node's slowly
        const QString who = NameOf(view, member), types = TypesOr(task.types);
        if (task.kind == "clearing")
            return QString("%1 isn't a good fit for this %2. It will earn EXP, but it will take twice as long. %3 types clear it best.")
                .arg(who, task.name.toLower(), types);
        const QString slower = task.kind == "node" ? QString("it will work the %1 slowly").arg(task.name)
                                                   : QString("it won't make the %1 any faster").arg(task.name);
        return QString("%1 isn't a good fit for the %2. It will earn EXP, but %3. %4 types work it best.").arg(who, task.name, slower, types);
    }
    if (page != Page::Recommend) return {};
    if (recommend.isEmpty()) return "Asking the island…";
    if (recommend["locked"].toBool()) return QString("Nobody can work the %1 until its badges are won.").arg(task.name);
    if (!recommend["reached"].toBool()) return "Clear a way to it first.";
    // what is good for it: each a star
    QStringList good{QString("%1 types").arg(TypesOr(recommend["types"].toArray()))};
    if (!recommend["moves"].toArray().isEmpty()) good << QString("knowing %1").arg(MovesOr(recommend["moves"].toArray()));
    good << "fully evolved" << "Gifted or rarer";
    QString head = QString("Good for the %1 (each is a star): %2.").arg(task.name, good.join(", "));
    if (recommend["who"].toArray().isEmpty())
        return head + QString(" Nobody here fits: bring %1 types.").arg(TypesOr(recommend["types"].toArray()));
    return head;
}

std::vector<FitPages::Row> FitPages::rows(const PcView& view)
{
    std::vector<Row> out;
    if (page == Page::HeadsUp)
    {
        const qint64 who = member;
        out.push_back({"Use it anyway", true, [this, who](PcView& v) {
                           const SetWorking s = set;
                           close();
                           s(v, who);
                           return true;
                       }});
        out.push_back({"Recommend", true, [this](PcView&) {
                           openRecommend(task, set);
                           return false;
                       }});
        out.push_back({"Don't tell me again", true, [this, who](PcView& v) {
                           const SetWorking s = set;
                           close();
                           sendSeen = true;
                           s(v, who);
                           return true;
                       }});
        return out;
    }
    if (page != Page::Recommend) return out;
    const int most = recommend["stars_max"].toInt();
    for (const auto& value : recommend["who"].toArray())
    {
        const QJsonObject w = value.toObject();
        const qint64 who = qint64(w["id"].toDouble());
        QStringList why;
        if (w["evolved"].toBool()) why << "fully evolved";
        if (!w["knows"].isNull()) why << QString("knows %1").arg(GameData::MoveNamed(w["knows"].toInt()));
        if (w["rare"].toBool()) why << "Gifted or rarer";
        QString label = QString("%1  %2").arg(NameOf(view, who), Stars(w["stars"].toInt(), most));
        if (!why.isEmpty()) label += " · " + why.join(", ");
        if (w["busy"].toBool()) label += " · leaves its job";
        out.push_back({label, true, [this, who](PcView& v) {
                           const SetWorking s = set;
                           close();
                           s(v, who);
                           return true;
                       }});
    }
    return out;
}

QJsonObject FitPages::state() const
{
    if (!shown()) return {};
    return {{"page", page == Page::HeadsUp ? "heads_up" : "recommend"}, {"task", task.asked}, {"kind", task.kind},
            {"member", double(member)}, {"recommend", recommend}};
}
}  // namespace PcPage
