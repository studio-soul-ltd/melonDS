/*
    Duotone: the field popups (GPL-3.0, same as melonDS). See FieldPopups.h.
*/

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include <QJsonArray>

#include "FieldPopups.h"
#include "FieldPopupsShared.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"

using namespace melonDS;
using namespace FieldPopupsShared;

namespace
{
bool InRam(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
u32 Rd32(NDS* nds, u32 a) { u32 v; std::memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; std::memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 2); return v; }

// The game's facts (Black 2, US; docs/MENUS.md "Field popups")
const u32 GameDataFromPlayerState = 0x114;   // the zone mailbox's player state = GameData + 0x114
const u32 GameDataBag = 0x190;               // GameData_GetBag (ARM9 0x2017355): *(GameData + 0x190)
const u32 BagSlots = 614;                    // the five pockets' {u16 item, u16 count} slots in a row
const int BiancaSprite = 38;               // a/0/7/1: Bianca's battle front (build/sprites/trainers/front/038_Bianca)
const char* const AskWords = "how it's done";   // Bianca's lesson question (src/events/bianca_lesson.py ASK_WORDS)
const int NotePendingMs = 20000;   // ... and is dropped if it couldn't be drawn this long after it came

QString Simple(const QString& s) { return s.simplified(); }
}

bool FieldPopups::IsYesNo(const QStringList& items)
{
    return items.size() == 2 && items[0].trimmed().compare("YES", Qt::CaseInsensitive) == 0
           && items[1].trimmed().compare("NO", Qt::CaseInsensitive) == 0;
}

// ---- the game's side (emulator thread) ------------------------------------------------------

void FieldPopups::loadRom(NDS* nds)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    if (!cart || cart->GetROM() == romFor) return;
    romFor = cart->GetROM();
    pocketOf.clear();
    PokeSprite ps;
    ps.setRom(cart->GetROM(), cart->GetROMLength());
    {
        // Bianca's battle front (a/0/7/1 sprite 38), its last intro frame = standing: the
        // "Watch Bianca" card of her lesson's question
        PokeSprite::Anim a;
        QImage pic;
        if (ps.renderTrainer(BiancaSprite, a)) pic = PokeSprite::Trim(PokeSprite::Picture(a, 1, -1));
        std::lock_guard<std::mutex> g(lock);
        biancaPic = pic;
    }
    u32 n = 0;
    // a NARC's members in place (FATB: start / end per member; FNTB; FIMG + 8)
    auto members = [](const u8* narc, u32 len, auto fn) {
        auto u32at = [&](u32 o) { return o + 3 < len ? u32(narc[o] | narc[o + 1] << 8 | narc[o + 2] << 16 | u32(narc[o + 3]) << 24) : 0u; };
        if (len < 0x20 || std::memcmp(narc, "NARC", 4) != 0) return;
        const u32 fatb = 0x10, count = u32at(fatb + 8);
        const u32 fntb = fatb + u32at(fatb + 4), fimg = fntb + u32at(fntb + 4) + 8;
        for (u32 i = 0; i < count && i < 4096; i++)
        {
            const u32 a = u32at(fatb + 12 + 8 * i), b = u32at(fatb + 16 + 8 * i);
            if (b < a || fimg + b > len) break;
            fn(int(i), narc + fimg + a, b - a);
        }
    };
    // the items' data (a/0/2/4, 36 bytes): +8 u16 bits 7-10 = the pocket
    if (const u8* narc = ps.romFile("a/0/2/4", n))
        members(narc, n, [&](int, const u8* d, u32 size) { pocketOf.push_back(size >= 10 ? u8(((d[8] | d[9] << 8) >> 7) & 0xF) : u8(0xFF)); });
}

