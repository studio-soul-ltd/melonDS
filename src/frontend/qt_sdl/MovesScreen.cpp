/*
    Duotone: the Moves screen: the IRONMOVE mailbox, the Pokemon's record, input and the control
    port (GPL-3.0, same as melonDS). What it is: MovesScreen.h; the drawing: MovesScreenPaint.cpp.
*/
#include "MovesScreen.h"

#include <QDateTime>
#include <QJsonArray>
#include <algorithm>

#include "DsRam.h"
#include "GameData.h"
#include "IRONMOVE_reader.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "duo_engine.h"

using namespace melonDS;
namespace Mb = IronMailbox::Move;

namespace
{
const u32 KeyA = 1u << 0, KeyB = 1u << 1, KeyRight = 1u << 4, KeyLeft = 1u << 5, KeyUp = 1u << 6, KeyDown = 1u << 7;
const u32 KeyDirs = KeyRight | KeyLeft | KeyUp | KeyDown;
const int RecordSize = 220;   // a party record
// the hint's story variable (src/events_vars.json; DsRam.h StoryVar)
const u32 HintVar = 0x4080;
const qint64 HintMs = 4500, ToastMs = 2500;
// held D-pad repeats: after 18 frames, then every 5 (the menus' framework)
const int RepeatFirst = 18, RepeatNext = 5;

bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }

// AskAnytime's request (the shell's lock held by whoever writes or reads it)
struct AnytimeAsk { bool want = false; u32 record = 0; int slot = 0, pick = 0; };
AnytimeAsk& Asked() { static AnytimeAsk a; return a; }

qint64 Now() { return QDateTime::currentMSecsSinceEpoch(); }
}

MovesScreen::MovesScreen(AppShellHost& host, std::function<bool()> battleShows) : host(host), battleShows(std::move(battleShows))
{
    enabled = qEnvironmentVariableIntValue("IRON_NO_MOVES_SCREEN") != 1;
    clock.start();
}

void MovesScreen::AskAnytime(u32 record, int slot, int pick)
{
    Asked() = AnytimeAsk{true, record, slot, pick};
}

// --- the ROM's files ---------------------------------------------------------------------------

void MovesScreen::loadRom(NDS* nds)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    const u8* r = cart ? cart->GetROM() : nullptr;
    if (r == rom) return;
    rom = r;
    personal = learnsets = evolutions = nullptr;
    personalLen = learnsetsLen = evolutionsLen = 0;
    movePp.clear();
    if (!r) return;
    const u32 len = cart->GetROMLength();
    personal = PokeSprite::RomFile(r, len, "a/0/1/6", personalLen);
    learnsets = PokeSprite::RomFile(r, len, "a/0/1/8", learnsetsLen);
    evolutions = PokeSprite::RomFile(r, len, "a/0/1/9", evolutionsLen);
    // the move data (a/0/2/1, 36 bytes a move: +5 the PP; Duotone's tools/data/moves.py)
    u32 n = 0;
    if (const u8* narc = PokeSprite::RomFile(r, len, "a/0/2/1", n))
        for (int i = 0; i < 1024; i++)
        {
            const std::vector<u8> m = PokeSprite::NarcMember(narc, n, i);
            if (m.empty()) break;
            movePp.push_back(m.size() > 5 ? m[5] : 0);
        }
}

int MovesScreen::basePp(int move) const
{
    if (move > 0 && move < int(movePp.size()) && movePp[move]) return movePp[move];
    GameData::MoveInfo mi;
    return GameData::Move(move, mi) ? mi.pp : 0;
}

// --- the mailbox ---------------------------------------------------------------------------------

bool MovesScreen::boxLive(NDS* nds, u32 a) const
{
    return Rd32(nds, a + Mb::OffMagic) == Mb::MagicA && Rd32(nds, a + Mb::OffMagic + 4) == Mb::MagicB &&
           Rd32(nds, a + Mb::OffVersion) == Mb::Version && Rd32(nds, a + Mb::OffSelf) == a;
}

