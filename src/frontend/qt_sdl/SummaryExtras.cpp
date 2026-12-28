/*
    Duotone: what Black 2's own summary has and our card lacked (GPL-3.0, same as melonDS).
    Their data, input, writes and state; the painting: SummaryPaint.cpp, SummaryTabsPaint.cpp. The members
    are declared in AffixScreens.h ("SummaryExtras.cpp").

    - Moves tab: the focused move's details (type, category, power, accuracy, priority, target,
      description: battle_data.tsv M lines) and **reordering**, the game's swap: two moves trade
      places with their PP and PP Ups. Controller / keys: A on the Moves tab = choose a move (the
      D-pad walks them), A picks it up, A on another swaps them, B cancels / leaves. Touch: a tap
      shows a move's details, "Move" then a tap on another swaps, or hold a move and drag it onto
      another (the phone).
    - Info tab: the Trainer Memo merged in (OT in its gender's colour, met place / level / date,
      hatched, the characteristic from the highest IV), markings (A then Left / Right / A, or a
      tap: each toggles), Pokerus, the ribbon count.
    - The card: a party strip (the party's icons, the one shown ringed, "3 / 6"); a tap on an icon
      or a swipe across the card steps the game's own summary there with its Up / Down.
    - Types (2026-12-03): the card's, the Info tab's and the move rows' types are our own type
      badges (TypeMark: PanelStyle::TypeBadge, the battle screen's ringed symbols; the game's icon
      pixel-sharp only with IRON_TYPE_SYMBOLS=0 or a type past 17); a tap / click on one says the type's name in a small
      label next to it for ~1.5 s (a second tap on it / a tap elsewhere hides it). Taps only: no
      controller highlight reaches the types.

    Writes (moves, markings) go into the Pokemon's own record exactly as the game keeps it, the way
    StatTraining writes EVs: the 128 block bytes decrypted with the record's checksum, changed, the
    checksum recomputed (sum of the decrypted u16s), re-encrypted, and every copy of the record in
    main RAM (the party, the save data's buffer; a box Pokemon's record in the box data) rewritten,
    found by its exact old 136 bytes. Battles, the PC, trades and the save all read the record, so
    the new order / markings hold everywhere (checked: a battle uses the new order; markings
    survive save + reload; tools/debug/summary_extras.py). Only the first 136 bytes change (PID,
    flags, checksum, blocks): the party form's battle part holds neither.

    Not while the game's summary is choosing a move to forget (extrasOn): its own A / Up / Down
    pick the move then, untouched.
*/
#include "AffixScreens.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>

#include "DsRam.h"
#include "GameData.h"
#include "NDS.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
const u32 KeyA = 1u << 0, KeyB = 1u << 1, KeyRight = 1u << 4, KeyLeft = 1u << 5, KeyUp = 1u << 6, KeyDown = 1u << 7;
// system text files (a/0/0/2) the summary's words come from: 380 the Trainer Memo (natures,
// memo lines, characteristics from line 54: 5 per stat), the met places: 109 (0+), 112 (30000+:
// link trades, other regions), 110 (40000+: events' places), 111 (60000+: people)
const int MemoFile = 380, CharacteristicLine = 54, AbilityFile = 375;   // (abilities: what each does, a line each)
const int PlaceFiles[4] = {109, 112, 110, 111}, PlaceBase[4] = {0, 30000, 40000, 60000};
const char* MarkNames[6] = {"circle", "triangle", "square", "heart", "star", "diamond"};
const char* Months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// One system text file's lines from the ROM (GameData::TextLines), trimmed
std::vector<QString> SystemText(const PokeSprite& ps, int file)
{
    std::vector<QString> out;
    u32 n = 0;
    if (const u8* narc = ps.romFile("a/0/0/2", n))
        for (const QString& s : GameData::TextLines(narc, n, file)) out.push_back(s.trimmed());
    return out;
}
}

// --- the ROM's words ----------------------------------------------------------------------------

void AffixScreens::loadRomText()
{
    u32 n = 0;
    const u8* r = sprites.romFile("a/0/0/2", n);   // (the text archive in place: a new ROM, a new pointer)
    if (r == textRom) return;
    textRom = r;
    memoText = SystemText(sprites, MemoFile);
    for (int k = 0; k < 4; k++) placeText[k] = SystemText(sprites, PlaceFiles[k]);
    abilityText = SystemText(sprites, AbilityFile);
}

