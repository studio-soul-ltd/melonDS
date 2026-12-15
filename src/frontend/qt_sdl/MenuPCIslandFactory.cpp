/*
    Duotone: the island's factory cards (GPL-3.0, same as melonDS): MenuPCIslandFactory.h.
*/
#include "MenuPCIslandFactory.h"

#include <algorithm>

#include "MenuGadgets.h"
#include "MenuPCGame.h"
#include "MenuPCIslandLand.h"
#include "MenuPCStore.h"
#include "MenuPCWindow.h"

using namespace MenuStyle;

namespace PcPage
{
namespace
{
// the store asked again this often while a card is open (ticks: the bar moves); the card's size
// and spacing (units, as the land's card)
constexpr int RefreshTicks = 30;
constexpr qreal CardW = 340, BuildW = 300, Gap = 12, Pad = 14, Line = 20;

QJsonArray Rect(const QRectF& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; }

// "2 Wood, 1 Stone" (empty: `none`)
QString Amounts(const QJsonArray& list, const QString& none = QString())
{
    QStringList parts;
    for (const auto& v : list)
    {
        const QJsonObject a = v.toObject();
        parts << QString("%1 %2").arg(a["count"].toInt()).arg(a["name"].toString());
    }
    return parts.isEmpty() ? none : parts.join(", ");
}

QString NameOf(const PcView& view, const QJsonValue& member)
{
    const Mon* m = member.isDouble() ? view.monAt(PcStore::memberKey(quint32(member.toDouble()))) : nullptr;
    return m ? monName(*m) : QString("A Pokemon");
}

QJsonObject Order(const char* what, std::initializer_list<std::pair<const char*, QJsonValue>> args)
{
    QJsonObject o{{"do", what}};
    for (const auto& [k, v] : args) o[k] = v;
    return o;
}

// " · needs 3 badges" (empty when none are needed)
QString Needs(int badges)
{
    return badges > 0 ? QString(" · needs %1 badge%2").arg(badges).arg(badges == 1 ? "" : "s") : QString();
}

// a batch's time at `rate` (one-unit seconds a second: duo_pocket_factory's rate_alone or rate_worked)
QString BatchTime(const QJsonObject& m, int rate)
{
    return Duration((m["seconds"].toInt() + std::max(rate, 1) - 1) / std::max(rate, 1));
}

// which card a machine has (duo_pocket_factory's `card`, decided there once: review finding 6
// of the ore piece): every part of the card below follows it
enum class CardKind { Machine, Node, NodeWithBuilding };

CardKind KindOf(const QJsonObject& m)
{
    const QString card = m["card"].toString();
    if (card == "node") return CardKind::Node;
    if (card == "node_with_building") return CardKind::NodeWithBuilding;
    return CardKind::Machine;
}

// one of the card's buttons under its routes
struct CardButton
{
    int hit;
    QString label;
    bool enabled;
};

// the buttons under a card's routes: a machine's Bring, Send, Move, Pick up; a node's Bring, Send
// and Build (the building that fits it, if any: never Move or Pick up, the land placed it); a node
// with a building's Bring, Send, Upgrade, Take down
std::vector<CardButton> ButtonsOf(CardKind kind, const QJsonObject& m)
{
    std::vector<CardButton> out{{FactoryCards::Bring, "Bring", !m["inputs"].toArray().isEmpty()},
                                {FactoryCards::Send, "Send", !m["outputs"].toArray().isEmpty()}};
    if (kind == CardKind::Machine)
    {
        out.push_back({FactoryCards::Move, "Move", true});
        out.push_back({FactoryCards::PickUp, "Pick up", true});
    }
    else if (kind == CardKind::Node)
    {
        const QJsonArray offers = m["can_build"].toArray();
        if (!offers.isEmpty())
        {
            const QJsonObject o = offers[0].toObject();
            out.push_back({FactoryCards::BuildOn, QString("Build %1").arg(o["name"].toString()), !o["locked"].toBool() && o["can_pay"].toBool()});
        }
    }
    else
    {
        const QJsonObject next = m["building"].toObject()["next"].toObject();
        out.push_back({FactoryCards::Upgrade, "Upgrade", !next.isEmpty() && !next["locked"].toBool() && next["can_pay"].toBool()});
        out.push_back({FactoryCards::TakeDown, "Take down", true});
    }
    return out;
}

// a node's line about the building that can go over it: "Build over it: Mine · 20 Stone, 10
// Planks · needs 3 badges" (empty: none fits); no article, so any name reads right (finding 7)
QString BuildOverWords(const QJsonObject& m)
{
    const QJsonArray offers = m["can_build"].toArray();
    if (offers.isEmpty()) return {};
    const QJsonObject o = offers[0].toObject();
    return QString("Build over it: %1 · %2%3").arg(o["name"].toString(), Amounts(o["cost"].toArray(), "free"), Needs(o["badges"].toInt()));
}

// a building's line about its next upgrade: "Upgrade 2 of 3: 10 Bricks, 10 Iron Ore · needs 4 badges"
QString UpgradeWords(const QJsonObject& m)
{
    const QJsonObject b = m["building"].toObject();
    const QJsonObject next = b["next"].toObject();
    if (next.isEmpty()) return QString("Fully upgraded (%1 of %1).").arg(b["steps"].toInt());
    return QString("Upgrade %1 of %2: %3%4")
        .arg(b["step"].toInt() + 1)
        .arg(b["steps"].toInt())
        .arg(Amounts(next["cost"].toArray(), "free"), Needs(next["badges"].toInt()));
}
}  // namespace

void FactoryCards::openBuild()
{
    close();
    stopPlacing();
    shows = Shows::Build;
}

void FactoryCards::openMachine(qint64 id, QPointF at)
{
    close();
    stopPlacing();
    shows = Shows::Machine;
    machine = id;
    anchor = at;
}

bool FactoryCards::back()
{
    if (!open()) return false;
    if (fit.back()) return true;
    if (shows == Shows::Machine && page != Page::Main)
    {
        page = Page::Main;
        draft = {};
        return true;
    }
    close();
    return true;
}

void FactoryCards::tick(MenuHost& host, int storeRevision)
{
    if (!open()) return;
    fit.tick(host, storeRevision);
    if (askedRevision == storeRevision && ++ticks < RefreshTicks) return;
    askedRevision = storeRevision;
    ticks = 0;
    info = host.storeFactory();
    if (info.isEmpty() || (shows == Shows::Machine && machineInfo().isEmpty())) close();   // (the island closed, the machine gone)
}

std::vector<QJsonObject> FactoryCards::routesOf() const
{
    std::vector<QJsonObject> out;
    const QJsonValue mine = double(machine);
    for (const auto& v : info["routes"].toArray())
    {
        const QJsonObject r = v.toObject();
        if (r["from"] == mine || r["to"] == mine) out.push_back(r);
    }
    return out;
}

QJsonObject FactoryCards::machineInfo() const
{
    for (const auto& v : info["machines"].toArray())
        if (v.toObject()["id"].toInt() == machine) return v.toObject();
    return {};
}

FitPages::Offer FactoryCards::offer() const
{
    const QJsonObject m = machineInfo();
    // (a node worked by hand gets the node's heads-up words; a building over one runs alone, so it
    // gets a machine's)
    const QString kind = KindOf(m) == CardKind::Node ? "node" : "machine";
    const FitPages::Task task{QJsonObject{{"machine", double(machine)}}, kind, m["name"].toString(), m["types"].toArray()};
    return {task, m["takes_workers"].toBool(), m["who"].toArray(), info["stars_max"].toInt(), nullptr};
}

FitPages::SetWorking FactoryCards::setWorking() const
{
    const qint64 id = machine;
    const QString name = machineInfo()["name"].toString();
    return [id, name](PcView& v, qint64 member) {
        const QString done = QString("%1 works the %2.").arg(NameOf(v, double(member)), name);
        v.factory({Order("work_machine", {{"id", double(id)}, {"member", double(member)}}), done, member});
    };
}

void FactoryCards::nextDraftPage()
{
    const QJsonObject m = machineInfo();
    if (draft.material < 0)
    {
        const QJsonArray list = m[draft.send ? "outputs" : "inputs"].toArray();
        if (list.size() != 1) { page = Page::Material; return; }
        draft.material = list[0].toObject()["material"].toInt();
    }
    page = draft.send && draft.to.isUndefined() ? Page::Where : Page::Carrier;
}

QString FactoryCards::rowsTitle() const
{
    switch (shows)
    {
    case Shows::Build: return info["offer"].toArray().isEmpty() ? "Nothing to build yet." : QString();
    case Shows::Nothing: return {};
    case Shows::Machine: break;
    }
    const QJsonObject m = machineInfo();
    if (page == Page::Material) return draft.send ? "Send which?" : "Bring which?";
    if (page == Page::Where) return "Send it where?";
    if (page == Page::Carrier) return info["carriers"].toArray().isEmpty() ? "No Pokemon here can carry." : "Who carries it?";
    if (page == Page::PickUp) return QString("Pick up the %1? Half its cost comes back, and what it holds.").arg(m["name"].toString());
    if (page == Page::TakeDown)
        return QString("Take down the %1? Half of it and its upgrades come back; the %2 stays.")
            .arg(m["name"].toString(), m["node_name"].toString().toLower());
    if (m["who"].toArray().isEmpty()) return {};   // (nobody on the island, or a node before its badges: the store offers none)
    return m["worker"].isNull() ? "Work it with" : "Or work it with";
}

std::vector<FactoryCards::Row> FactoryCards::rows(const PcView& view)
{
    std::vector<Row> out;
    if (shows == Shows::Build)
    {
        for (const auto& v : info["offer"].toArray())
        {
            const QJsonObject o = v.toObject();
            const bool locked = o["locked"].toBool();
            const int badges = o["badges"].toInt();
            QString label = QString("%1 · %2").arg(o["name"].toString(), Amounts(o["cost"].toArray(), "free"));
            if (locked) label += QString(" · needs %1 badge%2").arg(badges).arg(badges == 1 ? "" : "s");
            else if (!o["can_pay"].toBool()) label += " · not enough";
            // (a building goes over a node, from the node's card: choosing it says so)
            const QString over = o["over"].toString();
            if (!over.isEmpty())
            {
                label += QString(" · builds over: %1").arg(over);
                const QString hint = QString("Tap the %1 you want the %2 on.").arg(over, o["name"].toString());
                out.push_back({label, !locked && o["can_pay"].toBool(), [this, hint](PcView& v) {
                                   close();
                                   v.say(hint);
                                   return Acted::Done;
                               }});
                continue;
            }
            const QJsonArray size = o["size"].toArray();
            const Placing next{o["kind"].toInt(), QSize(size[0].toInt(), size[1].toInt()), o["name"].toString(), -1, 0};
            out.push_back({label, !locked && o["can_pay"].toBool(), [this, next](PcView& v) {
                               close();
                               place = next;
                               v.say(QString("Where should the %1 go? Pick cleared land.").arg(next.name));
                               return Acted::Placing;
                           }});
        }
        return out;
    }
    if (shows != Shows::Machine) return out;
    // the offer (the main page's, MenuPCIslandFit.h) and the fit pages over the card
    if (fit.shown() || page == Page::Main)
    {
        for (FitPages::Row& r : fit.rows(view, offer(), setWorking()))
            out.push_back({r.label, r.enabled, [choose = std::move(r.choose)](PcView& v) {
                               choose(v);
                               return Acted::Done;
                           }});
        return out;
    }
    const QJsonObject m = machineInfo();
    const qint64 id = machine;
    switch (page)
    {
    case Page::Main: break;
    case Page::Material:
        for (const auto& a : m[draft.send ? "outputs" : "inputs"].toArray())
        {
            const QJsonObject o = a.toObject();
            const int material = o["material"].toInt();
            out.push_back({o["name"].toString(), true, [this, material](PcView&) {
                               draft.material = material;
                               nextDraftPage();
                               return Acted::Done;
                           }});
        }
        break;
    case Page::Where:
    {
        out.push_back({"To the house", true, [this](PcView&) {
                           draft.to = "house";
                           nextDraftPage();
                           return Acted::Done;
                       }});
        // the other machines that take it
        for (const auto& v : info["machines"].toArray())
        {
            const QJsonObject o = v.toObject();
            if (o["id"].toInt() == id) continue;
            bool takes = false;
            for (const auto& in : o["inputs"].toArray()) takes |= in.toObject()["material"].toInt() == draft.material;
            if (!takes) continue;
            const int to = o["id"].toInt();
            out.push_back({QString("To the %1").arg(o["name"].toString()), true, [this, to](PcView&) {
                               draft.to = to;
                               nextDraftPage();
                               return Acted::Done;
                           }});
        }
        break;
    }
    case Page::Carrier:
    {
        const Draft d = draft;
        QString material;
        for (const auto& a : m[d.send ? "outputs" : "inputs"].toArray())
            if (a.toObject()["material"].toInt() == d.material) material = a.toObject()["name"].toString();
        for (const auto& v : info["carriers"].toArray())
        {
            const QJsonObject c = v.toObject();
            QString label = QString("%1 · carries %2").arg(NameOf(view, c["id"])).arg(c["load"].toInt());
            if (c["flies"].toBool()) label += " · flies";
            if (c["busy"].toBool()) label += " · leaves its job";
            const qint64 carrier = qint64(c["id"].toDouble());
            const QString done = QString("%1 carries the %2.").arg(NameOf(view, c["id"]), material);
            out.push_back({label, true, [this, d, carrier, done](PcView& v) {
                               v.factory({Order("add_route", {{"from", d.from}, {"to", d.to}, {"material", d.material}, {"carrier", double(carrier)}}),
                                          done, carrier});
                               page = Page::Main;
                               draft = {};
                               return Acted::Done;
                           }});
        }
        break;
    }
    case Page::PickUp:
    case Page::TakeDown: break;
    }
    if (int(out.size()) > RowsMax) out.resize(size_t(RowsMax));
    return out;
}

FactoryCards::Acted FactoryCards::act(int id, PcView& view)
{
    if (!open() || info.isEmpty()) return Acted::Nothing;
    if (id >= Rows && id < Rows + RowsMax)
    {
        // (the rows as painted: a refresh since, which may sort them anew, doesn't change what a
        // tap on one does: review N6)
        const size_t i = size_t(id - Rows);
        if (i >= rowsPainted.size() || !rowsPainted[i].enabled) return Acted::Nothing;
        const Row row = rowsPainted[i];
        return row.choose(view);
    }
    if (shows != Shows::Machine) return Acted::Nothing;
    const QJsonObject m = machineInfo();
    if (m.isEmpty()) return Acted::Nothing;
    const QString name = m["name"].toString();
    const double mid = double(machine);
    if (id >= RouteStops && id < RouteStops + RoutesMax)
    {
        const size_t n = size_t(id - RouteStops);
        if (n >= routesPainted.size()) return Acted::Nothing;
        const QJsonObject r = routesPainted[n];
        view.factory({Order("remove_route", {{"id", r["id"]}}), QString("The %1 isn't carried that way any more.").arg(r["name"].toString())});
        return Acted::Done;
    }
    switch (id)
    {
    case Stop:
        if (m["worker"].isNull()) return Acted::Nothing;
        view.factory({Order("stop_machine", {{"id", mid}}), QString("The %1 works alone now.").arg(name)});
        return Acted::Done;
    case Bring:
        if (m["inputs"].toArray().isEmpty()) return Acted::Nothing;
        draft = {QJsonValue("house"), QJsonValue(mid), -1, false};
        nextDraftPage();
        return Acted::Done;
    case Send:
        if (m["outputs"].toArray().isEmpty()) return Acted::Nothing;
        draft = {QJsonValue(mid), QJsonValue(QJsonValue::Undefined), -1, true};
        nextDraftPage();
        return Acted::Done;
    case Move:
    {
        const QJsonArray size = m["size"].toArray();
        const Placing moved{m["kind"].toInt(), QSize(size[0].toInt(), size[1].toInt()), name, machine, m["turn"].toInt()};
        close();
        place = moved;
        view.say(QString("Where should the %1 go? Pick cleared land.").arg(name));
        return Acted::Placing;
    }
    case PickUp:
        page = Page::PickUp;
        return Acted::Done;
    case BuildOn:
    {
        const QJsonArray offers = m["can_build"].toArray();
        if (offers.isEmpty()) return Acted::Nothing;
        const QJsonObject o = offers[0].toObject();
        view.factory({Order("build_on", {{"id", mid}, {"kind", o["kind"]}}),
                      QString("The %1 is built over the %2.").arg(o["name"].toString(), m["node_name"].toString())});
        return Acted::Done;
    }
    case Upgrade:
        if (m["building"].toObject()["next"].toObject().isEmpty()) return Acted::Nothing;
        view.factory({Order("upgrade_machine", {{"id", mid}}), QString("The %1 is upgraded.").arg(name)});
        return Acted::Done;
    case TakeDown:
        if (m["building"].toObject().isEmpty()) return Acted::Nothing;
        page = Page::TakeDown;
        return Acted::Done;
    case MoreRoutes:
        routeFirst += RoutesMax;
        return Acted::Done;
    case Yes:
        if (page == Page::TakeDown)
        {
            view.factory({Order("remove_building", {{"id", mid}}), QString("The %1 was taken down.").arg(name)});
            page = Page::Main;
            return Acted::Done;
        }
        if (page != Page::PickUp) return Acted::Nothing;
        view.factory({Order("remove_machine", {{"id", mid}}), QString("The %1 was picked up.").arg(name)});
        close();
        return Acted::Done;
    case No:
        return back() ? Acted::Done : Acted::Nothing;
    default: return Acted::Nothing;
    }
}

QString FactoryCards::fitWords(const PocketIsland::Under& under) const
{
    using Fit = PocketIsland::Under::Fit;
    switch (under.fit)
    {
    case Fit::NotAsked: return {};
    case Fit::Yes: return QString("The %1 fits here.").arg(place.name);
    case Fit::OffLand: return "That's off the land.";
    case Fit::Covered: return "Clear the land here first.";
    case Fit::Machine: return "Another machine stands here.";
    case Fit::Building: return "Something already stands here.";
    }
    return {};
}

void FactoryCards::placeAt(const PocketIsland::Under& under, PcView& view)
{
    if (!placing()) return;
    if (under.fit != PocketIsland::Under::Fit::Yes)
    {
        view.say(under.fit == PocketIsland::Under::Fit::NotAsked ? QString("Pick that place again.") : fitWords(under));
        return;
    }
    const QJsonArray tile{under.corner.x(), under.corner.y()};
    if (place.moved >= 0)
        view.factory({Order("move_machine", {{"id", double(place.moved)}, {"tile", tile}, {"turn", place.turn}}),
                      QString("The %1 moved.").arg(place.name)});
    else
        view.factory({Order("place_machine", {{"kind", place.kind}, {"tile", tile}, {"turn", place.turn}}),
                      QString("The %1 is built.").arg(place.name)});
    stopPlacing();
}

qreal FactoryCards::lay(QPainter* p, const Canvas& c, const Theme& t, const PcView& view, QRectF in, int focusedId, bool keep,
                        const Tappable& tappable)
{
    const qreal line = c.u(Line), bh = c.u(c.phone ? 44 : 36), gapRow = c.u(6);
    qreal y = in.top();
    auto text = [&](qreal px, const QColor& colour, const QString& s, int lines = 1) {
        if (p)
        {
            Font(*p, c, px);
            Text(*p, QRectF(in.left(), y, in.width(), line * lines), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, s, colour);
            if (keep) linesShown.append(s);
        }
        y += line * lines;
    };
    auto button = [&](int hit, const QRectF& r, const QString& label, bool enabled, qreal px) {
        if (!p) return;
        MenuGadgets::Button(*p, c, r, t, label, enabled, focusedId == hit, false, px);
        if (enabled) tappable(hit, r);
        if (keep) (hit >= Rows && hit < Rows + RowsMax ? rowsShown : buttonsShown).push_back({hit, label, enabled, r});
    };
    const QJsonObject m = machineInfo();
    const bool machineCard = shows == Shows::Machine;
    const CardKind kind = KindOf(m);

    // the title: Build, or the machine's name
    text(c.phone ? 18 : 16, t.title, machineCard ? m["name"].toString() : QString("Build"));
    if (!machineCard)
        text(c.phone ? 13 : 12, t.textDim, QString("Pouch: %1").arg(Amounts(info["pouch"].toArray(), "empty (clear the land for wood and stone)")), 2);
    else if (page == Page::Main && !fit.shown())
    {
        // what it makes, what it holds and how far, who works it (a node, piece 4c-3a: found on
        // the land, worked only by a Pokemon, locked till its badges; the ore piece: its size,
        // and a building over it that runs it alone)
        const QString size = SizeWord(m["node_size"]);
        const QString sized = size.isEmpty() ? QString() : size + " · ";
        if (kind == CardKind::NodeWithBuilding)
            text(c.phone ? 13 : 12, t.textDim,
                 QString("Built on: %1 · %2gives %3 · %4 a batch alone")
                     .arg(m["node_name"].toString(), sized, Amounts(m["outputs"].toArray()), BatchTime(m, m["rate_alone"].toInt())));
        else if (kind == CardKind::Node)
            text(c.phone ? 13 : 12, t.textDim,
                 QString("Found on the land · %1gives %2 · %3 a batch")
                     .arg(sized, Amounts(m["outputs"].toArray()), BatchTime(m, m["rate_worked"].toInt())));
        else
            text(c.phone ? 13 : 12, t.textDim,
                 QString("%1 → %2 · %3 alone")
                     .arg(Amounts(m["inputs"].toArray()), Amounts(m["outputs"].toArray()), Duration(m["seconds"].toInt())));
        text(c.phone ? 13 : 12, t.text,
             QString("Holds %1 · made %2").arg(Amounts(m["input"].toArray(), "nothing"), Amounts(m["output"].toArray(), "nothing")));
        if (p)
        {
            const qreal k = std::clamp(m["progress"].toDouble(), 0.0, 1.0);
            const QRectF bar(in.left(), y + c.u(2), in.width(), c.u(10));
            p->save();
            p->setPen(Qt::NoPen);
            p->setBrush(t.surfaceBand);
            p->drawRoundedRect(bar, bar.height() / 2, bar.height() / 2);
            p->setBrush(t.primary);
            p->drawRoundedRect(QRectF(bar.topLeft(), QSizeF(bar.width() * k, bar.height())), bar.height() / 2, bar.height() / 2);
            p->restore();
        }
        y += c.u(18);
        const int badges = m["badges"].toInt();
        if (kind != CardKind::Machine && m["locked"].toBool())
            text(c.phone ? 14 : 13, t.selection, QString("Needs %1 badge%2 before a Pokemon can work it.").arg(badges).arg(badges == 1 ? "" : "s"));
        else if (m["worker"].isNull())
            text(c.phone ? 14 : 13, t.text, kind == CardKind::Node ? "It needs a Pokemon to work it." : "It works alone, slowly.");
        else
        {
            const QRectF stop(in.right() - in.width() * 0.3, y, in.width() * 0.3, bh);
            if (p)
            {
                Font(*p, c, c.phone ? 14 : 13);
                Text(*p, QRectF(in.left(), y, in.width() * 0.68, bh), Qt::AlignLeft | Qt::AlignVCenter,
                     QString("%1 works it").arg(NameOf(view, m["worker"])), t.text);
            }
            button(Stop, stop, "Stop", true, c.phone ? 15 : 13);
            y += bh + gapRow;
        }
        // a node's building: the one that can go over it, or the next upgrade of the one there
        const QString building = kind == CardKind::Node             ? BuildOverWords(m)
                                 : kind == CardKind::NodeWithBuilding ? UpgradeWords(m)
                                                                      : QString();
        if (!building.isEmpty()) text(c.phone ? 13 : 12, t.textDim, building, 2);
    }

    // the page's rows (offers, workers, materials, destinations, carriers, the fit pages'), or
    // the question (the fit pages: their words)
    if (fit.shown())
    {
        const QString words = fit.words(view);
        text(c.phone ? 13 : 12, t.text, words, WrappedLines(c, c.phone ? 13 : 12, in.width(), words));
        y += c.u(4);
    }
    else if (const QString title = rowsTitle(); !title.isEmpty())
        text(c.phone ? 14 : 13, t.text, title, page == Page::PickUp || page == Page::TakeDown ? 2 : 1);
    const std::vector<Row> rs = rows(view);
    if (p && keep) rowsPainted = rs;
    for (size_t i = 0; i < rs.size(); i++)
    {
        const QRectF b(in.left(), y, in.width(), bh);
        button(Rows + int(i), b, rs[i].label, rs[i].enabled, c.phone ? 14 : 12);
        y += bh + gapRow;
    }
    if (!machineCard) return y;

    if (page == Page::Main && !fit.shown())
    {
        // its routes, each with Stop
        int n = 0;
        auto endName = [&](const QJsonValue& e) {
            if (e.isString()) return QString("the house");
            for (const auto& v : info["machines"].toArray())
                if (v.toObject()["id"] == e) return QString("the %1").arg(v.toObject()["name"].toString());
            return QString("?");
        };
        // (RoutesMax at a time: More shows the next ones, review N7)
        const std::vector<QJsonObject> all = routesOf();
        if (routeFirst >= int(all.size())) routeFirst = 0;
        const auto first = all.begin() + routeFirst;
        const std::vector<QJsonObject> shownRoutes(first, first + std::min<int>(RoutesMax, int(all.end() - first)));
        if (p && keep) routesPainted = shownRoutes;
        for (const QJsonObject& r : shownRoutes)
        {
            const QString words = QString("%1: %2 → %3 · %4")
                                      .arg(r["name"].toString(), endName(r["from"]), endName(r["to"]), NameOf(view, r["carrier"]));
            const QRectF stop(in.right() - in.width() * 0.22, y, in.width() * 0.22, bh);
            if (p)
            {
                Font(*p, c, c.phone ? 13 : 12);
                Text(*p, QRectF(in.left(), y, in.width() * 0.76, bh), Qt::AlignLeft | Qt::AlignVCenter, words, t.text);
            }
            button(RouteStops + n, stop, "Stop", true, c.phone ? 14 : 12);
            y += bh + gapRow;
            n++;
        }
        if (int(all.size()) > RoutesMax)
        {
            const QString more = QString("More routes (%1–%2 of %3)")
                                     .arg(routeFirst + 1)
                                     .arg(routeFirst + int(shownRoutes.size()))
                                     .arg(all.size());
            button(MoreRoutes, QRectF(in.left(), y, in.width(), bh), more, true, c.phone ? 14 : 12);
            y += bh + gapRow;
        }
        // the card's buttons (ButtonsOf), each a quarter of the width, from the left
        y += c.u(4);
        const qreal bw = (in.width() - 3 * c.u(6)) / 4;
        const std::vector<CardButton> buttons = ButtonsOf(kind, m);
        for (size_t i = 0; i < buttons.size(); i++)
            button(buttons[i].hit, QRectF(in.left() + qreal(i) * (bw + c.u(6)), y, bw, bh), buttons[i].label, buttons[i].enabled,
                   c.phone ? 14 : 12);
        return y + bh;
    }
    // the other pages: Back (Pick up's: Pick up and Keep it; Take down's alike)
    if (page == Page::PickUp || page == Page::TakeDown)
    {
        const qreal bw = (in.width() - c.u(8)) / 2;
        button(Yes, QRectF(in.left(), y, bw, bh), page == Page::PickUp ? "Pick up" : "Take down", true, c.phone ? 15 : 13);
        button(No, QRectF(in.left() + bw + c.u(8), y, bw, bh), "Keep it", true, c.phone ? 15 : 13);
    }
    else button(No, QRectF(in.left(), y, in.width() * 0.4, bh), "Back", true, c.phone ? 15 : 13);
    return y + bh;
}

void FactoryCards::paint(QPainter& p, const Canvas& c, const Theme& t, const PcView& view, QRectF safe, QRectF clear,
                         QRectF buildButton, int focusedId, bool keep, const Tappable& tappable)
{
    if (keep) { shownRect = QRectF(); rowsShown.clear(); buttonsShown.clear(); linesShown.clear(); }
    if (!open() || info.isEmpty()) return;
    const qreal pad = c.u(Pad), w = c.u(shows == Shows::Build ? BuildW : CardW);
    const qreal h = lay(nullptr, c, t, view, QRectF(0, 0, w - 2 * pad, 0), -1, false, tappable) + 2 * pad;
    const QSizeF size(w, h);
    const qreal gap = c.u(Gap);
    // Build's below its button (their right edges lined up); a machine's beside the tap
    const qreal x = shows == Shows::Build ? buildButton.right() - size.width()
                    : anchor.x() + gap + size.width() <= safe.right() ? anchor.x() + gap
                                                                      : anchor.x() - gap - size.width();
    const qreal y = shows == Shows::Build ? buildButton.bottom() + gap : anchor.y() - size.height() / 2;
    const QRectF r(std::clamp(x, safe.left(), safe.right() - size.width()),
                   std::clamp(y, clear.top(), std::max(clear.top(), clear.bottom() - size.height())), size.width(), size.height());
    if (keep) shownRect = r;
    MenuStyle::Panel(p, c, r, t);
    tappable(Panel, r);
    lay(&p, c, t, view, r.adjusted(pad, pad, -pad, -pad), focusedId, keep, tappable);
}

QJsonObject FactoryCards::state(const PcView& view) const
{
    static const char* const pages[] = {"main", "material", "where", "carrier", "pick_up", "take_down"};
    QJsonArray rowsJson, buttons;
    for (const Shown& s : rowsShown) rowsJson.append(QJsonObject{{"hit", s.hit}, {"label", s.label}, {"enabled", s.enabled}, {"rect", Rect(s.rect)}});
    for (const Shown& s : buttonsShown)
        buttons.append(QJsonObject{{"hit", s.hit}, {"label", s.label}, {"enabled", s.enabled}, {"rect", Rect(s.rect)}});
    const QJsonValue placingJson =
        placing() ? QJsonValue(QJsonObject{{"kind", place.kind}, {"size", QJsonArray{place.size.width(), place.size.height()}}, {"moved", double(place.moved)}})
                  : QJsonValue();
    return {{"shows", shows == Shows::Build ? QJsonValue("build") : shows == Shows::Machine ? QJsonValue("machine") : QJsonValue()},
            {"page", fit.allShown() ? "workers" : pages[int(page)]}, {"fit", fit.state(view)}, {"machine", double(machineShown())},
            {"placing", placingJson}, {"pouch", info["pouch"]},
            {"facts", shows == Shows::Machine ? QJsonValue(machineInfo()) : QJsonValue()}, {"rows", rowsJson}, {"buttons", buttons},
            {"lines", QJsonArray::fromStringList(linesShown)},
            {"rect", Rect(shownRect)}};
}
}  // namespace PcPage