bool MovesScreen::readMon(NDS* nds, u32 record, int slot, Mon& m) const
{
    DuoMon d;
    if (!InRAM(record) || !GameData::Record(nds, record, d, true) || !d.species || d.egg) return false;
    m.valid = true;
    m.record = record;
    m.pid = d.pid;
    m.slot = slot;
    m.species = d.species;
    m.form = d.form;
    m.level = d.level;
    m.name = GameData::Name(d.nickname, 11);
    if (m.name.isEmpty()) m.name = GameData::SpeciesNamed(d.species);
    for (int k = 0; k < 4; k++)
    {
        const int base = basePp(d.moves[k]);
        m.known[k] = Known{d.moves[k], d.pp[k], base * (5 + d.pp_ups[k]) / 5};
    }
    return true;
}

void MovesScreen::readOffer(NDS* nds, u32 b)
{
    offer = Offer{};
    offer.ask = Rd32(nds, b + Mb::OffAsk);
    offer.where = Rd8(nds, b + Mb::OffWhere);
    offer.move = Rd16(nds, b + Mb::OffMove);
    offer.item = Rd16(nds, b + Mb::OffItem);
    offer.battleId = Rd8(nds, b + Mb::OffBattleId);
    const int slot = Rd8(nds, b + Mb::OffPartyIndex);
    const u32 party = Rd32(nds, b + Mb::OffParty);
    mon = Mon{};
    // the record for its name (the mailbox has the rest; the record may be the battle's copy)
    if (!readMon(nds, party + 8 + u32(RecordSize) * u32(std::clamp(slot, 0, 5)), slot, mon))
    {
        mon.valid = true;
        mon.slot = slot;
        mon.name = GameData::SpeciesNamed(Rd16(nds, b + Mb::OffSpecies));
    }
    mon.species = Rd16(nds, b + Mb::OffSpecies);
    mon.form = Rd8(nds, b + Mb::OffForm);
    mon.level = Rd8(nds, b + Mb::OffLevel);
    for (int k = 0; k < 4; k++)
        mon.known[k] = Known{Rd16(nds, b + Mb::OffMoves + 2 * k), Rd8(nds, b + Mb::OffPp + k), Rd8(nds, b + Mb::OffMaxPp + k)};
}

void MovesScreen::writeAnswer(NDS* nds)
{
    const u32 box = watch.box;
    if (mode != Mode::Offer || offer.answered < 0 || offer.sent || offer.pretend || !box) return;
    if (Rd32(nds, box + Mb::OffAsk) != offer.ask) return;   // (the game moved on: step() closes it)
    nds->MainRAM[(box + Mb::OffChoice) & nds->MainRAMMask] = u8(offer.answered);
    Wr32(nds, box + Mb::OffAnswer, offer.ask);   // (last: the game reads the choice once this matches)
    offer.sent = true;
}

void MovesScreen::openOffer(NDS* nds, u32 box)
{
    if (mode == Mode::Anytime) closeAnytime();
    readOffer(nds, box);
    mode = Mode::Offer;
    sel = 0;
    padUsed = false;
    openedAt = Now();
    offers++;
    ver++;
}

