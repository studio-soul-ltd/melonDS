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
        parts << QString("%1 %2").arg(a["count"].toInt()).arg(ThingName(a));
    }
    return parts.isEmpty() ? none : parts.join(", ");
}

// a cost, saying when the Bag pays part of it (the rules' split, duo_pocket_factory's from_bag
// and short: the Crates first, then the Materials in the Bag): "8 Planks (3 from the Bag)", "8
// Planks (5 of 8)" when both together are short
QString CostWords(const QJsonArray& cost)
{
    QStringList parts;
    for (const auto& v : cost)
    {
        const QJsonObject a = v.toObject();
        const int count = a["count"].toInt(), bag = a["from_bag"].toInt(), shortBy = a["short"].toInt();
        QString part = QString("%1 %2").arg(count).arg(ThingName(a));
        if (shortBy > 0) part += QString(" (%1 of %2)").arg(count - shortBy).arg(count);
        else if (bag > 0) part += QString(" (%1 from the Bag)").arg(bag);
        parts << part;
    }
    return parts.isEmpty() ? QString("free") : parts.join(", ");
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
// of the ore piece): every part of the card below follows it (4c-3b: a crate's is the Crate
// Terminal, a plant's its fruit)
enum class CardKind { Machine, Node, NodeWithBuilding, Crate, Plant };

CardKind KindOf(const QJsonObject& m)
{
    const QString card = m["card"].toString();
    if (card == "node") return CardKind::Node;
    if (card == "node_with_building") return CardKind::NodeWithBuilding;
    if (card == "crate") return CardKind::Crate;
    if (card == "plant") return CardKind::Plant;
    return CardKind::Machine;
}

// a route's end in words: "the house", "the Wooden Crate", "the Sawmill"
QString EndName(const QJsonObject& info, const QJsonValue& end)
{
    if (end.isString()) return "the house";
    const QJsonValue id = end.isObject() ? end.toObject()["crate"] : end;
    for (const auto& v : info["machines"].toArray())
        if (v.toObject()["id"] == id) return QString("the %1").arg(v.toObject()["name"].toString());
    return "?";
}

// one of the card's buttons under its routes
struct CardButton
{
    int hit;
    QString label;
    bool enabled;
};

// a Crate Terminal button's hit id (CratePages::Button's, from CollectAll in its order; its Back
// is the card's No), and back
int HitOf(CratePages::Button b)
{
    return b == CratePages::Button::Back ? FactoryCards::No : FactoryCards::CollectAll + int(b);
}
std::optional<CratePages::Button> CrateButtonOf(int hit)
{
    if (hit < FactoryCards::CollectAll || hit > FactoryCards::CrateConfirm) return std::nullopt;
    return CratePages::Button(hit - FactoryCards::CollectAll);
}
static_assert(FactoryCards::CollectAll + int(CratePages::Button::Confirm) == FactoryCards::CrateConfirm, "the terminal's hit ids follow its buttons");

// the Crate Terminal's buttons on its list (Collect all and Put in: CratePages's); a crate's adds
// Move and Pick up
std::vector<CardButton> TerminalButtons(const std::vector<CratePages::ButtonShown>& shown, bool crate)
{
    std::vector<CardButton> out;
    out.reserve(shown.size() + 2);
    for (const auto& b : shown) out.push_back({HitOf(b.which), b.label, b.enabled});
    if (crate)
    {
        out.push_back({FactoryCards::Move, "Move", true});
        out.push_back({FactoryCards::PickUp, "Pick up", true});
    }
    return out;
}

// the buttons under a machine card's routes: a machine's Bring, Send, Move, Pick up; a node's
// Bring, Send and Build (the building that fits it, if any: never Move or Pick up, the land placed
// it); a node with a building's Bring, Send, Upgrade, Take down; a plant's none (the land placed
// it, nobody works it). (A crate's card is a Crate Terminal: TerminalButtons.)
std::vector<CardButton> ButtonsOf(CardKind kind, const QJsonObject& m)
{
    if (kind == CardKind::Plant || kind == CardKind::Crate) return {};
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
    return QString("Build over it: %1 · %2%3").arg(o["name"].toString(), CostWords(o["cost"].toArray()), Needs(o["badges"].toInt()));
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
        .arg(CostWords(next["cost"].toArray()), Needs(next["badges"].toInt()));
}

// the Crates' fill and contents (the Crate Terminal, duo_pocket_factory's `crates`): "Your Crates
// (the house and 2 crates): 7 of 30 kinds", then what they hold
QString CratesWords(const QJsonObject& crates)
{
    const int others = std::max(0, int(crates["holders"].toArray().size()) - 1);
    const QString where = others == 0 ? QString("the house") : QString("the house and %1 crate%2").arg(others).arg(others == 1 ? "" : "s");
    return QString("Your Crates (%1): %2 of %3 kinds").arg(where).arg(crates["used"].toInt()).arg(crates["kinds"].toInt());
}

// a plant's ripening: "3 of 6 ripe · one ripens every 15 min (+25 %: 1 helper)"
QString RipeWords(const QJsonObject& m)
{
    const QJsonObject plant = m["plant"].toObject();
    int ripe = 0;
    for (const auto& v : m["output"].toArray()) ripe += v.toObject()["count"].toInt();
    const int alone = plant["seconds"].toInt(), now = std::max(1, plant["seconds_now"].toInt()), helpers = plant["helpers"].toInt();
    QString words = QString("%1 of %2 ripe · one ripens every %3").arg(ripe).arg(plant["holds"].toInt()).arg(Duration(now));
    if (helpers > 0)
        words += QString(" (+%1 %: %2 helper%3)").arg(qRound((double(alone) / now - 1) * 100)).arg(helpers).arg(helpers == 1 ? "" : "s");
    return words;
}

// who picks a plant: "Picked by the free Pokemon of the Meadow · Grass, Bug or Flying types pick
// it faster"
QString PickedByWords(const QJsonObject& m)
{
    const QJsonObject plant = m["plant"].toObject();
    const QJsonValue place = plant["place"];
    const QString by = place.isString() ? QString("Picked by the free Pokemon of the %1").arg(PcStore::placeName(place.toString()))
                                        : QString("Picked by the free Pokemon of the nearest Place");
    const QJsonArray types = plant["pickers"].toArray();
    return types.isEmpty() ? by : QString("%1 · %2 types pick it faster").arg(by, TypesOr(types));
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

void FactoryCards::openTerminal(QPointF at)
{
    close();
    stopPlacing();
    shows = Shows::Terminal;
    anchor = at;
}

bool FactoryCards::openOn(const PocketIsland::Under& under, QPointF at, PcView&)
{
    if (under.onMachine()) openMachine(under.machine, at);
    else if (under.house) openTerminal(at);
    else return false;
    return true;
}

qint64 FactoryCards::cardId() const
{
    if (shows == Shows::Machine) return machine;
    return shows == Shows::Terminal && crate ? *crate : -1;
}

IslandCard::Went FactoryCards::back()
{
    if (!open()) return {};
    if (fit.back()) return {Went::Is::Page};
    if (shows == Shows::Terminal && page == Page::Main && terminal.back()) return {Went::Is::Page};
    if (cardId() >= 0 && page != Page::Main)
    {
        page = Page::Main;
        draft = {};
        return {Went::Is::Page};
    }
    close();
    return {Went::Is::Closed};
}

void FactoryCards::tick(const Tick& k)
{
    if (!open()) return;
    fit.tick(k.host, k.storeRevision);
    if (askedRevision == k.storeRevision && ++ticks < RefreshTicks) return;
    askedRevision = k.storeRevision;
    ticks = 0;
    info = k.host.storeFactory();
    if (info.isEmpty() || (cardId() >= 0 && machineInfo().isEmpty()))
    {
        close();   // (the island closed, the machine gone)
        return;
    }
    // (a tapped machine that the store says is a crate: its card is the crate's Crate Terminal)
    if (shows == Shows::Machine && KindOf(machineInfo()) == CardKind::Crate)
    {
        shows = Shows::Terminal;
        crate = std::exchange(machine, -1);
    }
}

std::vector<QJsonObject> FactoryCards::routesOf() const
{
    std::vector<QJsonObject> out;
    // (the card's end: a machine's id; the Crate Terminal's the house's "house" or a crate's
    // {"crate": id})
    const QJsonValue mine = shows == Shows::Machine ? QJsonValue(double(machine))
                            : crate                 ? QJsonValue(QJsonObject{{"crate", double(*crate)}})
                                                    : QJsonValue("house");
    for (const auto& v : info["routes"].toArray())
    {
        const QJsonObject r = v.toObject();
        if (r["from"] == mine || r["to"] == mine) out.push_back(r);
    }
    return out;
}

std::vector<std::pair<QJsonValue, QString>> FactoryCards::crateEnds() const
{
    // (the rules' list and walks: duo_pocket_factory's crate_ends, the house first, then each
    // crate nearest the machine)
    std::vector<std::pair<QJsonValue, QString>> out;
    for (const auto& v : machineInfo()["crate_ends"].toArray())
    {
        const QJsonObject e = v.toObject();
        const QJsonValue end = e["end"];
        const int tiles = e["tiles"].toInt();
        if (end.isString()) out.push_back({end, "your Crates (the house)"});
        else
            out.push_back({end, QString("%1 (%2 tile%3 away)").arg(EndName(info, end)).arg(tiles).arg(tiles == 1 ? "" : "s")});
    }
    return out;
}

QJsonObject FactoryCards::machineInfo() const
{
    for (const auto& v : info["machines"].toArray())
        if (v.toObject()["id"].toInt() == cardId()) return v.toObject();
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
    if (draft.want < 0)
    {
        const QJsonArray list = m[draft.send ? "outputs" : "inputs"].toArray();
        if (list.size() != 1) { page = Page::Want; return; }
        draft.want = list[0].toObject()["want"].toInt();
    }
    // (a Bring starts at the house while there are no crates: nothing to choose)
    if (!draft.send && draft.from.isUndefined() && crateEnds().size() == 1) draft.from = "house";
    page = draft.send && draft.to.isUndefined()    ? Page::Where
           : !draft.send && draft.from.isUndefined() ? Page::From
                                                     : Page::Carrier;
}

QString FactoryCards::rowsTitle() const
{
    switch (shows)
    {
    case Shows::Build: return info["offer"].toArray().isEmpty() ? "Nothing to build yet." : QString();
    case Shows::Nothing: return {};
    case Shows::Terminal:
        return page == Page::PickUp
                   ? QString("Pick up the %1? Half its cost comes back; what it holds goes to your other Crates.").arg(machineInfo()["name"].toString())
                   : QString();   // (its list, Put in and the count say their own words: CratePages)
    case Shows::Machine: break;
    }
    const QJsonObject m = machineInfo();
    if (page == Page::Want) return draft.send ? "Send which?" : "Bring which?";
    if (page == Page::From) return "Bring it from where?";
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
            QString label = QString("%1 · %2").arg(o["name"].toString(), CostWords(o["cost"].toArray()));
            if (o["crate_kinds"].isDouble()) label += QString(" · holds %1 kinds").arg(o["crate_kinds"].toInt());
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
    if (shows == Shows::Terminal)
    {
        // the Crate Terminal's list, or Put in's (CratePages)
        if (page != Page::Main) return out;
        for (CratePages::Row& r : terminal.rows(view, info))
            out.push_back({r.label, r.enabled, [choose = std::move(r.choose)](PcView& v) {
                               choose(v);
                               return Acted::Done;
                           }});
        return out;
    }
    if (shows != Shows::Machine) return out;
    const QJsonObject m = machineInfo();
    // the offer (the main page's, MenuPCIslandFit.h) and the fit pages over the card (not a
    // plant's: nobody works it)
    if (page == Page::Main && KindOf(m) == CardKind::Plant) return out;
    if (fit.shown() || page == Page::Main)
    {
        for (FitPages::Row& r : fit.rows(view, offer(), setWorking()))
            out.push_back({r.label, r.enabled, [choose = std::move(r.choose)](PcView& v) {
                               choose(v);
                               return Acted::Done;
                           }});
        return out;
    }
    const qint64 id = machine;
    switch (page)
    {
    case Page::Main: break;
    case Page::Want:
        for (const auto& a : m[draft.send ? "outputs" : "inputs"].toArray())
        {
            const QJsonObject o = a.toObject();
            const int want = o["want"].toInt();
            out.push_back({ThingName(o), true, [this, want](PcView&) {
                               draft.want = want;
                               nextDraftPage();
                               return Acted::Done;
                           }});
        }
        break;
    case Page::From:
        for (const auto& [end, words] : crateEnds())
            out.push_back({QString("From %1").arg(words), true, [this, end = end](PcView&) {
                               draft.from = end;
                               nextDraftPage();
                               return Acted::Done;
                           }});
        break;
    case Page::Where:
    {
        // the Crates' ends (the house, each crate), then the other machines that take it
        for (const auto& [end, words] : crateEnds())
            out.push_back({QString("To %1").arg(words), true, [this, end = end](PcView&) {
                               draft.to = end;
                               nextDraftPage();
                               return Acted::Done;
                           }});
        for (const auto& v : info["machines"].toArray())
        {
            const QJsonObject o = v.toObject();
            if (o["id"].toInt() == id) continue;
            if (!o["takes"].toArray().contains(QJsonValue(draft.want))) continue;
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
        QString thing;
        for (const auto& a : m[d.send ? "outputs" : "inputs"].toArray())
            if (a.toObject()["want"].toInt() == d.want) thing = ThingName(a.toObject());
        for (const auto& v : info["carriers"].toArray())
        {
            const QJsonObject c = v.toObject();
            QString label = QString("%1 · carries %2").arg(NameOf(view, c["id"])).arg(c["load"].toInt());
            if (c["flies"].toBool()) label += " · flies";
            if (c["busy"].toBool()) label += " · leaves its job";
            const qint64 carrier = qint64(c["id"].toDouble());
            const QString done = QString("%1 carries the %2.").arg(NameOf(view, c["id"]), thing);
            out.push_back({label, true, [this, d, carrier, done](PcView& v) {
                               v.factory({Order("add_route", {{"from", d.from}, {"to", d.to}, {"want", d.want}, {"carrier", double(carrier)}}),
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
    return out;
}

int FactoryCards::list() const
{
    // (the card's own pages, the fit pages over a machine card, the Crate Terminal's pages)
    return ((int(shows) * 16 + int(page)) * 16 + fit.list()) * 16 + terminal.list();
}

std::vector<FactoryCards::Row> FactoryCards::pageOf(const PcView& view)
{
    const auto more = [](const QString& words, std::function<void()> next) {
        return Row{words, true, [next = std::move(next)](PcView&) {
                       next();
                       return Acted::Done;
                   }};
    };
    return pager.page(rows(view), rowsRoom, list(), more);
}

IslandCard::Then FactoryCards::act(int id, bool, PcView& view)
{
    if (press(id, view) != Acted::Placing) return {};
    Then then;
    then.is = Then::Is::Placing;
    then.focusLetGo = true;
    return then;
}

FactoryCards::Acted FactoryCards::press(int id, PcView& view)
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
    if (id >= RouteStops && id < RouteStops + RoutesMax)
    {
        const size_t n = size_t(id - RouteStops);
        if (n >= routesPainted.size()) return Acted::Nothing;
        const QJsonObject r = routesPainted[n];
        view.factory({Order("remove_route", {{"id", r["id"]}}),
                      QString("The %1 isn't carried that way any more.").arg(ThingName(r["want"].toObject()))});
        return Acted::Done;
    }
    if (id == MoreRoutes)
    {
        routeFirst += RoutesMax;
        return Acted::Done;
    }
    // the Crate Terminal's own buttons (and Back on its pages: the house's terminal has no machine)
    if (shows == Shows::Terminal && page == Page::Main)
    {
        if (const auto b = CrateButtonOf(id))
        {
            terminal.press(*b, view, info);
            return Acted::Done;
        }
        if (id == No && terminal.shown())
        {
            terminal.back();
            return Acted::Done;
        }
    }
    const QJsonObject m = machineInfo();
    if (m.isEmpty()) return Acted::Nothing;
    const QString name = m["name"].toString();
    const qint64 card = cardId();
    const double mid = double(card);
    switch (id)
    {
    case Stop:
        if (m["worker"].isNull()) return Acted::Nothing;
        view.factory({Order("stop_machine", {{"id", mid}}), QString("The %1 works alone now.").arg(name)});
        return Acted::Done;
    case Bring:
        if (m["inputs"].toArray().isEmpty()) return Acted::Nothing;
        draft = {QJsonValue(QJsonValue::Undefined), QJsonValue(mid), -1, false};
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
        const Placing moved{m["kind"].toInt(), QSize(size[0].toInt(), size[1].toInt()), name, card, m["turn"].toInt()};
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
        return back().is != Went::Is::Nothing ? Acted::Done : Acted::Nothing;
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

// the card's insides laid from the top of `in`: painted when `p` is set (else only measured),
// what was painted kept for the control port while `keep`; `y` the line below what is laid
struct FactoryCards::Pen
{
    FactoryCards& cards;
    QPainter* p;
    const Canvas& c;
    const Theme& t;
    QRectF in;
    int focusedId;
    bool keep;
    const Tappable& tappable;
    qreal y;

    qreal line() const { return c.u(Line); }
    qreal buttonH() const { return c.u(c.phone ? 44 : 36); }
    qreal small() const { return c.phone ? 13 : 12; }

    void text(qreal px, const QColor& colour, const QString& s, int lines = 1)
    {
        if (p)
        {
            Font(*p, c, px);
            Text(*p, QRectF(in.left(), y, in.width(), line() * lines), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, s, colour);
            if (keep) cards.linesShown.append(s);
        }
        y += line() * lines;
    }
    // as many lines as `s` wraps to
    void wrapped(qreal px, const QColor& colour, const QString& s) { text(px, colour, s, WrappedLines(c, px, in.width(), s)); }
    void button(int hit, const QRectF& r, const QString& label, bool enabled, qreal px)
    {
        if (!p) return;
        MenuGadgets::Button(*p, c, r, t, label, enabled, focusedId == hit, false, px);
        if (enabled) tappable(hit, r);
        if (keep) (hit >= Rows && hit < Rows + RowsMax ? cards.rowsShown : cards.buttonsShown).push_back({hit, label, enabled, r});
    }
    // a bar `k` (0-1) along: a batch's or a fruit's progress
    void bar(double k)
    {
        if (p)
        {
            const QRectF r(in.left(), y + c.u(2), in.width(), c.u(10));
            p->save();
            p->setPen(Qt::NoPen);
            p->setBrush(t.surfaceBand);
            p->drawRoundedRect(r, r.height() / 2, r.height() / 2);
            p->setBrush(t.primary);
            p->drawRoundedRect(QRectF(r.topLeft(), QSizeF(r.width() * std::clamp(k, 0.0, 1.0), r.height())), r.height() / 2, r.height() / 2);
            p->restore();
        }
        y += c.u(18);
    }
};

void FactoryCards::layBuild(Pen& pen) const
{
    // what pays: the Crates first, then the Materials in the Bag (4c-3b)
    pen.text(pen.small(), pen.t.textDim, CratesWords(info["crates"].toObject()));
    pen.wrapped(pen.small(), pen.t.textDim, QString("Materials in your Bag: %1").arg(Amounts(info["materials"].toArray(), "none")));
}

void FactoryCards::layTerminal(Pen& pen, const PcView& view) const
{
    // how full the Crates are (a crate's: what it holds itself too); its things are the rows
    // below (CratePages), or the page over them says its words
    pen.text(pen.small(), pen.t.textDim, CratesWords(info["crates"].toObject()));
    if (!terminal.shown())
    {
        if (info["crates"].toObject()["all"].toArray().isEmpty())
            pen.wrapped(pen.small(), pen.t.text, "Empty: cleared land, picked fruit and the machines' goods come here.");
        if (crate) pen.wrapped(pen.small(), pen.t.textDim, QString("This crate holds: %1").arg(Amounts(machineInfo()["crate_holds"].toArray(), "nothing")));
    }
    if (const QString words = terminal.words(view, info); !words.isEmpty()) pen.wrapped(pen.c.phone ? 14 : 13, pen.t.text, words);
}

void FactoryCards::layPlant(Pen& pen, const PcView& view) const
{
    // its fruit, how fast it ripens, who picks it (4c-3b)
    const QJsonObject m = machineInfo();
    pen.text(pen.small(), pen.t.text, RipeWords(m));
    pen.bar(m["progress"].toDouble());
    const QJsonValue picker = m["plant"].toObject()["picker"];
    if (picker.isDouble()) pen.text(pen.c.phone ? 14 : 13, pen.t.text, QString("%1 is picking it.").arg(NameOf(view, picker)));
    pen.wrapped(pen.small(), pen.t.textDim, PickedByWords(m));
}

void FactoryCards::layMachine(Pen& pen, const PcView& view) const
{
    // what it makes, what it holds and how far, who works it (a node, piece 4c-3a: found on the
    // land, worked only by a Pokemon, locked till its badges; the ore piece: its size, and a
    // building over it that runs it alone)
    const QJsonObject m = machineInfo();
    const CardKind kind = KindOf(m);
    const Canvas& c = pen.c;
    const Theme& t = pen.t;
    const QString size = SizeWord(m["node_size"]);
    const QString sized = size.isEmpty() ? QString() : size + " · ";
    if (kind == CardKind::NodeWithBuilding)
        pen.text(pen.small(), t.textDim,
                 QString("Built on: %1 · %2gives %3 · %4 a batch alone")
                     .arg(m["node_name"].toString(), sized, Amounts(m["outputs"].toArray()), BatchTime(m, m["rate_alone"].toInt())));
    else if (kind == CardKind::Node)
        pen.text(pen.small(), t.textDim,
                 QString("Found on the land · %1gives %2 · %3 a batch")
                     .arg(sized, Amounts(m["outputs"].toArray()), BatchTime(m, m["rate_worked"].toInt())));
    else
        pen.text(pen.small(), t.textDim,
                 QString("%1 → %2 · %3 alone")
                     .arg(Amounts(m["inputs"].toArray()), Amounts(m["outputs"].toArray()), Duration(m["seconds"].toInt())));
    pen.text(pen.small(), t.text,
             QString("Holds %1 · made %2").arg(Amounts(m["input"].toArray(), "nothing"), Amounts(m["output"].toArray(), "nothing")));
    pen.bar(m["progress"].toDouble());
    const int badges = m["badges"].toInt();
    if (kind != CardKind::Machine && m["locked"].toBool())
        pen.text(c.phone ? 14 : 13, t.selection, QString("Needs %1 badge%2 before a Pokemon can work it.").arg(badges).arg(badges == 1 ? "" : "s"));
    else if (m["worker"].isNull())
        pen.text(c.phone ? 14 : 13, t.text, kind == CardKind::Node ? "It needs a Pokemon to work it." : "It works alone, slowly.");
    else
    {
        const qreal bh = pen.buttonH();
        const QRectF stop(pen.in.right() - pen.in.width() * 0.3, pen.y, pen.in.width() * 0.3, bh);
        if (pen.p)
        {
            Font(*pen.p, c, c.phone ? 14 : 13);
            Text(*pen.p, QRectF(pen.in.left(), pen.y, pen.in.width() * 0.68, bh), Qt::AlignLeft | Qt::AlignVCenter,
                 QString("%1 works it").arg(NameOf(view, m["worker"])), t.text);
        }
        pen.button(Stop, stop, "Stop", true, c.phone ? 15 : 13);
        pen.y += bh + c.u(6);
    }
    // a node's building: the one that can go over it, or the next upgrade of the one there
    const QString building = kind == CardKind::Node             ? BuildOverWords(m)
                             : kind == CardKind::NodeWithBuilding ? UpgradeWords(m)
                                                                  : QString();
    if (!building.isEmpty()) pen.text(pen.small(), t.textDim, building, 2);
}

qreal FactoryCards::lay(QPainter* p, const Canvas& c, const Theme& t, const PcView& view, QRectF in, int focusedId, bool keep,
                        const Tappable& tappable)
{
    Pen pen{*this, p, c, t, in, focusedId, keep, tappable, in.top()};
    const qreal bh = pen.buttonH(), gapRow = c.u(6);
    const QJsonObject m = machineInfo();
    const CardKind kind = KindOf(m);

    // the title, then the card's body: one part for each card (Build, the Crate Terminal, a
    // plant's, a machine's), on its main page
    const QString title = shows == Shows::Build ? QString("Build") : shows == Shows::Terminal && !crate ? QString("Crate Terminal") : m["name"].toString();
    pen.text(c.phone ? 18 : 16, t.title, title);
    // (the Crate Terminal's pages over its list, Put in's and the count: not its main page)
    const bool terminalPage = shows == Shows::Terminal && page == Page::Main && terminal.shown();
    const bool main = page == Page::Main && !fit.shown() && !terminalPage;
    if (shows == Shows::Build) layBuild(pen);
    else if (shows == Shows::Terminal && page == Page::Main) layTerminal(pen, view);
    else if (kind == CardKind::Plant && main) layPlant(pen, view);
    else if (main) layMachine(pen, view);

    // the page's rows (offers, workers, materials, destinations, carriers, the fit pages'), or
    // the question (the fit pages: their words)
    if (fit.shown())
    {
        const QString words = fit.words(view);
        pen.text(c.phone ? 13 : 12, t.text, words, WrappedLines(c, c.phone ? 13 : 12, in.width(), words));
        pen.y += c.u(4);
    }
    else if (const QString question = rowsTitle(); !question.isEmpty())
        pen.text(c.phone ? 14 : 13, t.text, question, page == Page::PickUp || page == Page::TakeDown ? 2 : 1);
    const std::vector<Row> rs = pageOf(view);
    Q_ASSERT(int(rs.size()) <= RowsMax);
    if (p && keep) rowsPainted = rs;
    for (size_t i = 0; i < rs.size(); i++)
    {
        pen.button(Rows + int(i), QRectF(in.left(), pen.y, in.width(), bh), rs[i].label, rs[i].enabled, c.phone ? 14 : 12);
        pen.y += bh + gapRow;
    }
    if (shows == Shows::Build) return pen.y;

    if (main)
    {
        // its routes, each with Stop
        int n = 0;
        // (RoutesMax at a time: More shows the next ones, review N7)
        const std::vector<QJsonObject> all = routesOf();
        if (routeFirst >= int(all.size())) routeFirst = 0;
        const auto first = all.begin() + routeFirst;
        const std::vector<QJsonObject> shownRoutes(first, first + std::min<int>(RoutesMax, int(all.end() - first)));
        if (p && keep) routesPainted = shownRoutes;
        for (const QJsonObject& r : shownRoutes)
        {
            const QString words = QString("%1: %2 → %3 · %4")
                                      .arg(ThingName(r["want"].toObject()), EndName(info, r["from"]), EndName(info, r["to"]),
                                           NameOf(view, r["carrier"]));
            const QRectF stop(in.right() - in.width() * 0.22, pen.y, in.width() * 0.22, bh);
            if (p)
            {
                Font(*p, c, c.phone ? 13 : 12);
                Text(*p, QRectF(in.left(), pen.y, in.width() * 0.76, bh), Qt::AlignLeft | Qt::AlignVCenter, words, t.text);
            }
            pen.button(RouteStops + n, stop, "Stop", true, c.phone ? 14 : 12);
            pen.y += bh + gapRow;
            n++;
        }
        if (int(all.size()) > RoutesMax)
        {
            const QString more = QString("More routes (%1–%2 of %3)")
                                     .arg(routeFirst + 1)
                                     .arg(routeFirst + int(shownRoutes.size()))
                                     .arg(all.size());
            pen.button(MoreRoutes, QRectF(in.left(), pen.y, in.width(), bh), more, true, c.phone ? 14 : 12);
            pen.y += bh + gapRow;
        }
        // the card's buttons (the Crate Terminal's, or a machine card's: ButtonsOf), each a
        // quarter of the width, from the left
        pen.y += c.u(4);
        const qreal bw = (in.width() - 3 * c.u(6)) / 4;
        const std::vector<CardButton> buttons = shows == Shows::Terminal ? TerminalButtons(terminal.buttons(view, info), crate.has_value()) : ButtonsOf(kind, m);
        if (buttons.empty()) return pen.y;
        for (size_t i = 0; i < buttons.size(); i++)
            pen.button(buttons[i].hit, QRectF(in.left() + qreal(i) * (bw + c.u(6)), pen.y, bw, bh), buttons[i].label,
                       buttons[i].enabled, c.phone ? 14 : 12);
        return pen.y + bh;
    }
    // the other pages: the Crate Terminal's (four to a row: the count's −10 −1 +1 +10, then the
    // move and Back); Back (Pick up's: Pick up and Keep it; Take down's alike)
    if (terminalPage)
    {
        const qreal bw = (in.width() - 3 * c.u(6)) / 4;
        const std::vector<CratePages::ButtonShown> shown = terminal.buttons(view, info);
        for (size_t i = 0; i < shown.size(); i++)
        {
            if (i > 0 && i % 4 == 0) pen.y += bh + gapRow;
            const qreal x = in.left() + qreal(i % 4) * (bw + c.u(6));
            pen.button(HitOf(shown[i].which), QRectF(x, pen.y, bw, bh), shown[i].label, shown[i].enabled, c.phone ? 14 : 12);
        }
    }
    else if (page == Page::PickUp || page == Page::TakeDown)
    {
        const qreal bw = (in.width() - c.u(8)) / 2;
        pen.button(Yes, QRectF(in.left(), pen.y, bw, bh), page == Page::PickUp ? "Pick up" : "Take down", true, c.phone ? 15 : 13);
        pen.button(No, QRectF(in.left() + bw + c.u(8), pen.y, bw, bh), "Keep it", true, c.phone ? 15 : 13);
    }
    else pen.button(No, QRectF(in.left(), pen.y, in.width() * 0.4, bh), "Back", true, c.phone ? 15 : 13);
    return pen.y + bh;
}

void FactoryCards::paint(const Paint& k)
{
    QPainter& p = k.p;
    const Canvas& c = k.c;
    const Theme& t = k.t;
    const QRectF safe = k.safe, clear = k.clear;
    if (k.keep) { shownRect = QRectF(); rowsShown.clear(); buttonsShown.clear(); linesShown.clear(); }
    if (!open() || info.isEmpty()) return;
    const qreal pad = c.u(Pad), w = c.u(shows == Shows::Build ? BuildW : CardW);   // (the Crate Terminal beside the house, as a card)
    const qreal gap = c.u(Gap);
    // as many rows as the card has room for (Build's panel: below its button; a card: the
    // picture's height), a page at a time past that (RowPager)
    const qreal room = shows == Shows::Build ? clear.bottom() - std::max(clear.top(), k.build.bottom() + gap) : clear.height();
    const auto measure = [&] { return lay(nullptr, c, t, k.view, QRectF(0, 0, w - 2 * pad, 0), -1, false, k.tappable) + 2 * pad; };
    rowsRoom = RowsMax;
    qreal h = measure();
    while (h > room && rowsRoom > RowPager::RoomLeast)
    {
        rowsRoom--;
        h = measure();
    }
    const QSizeF size(w, h);
    // Build's below its button (their right edges lined up); a machine's beside the tap
    const qreal x = shows == Shows::Build ? k.build.right() - size.width()
                    : anchor.x() + gap + size.width() <= safe.right() ? anchor.x() + gap
                                                                      : anchor.x() - gap - size.width();
    const qreal y = shows == Shows::Build ? k.build.bottom() + gap : anchor.y() - size.height() / 2;
    const QRectF r(std::clamp(x, safe.left(), safe.right() - size.width()),
                   std::clamp(y, clear.top(), std::max(clear.top(), clear.bottom() - size.height())), size.width(), size.height());
    if (k.keep) shownRect = r;
    MenuStyle::Panel(p, c, r, t);
    k.tappable(Panel, r);
    lay(&p, c, t, k.view, r.adjusted(pad, pad, -pad, -pad), k.focusedId, k.keep, k.tappable);
}

QJsonObject FactoryCards::state(const PcView& view) const
{
    static const char* const pages[] = {"main", "want", "from", "where", "carrier", "pick_up", "take_down"};
    QJsonArray rowsJson, buttons;
    for (const Shown& s : rowsShown) rowsJson.append(QJsonObject{{"hit", s.hit}, {"label", s.label}, {"enabled", s.enabled}, {"rect", Rect(s.rect)}});
    for (const Shown& s : buttonsShown)
        buttons.append(QJsonObject{{"hit", s.hit}, {"label", s.label}, {"enabled", s.enabled}, {"rect", Rect(s.rect)}});
    const QJsonValue placingJson =
        placing() ? QJsonValue(QJsonObject{{"kind", place.kind}, {"size", QJsonArray{place.size.width(), place.size.height()}}, {"moved", double(place.moved)}})
                  : QJsonValue();
    const QJsonValue showsJson = shows == Shows::Build      ? QJsonValue("build")
                                 : shows == Shows::Machine  ? QJsonValue("machine")
                                 : shows == Shows::Terminal ? QJsonValue("terminal")
                                                            : QJsonValue();
    return {{"shows", showsJson},
            {"page", fit.allShown() ? "workers" : pages[int(page)]}, {"fit", fit.state(view)}, {"machine", double(machineShown())},
            {"terminal", shows == Shows::Terminal ? terminal.state(view, info) : QJsonValue()},
            {"placing", placingJson}, {"materials", info["materials"]}, {"crates", info["crates"]},
            {"facts", cardId() >= 0 ? QJsonValue(machineInfo()) : QJsonValue()}, {"rows", rowsJson}, {"buttons", buttons},
            {"lines", QJsonArray::fromStringList(linesShown)},
            {"rect", Rect(shownRect)}};
}
}  // namespace PcPage