QString AffixScreens::placeName(int id) const
{
    if (id == 0) return QString::fromUtf8("—");   // (none: the game's line 0 is a row of dashes)
    for (int k = 3; k >= 0; k--)
        if (id > PlaceBase[k] || (k == 0 && id >= 0))
        {
            const int i = id - PlaceBase[k];
            if (i >= 0 && i < int(placeText[k].size()) && !placeText[k][i].isEmpty()) return placeText[k][i];
            break;
        }
    const QString pl = GameData::Text(DUO_TEXT_PLACE, id);   // (no ROM yet: battle_data.tsv's Q lines, 1-153)
    return pl.isEmpty() ? QString("a faraway place") : pl;
}

// The game's rule (Gen 5): the highest IV decides, ties broken by starting at stat PID % 6 (HP,
// Atk, Def, Spe, SpA, SpD, the record's IV order) and going round; the line = that stat's five
// (text 380 from line 54) at IV % 5.
QString AffixScreens::characteristic(const Mon& m) const
{
    int best = 0;
    for (int v : m.ivs) best = std::max(best, v);
    int stat = 0;
    for (int k = 0; k < 6; k++)
    {
        const int st = int((m.pid % 6 + k) % 6);
        if (m.ivs[st] == best) { stat = st; break; }
    }
    const size_t line = CharacteristicLine + 5 * stat + best % 5;
    QString t = line < memoText.size() ? memoText[line] : QString();
    if (t.endsWith('.')) t.chop(1);
    return t;
}

QString AffixScreens::dateText(const int d[3]) const
{
    if (d[1] < 1 || d[1] > 12 || d[2] < 1) return QString();
    return QString("%1 %2 %3").arg(d[2]).arg(Months[d[1] - 1]).arg(2000 + d[0]);
}

// The memo in one sentence, as the game's lines (text 380 25-36) say it
QString AffixScreens::metLine(const Mon& m) const
{
    const QString date = dateText(m.metDate), egg = dateText(m.eggDate);
    if (m.eggPlace)
    {
        QString s = QString("Egg obtained%1 in %2. ").arg(egg.isEmpty() ? QString() : " " + egg).arg(placeName(m.eggPlace));
        return s + QString("Hatched%1 in %2.").arg(date.isEmpty() ? QString() : " " + date).arg(placeName(m.metPlace));
    }
    QString s = QString("Met%1 in %2 at Lv %3.").arg(date.isEmpty() ? QString() : " " + date).arg(placeName(m.metPlace)).arg(m.metLevel);
    if (m.fateful) s += " Fateful encounter.";
    return s;
}

// The game's ordinary summary (from the party, the PC, the X menu): not an Egg's, and not the
// summary that chooses a move to forget (its set-up data's mode byte, see summaryMode)
bool AffixScreens::extrasOn() const
{
    return summaryShown() && !summary.mon.egg && summaryMode() == 0;
}

// --- writing the record -------------------------------------------------------------------------

void AffixScreens::queueSwap(int a, int b)
{
    if (a == b || a < 0 || b < 0 || a > 3 || b > 3 || !summary.mon.moves[a] || !summary.mon.moves[b]) return;
    edits.push_back(Edit{1, a, b, summary.mon.pid});
    ver++;
}

void AffixScreens::queueMark(int k)
{
    if (k < 0 || k > 5) return;
    edits.push_back(Edit{2, k, 0, summary.mon.pid});
    ver++;
}

void AffixScreens::applyEdits(NDS* nds)
{
    for (const Edit& e : edits)
    {
        if (rewrite(nds, e)) writes++;
        else { writeFails++; note = "Couldn't change it here."; noteIsWhy = false; noteAt = clock.elapsed(); }
    }
    edits.clear();
}

bool AffixScreens::rewrite(NDS* nds, const Edit& e)
{
    if (!InMainRam(summary.record) || !extrasOn()) return false;
    // the change itself is the game data reader's (duo_record_*: decrypt, change, encrypt again)
    QString what;
    const int n = GameData::RewriteRecord(nds, summary.record, e.pid, [&](const u8* old, u8* neu) {
        if (e.kind == 1)   // the game's swap: move, PP and PP Ups trade places
        {
            DuoMon d;
            if (!GameData::Decode(old, d, BoxRecord) || !duo_record_swap_moves(neu, BoxRecord, e.a, e.b)) return false;
            auto name = [](int mv) { const QString s = GameData::MoveName(mv); return s.isEmpty() ? QString("?") : s; };
            what = QString("Swapped %1 and %2.").arg(name(d.moves[e.a])).arg(name(d.moves[e.b]));
            return true;
        }
        if (e.kind == 2)   // markings: bit k
        {
            const int on = duo_record_toggle_marking(neu, BoxRecord, u8(e.a));
            if (on < 0) return false;
            what = QString("%1 %2.").arg(on ? "Marked" : "Unmarked").arg(MarkNames[e.a]);
            return true;
        }
        return false;
    });
    if (!n) return false;
    note = what;
    noteIsWhy = false;
    noteAt = clock.elapsed();
    ver++;
    return true;
}