// What shows comes from the mailbox's state, every frame, never from a change of `ask` (a save
// state loaded mid-offer, a lost frame, an offer this app forgot all meet the same rules):
//   - our offer is over: the game carried our answer out (done), moved on or gave up (`ask`
//     changed), the mailbox went (a reset), or our answer isn't in RAM any more (a save state from
//     before it): closed; in the last case it opens again just below;
//   - asking and not attached (attach neither ask nor ~ask): attach and open; switched off, decline
//     (~ask: the game's own screens run);
//   - attached, not answered, not on screen: open (switched off or not: the game waits for us).
// A test's pretend offer on screen holds a real one back (not attached in time, it falls back).
// The mailbox is found and kept by a MailboxWatch (DsRam.h): it looks every other frame until it
// knows the live copy, well inside the game's attach wait (kAttachFrames).
void MovesScreen::mailbox(NDS* nds)
{
    auto at = [&](u32 b, u32 off) { return Rd32(nds, b + off); };
    auto waiting = [&](u32 b) { const u32 ask = at(b, Mb::OffAsk); return ask && at(b, Mb::OffAnswer) != ask && at(b, Mb::OffAttach) != ~ask; };
    bool lost = false;
    const u32 asking = watch.step(nds, Mb::MagicA, Mb::Size, [&](u32 a) { return boxLive(nds, a); }, waiting, false, &lost);
    if (lost) ver++;
    if (mode == Mode::Offer && !offer.pretend)
    {
        const u32 b = watch.box;
        const bool over = !b || at(b, Mb::OffAsk) != offer.ask ||
                          (offer.sent && (at(b, Mb::OffDone) == offer.ask || at(b, Mb::OffAnswer) != offer.ask));
        if (over) { mode = Mode::None; ver++; }
    }
    if (!asking || (mode == Mode::Offer && offer.pretend)) return;
    const u32 ask = at(asking, Mb::OffAsk);
    if (at(asking, Mb::OffAttach) != ask)
    {
        if (!enabled) { Wr32(nds, asking + Mb::OffAttach, ~ask); declined++; return; }
        Wr32(nds, asking + Mb::OffAttach, ask);
        openOffer(nds, asking);
    }
    else if (mode != Mode::Offer) openOffer(nds, asking);   // (an open offer here is this one: other stamps closed above)
}

u32 MovesScreen::findParty(NDS* nds) const
{
    const std::vector<u32> parties = GameData::FindParties(nds);
    return parties.empty() ? 0 : 0x02000000 + parties.front();
}

void MovesScreen::step(NDS* nds, u32 playerState)
{
    if (!nds) return;
    loadRom(nds);
    const GameFacts& g = host.game();

    mailbox(nds);
    writeAnswer(nds);

    // a test's pretend offer (act "offer"): from the party in RAM, nothing to answer
    if (pretendWant)
    {
        pretendWant = false;
        const u32 party = findParty(nds);
        Mon m;
        if (party && readMon(nds, party + 8 + u32(RecordSize) * u32(pretendSlot), pretendSlot, m))
        {
            if (mode == Mode::Anytime) closeAnytime();
            mon = m;
            offer = Offer{};
            offer.pretend = true;
            offer.where = pretendWhere;
            offer.move = pretendMove;
            offer.battleId = pretendWhere == Mb::WhereBattle ? 0 : 0xFF;
            mode = Mode::Offer;
            sel = 0;
            padUsed = false;
            openedAt = Now();
            ver++;
        }
    }
    // anytime: our party screen / the summary card asked (never in a battle)
    if (anytimeTestWant)
    {
        anytimeTestWant = false;
        if (const u32 party = findParty(nds)) AskAnytime(party + 8 + u32(RecordSize) * u32(anytimeTestSlot), anytimeTestSlot);
    }
    if (Asked().want)
    {
        const AnytimeAsk a = Asked();
        Asked().want = false;
        Mon m;
        if (mode != Mode::Offer && !g.inBattle && !g.battleLoaded && readMon(nds, a.record, a.slot, m))
        {
            mon = m;
            mode = Mode::Anytime;
            pickMove = a.pick;
            slotPick = 0;
            zone = pickMove ? 1 : 0;
            swaps.clear();
            toast.clear();
            buildList();
            openedAt = Now();
            ver++;
        }
    }
    if (mode == Mode::Anytime)
    {
        if (g.inBattle || g.battleLoaded) closeAnytime();
        else
        {
            applySwaps(nds);
            // the record as it is now (PP used meanwhile, our writes): the same Pokemon only
            Mon m;
            if (readMon(nds, mon.record, mon.slot, m) && m.pid == mon.pid)
            {
                bool same = true;
                for (int k = 0; k < 4; k++) same = same && m.known[k].move == mon.known[k].move && m.known[k].pp == mon.known[k].pp;
                if (!same) { for (int k = 0; k < 4; k++) mon.known[k] = m.known[k]; ver++; }
            }
        }
    }
    hintStep(nds, playerState);
}