std::vector<bool> FieldPopups::frame(NDS* nds, u32 playerState, const FrameIn& in)
{
    loadRom(nds);
    const u32 frameNo = nds->NumFrames;
    const bool fresh = !haveCounts || frameNo != lastFrame + 1;   // a frame (or many) missed: counts only
    lastFrame = frameNo;
    const qint64 now = clock.nowMs();
    const u32 gd = InRam(playerState) ? playerState - GameDataFromPlayerState : 0;
    const u32 bag = gd ? Rd32(nds, gd + GameDataBag) : 0;
    const bool r = InRam(playerState) && nds->MainRAM[(playerState + 0x20 + 0x1D) & nds->MainRAMMask] == 1;
    static const char* sx = getenv("IRON_PANEL_SEX");   // (tests: Rosa's colours, as the menus)

    std::array<u16, 1024> now_counts{};
    bool haveNow = false;
    if (InRam(bag) && InRam(bag + BagSlots * 4))
    {
        haveNow = true;
        for (u32 k = 0; k < BagSlots; k++)
        {
            const u16 item = Rd16(nds, bag + k * 4), c = Rd16(nds, bag + k * 4 + 2);
            if (item && item < now_counts.size()) now_counts[item] = u16(std::min<u32>(0xFFFF, now_counts[item] + c));
        }
    }
    std::lock_guard<std::mutex> g(lock);
    dropStaleNote(now);   // (also where nothing paints the popups: a long bag or shop)
    rosa = sx ? std::atoi(sx) == 1 : r;
    this->playerState = playerState;
    if (in.shop || in.bag) shopCool = 0;
    else if (shopCool < 1000) shopCool++;
    const bool anyMessage = !in.messages.isEmpty();
    std::vector<bool> hides(in.messages.size(), false);

    // an item got: a count that rose and nothing else tells of (the biggest rise; a TM / key item rises by one)
    if (haveNow && enabled)
    {
        if (!fresh && shopCool > 60)
        {
            for (const u16 item : told)
                if (item < counts.size()) counts[item] = now_counts[item];
            int best = 0, bestRise = 0;
            for (size_t i = 1; i < counts.size(); i++)
                if (now_counts[i] > counts[i] && now_counts[i] - counts[i] > bestRise) { best = int(i); bestRise = now_counts[i] - counts[i]; }
            if (best)
            {
                card = Card();
                card.on = true;
                card.item = best;
                card.count = bestRise;
                card.total = now_counts[best];
                card.pocket = best < int(pocketOf.size()) && pocketOf[best] < 5 ? pocketOf[best] : -1;
                card.startMs = now;
                cardsShown++;
            }
        }
        counts = now_counts;
        haveCounts = true;
    }
    else if (!haveNow) haveCounts = false;
    told.clear();

    if (card.on)
    {
        card.age++;
        if (anyMessage)
        {
            if (!card.messageSeen) card.startMs = now;   // (drawn from here on: its fade-in starts now)
            card.messageSeen = true;
            card.quiet = 0;
            if (card.kind < 0)
                for (const QString& m : in.messages)
                {
                    if (m.contains("found", Qt::CaseInsensitive)) { card.kind = 0; break; }
                    if (m.contains("received", Qt::CaseInsensitive) || m.contains("obtained", Qt::CaseInsensitive)) { card.kind = 1; break; }
                }
        }
        else card.quiet++;
        // the card stands in for the game's "You found / received X!" (no speech box for it): the
        // message with those words; one still printing before them is held back too (no box for a
        // frame). Another line after it ("put the X in the ... Case", the giver's next words)
        // is shown in its box and the card goes (a fade). (Black 2 says "Nate put the Rare Candies in
        // the MEDICINE Case.")
        if (enabled && !in.shop && !in.bag && anyMessage)
        {
            auto standsFor = [](const QString& m) {
                const QString t = Simple(m);
                return (t.contains("found", Qt::CaseInsensitive) || t.contains("received", Qt::CaseInsensitive)
                        || t.contains("obtained", Qt::CaseInsensitive))
                       && !t.contains("pocket", Qt::CaseInsensitive) && !t.contains(" Case.", Qt::CaseInsensitive);
            };
            bool its = false, other = false;
            for (int i = 0; i < in.messages.size(); i++)
            {
                const bool waits = i < int(in.waiting.size()) && in.waiting[i];
                if (standsFor(in.messages[i])) { hides[i] = true; its = true; card.waiting = waits; }
                else if (!card.standsIn && !waits) hides[i] = true;
                else other = true;
            }
            if (its) card.standsIn = true;
            else if (card.standsIn && other)
            {
                card.on = false;
                card.endMs = now;
                std::fill(hides.begin(), hides.end(), false);
            }
        }
        // out when the message closes; never one with no message at all (~1.5 s)
        if ((card.messageSeen && card.quiet > 8) || (!card.messageSeen && card.age > 90) || in.shop || in.bag || !enabled)
        {
            card.on = false;
            card.endMs = card.messageSeen ? now : card.startMs;   // (never shown: no fade)
        }
    }

    {
        // Bianca's lesson question (src/events/bianca_lesson.py ASK_WORDS)
        bool ask = false;
        for (const QString& m : in.messages) ask |= Simple(m).contains(AskWords);
        // (the lock is already held: frame() took it above)
        if (ask && !askWasUp) asksShown++;
        askWasUp = ask;
        askBianca = ask && enabled;
    }
    if (!card.on) std::fill(hides.begin(), hides.end(), false);
    return hides;
}

