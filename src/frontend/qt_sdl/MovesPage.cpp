/*
    Duotone: the Moves page: the record, the writes, input and the control port (GPL-3.0, same as
    melonDS). What it is: MovesPage.h; the drawing: MovesPagePaint.cpp.
*/
#include "MovesPage.h"

#include <QDateTime>
#include <QJsonArray>
#include <algorithm>

#include "GameData.h"
#include "PocketKeeper.h"
#include "duo_engine.h"

using namespace melonDS;

void MovesPage::open(const MovesMon& m, int pick)
{
    who = m;
    isOpen = true;
    swaps.clear();
    // the first empty slot when there is one (a move tapped then fills it, replacing nothing),
    // else the first (Playwright 2026-12-17: every way the page opens)
    slotPick = std::max(0, freeSlot());
    zone = pick ? 1 : 0;
    rowCursor = 0;
    padUsed = false;
    toast.clear();
    rows = rom.learnable(who, pick, HitRows);   // (every row tappable: HitRow + row)
    list.reset();
    pad.swallow();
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

void MovesPage::step(NDS* nds, bool offerOpen)
{
    const GameFacts& g = host.game();
    const bool battle = g.inBattle || g.battleLoaded;
    if (request.want)
    {
        Request a = request;
        request.want = false;
        MovesMon m;
        bool found = false;
        if (a.member)
        {
            const std::vector<u8> rec = storedRecord(nds, a.member);
            found = rom.readBytes(rec.data(), rec.size(), m);
            m.stored = true;
            m.member = a.member;
        }
        else
        {
            if (!a.record)
                if (const u32 party = MovesRom::FindParty(nds)) a.record = MovesRom::PartyRecord(party, a.slot);
            found = rom.readMon(nds, a.record, a.slot, m);
        }
        if (!offerOpen && !battle && found) open(m, a.pick);
    }
    if (!isOpen) return;
    if (offerOpen || battle) { close(); return; }
    applySwaps(nds);
    // the record as it is now (PP used meanwhile, our writes): the same Pokemon only (a stored
    // one changes only by our writes: applySwaps reads it again)
    MovesMon m;
    if (!who.stored && reread(nds, m))
    {
        bool same = true;
        for (int k = 0; k < 4; k++) same = same && m.known[k].move == who.known[k].move && m.known[k].pp == who.known[k].pp;
        if (!same) { for (int k = 0; k < 4; k++) who.known[k] = m.known[k]; ver++; }
    }
}

std::vector<u8> MovesPage::storedRecord(NDS* nds, u32 member) const
{
    if (!keeper) return {};
    for (const auto& mv : keeper->pcView(nds)["members"].toArray())
    {
        const QJsonObject o = mv.toObject();
        if (u32(o["id"].toDouble()) != member) continue;
        const QByteArray b = QByteArray::fromHex(o["mon"].toString().toLatin1());
        return std::vector<u8>(b.begin(), b.end());
    }
    return {};
}

int MovesPage::writeMove(NDS* nds, int slot, int move, int pp)
{
    if (!who.stored)
    {
        // every copy in main RAM (GameData::RewriteRecord)
        int was = -1;
        const int copies = GameData::RewriteRecord(nds, who.record, who.pid, [&](const u8*, u8* neu) {
            was = duo_record_set_move(neu, GameData::BoxRecordSize, slot, u16(move), u8(pp));
            return was >= 0;
        });
        return copies ? was : -1;
    }
    // the store's record, as it is now (the PC page may have changed its item or markings)
    std::vector<u8> rec = storedRecord(nds, who.member);
    if (rec.size() != size_t(GameData::BoxRecordSize) || !keeper) return -1;
    const int was = duo_record_set_move(rec.data(), rec.size(), slot, u16(move), u8(pp));
    if (was < 0) return -1;
    const QString hex = QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(rec.data()), int(rec.size())).toHex());
    const QJsonObject answer = keeper->pcChange(QJsonObject{{"do", "set"}, {"id", double(who.member)}, {"mon", hex}});
    return answer["ok"].toBool() ? was : -1;
}

bool MovesPage::reread(NDS* nds, MovesMon& m) const
{
    if (who.stored)
    {
        const std::vector<u8> rec = storedRecord(nds, who.member);
        if (!rom.readBytes(rec.data(), rec.size(), m) || m.pid != who.pid) return false;
        m.stored = true;
        m.member = who.member;
        return true;
    }
    return rom.readMon(nds, who.record, who.slot, m) && m.pid == who.pid;
}