// --- anytime: the list and the writes ------------------------------------------------------------

void MovesScreen::buildList()
{
    rows.clear();
    std::vector<DuoLearnable> out(HitRows);
    const int n = duo_learnable(personal, personalLen, learnsets, learnsetsLen, evolutions, evolutionsLen, u16(mon.species), u8(mon.form),
                                u8(mon.level), out.data(), out.size());
    for (int i = 0; i < std::min<int>(n, int(out.size())); i++) rows.push_back(Row{out[i].mv, out[i].level, out[i].from});
    // the move asked for (the Pocket Dimension's "!") first
    if (pickMove)
    {
        auto it = std::find_if(rows.begin(), rows.end(), [&](const Row& r) { return r.move == pickMove; });
        Row r = it != rows.end() ? *it : Row{pickMove, -1, 0};
        if (it != rows.end()) rows.erase(it);
        rows.insert(rows.begin(), r);
    }
    if (int(rows.size()) > HitRows) rows.resize(HitRows);   // (every row tappable: HitRow + row)
    rowCursor = 0;
    scroll = 0;
}

void MovesScreen::applySwaps(NDS* nds)
{
    for (const auto& sw : swaps)
    {
        const int slot = sw.first, move = sw.second;
        // (the move's slot with full PP, no PP Ups; every copy in main RAM: GameData::RewriteRecord)
        int was = -1;
        const int copies = GameData::RewriteRecord(nds, mon.record, mon.pid, [&](const u8*, u8* neu) {
            was = duo_record_set_move(neu, GameData::BoxRecordSize, slot, u16(move), u8(std::min(255, basePp(move))));
            return was >= 0;
        });
        if (copies)
        {
            writes++;
            const QString oldName = was ? GameData::MoveName(was) : QString();
            toast = was ? QString("%1 forgot %2 and learned %3.").arg(mon.name, oldName, GameData::MoveName(move))
                        : QString("%1 learned %2.").arg(mon.name, GameData::MoveName(move));
        }
        else { writeFails++; toast = "Couldn't change it here."; }
        toastAt = Now();
        Mon m;
        if (readMon(nds, mon.record, mon.slot, m)) mon = m;
        ver++;
    }
    swaps.clear();
}

void MovesScreen::hintStep(NDS* nds, u32 ps)
{
    if (!InRAM(ps)) return;
    const u32 ew = EventWork(nds, ps);
    if (!ew) return;
    if (hintWrite >= 0)
    {
        SetStoryVar(nds, ew, HintVar, u8(hintWrite));
        hintWrite = -1;
    }
    hintVar = StoryVar(nds, ew, HintVar);
}

// --- input ---------------------------------------------------------------------------------------

bool MovesScreen::offerUp() const
{
    return mode == Mode::Offer && offer.answered < 0;
}

// The battle panel is the one owner of "where": its side panel when it shows the offer, else our card.
bool MovesScreen::cardUp() const
{
    return mode == Mode::Anytime || (offerUp() && !(battleShows && battleShows()));
}

bool MovesScreen::wantsSide() const
{
    return offerUp() && offer.where == Mb::WhereBattle;
}

bool MovesScreen::coopOffer(int& species, QString& name) const
{
    species = 0;
    name.clear();
    if (!wantsSide()) return false;
    species = mon.species;
    name = mon.name;
    return species > 0;
}

bool MovesScreen::visible() const
{
    return cardUp() || (hintAt >= 0 && Now() - hintAt < HintMs);
}

bool MovesScreen::animating()
{
    const qint64 now = Now();
    if (hintAt >= 0 && now - hintAt < HintMs + 100) return true;
    if (toastAt >= 0 && now - toastAt < ToastMs + 100) return true;
    return cardUp() && now - openedAt < 400;   // (the card's fade in)
}

