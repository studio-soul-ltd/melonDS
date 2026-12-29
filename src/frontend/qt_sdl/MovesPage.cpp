/*
    Duotone: the Moves page: the record, the writes, input and the control port (GPL-3.0, same as
    melonDS). What it is: MovesPage.h; the drawing: MovesPagePaint.cpp.
*/
#include "MovesPage.h"

#include <QDateTime>
#include <QJsonArray>
#include <algorithm>

#include "GameData.h"
#include "MovesPageLook.h"
#include "PocketKeeper.h"
#include "duo_engine.h"

using namespace melonDS;

MovesPage::MovesPage(AppShellHost& host, const MovesRom& rom) : host(host), rom(rom), look(std::make_unique<NewLook>(*this)) {}
MovesPage::~MovesPage() = default;

void MovesPage::cartGoes() { look->cartGoes(); }

void MovesPage::open(const MovesMon& m, int pick)
{
    who = m;
    isOpen = true;
    unread = 0;
    swaps.clear();
    // the first empty slot when there is one (a move tapped then fills it, replacing nothing),
    // else the first (Playwright 2026-12-17: every way the page opens)
    slotPick = std::max(0, freeSlot());
    zone = pick ? 1 : 0;
    rowCursor = 0;
    askRow = -1;
    padUsed = false;
    toast.clear();
    rows = rom.learnable(who, pick, HitRows);   // (every row tappable: HitRow + row)
    list.reset();
    pad.swallow();
    look->opened();
    ver++;
}

void MovesPage::close()
{
    if (!isOpen) return;
    isOpen = false;
    rows.clear();
    swaps.clear();
    ver++;
    host.redraw();
}

void MovesPage::step(NDS* nds, const PartyInPlay& inPlay, bool offerOpen)
{
    const GameFacts& g = host.game();
    const bool busy = offerOpen || g.inBattle || g.battleLoaded;
    const MovesWhere w{nds, &rom, keeper, inPlay};
    if (request.want) take(w, busy);
    if (!isOpen) return;
    if (busy) { close(); return; }
    // the record as it is now (PP used meanwhile, our writes): the same Pokemon only; gone from
    // its home (released, the store closed, another Pokemon there): closed
    MovesMon m;
    const MovesRead now = home.read(w, m);
    if (now == MovesRead::HalfOpen)
    {
        if (++unread < PartyInPlay::Patience) return;   // (the swaps wait too)
        if (!swaps.empty()) { swaps.clear(); refused(); return; }
    }
    unread = 0;
    if (now != MovesRead::Ok || m.pid != who.pid) { close(); return; }
    if (!swaps.empty()) { applySwaps(w); return; }
    bool same = true;
    for (int k = 0; k < 4; k++) same = same && m.known[k].move == who.known[k].move && m.known[k].pp == who.known[k].pp;
    if (!same) { for (int k = 0; k < 4; k++) who.known[k] = m.known[k]; ver++; }
}

void MovesPage::take(const MovesWhere& w, bool busy)
{
    MovesMon m;
    const MovesRead now = busy ? MovesRead::Gone : request.home.read(w, m);
    if (now == MovesRead::HalfOpen && ++request.waited < PartyInPlay::Patience) return;
    request.want = false;
    if (now != MovesRead::Ok) return;
    home = request.home;
    open(m, request.pick);
    home.opened(w);   // (a stored Pokemon: its "!" seen, now that the page shows it)
}

void MovesPage::refused()
{
    writeFails++;
    toast = "Couldn't change it here.";
    toastRefused = true;
    toastAt = host.clock().nowMs();
    unread = 0;
    ver++;
}

void MovesPage::applySwaps(const MovesWhere& w)
{
    for (const auto& sw : swaps)
    {
        const int slot = sw.first, move = sw.second;
        // (the move's slot with full PP, no PP Ups)
        const int was = home.write(w, who, slot, move, std::min(255, rom.basePp(move)));
        if (was >= 0)
        {
            writes++;
            toast = was ? QString("%1 forgot %2 and learned %3.").arg(who.name, GameData::MoveName(was), GameData::MoveName(move))
                        : QString("%1 learned %2.").arg(who.name, GameData::MoveName(move));
            toastRefused = false;
            toastAt = host.clock().nowMs();
            ver++;
        }
        else refused();
        MovesMon m;
        if (home.read(w, m) == MovesRead::Ok && m.pid == who.pid) who = m;
    }
    swaps.clear();
}