// ---- drawing (GUI thread) -------------------------------------------------------------------

void FieldPopups::notePaint(int part, double ms)
{
    std::lock_guard<std::mutex> g(lock);
    paintSum[part] += ms; paintN[part]++; paintMax[part] = std::max(paintMax[part], ms);
    static const bool timing = getenv("IRON_POPUP_TIMING") != nullptr;
    static const char* const names[TimeParts] = {"rays", "card", "card text", "yes/no", "list"};
    if (timing && paintN[part] % 60 == 0)
        fprintf(stderr, "popup paint %s: avg %.2f ms max %.2f ms (%d paints)\n", names[part], paintSum[part] / paintN[part], paintMax[part], paintN[part]);
}

bool FieldPopups::showsCards() const
{
    std::lock_guard<std::mutex> g(lock);
    const qint64 now = clock.nowMs();
    auto live = [&](bool on, qint64 start, qint64 end) { return on || (end && now - end < FadeOutMs && end > start); };
    return live(card.on && card.messageSeen, card.startMs, card.endMs) || (noteUp(now) && !noteHidden());
}

bool FieldPopups::noteUp(qint64 now) const
{
    if (!note.on || !(enabled || note.app)) return false;
    return noteAge(now) < (note.startMs ? NoteTime(note.app, note.line) + FadeOutMs : NotePendingMs);
}

void FieldPopups::boxNote(const QString& title, const QString& line)
{
    if (enabled) addNote(Note{title, line, true, clock.nowMs()});
}

void FieldPopups::appNote(const QString& title, const QString& line)
{
    addNote(Note{title, line, true, clock.nowMs(), 0, true});
}

void FieldPopups::addNote(const Note& n)
{
    std::lock_guard<std::mutex> g(lock);
    dropStaleNote(n.cameMs);
    notesShown++;
    if (note.on && n.app && !note.app) { laterNote = n; return; }
    if (note.on && note.app && !n.app) laterNote = note;
    else if (note.on && !note.startMs) noteDropped("another came before it was drawn");
    note = n;
    if (noteHidden()) note.cameMs = hiddenAt;
}

void FieldPopups::hideAppNote(bool on)
{
    std::lock_guard<std::mutex> g(lock);
    if (on == (hiddenAt != 0)) return;
    const qint64 now = clock.nowMs();
    if (noteHidden())
    {
        note.cameMs += now - hiddenAt;
        if (note.startMs) note.startMs += now - hiddenAt;
    }
    hiddenAt = on ? now : 0;
}

void FieldPopups::dropStaleNote(qint64 now)
{
    if (!note.on || noteUp(now)) return;
    if (!note.startMs) noteDropped(enabled ? "not drawn in time" : "the popups were turned off");
    note.on = false;
    if (!laterNote) return;
    note = *laterNote;
    laterNote.reset();
    note.startMs = 0;
    note.cameMs = hiddenAt ? hiddenAt : now;
}

void FieldPopups::noteDropped(const char* why)
{
    notesDropped++;
    // (analyze.py --latest and the tests read it: a warning the player never saw)
    fprintf(stderr, "Duotone: pocket note dropped (%s): %s\n", why, note.line.toUtf8().constData());
}