void MovesScreen::choose(int choice)
{
    if (mode != Mode::Offer || offer.answered >= 0) return;
    offer.answered = choice;
    if (choice == Mb::ChoiceDontLearn && hintVar != 1)
    {
        // the first Skip of this save: the line once (story variable 0x4080; written on the field)
        hintText = QString("%1 skipped. You can learn it any time: Party › Moves.").arg(GameData::MoveName(offer.move));
        hintAt = Now();
        hintWrite = 1;
        hintVar = 1;
    }
    if (offer.pretend) mode = Mode::None;   // (nothing to wait for)
    ver++;
    host.redraw();
}

void MovesScreen::moveSel(int dx, int dy)
{
    int c = sel % 2, r = sel / 2;
    c = std::clamp(c + dx, 0, 1);
    r = std::clamp(r + dy, 0, 1);
    if (r * 2 + c != sel) { sel = r * 2 + c; ver++; }
}

void MovesScreen::sidePad(u32 pressed)
{
    if (!wantsSide()) return;
    const int dx = (pressed & KeyRight) ? 1 : (pressed & KeyLeft) ? -1 : 0, dy = (pressed & KeyDown) ? 1 : (pressed & KeyUp) ? -1 : 0;
    if (dx || dy) { padUsed = true; moveSel(dx, dy); host.redraw(); return; }
    if (pressed & KeyA) choose(sel);
    else if (pressed & KeyB) choose(Mb::ChoiceDontLearn);
}

void MovesScreen::sideAction(int id)
{
    if (id >= PartBase && id < PartBase + 4) { sel = id - PartBase; padUsed = false; ver++; host.redraw(); }
    else if (id == PartLearn) choose(sel);
    else if (id == PartSkip) choose(Mb::ChoiceDontLearn);
}

void MovesScreen::closeAnytime()
{
    mode = Mode::None;
    rows.clear();
    swaps.clear();
    ver++;
    host.redraw();
}

void MovesScreen::swapIn(int row)
{
    if (mode != Mode::Anytime || row < 0 || row >= int(rows.size())) return;
    const int mv = rows[row].move;
    for (const Known& k : mon.known) if (k.move == mv) return;   // (known: greyed)
    swaps.push_back({slotPick, mv});
    ver++;
}

void MovesScreen::ensureVisible()
{
    const qreal shown = rowH > 0 ? listRect.height() / rowH : 8;
    if (rowCursor < scroll) scroll = rowCursor;
    if (rowCursor + 1 > scroll + shown) scroll = rowCursor + 1 - shown;
    scroll = std::clamp<qreal>(scroll, 0, std::max<qreal>(0, rows.size() - shown));
}

void MovesScreen::anyPad(int dx, int dy, bool a, bool b)
{
    if (b) { closeAnytime(); return; }
    padUsed = true;
    if (dx > 0 && zone == 0 && !rows.empty()) zone = 1;
    else if (dx < 0 && zone == 1) zone = 0;
    if (dy)
    {
        if (zone == 0) slotPick = std::clamp(slotPick + dy, 0, 3);
        else { rowCursor = std::clamp(rowCursor + dy, 0, std::max(0, int(rows.size()) - 1)); ensureVisible(); }
    }
    if (a)
    {
        if (zone == 0) { if (!rows.empty()) zone = 1; }
        else swapIn(rowCursor);
    }
    ver++;
}

bool MovesScreen::buttons(const AppFrame& f, u32& mask, const AppButtons& b)
{
    (void)f;
    if (!cardUp()) { heldPrev = b.held; return false; }
    // a held direction repeats (as the menus' framework does)
    u32 pressed = b.pressed;
    const u32 dirs = b.held & KeyDirs;
    if (dirs && dirs == (heldPrev & KeyDirs))
    {
        repeatFrames++;
        if (repeatFrames >= RepeatFirst && (repeatFrames - RepeatFirst) % RepeatNext == 0) pressed |= dirs;
    }
    else repeatFrames = 0;
    heldPrev = b.held;
    const int dx = (pressed & KeyRight) ? 1 : (pressed & KeyLeft) ? -1 : 0, dy = (pressed & KeyDown) ? 1 : (pressed & KeyUp) ? -1 : 0;
    if (mode == Mode::Offer)
    {
        if (dx || dy) { padUsed = true; moveSel(dx, dy); }
        else if (pressed & KeyA) choose(sel);
        else if (pressed & KeyB) choose(Mb::ChoiceDontLearn);
    }
    else if (dx || dy || (pressed & (KeyA | KeyB))) anyPad(dx, dy, pressed & KeyA, pressed & KeyB);
    mask |= 0xFFF;   // (no button reaches the game meanwhile)
    return true;
}