// --- input --------------------------------------------------------------------------------------

void AffixScreens::stepTo(int place)
{
    if (summary.mon.boxForm || place < 0 || place >= summary.count) return;
    if (!steps.to(place, summary.pos)) return;
    moveMode = markMode = false;
    grab = -1;
}

int AffixScreens::firstMove(int from, int dir) const
{
    for (int k = 0; k < 4; k++)
    {
        const int i = ((from + dir * k) % 4 + 4) % 4;
        if (summary.mon.moves[i]) return i;
    }
    return 0;
}

void AffixScreens::padExtras(u32 down, u32& mask)
{
    if (!extrasOn()) { moveMode = markMode = false; grab = -1; return; }
    const int cur = tabNow();
    if (cur == 2)   // Moves: A = choose (the game's moves page); then the D-pad walks, A picks / swaps
    {
        if (!moveMode)
        {
            if (down & KeyA) { moveMode = true; moveFocus = firstMove(moveFocus, 1); showPart(); ver++; }
        }
        else
        {
            if (down & KeyUp) { moveFocus = firstMove(moveFocus - 1, -1); showPart(); ver++; }
            if (down & KeyDown) { moveFocus = firstMove(moveFocus + 1, 1); showPart(); ver++; }
            if (down & KeyA)
            {
                if (grab < 0) grab = moveFocus;
                else if (grab == moveFocus) grab = -1;
                else { queueSwap(grab, moveFocus); grab = -1; }
                ver++;
            }
            if (down & KeyB) { if (grab >= 0) grab = -1; else moveMode = false; swallowB = true; ver++; }
            mask |= KeyUp | KeyDown | KeyLeft | KeyRight;
        }
        mask |= KeyA;   // (the game's moves page never opens under ours)
    }
    else if (cur == 0)   // Info: A = the markings; Left / Right walk them, A toggles, B done
    {
        if (!markMode)
        {
            if (down & KeyA) { markMode = true; showPart(); ver++; }
        }
        else
        {
            if (down & KeyLeft) { markFocus = (markFocus + 5) % 6; ver++; }
            if (down & KeyRight) { markFocus = (markFocus + 1) % 6; ver++; }
            if (down & KeyA) queueMark(markFocus);
            if (down & KeyB) { markMode = false; swallowB = true; showPart(); ver++; }
            mask |= KeyUp | KeyDown | KeyLeft | KeyRight;
        }
        mask |= KeyA;
    }
    else if (cur == TabAffixes && look && Phone())   // Affixes, on a phone: A = its end, its top
    {
        if (down & KeyA) otherEnd();
        mask |= KeyA;
    }
}

bool AffixScreens::pressExtras(int x, int y)
{
    touch = Touch();
    const QPointF pt(x, y);
    if (evsButton.contains(pt)) { touch.on = true; touch.at = pt; touch.kind = 4; ver++; return true; }   // (an Egg's too: it says why)
    if (!extrasOn()) return false;
    for (int k = 0; k < 6; k++)
        if (stripRects[k].contains(pt)) { stepTo(k); ver++; return true; }
    const int cur = tabNow();
    if (cur == 0)
        for (int k = 0; k < 6; k++)
            if (markRects[k].contains(pt))
            {
                if (scrolls()) { touch.on = true; touch.at = pt; touch.kind = 3; touch.index = k; }   // (when it is let go: it may scroll)
                else { markFocus = k; queueMark(k); }
                return true;
            }
    if (cur == 2)
    {
        if (changeButton.contains(pt) && !summary.mon.boxForm)   // the Moves page over the card (MovesPage.h)
        {
            if (movesPage) movesPage(summary.record, summary.pos);
            grab = -1;
            ver++;
            return true;
        }
        if (swapButton.contains(pt))
        {
            moveMode = true;
            grab = grab == moveFocus ? -1 : moveFocus;
            ver++;
            return true;
        }
        for (int i = 0; i < 4; i++)
            if (moveRects[i].contains(pt) && summary.mon.moves[i])
            {
                touch.on = true; touch.at = pt; touch.ms = holdClock.elapsed(); touch.kind = 1; touch.index = i; touch.over = i;
                return true;   // decided when lifted (a tap) or dragged (hold + drag)
            }
        if (detailRect.contains(pt)) return true;
    }
    // the card: a swipe across it steps to the next / previous Pokemon (decided when lifted; a
    // press on the sprite keeps its flip / credits, a swipe that starts there steps instead)
    if (cardRect.contains(pt) && !summary.mon.boxForm && summary.count > 1)
    {
        touch.on = true; touch.at = pt; touch.ms = holdClock.elapsed(); touch.kind = 2;
        return !spriteRect.contains(pt);
    }
    return false;
}

