/*
    Duotone: the PC page's Store mode (GPL-3.0, same as melonDS): StoreGrid (MenuPCGrid.h, the
    store's pages in the middle of the page). The rules: MenuPCStore.h; the steps it queues are
    carried out by PcSteps (MenuPCSteps.cpp); docs/POCKET_DIMENSION.md "Built: the Store's page".
*/
#include "MenuPCGrid.h"

#include <QJsonArray>

namespace PcPage
{
using namespace IronMailbox::Menu;

// ---- StoreGrid: what the store holds ------------------------------------------------------------
StoreGrid::Polled StoreGrid::poll(MenuHost& host)
{
    Polled out = Polled::Same;
    if (++refresh >= 30) { refresh = 0; dirty = true; }
    if (dirty)
    {
        dirty = false;
        const QJsonObject h = host.storeHead();
        const bool show = h["serving"].toBool() && h["writable"].toBool() && MenuReader::ram(game.hand);
        const u32 rev = u32(h["revision"].toDouble());
        if (h["island"].toBool() != island) { island = h["island"].toBool(); out = Polled::Read; }
        if (show != shown || (show && (rev != revision || places.empty())))
        {
            const bool was = shown;
            read(show ? host.storeView() : QJsonObject{});
            // (what each one's level-ups brought: the ROM's learnsets, the shell's MovesRom)
            for (auto& [id, sm] : members)
                if (sm.unseenFrom) sm.newMoves = host.newMoves(sm.rec.data(), sm.rec.size(), sm.unseenFrom);
            out = shown != was ? Polled::Switched : Polled::Read;
        }
        revision = rev;
    }
    if (pagesWanted)
    {
        pagesWanted = false;
        buildPages();
        if (shown && out == Polled::Same) out = Polled::Read;   // (the pages changed around the page shown: redraw)
    }
    return out;
}

// `v` = duo_pocket_view's JSON; empty: the game's boxes again
void StoreGrid::read(const QJsonObject& v)
{
    generation_++;
    const bool was = shown;
    shown = !v.isEmpty();
    if (!shown) { members.clear(); places.clear(); pages.clear(); return; }
    if (!was) curPage = 0;
    order_ = PcStore::orderNamed(v["order"].toString());
    membersMax = v["members_max"].toInt();
    places.clear();
    for (const auto& pv : v["places"].toArray())
    {
        const QJsonObject o = pv.toObject();
        places.push_back({o["kind"].toString(), o["capacity"].toInt(), o["count"].toInt()});
    }
    members.clear();
    int arrival = 0;
    for (const auto& mv : v["members"].toArray())
    {
        const QJsonObject o = mv.toObject();
        StoreMon sm;
        sm.place = o["place"].toInt();
        sm.arrival = arrival++;
        sm.rec = PocketKeeper::RecordBytes(o["mon"].toString());
        sm.unseenFrom = o["unseen_from"].toInt();
        if (int(sm.rec.size()) != BoxedSize) continue;
        sm.mon = ReadMon(sm.rec.data(), false);
        members[u32(o["id"].toDouble())] = std::move(sm);
    }
    pagesWanted = true;
}

// Each Place's members in the order shown (the order never moves anyone in the store), then the
// pages (MenuPCStore.h buildPages)
void StoreGrid::buildPages()
{
    if (!shown) return;
    placeKeys.assign(places.size(), {});
    for (const auto& [id, sm] : members)
        if (sm.place < int(places.size())) placeKeys[sm.place].push_back(PcStore::memberKey(id));
    auto smOf = [&](int key) -> const StoreMon& { return members.at(PcStore::memberId(key)); };
    for (auto& keys : placeKeys)
        std::stable_sort(keys.begin(), keys.end(), [&](int a, int b) {
            const StoreMon &x = smOf(a), &y = smOf(b);
            switch (order_)
            {
            case PcStore::Order::Dex: if (x.mon.species != y.mon.species) return x.mon.species < y.mon.species; break;
            case PcStore::Order::Level: if (x.mon.level != y.mon.level) return x.mon.level > y.mon.level; break;
            case PcStore::Order::Type:
            {
                const int tx = x.mon.egg ? 99 : Db().typesOf(x.mon.species)[0], ty = y.mon.egg ? 99 : Db().typesOf(y.mon.species)[0];
                if (tx != ty) return tx < ty;
                if (x.mon.species != y.mon.species) return x.mon.species < y.mon.species;
                break;
            }
            case PcStore::Order::Name:
            {
                const int c = monName(x.mon).compare(monName(y.mon), Qt::CaseInsensitive);
                if (c != 0) return c < 0;
                break;
            }
            default: break;
            }
            return x.arrival < y.arrival;
        });
    std::vector<int> waiting;
    for (int b = 0; b < game.boxCount; b++) if (game.monsIn(b) > 0) waiting.push_back(b);
    const PcStore::Page was = curPage < int(pages.size()) ? pages[curPage] : PcStore::Page{};
    pages = PcStore::buildPages(places, game.battleBoxPage(), waiting);
    // the same page stays up when the pages change around it (a Place grew a page, a box emptied)
    int keep = -1;
    for (int i = 0; i < int(pages.size()); i++) if (pages[i].same(was)) keep = i;
    curPage = keep >= 0 ? keep : std::clamp(curPage, 0, std::max(0, int(pages.size()) - 1));
}

// ---- StoreGrid: the grid --------------------------------------------------------------------------
int StoreGrid::keyAt(int cell) const
{
    const PcStore::Page* pg = page_();
    if (!pg || cell < 0 || cell >= pg->cells()) return -1;
    switch (pg->kind)
    {
    case PcStore::PageKind::Place: return PcStore::placeCell(*pg, places[pg->which], placeKeys[pg->which], cell);
    case PcStore::PageKind::BattleBox: return int(PcStore::PlaceBattleBox) + cell;
    case PcStore::PageKind::GameBox: return PcGame::cellPlace(pg->which, cell);
    }
    return -1;
}
const Mon* StoreGrid::own(int key) const
{
    if (!PcStore::isMember(key)) return nullptr;
    const auto it = members.find(PcStore::memberId(key));
    return it == members.end() ? nullptr : &it->second.mon;
}
void StoreGrid::goTo(PcSteps& steps, int n)
{
    (void)steps;   // (the store's pages are the page's own: nothing to tell the game)
    const int count = std::max(1, int(pages.size()));
    curPage = ((n % count) + count) % count;
}
QString StoreGrid::where(const QString& who) const
{
    return QString("%1 · the Pocket Dimension · page %2 of %3").arg(who).arg(curPage + 1).arg(std::max<int>(1, pages.size()));
}
// the pill: the page's name ("Meadow · 2 of 4"), its count against the room (in the warning colour
// when over: decision 3), the wallpaper (a Place's kind has its own: the Meadow, Forest)
StoreGrid::Pill StoreGrid::pill() const
{
    const PcStore::Page* pg = page_();
    if (!pg) return {"The Pocket Dimension", QString(), false, WallSimple};
    if (pg->kind == PcStore::PageKind::Place)
    {
        const PcStore::Place& pl = places[pg->which];
        const QString name = PcStore::placeName(pl.kind);
        return {pg->of > 1 ? QString("%1 · %2 of %3").arg(name).arg(pg->index + 1).arg(pg->of) : name,
                QString("%1 / %2").arg(pl.count).arg(pl.capacity), pl.count > pl.capacity, pl.kind == "meadow" ? WallForest : WallSimple};
    }
    if (pg->kind == PcStore::PageKind::BattleBox)
        return {game.locked ? QString("Battle Box · locked") : QString("Battle Box"), QString("%1 / 6").arg(game.battleBoxCount()), false, WallPokeCenter};
    return {QString("%1 · waiting to move in").arg(game.names[pg->which]), QString::number(game.monsIn(pg->which)), false, game.walls[pg->which]};
}
QString StoreGrid::pageLabel(int i) const
{
    const PcStore::Page& pg = pages[i];
    if (pg.kind == PcStore::PageKind::Place)
    {
        const QString name = PcStore::placeName(places[pg.which].kind);
        return pg.of > 1 ? QString("%1 %2").arg(name).arg(pg.index + 1) : name;
    }
    return pg.kind == PcStore::PageKind::BattleBox ? QString("Battle Box") : game.names[pg.which];
}
std::vector<int> StoreGrid::find(const std::function<bool(const Mon&)>& match) const
{
    std::vector<int> out;
    for (const auto& keys : placeKeys)
        for (int key : keys)
            if (const Mon* m = own(key); m && match(*m)) out.push_back(key);
    return out;
}
int StoreGrid::placeOfKey(int key) const
{
    if (PcStore::isSeat(key)) return PcStore::seatPlace(key);
    if (PcStore::isMember(key)) { const auto it = members.find(PcStore::memberId(key)); return it == members.end() ? -1 : it->second.place; }
    return -1;
}
QString StoreGrid::destination(int from, int to) const
{
    if (PcStore::isSeat(to) || (PcStore::isMember(from) && !PcStore::isGame(to))) return placeLabel(placeOfKey(to));
    return {};
}

// ---- StoreGrid: moves and changes (the steps: MenuPCStore.h) ------------------------------------
bool StoreGrid::move(PcSteps& steps, int from, int to, QString& done, QString& message)
{
    const int toPlace = placeOfKey(to), fromPlace = placeOfKey(from);
    if (PcStore::isMember(from))
    {
        const auto it = members.find(PcStore::memberId(from));
        if (it == members.end()) return false;
        if (steps.touching(it->first)) { message = QString("%1 is still on its way.").arg(monName(it->second.mon)); return false; }
        if (PcStore::isGame(to))
        {
            // out to the party / the Battle Box (a Pokemon there comes back in its place)
            PcStore::Step st;
            st.kind = PcStore::StepKind::Out;
            st.id = it->first;
            st.cmd = CmdPcMove; st.a0 = PcStore::PlaceHand; st.a1 = u32(to);
            st.lend = it->second.rec;
            st.place = it->second.place;
            st.back = to;
            st.toPartyEnd = PcStore::isParty(to) && to - int(PcStore::PlaceParty) >= game.leftCount;
            steps.step(std::move(st));
            return true;
        }
        if (toPlace < 0 || toPlace == fromPlace) return false;
        if (!placeHasRoom(toPlace)) { message = QString("%1 has no room.").arg(placeLabel(toPlace)); return false; }
        PcStore::Step st;
        st.id = it->first;
        st.place = toPlace;
        st.change = {{"do", "move"}, {"id", double(st.id)}, {"place", toPlace}};
        st.done = done;
        done.clear();
        steps.step(std::move(st));
        return true;
    }
    if (!PcStore::isGame(from)) return false;
    if (PcStore::isMember(to)) return move(steps, to, from, done, message);   // a swap with a stored Pokemon: it comes out
    if (PcStore::isSeat(to))
    {
        // (what the store would refuse, checked before the game's half: review B1)
        if (!placeHasRoom(toPlace)) { message = QString("%1 has no room.").arg(placeLabel(toPlace)); return false; }
        if (int(members.size()) >= membersMax) { message = "The Pocket Dimension is full."; return false; }
        PcStore::Step st;
        st.kind = PcStore::StepKind::In;
        st.place = toPlace;
        st.back = from;
        st.cmd = CmdPcMove; st.a0 = u32(from); st.a1 = PcStore::PlaceHand;
        steps.step(std::move(st));
        return true;
    }
    if (PcStore::isGame(to)) { steps.send(CmdPcMove, u32(from), u32(to)); return true; }
    return false;
}

bool StoreGrid::placeAt(PcSteps& steps, int key, PlaceSpot spot, QString& done, QString& message)
{
    const int place = spot.place;
    if (!spot.on() || place >= int(places.size())) return false;
    if (PcStore::isMember(key))
    {
        const auto it = members.find(PcStore::memberId(key));
        if (it == members.end()) return false;
        if (steps.touching(it->first)) { message = QString("%1 is still on its way.").arg(monName(it->second.mon)); return false; }
        if (place != it->second.place && !placeHasRoom(place)) { message = QString("%1 has no room.").arg(placeLabel(place)); return false; }
        PcStore::Step st;
        st.id = it->first;
        st.place = place;
        st.change = {{"do", "move"}, {"id", double(st.id)}, {"place", place}, {"spot", spot.json()}};
        st.done = done;
        done.clear();
        steps.step(std::move(st));
        return true;
    }
    if (!PcStore::isGame(key)) return false;
    // (what the store would refuse, checked before the game's half: as move()'s, review B1)
    if (!placeHasRoom(place)) { message = QString("%1 has no room.").arg(placeLabel(place)); return false; }
    if (int(members.size()) >= membersMax) { message = "The Pocket Dimension is full."; return false; }
    PcStore::Step st;
    st.kind = PcStore::StepKind::In;
    st.place = place;
    st.back = key;
    st.spot = spot;
    st.cmd = CmdPcMove; st.a0 = u32(key); st.a1 = PcStore::PlaceHand;
    steps.step(std::move(st));
    return true;
}

bool StoreGrid::trade(PcSteps& steps, int a, PlaceSpot atA, int b, PlaceSpot atB, QString& message)
{
    if (!PcStore::isMember(a) || !PcStore::isMember(b) || a == b) return false;
    const auto ma = members.find(PcStore::memberId(a)), mb = members.find(PcStore::memberId(b));
    if (ma == members.end() || mb == members.end() || ma->second.place != mb->second.place) return false;
    for (const auto& m : {ma, mb})
        if (steps.touching(m->first)) { message = QString("%1 is still on its way.").arg(monName(m->second.mon)); return false; }
    PcStore::Step st;
    st.id = ma->first;
    st.with = mb->first;
    st.place = ma->second.place;
    st.change = {{"do", "trade"}, {"a", double(ma->first)}, {"b", double(mb->first)}};
    if (atA.on() && atA.place == ma->second.place) st.change["at_a"] = atA.json();
    if (atB.on() && atB.place == mb->second.place) st.change["at_b"] = atB.json();
    st.done = QString("%1 and %2 traded places.").arg(monName(ma->second.mon)).arg(monName(mb->second.mon));
    steps.step(std::move(st));
    return true;
}

bool StoreGrid::clearTile(PcSteps& steps, int key, QPoint tile, const QString& what, QString& message)
{
    if (!PcStore::isMember(key)) { message = "Only a Pokemon living on the island can clear the land."; return false; }
    const auto m = members.find(PcStore::memberId(key));
    if (m == members.end()) return false;
    if (steps.touching(m->first)) { message = QString("%1 is still on its way.").arg(monName(m->second.mon)); return false; }
    PcStore::Step st;
    st.id = m->first;
    st.place = m->second.place;
    st.change = {{"do", "clear"}, {"id", double(m->first)}, {"tile", QJsonArray{tile.x(), tile.y()}}};
    st.done = QString("%1 is clearing the %2.").arg(monName(m->second.mon), what);
    steps.step(std::move(st));
    return true;
}

void StoreGrid::stopClearing(PcSteps& steps, QPoint tile) const
{
    PcStore::Step st;
    st.change = {{"do", "stop_clearing"}, {"tile", QJsonArray{tile.x(), tile.y()}}};
    st.done = "It stopped clearing.";
    steps.step(std::move(st));
}

bool StoreGrid::factory(PcSteps& steps, const PcStore::FactoryOrder& order, QString& message)
{
    PcStore::Step st;
    st.change = order.change;
    st.done = order.done;
    if (order.member >= 0)
    {
        const auto m = members.find(u32(order.member));
        if (m == members.end()) { message = "Only a Pokemon living on the island can do that."; return false; }
        if (steps.touching(m->first)) { message = QString("%1 is still on its way.").arg(monName(m->second.mon)); return false; }
        st.id = m->first;
        st.place = m->second.place;
    }
    steps.step(std::move(st));
    return true;
}

void StoreGrid::rememberSpots(PcSteps& steps, const std::vector<SpotOf>& spots) const
{
    if (spots.empty()) return;
    QJsonArray all;
    for (const SpotOf& s : spots)
        all.append(QJsonObject{{"id", double(s.id)}, {"place", s.spot.place}, {"spot", s.spot.json()}});
    PcStore::Step st;
    st.change = {{"do", "spots"}, {"spots", all}};
    st.quiet = true;
    steps.step(std::move(st));
}

const std::vector<int>& StoreGrid::newMoves(int key) const
{
    static const std::vector<int> none;
    if (!PcStore::isMember(key)) return none;
    const auto it = members.find(PcStore::memberId(key));
    return it == members.end() ? none : it->second.newMoves;
}

bool StoreGrid::unseen(int key) const
{
    if (!PcStore::isMember(key)) return false;
    const auto it = members.find(PcStore::memberId(key));
    return it != members.end() && it->second.unseenFrom > 0;
}

void StoreGrid::seen(PcSteps& steps, int key) const
{
    if (!unseen(key)) return;
    PcStore::Step st;
    st.change = PocketKeeper::SeenChange(PcStore::memberId(key));
    st.quiet = true;
    steps.step(std::move(st));
}

void StoreGrid::fitTipSeen(PcSteps& steps, bool never) const
{
    PcStore::Step st;
    st.change = {{"do", "fit_tip_seen"}, {"never", never}};
    st.quiet = true;
    steps.step(std::move(st));
}

// A command on the picked Pokemon: a stored one goes through the hand (Edit / Release)
bool StoreGrid::sendOn(PcSteps& steps, melonDS::u16 cmd, int key, u32 a1, u32 a2, QString& message)
{
    if (!PcStore::isMember(key)) { steps.send(cmd, u32(key), a1, a2); return true; }
    const auto it = members.find(PcStore::memberId(key));
    if (it == members.end()) return false;
    if (steps.touching(it->first)) { message = QString("%1 is still on its way.").arg(monName(it->second.mon)); return false; }   // (review B1)
    PcStore::Step st;
    st.kind = cmd == CmdPcRelease ? PcStore::StepKind::Release : PcStore::StepKind::Edit;
    st.id = it->first;
    st.cmd = cmd; st.a0 = PcStore::PlaceHand; st.a1 = a1; st.a2 = a2;
    st.lend = it->second.rec;
    steps.step(std::move(st));
    return true;
}
void StoreGrid::setOrder(PcSteps& steps, PcStore::Order o) const
{
    PcStore::Step st;
    st.change = {{"do", "order"}, {"order", PcStore::OrderKeys[int(o)]}};
    st.done = QString("Sorted by %1.").arg(PcStore::OrderNames[int(o)]);
    steps.step(std::move(st));
}

QJsonObject StoreGrid::state(const std::function<QJsonObject(const Mon&)>& monJson) const
{
    QJsonObject o{{"page", curPage}, {"order", PcStore::OrderKeys[int(order_)]}};
    QJsonArray pl, pg, cellsJ, membersJ;
    for (const auto& p : places) pl.append(QJsonObject{{"kind", p.kind}, {"capacity", p.capacity}, {"count", p.count}});
    const char* kinds[3] = {"place", "battle_box", "game_box"};
    for (const auto& p : pages) pg.append(QJsonObject{{"kind", kinds[int(p.kind)]}, {"which", p.which}, {"index", p.index}, {"of", p.of}});
    if (const PcStore::Page* now = page_())
        for (int s = 0; s < now->cells(); s++)
        {
            const int key = keyAt(s);
            const Mon* m = PcStore::isMember(key) ? own(key) : game.monAt(key);
            cellsJ.append(QJsonObject{{"key", key}, {"mon", m ? QJsonValue(monJson(*m)) : QJsonValue()}});
        }
    for (const auto& [id, sm] : members)
        membersJ.append(QJsonObject{{"id", double(id)}, {"key", PcStore::memberKey(id)}, {"place", sm.place}, {"mon", monJson(sm.mon)}});
    o["places"] = pl;
    o["pages"] = pg;
    o["cells"] = cellsJ;
    o["members"] = membersJ;
    return o;
}

}  // namespace PcPage