bool MovesScreen::press(QPoint at)
{
    if (!cardUp()) return false;
    pressId = -1;
    for (const Hit& h : hits) if (h.r.contains(at)) { pressId = h.id; break; }
    pressAt = at;
    pressScroll = scroll;
    dragging = false;
    return true;
}

void MovesScreen::drag(QPoint at)
{
    if (mode != Mode::Anytime || !listRect.contains(pressAt) || rowH <= 0) return;
    if (!dragging && std::abs(at.y() - pressAt.y()) > rowH * 0.3) dragging = true;
    if (!dragging) return;
    const qreal shown = listRect.height() / rowH;
    scroll = std::clamp<qreal>(pressScroll - (at.y() - pressAt.y()) / rowH, 0, std::max<qreal>(0, rows.size() - shown));
    ver++;
    host.redraw();
}

void MovesScreen::release(QPoint at, bool lost)
{
    const int id = pressId;
    pressId = -1;
    if (lost || dragging || id < 0) { dragging = false; return; }
    bool still = false;
    for (const Hit& h : hits) if (h.id == id && h.r.contains(at)) still = true;
    if (!still) return;
    padUsed = false;
    if (mode == Mode::Offer) sideAction(id);
    else if (mode == Mode::Anytime)
    {
        if (id == HitClose) { closeAnytime(); return; }
        if (id >= HitSlot && id < HitSlot + 4) { slotPick = id - HitSlot; zone = 0; }
        else if (id >= HitRow && id < HitRow + HitRows) { rowCursor = id - HitRow; zone = 1; swapIn(rowCursor); }
    }
    ver++;
    host.redraw();
}

bool MovesScreen::wheel(int steps)
{
    if (mode != Mode::Anytime) return cardUp();
    const qreal shown = rowH > 0 ? listRect.height() / rowH : 8;
    scroll = std::clamp<qreal>(scroll + steps * 2, 0, std::max<qreal>(0, rows.size() - shown));
    ver++;
    return true;
}

bool MovesScreen::key(int qtKey, const QString& text)
{
    (void)text;
    if (!cardUp()) return false;
    if (qtKey == Qt::Key_Escape)
    {
        if (mode == Mode::Anytime) closeAnytime();
        else choose(Mb::ChoiceDontLearn);
        return true;
    }
    return false;   // (the keyboard plays the DS buttons: buttons() takes them)
}

// --- the control port ----------------------------------------------------------------------------