bool AffixScreens::drag(int x, int y)
{
    if (trip.moves()) return false;
    if (scrolls() && !touch.dragging && scroll.drag(QPointF(x, y), holdClock.elapsed())) { dropTouch(); return true; }
    if (!touch.on || !summaryShown()) return false;
    const QPointF pt(x, y);
    if (touch.kind >= 3) return true;
    if (touch.kind == 1 && scrolls() && !touch.dragging) return true;   // (not lifted yet: update())
    if (touch.kind == 1)
    {
        const qreal unit = std::max<qreal>(8, moveRects[0].height() * 0.15);
        if (!touch.dragging && (std::abs(pt.y() - touch.at.y()) > unit || holdClock.elapsed() - touch.ms >= 300))
            touch.dragging = std::abs(pt.y() - touch.at.y()) > unit;
        int over = -1;
        for (int i = 0; i < 4; i++)
            if (moveRects[i].adjusted(-4, -6, 4, 6).contains(pt) && summary.mon.moves[i]) over = i;
        if (over != touch.over) { touch.over = over; ver++; }
        if (touch.dragging) ver++;
        return true;
    }
    return touch.kind == 2;
}

bool AffixScreens::releaseExtras(int x, int y)
{
    if (!touch.on) return false;
    const Touch t = touch;
    touch = Touch();
    if (!summaryShown()) return false;
    if (t.kind == 1)
    {
        if (x < 0) { ver++; return true; }   // (lost)
        if (t.dragging && t.over >= 0 && t.over != t.index) { moveFocus = t.over; grab = -1; queueSwap(t.index, t.over); }
        else if (!t.dragging)
        {
            // a tap: its details; with a move picked up ("Move"), the swap; on its type icon (no
            // swap), also the type's name (again on the same icon: hidden; press() hid any other)
            bool swapped = false;
            if (grab >= 0 && grab != t.index) { queueSwap(grab, t.index); grab = -1; swapped = true; }
            else if (grab == t.index) grab = -1;
            else if (look && moveFocus == t.index && extrasOn()) { moveMode = true; grab = t.index; }   // (the look has no "Move": the picked one again)
            moveFocus = t.index;
            if (!swapped && x >= 0 && typeHitAt(x, y) == 4 + t.index)
            {
                if (tipSlot == 4 + t.index) hideTip();
                else showTip(4 + t.index);
            }
        }
        ver++;
        return true;
    }
    if (t.kind == 3)
    {
        if (x >= 0) { markFocus = t.index; queueMark(t.index); }
        return true;
    }
    if (t.kind == 4)
    {
        if (evsButton.contains(x, y)) toStats();
        ver++;
        return true;
    }
    if (t.kind == 2)
    {
        const qreal dx = x - t.at.x(), dy = y - t.at.y();
        const qreal need = std::max<qreal>(30, cardRect.width() * 0.18);
        if (x >= 0 && std::abs(dx) >= need && std::abs(dx) > 1.5 * std::abs(dy))
        {
            // finger left = the next one (as the phone's choice screens)
            const int n = summary.count, from = steps.from(summary.pos);
            stepTo((from + (dx < 0 ? 1 : n - 1)) % n);
            ver++;
            return true;
        }
        return false;   // (a tap: the sprite's own release decides, or nothing)
    }
    return false;
}