void MovesPage::applySwaps(NDS* nds)
{
    for (const auto& sw : swaps)
    {
        const int slot = sw.first, move = sw.second;
        // (the move's slot with full PP, no PP Ups)
        const int was = writeMove(nds, slot, move, std::min(255, rom.basePp(move)));
        if (was >= 0)
        {
            writes++;
            toast = was ? QString("%1 forgot %2 and learned %3.").arg(who.name, GameData::MoveName(was), GameData::MoveName(move))
                        : QString("%1 learned %2.").arg(who.name, GameData::MoveName(move));
        }
        else { writeFails++; toast = "Couldn't change it here."; }
        toastAt = host.clock().nowMs();
        MovesMon m;
        if (reread(nds, m)) who = m;
        ver++;
    }
    swaps.clear();
}

bool MovesPage::animating()
{
    if (!isOpen) return false;
    return list.moving() || (toastAt >= 0 && host.clock().nowMs() - toastAt < ToastMs + 100);
}

// --- input ---------------------------------------------------------------------------------------

void MovesPage::swapIn(int row)
{
    if (!isOpen || row < 0 || row >= int(rows.size())) return;
    const int mv = rows[size_t(row)].move;
    if (who.knows(mv)) return;   // (known: greyed)
    const bool filling = !who.known[slotPick].move;
    swaps.push_back({slotPick, mv});
    // an empty slot filled: the pick moves on to the next empty one, so the next move tapped
    // doesn't replace the one just learned (none left: it stays)
    if (filling)
        if (const int next = freeSlot(); next >= 0) slotPick = next;
    ver++;
}

int MovesPage::freeSlot() const
{
    for (int k = 0; k < 4; k++)
    {
        if (who.known[k].move) continue;
        bool queued = false;   // (a swap into it waits for the next step)
        for (const auto& sw : swaps) queued = queued || sw.first == k;
        if (!queued) return k;
    }
    return -1;
}

void MovesPage::onPad(const MenuPad& p)
{
    if (p.b) { close(); return; }
    padUsed = true;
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
        else swapIn(rowCursor);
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
    for (const Hit& h : hits) if (h.r.contains(at)) { pressId = h.id; break; }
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
    bool still = false;
    for (const Hit& h : hits) if (h.id == id && h.r.contains(at)) still = true;
    if (!still) return;
    padUsed = false;
    if (id == HitClose) { close(); return; }
    if (id >= HitSlot && id < HitSlot + 4) { slotPick = id - HitSlot; zone = 0; }
    else if (id >= HitRow && id < HitRow + HitRows) { rowCursor = id - HitRow; zone = 1; swapIn(rowCursor); }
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
    if (qtKey == Qt::Key_Escape) { close(); return true; }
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
    o["scroll"] = list.json()["pos"];
    o["toast"] = toast;
    o["writes"] = writes;
    o["write_fails"] = writeFails;
    o["ids"] = QJsonObject{{"slot", HitSlot}, {"close", HitClose}, {"row", HitRow}};   // (tests read them)
    o["stored"] = who.stored ? QJsonValue(double(who.member)) : QJsonValue();   // (a stored Pokemon's member id; null: the party's)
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
        // {"slot": n} a party Pokemon; {"member": id, "pick": move} a stored one (the island's "!")
        if (a.contains("member")) askStored(u32(a["member"].toDouble()), a["pick"].toInt());
        else ask(0, std::clamp(a["slot"].toInt(0), 0, 5));
        return {};
    }
    if (what == "pad") { padUsed = a["on"].toBool(true); ver++; return {}; }
    if (!isOpen) return "not open";
    if (what == "pick") { slotPick = std::clamp(a["slot"].toInt(), 0, 3); zone = 0; ver++; return {}; }
    if (what == "swap")   // {"row": n} or {"move": id}, into the picked slot (or "slot")
    {
        if (a.contains("slot")) slotPick = std::clamp(a["slot"].toInt(), 0, 3);
        int row = a["row"].toInt(-1);
        if (a.contains("move"))
            for (int i = 0; i < int(rows.size()); i++) if (rows[size_t(i)].move == a["move"].toInt()) row = i;
        if (row < 0 || row >= int(rows.size())) return "no such row";
        rowCursor = row;
        swapIn(row);
        return {};
    }
    if (what == "scroll") { list.jump(std::max<qreal>(0, a["to"].toDouble())); ver++; return {}; }
    if (what == "close") { close(); return {}; }
    return "unknown act";
}
