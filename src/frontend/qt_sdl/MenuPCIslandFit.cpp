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
// the Pokemon a card's main page offers (More Pokemon: all the store offers)
constexpr int BestMain = 3;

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
    page = Page::Nothing;
    task = {};
    set = {};
    member = -1;
    recommend = {};
    said = {};
}

bool FitPages::back()
{
    if (!shown()) return false;
    close();
    return true;
}

void FitPages::tick(MenuHost& host, int storeRevision)
{
    if (askedRevision == storeRevision) return;
    askedRevision = storeRevision;
    tip = host.storeFitTip();
    if (page == Page::Recommend) recommend = host.storeRecommend(task.asked);
}

std::vector<FitPages::Entry> FitPages::entries(const Offer& offer) const
{
    std::vector<Entry> out;
    if (!offer.open || (page != Page::Nothing && page != Page::All)) return out;
    const int shown = std::min<int>(page == Page::All ? RowsMost : BestMain, offer.who.size());
    for (int i = 0; i < shown; i++) out.push_back({Entry::Does::Member, offer.who[i].toObject()});
    if (page == Page::All) return out;
    if (offer.who.size() > BestMain) out.push_back({Entry::Does::More, {}});
    out.push_back({Entry::Does::Recommend, {}});
    return out;
}

bool FitPages::choose(PcView& view, const Task& t, const SetWorking& setWorking, qint64 who, int stars)
{
    if (stars > 0 || !tip)
    {
        close();
        setWorking(view, who);
        return true;
    }
    page = Page::HeadsUp;
    task = t;
    member = who;
    set = setWorking;
    view.fitTipSeen(false);   // (counted as shown: three times at most)
    return false;
}

void FitPages::openRecommend(const Task& t, const SetWorking& setWorking)
{
    page = Page::Recommend;
    task = t;
    set = setWorking;
    recommend = {};
    askedRevision = -2;
}

QString FitPages::wordsOf(const PcView& view) const
{
    if (page == Page::All) return task.kind == "clearing" ? "Clear with" : "Work it with";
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
    // what is good for it: each a star
    QStringList good{QString("%1 types").arg(TypesOr(recommend["types"].toArray()))};
    if (!recommend["moves"].toArray().isEmpty()) good << QString("knowing %1").arg(MovesOr(recommend["moves"].toArray()));
    good << "fully evolved" << "Gifted or rarer";
    QString head = QString("Good for the %1 (each is a star): %2.").arg(task.name, good.join(", "));
    if (recommend["who"].toArray().isEmpty())
        return head + QString(" Nobody here fits: bring %1 types.").arg(TypesOr(recommend["types"].toArray()));
    return head;
}

QString FitPages::words(const PcView& view)
{
    said = wordsOf(view);
    return said;
}

std::vector<FitPages::Row> FitPages::rows(const PcView& view, const Offer& offer, const SetWorking& setWorking)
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
                           v.fitTipSeen(true);
                           s(v, who);
                           return true;
                       }});
        return out;
    }
    if (page == Page::Recommend)
    {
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
    // the card's offer (its main page, or More Pokemon's)
    for (const Entry& e : entries(offer))
    {
        if (e.does == Entry::Does::More)
        {
            const Task t = offer.task;
            out.push_back({QString("More Pokemon (%1)").arg(std::min<int>(RowsMost, offer.who.size())), true, [this, t](PcView&) {
                               page = Page::All;
                               task = t;
                               return false;
                           }});
            continue;
        }
        if (e.does == Entry::Does::Recommend)
        {
            const Task t = offer.task;
            out.push_back({"Recommend", true, [this, t, setWorking](PcView&) {
                               openRecommend(t, setWorking);
                               return false;
                           }});
            continue;
        }
        const int stars = e.who["stars"].toInt();
        const qint64 who = qint64(e.who["id"].toDouble());
        QString label = QString("%1  %2").arg(NameOf(view, who), Stars(stars, offer.most));
        if (offer.extra) label += "  " + offer.extra(e.who);
        if (stars == 0) label += " · not a good fit";
        if (e.who["busy"].toBool()) label += " · leaves its job";
        const Task t = offer.task;
        out.push_back({label, true, [this, t, setWorking, who, stars](PcView& v) { return choose(v, t, setWorking, who, stars); }});
    }
    return out;
}

QJsonArray FitPages::offerState(const Offer& offer) const
{
    QJsonArray out;
    for (const Entry& e : entries(offer))
    {
        if (e.does == Entry::Does::More) out.append(QJsonObject{{"does", "more"}});
        else if (e.does == Entry::Does::Recommend) out.append(QJsonObject{{"does", "recommend"}});
        else
        {
            QJsonObject row = e.who;
            row["does"] = "member";
            out.append(row);
        }
    }
    return out;
}

QJsonObject FitPages::state() const
{
    if (!shown()) return {{"tip", tip}};
    static const char* const pages[] = {"", "all", "heads_up", "recommend"};
    return {{"page", pages[int(page)]}, {"task", task.asked}, {"kind", task.kind}, {"member", double(member)},
            {"words", said}, {"recommend", recommend}, {"tip", tip}};
}
}  // namespace PcPage