void AffixScreens::stateExtras(QJsonObject& s) const
{
    const Mon& m = summary.mon;
    auto rect = [](const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; };
    QJsonArray moves, pp, ppUps, mrects, krects, srects;
    for (int i = 0; i < 4; i++) { moves.append(m.moves[i]); pp.append(m.pp[i]); ppUps.append(m.ppUps[i]); mrects.append(rect(moveRects[i])); }
    for (int k = 0; k < 6; k++) { krects.append(rect(markRects[k])); srects.append(rect(stripRects[k])); }
    QJsonObject e;
    e["on"] = extrasOn();
    e["mode"] = summaryMode();
    e["moves"] = moves;
    e["pp"] = pp;
    e["pp_ups"] = ppUps;
    QJsonArray can;   // (the new look's "Can learn")
    for (const MoveRow& row : learns) can.append(int(row.move));
    e["learns"] = can;
    e["move_focus"] = moveFocus;
    e["move_mode"] = moveMode;
    e["grab"] = grab;
    e["mark_mode"] = markMode;
    e["mark_focus"] = markFocus;
    e["markings"] = m.markings;
    e["ribbons"] = m.ribbons;
    e["pokerus"] = m.pokerus;
    e["ot"] = m.ot;
    e["ot_female"] = m.otFemale;
    e["tid"] = m.tid;
    e["pid"] = QString::number(m.pid, 16);
    e["met_place"] = m.metPlace;
    e["met_place_name"] = placeName(m.metPlace);
    e["met_level"] = m.metLevel;
    e["met_date"] = QJsonArray{m.metDate[0], m.metDate[1], m.metDate[2]};
    e["egg_place"] = m.eggPlace;
    e["ivs"] = QJsonArray{m.ivs[0], m.ivs[1], m.ivs[2], m.ivs[3], m.ivs[4], m.ivs[5]};
    e["characteristic"] = characteristic(m);
    e["memo"] = metLine(m);
    e["pos"] = summary.pos;
    e["count"] = summary.count;
    QJsonArray strip;
    for (int sp : summary.strip) strip.append(sp);
    e["strip"] = strip;
    e["step_target"] = steps.target();
    e["writes"] = writes;
    e["write_fails"] = writeFails;
    e["note"] = noteNow();
    e["lifted"] = touch.on && touch.kind == 1 && touch.dragging ? touch.index : -1;
    e["scroll"] = scroll.json();   // (a phone's page in the new look)
    e["scroll_view"] = rect(scrollView);
    e["more"] = scrollSign.state();
    e["record"] = QString::number(summary.record, 16);
    e["setup"] = QString::number(summary.setup, 16);
    QString hex;
    for (u8 b : summary.setupBytes) hex += QString("%1").arg(b, 2, 16, QChar('0'));
    e["setup_bytes"] = hex;
    e["move_rects"] = mrects;
    e["mark_rects"] = krects;
    e["strip_rects"] = srects;
    e["swap_button"] = rect(swapButton);
    e["change_button"] = rect(changeButton);
    e["evs_button"] = rect(evsButton);
    e["evs"] = QJsonArray{m.evs[0], m.evs[1], m.evs[2], m.evs[3], m.evs[4], m.evs[5]};
    e["evs_pressed"] = trip.leaving() || (touch.on && touch.kind == 4);
    e["evs_why"] = hasEvsButton() ? whyNoStats() : QString();
    e["card_rect"] = rect(cardRect);
    QJsonArray trects;   // the tabs' tap areas (window units, as last painted; phone 56 tall, PC 40)
    for (const QRectF& r : tabRects) trects.append(rect(r));
    e["tab_rects"] = trects;
    e["detail_rect"] = rect(detailRect);
    // the type icons (window units, as last painted: tap one's middle for its name) and the name shown
    static const char* Where[TypeSlots] = {"card", "card", "info", "info", "move", "move", "move", "move"};
    QJsonArray types;
    for (int i = 0; i < TypeSlots; i++)
    {
        if (typeRects[i].type < 0 || typeRects[i].rect.isEmpty()) continue;
        QJsonObject t;
        t["slot"] = i;
        t["where"] = Where[i];
        t["type"] = typeRects[i].type;
        t["name"] = typeName(typeRects[i].type);
        t["rect"] = rect(typeRects[i].rect);
        t["size"] = QJsonArray{typeRects[i].rect.width(), typeRects[i].rect.height()};
        t["badge"] = HasTypeSymbol(typeRects[i].type);   // our ringed badge (round, square rect), else the game's icon
        types.append(t);
    }
    e["type_rects"] = types;
    QJsonObject tip;
    tip["shown"] = tipSlot >= 0;
    tip["slot"] = tipSlot;
    tip["type"] = tipType;
    tip["name"] = tipSlot >= 0 ? typeName(tipType) : QString();
    tip["alpha"] = tipAlpha();
    tip["rect"] = rect(tipRect);
    tip["side"] = tipSlot >= 0 ? QString(tipSide) : QString();
    e["type_tip"] = tip;
    QJsonArray ink;   // the summary's text as last painted (window units: the label covers none of it)
    for (const QRectF& r : inkRects) ink.append(rect(r));
    e["text_rects"] = ink;
    QJsonArray cards, cardsInk;   // the Affixes tab's cards as last painted, both in window units: as the taps take them / noted like text_rects
    for (const QRectF& r : asked.places()) cards.append(rect(r));
    for (const QRectF& r : affixCardsInk) cardsInk.append(rect(r));
    e["affix_cards"] = cards;
    QJsonArray shown;   // ... what each says now (AffixLines.h)
    const std::vector<AffixLines::Line>& lines = affixLines.of(summary.mon.record);
    for (size_t i = 0; i < lines.size(); i++) shown.append(AffixLines::Json(lines[i].shown(asked.numbers(int(i)))));
    e["affix_lines"] = shown;
    e["affix_help"] = AffixLines::HelpFor(affixKey, "an affix").full();
    e["affix_cards_ink"] = cardsInk;
    s["extras"] = e;
}

