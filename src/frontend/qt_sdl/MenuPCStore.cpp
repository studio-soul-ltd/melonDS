/*
    Duotone: the PC page's Store mode (GPL-3.0, same as melonDS): StoreGrid (MenuPCGrid.h, the
    store's pages in the middle of the page) and PcSteps (MenuPCSteps.h, the answers and the
    store steps). What they carry out: MenuPCStore.h; docs/POCKET_DIMENSION.md "Built: the
    Store's page".
*/
#include "MenuPCGrid.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <cstdio>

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
        if (show != shown || (show && (rev != revision || places.empty())))
        {
            const bool was = shown;
            read(show ? host.storeView() : QJsonObject{});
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
        sm.rec = PcStore::unhex(o["mon"].toString());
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
void StoreGrid::goTo(int n, PcSteps& steps)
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
bool StoreGrid::move(int from, int to, PcSteps& steps, QString& done, QString& message)
{
    const int toPlace = placeOfKey(to), fromPlace = placeOfKey(from);
    if (PcStore::isMember(from))
    {
        const auto it = members.find(PcStore::memberId(from));
        if (it == members.end()) return false;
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
    if (PcStore::isMember(to)) return move(to, from, steps, done, message);   // a swap with a stored Pokemon: it comes out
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
// A command on the picked Pokemon: a stored one goes through the hand (Edit / Release)
void StoreGrid::sendOn(PcSteps& steps, melonDS::u16 cmd, int key, u32 a1, u32 a2)
{
    if (!PcStore::isMember(key)) { steps.send(cmd, u32(key), a1, a2); return; }
    const auto it = members.find(PcStore::memberId(key));
    if (it == members.end()) return;
    PcStore::Step st;
    st.kind = cmd == CmdPcRelease ? PcStore::StepKind::Release : PcStore::StepKind::Edit;
    st.id = it->first;
    st.cmd = cmd; st.a0 = PcStore::PlaceHand; st.a1 = a1; st.a2 = a2;
    st.lend = it->second.rec;
    steps.step(std::move(st));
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

// ---- PcSteps ------------------------------------------------------------------------------------
bool PcSteps::pending() const
{
    if (inFlight) return true;
    for (const Answer& a : queue) if (a.step && a.step->kind != PcStore::StepKind::Store) return true;
    return false;
}

PcSteps::Next PcSteps::next(MenuHost& host, const StoreGrid& store, const PcGame& game)
{
    Next n;
    if (queue.empty() || inFlight) return n;
    const Answer a = queue.front();
    queue.pop_front();
    if ((a.cmd == CmdPcGame || a.cmd == CmdPcBack) && held)
    {
        // (leaving would end our page: the next opening clears the hand)
        n.sent = Sent::Dropped;
        n.message = "A Pokemon is held in the PC: it can't close now. Please report this.";
        return n;
    }
    if (a.step && a.step->kind == PcStore::StepKind::Store)
    {
        n.sent = Sent::Store;
        n.answer = a;
        n.done = finish(host, *a.step, {}, false, store, game);
        return n;
    }
    if (a.step && held)
    {
        n.sent = Sent::Dropped;
        n.message = "A Pokemon is held in the PC: nothing more can be moved now.";
        return n;
    }
    if (a.step)
    {
        // a step: the hand gets its record first (writeRam goes before the answer)
        if (!a.step->lend.empty() && MenuReader::ram(game.hand)) host.writeRam(game.hand, a.step->lend);
        inFlight = a.step;
    }
    n.sent = Sent::Game;
    n.answer = a;
    return n;
}

void PcSteps::gameDone(const MenuReader& r, u32 hand)
{
    if (!inFlight || !MenuReader::ram(hand)) return;
    // the game carried out the step's half: the hand as it left it (finishConfirmed does the store's)
    handAfter.assign(PcStore::RecordBytes, 0);
    r.read(hand, handAfter.data(), PcStore::RecordBytes);
    confirmed = true;
}

std::optional<PcSteps::Done> PcSteps::finishConfirmed(MenuHost& host, const StoreGrid& store, const PcGame& game)
{
    if (!confirmed || !inFlight) return std::nullopt;
    const PcStore::Step st = *inFlight;
    inFlight.reset();
    confirmed = false;
    return finish(host, st, handAfter, ReadMon(handAfter.data(), false).valid, store, game);
}

bool PcSteps::refused(int why)
{
    const bool gaveBack = inFlight && inFlight->kind == PcStore::StepKind::GiveBack;
    inFlight.reset();   // (the game did nothing: the store does nothing)
    confirmed = false;
    if (!gaveBack) return false;
    // (never seen: the place it goes back to is empty and was just its own) the hand keeps the
    // only copy: nothing may write it, and the player is told not to close the PC
    held = true;
    fprintf(stderr, "Duotone: pc page: a give-back was refused (%d): the hand holds a Pokemon nothing else does\n", why);
    return true;
}

// A step's end: the store's half of what the game carried out (MenuPCStore.h). A refusal is said
// as it is; a Pokemon the game left in the hand always gets a home (the store, or back to the
// game: GiveBack).
PcSteps::Done PcSteps::finish(MenuHost& host, const PcStore::Step& st, const std::vector<u8>& handNow, bool handHolds, const StoreGrid& store, const PcGame& game)
{
    Done d;
    auto say = [&](const QString& m) { d.say = true; d.message = m; };
    if (st.kind == PcStore::StepKind::GiveBack)
    {
        say("The Pocket Dimension couldn't take it: it went back where it came from.");
        return d;
    }
    const QJsonObject change = PcStore::storeHalf(st, handNow, handHolds);
    if (change.isEmpty())
    {
        if (st.kind == PcStore::StepKind::Edit)
        {
            fprintf(stderr, "Duotone: pc page: the hand didn't hold member %u after the game's change: the store left as it was\n", st.id);
            say("That change reached only the game's copy: the Pocket Dimension kept its own as it was.");
            d.dropDone = true;
        }
        return d;
    }
    const QJsonObject a = host.storeChange(change);
    if (a["ok"].toBool())
    {
        if (st.kind == PcStore::StepKind::Store) say(st.done);
        if (st.kind == PcStore::StepKind::In && a.contains("id")) d.select = PcStore::memberKey(u32(a["id"].toDouble()));
        return d;
    }
    const QString why = a["error"].toString();
    fprintf(stderr, "Duotone: pc page: the store refused %s: %s\n", QJsonDocument(change).toJson(QJsonDocument::Compact).constData(), why.toUtf8().constData());
    d.dropDone = true;
    switch (st.kind)
    {
    case PcStore::StepKind::In:
        // (the page checked for room first: the store's absolute limit, or it can't be written now)
        giveBack(st, game);
        break;
    case PcStore::StepKind::Out:
        if (handHolds)
        {
            // the swap refused: the party's Pokemon in the hand goes into the Place all the same
            PcStore::Step in;
            in.kind = PcStore::StepKind::In;
            in.place = st.place;
            in.back = st.back;
            const QJsonObject r = host.storeChange(PcStore::storeHalf(in, handNow, true));
            if (!r["ok"].toBool()) giveBack(in, game, true);   // (the swap undone: T itself, the stored record back in the hand: a copy)
            say(QString("The swap went only halfway (%1): both are kept, nothing was lost.").arg(why));
        }
        else say(QString("It came out, but the Pocket Dimension still lists it (%1).").arg(why));
        break;
    case PcStore::StepKind::Release: say(QString("Released, but the Pocket Dimension still lists it (%1).").arg(why)); break;
    case PcStore::StepKind::Edit: say(QString("That change reached only the game's copy (%1).").arg(why)); break;
    case PcStore::StepKind::Store: say(why == "no_room" ? QString("%1 has no room.").arg(store.placeLabel(st.place)) : QString("That didn't work (%1).").arg(why)); break;
    case PcStore::StepKind::GiveBack: break;
    }
    return d;
}

// The hand's Pokemon back to an empty game place, as a step of its own (MenuPCStore.h GiveBack):
// the party's end, the Battle Box's first free slot (it is kept packed), or the box space it
// left. `undo` = an Out swap's own place T (the stored Pokemon's record comes back into the hand:
// it is still in the store, a copy)
void PcSteps::giveBack(const PcStore::Step& in, const PcGame& game, bool undo)
{
    const int back = undo ? in.back
                   : PcStore::isParty(in.back) ? int(PcStore::PlaceParty) + game.leftCount
                   : PcStore::isBattleBox(in.back) ? int(PcStore::PlaceBattleBox) + game.battleBoxCount() : in.back;
    PcStore::Step gb;
    gb.kind = PcStore::StepKind::GiveBack;
    gb.back = back;
    gb.cmd = CmdPcMove; gb.a0 = PcStore::PlaceHand; gb.a1 = u32(back);
    queue.push_front({gb.cmd, gb.a0, gb.a1, gb.a2, std::move(gb)});
}
}  // namespace PcPage