namespace { thread_local bool PartialPaint = false; }
void FieldPopups::SetPartialPaint(bool on) { PartialPaint = on; }
bool FieldPopups::PartialPaintOn() { return PartialPaint; }

// which card and note are up (0 = none): their start times
qint64 FieldPopups::cardsKey(qint64 now) const
{
    const bool cardUp = card.item && (card.on ? card.messageSeen : (card.endMs > card.startMs && now - card.endMs < FadeOutMs));
    return (cardUp ? card.startMs : 0) * 3 + (noteUp(now) && !noteHidden() ? note.startMs * 7 + 1 : 0);
}

bool FieldPopups::animating() const
{
    std::lock_guard<std::mutex> g(lock);
    const qint64 now = clock.nowMs();
    const bool cardShown = card.on && card.messageSeen;
    const bool cardFading = !card.on && card.endMs > card.startMs && now - card.endMs < FadeOutMs;
    // (the Pocket Dimension's note: its first paint, its fade in, its fade out)
    const bool noteShows = noteUp(now) && !noteHidden();
    const bool noteMoving = noteShows && (!note.startMs || !paintedVisible || noteAge(now) < FadeInMs || noteAge(now) >= NoteTime(note.app, note.line));
    const bool visible = cardShown || cardFading || noteShows;
    if (laterNote && !noteUp(now)) return true;     // (the paint that puts it up)
    const bool cardMoves = cardShown && !(paintedStill && paintedKey == cardsKey(now));
    return cardMoves || cardFading || noteMoving || (paintedVisible && !visible);
}

QRect FieldPopups::animRect(int w, int h) const
{
    std::lock_guard<std::mutex> g(lock);
    // only for the card / note painted last (a new one, or one gone: painted whole)
    return paintedDev == QSize(w, h) && paintedVisible && cardsKey(clock.nowMs()) == paintedKey ? paintedRect : QRect();
}

QJsonObject FieldPopups::state() const
{
    std::lock_guard<std::mutex> g(lock);
    QJsonObject o;
    o["on"] = enabled.load();
    o["menu"] = lastKind;
    o["look"] = lastInLook;
    o["sideways"] = yesNoSideways.load();
    QJsonArray rs;
    for (const QRectF& r : lastRects) rs.append(QJsonArray{r.x(), r.y(), r.width(), r.height()});
    o["rects"] = rs;
    o["cursor"] = lastCursor;
    o["menu_ms"] = lastPaintMs ? qint64(RealMs() - lastPaintMs) : qint64(-1);   // since the last popup menu was drawn
    const bool noteOn = noteUp(clock.nowMs());
    o["pocket_note"] = QJsonObject{{"on", noteOn}, {"shown", noteOn && !noteHidden() && note.startMs != 0}, {"title", note.title},
                                   {"line", note.line}, {"height", note.height}, {"count_shown", notesShown}, {"dropped", notesDropped}};
    o["card"] = QJsonObject{{"on", card.on}, {"shown", card.on && card.messageSeen}, {"item", card.item}, {"count", card.count},
                            {"total", card.total}, {"pocket", card.pocket}, {"kind", card.kind}, {"count_shown", cardsShown},
                            {"stands_in", card.on && card.standsIn}, {"waiting", card.waiting},
                            {"opaque", card.on && card.messageSeen && FadeAlpha(clock.nowMs(), card.startMs, 0) >= 1}};
    o["ask"] = QJsonObject{{"up", askBianca}, {"count_shown", asksShown}, {"bianca_sprite", !biancaPic.isNull()}};   // Bianca's lesson question
    o["rosa"] = rosa;
    o["player_state"] = qint64(playerState);
    {
        // paint time per part: sums (ms) + counts (a test divides two readings' differences)
        static const char* const names[TimeParts] = {"rays", "card", "card_text", "yesno", "list"};
        QJsonObject pm, pn, px;
        for (int i = 0; i < TimeParts; i++) { pm[names[i]] = paintSum[i]; pn[names[i]] = paintN[i]; px[names[i]] = paintMax[i]; }
        o["paint_ms"] = QJsonObject{{"sum", pm}, {"n", pn}, {"max", px}};
    }
    return o;
}