// --- the type icons' names (2026-12-03) ---------------------------------------------------------

namespace
{
const qint64 TipInMs = 90, TipShowMs = 1500, TipOutMs = 300;   // fade in, shown in full, fade out
}

int AffixScreens::typeHitAt(int x, int y) const
{
    // a little margin round the icon (a finger's slack); a badge = its circle + 30 % of its radius;
    // where two margins meet (the card's / Info's two badges) the nearer middle wins
    int best = -1;
    qreal bestD = 0;
    for (int i = 0; i < TypeSlots; i++)
    {
        const QRectF& r = typeRects[i].rect;
        if (typeRects[i].type < 0 || r.isEmpty()) continue;
        const QPointF d = QPointF(x, y) - r.center();
        const qreal dist = std::hypot(d.x(), d.y());
        bool in;
        if (HasTypeSymbol(typeRects[i].type)) in = dist <= r.width() / 2 * 1.3;
        else
        {
            const qreal mx = std::min<qreal>(r.height() * 0.25, 8), my = r.height() * 0.35;
            in = r.adjusted(-mx, -my, mx, my).contains(x, y);
        }
        if (in && (best < 0 || dist < bestD)) { best = i; bestD = dist; }
    }
    return best;
}

void AffixScreens::showTip(int slot)
{
    if (slot < 0 || slot >= TypeSlots || typeRects[slot].type < 0) return;
    tipSlot = slot;
    tipType = typeRects[slot].type;
    tipAt = clock.elapsed();
    ver++;
}

void AffixScreens::hideTip()
{
    if (tipSlot < 0) return;
    tipSlot = tipType = -1;
    tipAt = -1;
    ver++;
}

qreal AffixScreens::tipAlpha() const
{
    if (tipSlot < 0 || tipAt < 0) return 0;
    const qint64 e = clock.elapsed() - tipAt;
    if (e < TipInMs) return qreal(e) / TipInMs;
    if (e < TipInMs + TipShowMs) return 1;
    const qint64 out = e - TipInMs - TipShowMs;
    return out < TipOutMs ? 1 - qreal(out) / TipOutMs : 0;
}

void AffixScreens::tickTip()
{
    if (tipSlot < 0) return;
    if (!summaryShown()) { hideTip(); return; }
    const qint64 e = clock.elapsed() - tipAt;
    if (e >= TipInMs + TipShowMs + TipOutMs) hideTip();
    else if (e < TipInMs || e >= TipInMs + TipShowMs) ver++;   // (fading: a picture every frame)
}

QString AffixScreens::typeName(int t) const
{
    const QString n = GameData::TypeName(t);
    if (!n.isEmpty()) return n;
    return t == 17 ? QString("Fairy") : QString("Type %1").arg(t);   // (tables without a Fairy T line)
}

// The set-up data's mode (PSTATUS_DATA u8 +0x0D; found 2026-12-02 from RAM dumps: +0x00 the list,
// +0x0C u8 the list's kind (1 the party), +0x0D the mode, +0x0E u8 count, +0x0F u8 place, +0x14
// u16 the move to learn): 0 = the ordinary summary (from the party / the PC), 2 = choosing a move to
// forget for the move at +0x14 (a Rare Candy, a TM: the game's own screen shows then, untouched;
// AffixScreens.h summaryShown). As Diamond / Pearl's PST_MODE_* (1 = no move changes).
int AffixScreens::summaryMode() const
{
    return summary.setupBytes[0x0D];
}