QJsonObject MovesScreen::state() const
{
    QJsonObject o;
    o["enabled"] = enabled;
    o["mode"] = mode == Mode::Offer ? "offer" : mode == Mode::Anytime ? "anytime" : "none";
    o["mailbox"] = watch.box ? QString::number(watch.box, 16) : QString();
    o["visible"] = visible();
    o["card"] = cardUp();
    o["battle_panel"] = offerUp() && !cardUp();   // (the battle panel shows it: BattlePanel::showsSide)
    o["offers"] = offers;
    o["declined"] = declined;
    QJsonObject of{{"ask", double(offer.ask)}, {"where", offer.where}, {"move", offer.move}, {"move_name", GameData::MoveName(offer.move)},
                   {"item", offer.item}, {"battle_id", offer.battleId}, {"pretend", offer.pretend}, {"answered", offer.answered}, {"sent", offer.sent}};
    o["offer"] = of;
    QJsonArray known;
    for (const Known& k : mon.known) known.append(QJsonObject{{"move", k.move}, {"name", GameData::MoveName(k.move)}, {"pp", k.pp}, {"max_pp", k.maxPp}});
    o["mon"] = QJsonObject{{"valid", mon.valid}, {"name", mon.name}, {"species", mon.species}, {"form", mon.form}, {"level", mon.level},
                           {"slot", mon.slot}, {"record", QString::number(mon.record, 16)}, {"known", known}};
    o["sel"] = sel;
    o["say"] = sayLine();
    QJsonArray rs;
    for (const Row& r : rows) rs.append(QJsonObject{{"move", r.move}, {"name", GameData::MoveName(r.move)}, {"level", r.level}, {"from", r.from}});
    o["rows"] = rs;
    o["slot_pick"] = slotPick;
    o["zone"] = zone;
    o["row_cursor"] = rowCursor;
    o["scroll"] = scroll;
    o["toast"] = toast;
    o["writes"] = writes;
    o["write_fails"] = writeFails;
    o["hint"] = QJsonObject{{"var", hintVar}, {"text", hintText}, {"shown", hintAt >= 0 && Now() - hintAt < HintMs}, {"pending_write", hintWrite}};
    QJsonArray hs;
    for (const Hit& h : hits) hs.append(QJsonArray{int(h.r.x()), int(h.r.y()), int(h.r.width()), int(h.r.height()), h.id});
    o["hits"] = hs;
    o["ids"] = QJsonObject{{"slot", HitSlot}, {"close", HitClose}, {"row", HitRow}};   // (tests read them)
    return o;
}

QString MovesScreen::act(const QJsonObject& a)
{
    const QString what = a["act"].toString();
    if (what == "enable") { enabled = a["on"].toBool(true); return {}; }
    if (what == "offer")   // a pretend offer from the party: {"slot": 0, "move": 488, "where": 1}
    {
        pretendWant = true;
        pretendSlot = std::clamp(a["slot"].toInt(0), 0, 5);
        pretendMove = a["move"].toInt(488);
        pretendWhere = a["where"].toInt(Mb::WhereLevelUp);
        return {};
    }
    if (what == "select") { if (mode != Mode::Offer) return "no offer"; sel = std::clamp(a["slot"].toInt(), 0, 3); ver++; return {}; }
    if (what == "learn") { if (mode != Mode::Offer) return "no offer"; if (a.contains("slot")) sel = std::clamp(a["slot"].toInt(), 0, 3); choose(sel); return {}; }
    if (what == "skip") { if (mode != Mode::Offer) return "no offer"; choose(Mb::ChoiceDontLearn); return {}; }
    if (what == "anytime") { anytimeTestWant = true; anytimeTestSlot = std::clamp(a["slot"].toInt(0), 0, 5); return {}; }
    if (what == "pick") { if (mode != Mode::Anytime) return "not open"; slotPick = std::clamp(a["slot"].toInt(), 0, 3); zone = 0; ver++; return {}; }
    if (what == "swap")   // {"row": n} or {"move": id}, into the picked slot (or "slot")
    {
        if (mode != Mode::Anytime) return "not open";
        if (a.contains("slot")) slotPick = std::clamp(a["slot"].toInt(), 0, 3);
        int row = a["row"].toInt(-1);
        if (a.contains("move"))
            for (int i = 0; i < int(rows.size()); i++) if (rows[i].move == a["move"].toInt()) row = i;
        if (row < 0 || row >= int(rows.size())) return "no such row";
        rowCursor = row;
        swapIn(row);
        return {};
    }
    if (what == "scroll") { scroll = std::max<qreal>(0, a["to"].toDouble()); ver++; return {}; }
    if (what == "close") { if (mode == Mode::Anytime) closeAnytime(); else if (mode == Mode::Offer) choose(Mb::ChoiceDontLearn); return {}; }
    if (what == "hint_reset") { hintVar = 0; hintAt = -1; hintWrite = 0; return {}; }   // (story variable 0x4080 back to 0 on the field)
    if (what == "pad") { padUsed = a["on"].toBool(true); ver++; return {}; }
    return "unknown act (enable, offer, select, learn, skip, anytime, pick, swap, scroll, close, hint_reset, pad)";
}