bool MovesPage::animating()
{
    if (!isOpen) return false;
    return list.moving() || (toastAt >= 0 && host.clock().nowMs() - toastAt < ToastMs + 100);
}

// --- input ---------------------------------------------------------------------------------------

void MovesPage::pickRow(int row)
{
    if (!isOpen || !canLearn(row)) return;   // (known: greyed)
    // (a tap in the new look shows the move first, and Learn teaches it: Playwright 2026-12-28)
    if (!who.known[slotPick].move && (padUsed || !look->on())) { swapIn(row); return; }
    askRow = row;
    askOnLearn = true;
    askPress.pressed(host.clock().nowMs());
    ver++;
}

void MovesPage::answer(bool learn)
{
    const int row = askRow;
    askRow = -1;
    if (learn) swapIn(row);
    ver++;
}

QString MovesPage::askLine() const
{
    if (!asking()) return {};
    const int was = who.known[slotPick].move;
    const QString learns = GameData::MoveNamed(rows[size_t(askRow)].move);
    return was ? QString("%1 forgets %2 and learns %3.").arg(who.name, GameData::MoveNamed(was), learns)
               : QString("%1 learns %2.").arg(who.name, learns);   // (a tap in the new look asks for a free place too)
}

void MovesPage::swapIn(int row)
{
    if (!isOpen || !canLearn(row)) return;   // (known: greyed)
    const int mv = rows[size_t(row)].move;
    const bool filling = !who.known[slotPick].move;
    swaps.push_back({slotPick, mv});
    // an empty slot filled: the pick moves on to the next empty one, so the next move tapped
    // doesn't replace the one just learned (none left: it stays)
    if (filling)
        if (const int next = freeSlot(); next >= 0) slotPick = next;
    ver++;
}

bool MovesPage::isFree(int slot) const
{
    return !who.known[slot].move && std::none_of(swaps.begin(), swaps.end(), [&](const auto& sw) { return sw.first == slot; });
}

int MovesPage::freeSlot() const
{
    for (int k = 0; k < 4; k++)
        if (isFree(k)) return k;
    return -1;
}

bool MovesPage::canLearn(int row) const { return row >= 0 && row < int(rows.size()) && !who.knows(rows[size_t(row)].move); }

bool MovesPage::toastUp() const { return !toast.isEmpty() && toastAt >= 0 && host.clock().nowMs() - toastAt < ToastMs; }

void MovesPage::onPad(const MenuPad& p)
{
    if (asking())
    {
        padUsed = true;
        if (p.dx) askOnLearn = p.dx < 0;
        else if (p.a && tooSoon()) askPress.pressed(host.clock().nowMs());   // (A mashed: the pause starts again)
        else if (p.a) answer(askOnLearn);
        else if (p.b) answer(false);
        ver++;
        return;
    }
    if (p.b) { close(); return; }
    padUsed = true;
    if (look->on()) toastAt = -1;   // (what it did last goes when something else is picked: its box says that)
    if (p.dx > 0 && zone == 0 && !rows.empty()) zone = 1;
    else if (p.dx < 0 && zone == 1) zone = 0;
    if (p.dy)
    {
        if (zone == 0) slotPick = std::clamp(slotPick + p.dy, 0, 3);
        else { rowCursor = std::clamp(rowCursor + p.dy, 0, std::max(0, int(rows.size()) - 1)); list.show(rowCursor); }
    }
    if (p.a)
    {
        if (zone == 0) { if (!rows.empty()) zone = 1; }
        else pickRow(rowCursor);
    }
    ver++;
}

bool MovesPage::buttons(const AppFrame& f, u32& mask, const AppButtons& b)
{
    (void)f;
    const MenuPad p = pad.step(~b.held & 0xFFF);
    if (!isOpen) return false;
    if (p.dx || p.dy || p.a || p.b) onPad(p);
    mask |= 0xFFF;   // (no button reaches the game meanwhile)
    return true;
}

bool MovesPage::press(QPoint at)
{
    if (!isOpen) return false;
    pressId = -1;
    if (look->on()) pressId = look->idAt(at);
    else for (const Hit& h : hits) if (h.r.contains(at)) { pressId = h.id; break; }
    list.press(at, listRect);
    return true;
}

void MovesPage::drag(QPoint at)
{
    if (isOpen && list.drag(at)) { ver++; host.redraw(); }
}

void MovesPage::release(QPoint at, bool lost)
{
    const int id = pressId;
    pressId = -1;
    const bool scrolled = list.lift(at);
    if (lost || scrolled || id < 0) { ver++; host.redraw(); return; }
    bool still = look->on() && look->idAt(at) == id;
    for (const Hit& h : hits) if (h.id == id && h.r.contains(at)) still = true;
    if (!still) return;
    tapped(id);
}

void MovesPage::tapped(int id)
{
    padUsed = false;
    if (id == HitClose) { close(); return; }
    if (look->on()) toastAt = -1;
    if (id == HitLearn || id == HitBack)
    {
        answer(id == HitLearn);
        if (look->on()) zone = 0;   // (its row's facts go with it)
    }
    else if (id >= HitSlot && id < HitSlot + 4) { slotPick = id - HitSlot; zone = 0; askRow = -1; }   // (another slot: its own question)
    else if (id >= HitRow && id < HitRow + HitRows) { rowCursor = id - HitRow; zone = 1; pickRow(rowCursor); }
    ver++;
    host.redraw();
}

bool MovesPage::wheel(int steps)
{
    if (!isOpen) return false;
    list.wheel(steps);
    ver++;
    return true;
}

bool MovesPage::key(int qtKey, const QString& text)
{
    (void)text;
    if (!isOpen) return false;
    if (qtKey == Qt::Key_Escape)
    {
        if (asking()) answer(false);
        else close();
        host.redraw();
        return true;
    }
    return false;   // (the keyboard plays the DS buttons: buttons() takes them)
}

// --- the control port ----------------------------------------------------------------------------

void MovesPage::addState(QJsonObject& o) const
{
    QJsonArray rs;
    for (const MoveRow& r : rows) rs.append(QJsonObject{{"move", r.move}, {"name", GameData::MoveName(r.move)}, {"level", r.level}, {"from", r.from}});
    o["rows"] = rs;
    o["slot_pick"] = slotPick;
    o["zone"] = zone;
    o["row_cursor"] = rowCursor;
    o["ask"] = askLine();   // (the question's words; empty: none)
    o["ask_row"] = askRow;
    o["ask_on_learn"] = askOnLearn;
    if (isOpen) o["too_soon"] = tooSoon();   // (an A now does nothing: DoublePress; shut, the offer's own stays)
    o["scroll"] = list.json()["pos"];
    o["toast"] = toast;
    o["writes"] = writes;
    o["write_fails"] = writeFails;
    o["ids"] = QJsonObject{{"slot", HitSlot}, {"close", HitClose}, {"learn", HitLearn}, {"back", HitBack}, {"row", HitRow}};   // (tests read them)
    o["stored"] = home.stored();   // (a stored Pokemon's member id; null: the party's)
    look->addTo(o);
}

QJsonArray MovesPage::hitsJson() const
{
    QJsonArray hs;
    for (const Hit& h : hits) hs.append(QJsonArray{int(h.r.x()), int(h.r.y()), int(h.r.width()), int(h.r.height()), h.id});
    return hs;
}

QString MovesPage::act(const QJsonObject& a)
{
    const QString what = a["act"].toString();
    if (what == "anytime")
    {
        // {"slot": n} a party Pokemon, with "pick": move on top; {"member": id, "pick": move} a stored one (the island's "!")
        if (a.contains("member")) askStored(u32(a["member"].toDouble()), a["pick"].toInt());
        else ask(0, std::clamp(a["slot"].toInt(0), 0, 5), a["pick"].toInt());
        return {};
    }
    if (what == "pad") { padUsed = a["on"].toBool(true); ver++; return {}; }
    if (!isOpen) return "not open";
    if (what == "pick") { slotPick = std::clamp(a["slot"].toInt(), 0, 3); zone = 0; askRow = -1; ver++; return {}; }
    if (what == "swap")   // {"row": n} or {"move": id}, into the picked slot (or "slot"); never asks
    {
        if (a.contains("slot")) slotPick = std::clamp(a["slot"].toInt(), 0, 3);
        int row = a["row"].toInt(-1);
        if (a.contains("move"))
            for (int i = 0; i < int(rows.size()); i++) if (rows[size_t(i)].move == a["move"].toInt()) row = i;
        if (row < 0 || row >= int(rows.size())) return "no such row";
        rowCursor = row;
        askRow = -1;
        swapIn(row);
        return {};
    }
    if (what == "scroll") { list.jump(std::max<qreal>(0, a["to"].toDouble())); ver++; return {}; }
    if (what == "close") { close(); return {}; }
    return "unknown act";
}
