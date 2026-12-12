/*
    Duotone: the field popups (GPL-3.0, same as melonDS). See FieldPopups.h.
*/

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include <QElapsedTimer>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QPainterPath>
#include <QRadialGradient>

#include "FieldPopups.h"
#include "GameData.h"
#include "MenuIcons.h"
#include "MenuScreens.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PokeSprite.h"

using namespace melonDS;

namespace
{
// real time, for the tests' menu_ms only (the popups' animations run on the overlay clock: clock.nowMs())
qint64 RealMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
bool InRam(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
u32 Rd32(NDS* nds, u32 a) { u32 v; std::memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; std::memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 2); return v; }

// The game's facts (Black 2, US; docs/MENUS.md "Field popups")
const u32 GameDataFromPlayerState = 0x114;   // the zone mailbox's player state = GameData + 0x114
const u32 GameDataBag = 0x190;               // GameData_GetBag (ARM9 0x2017355): *(GameData + 0x190)
const u32 GameDataParty = 0x194;             // the party: u32 capacity 6, u32 count, 220-byte Pokemon
const u32 BagSlots = 614;                    // the five pockets' {u16 item, u16 count} slots in a row
const int BiancaSprite = 38;               // a/0/7/1: Bianca's battle front (build/sprites/trainers/front/038_Bianca)
const char* const AskWords = "how it's done";   // Bianca's lesson question (src/events/bianca_lesson.py ASK_WORDS)
const int HealTextFile = 512, HealTextLine = 7;   // story text (a/0/0/3): the nurse, "Thank you for
                                                  // waiting. / We've restored your Pokemon to full health."
const int FadeInMs = 180, FadeOutMs = 220;
const int NoteMs = 5000;   // the Pocket Dimension's note stays this long once drawn, then fades
const int NotePendingMs = 20000;   // ... and is dropped if it couldn't be drawn this long after it came
const char* const PocketNames[5] = {"Items pocket", "Medicine pocket", "TMs & HMs", "Berries pocket", "Key Items"};

QString Simple(const QString& s) { return s.simplified(); }

// "YES" -> "Yes" (the game's menu rows are in capitals)
QString Label(const QString& s)
{
    const QString t = s.trimmed();
    if (t.size() > 1 && t == t.toUpper() && t != t.toLower()) return t.left(1) + t.mid(1).toLower();
    return t;
}

qreal Ease(qreal t) { t = std::clamp<qreal>(t, 0, 1); return 1 - (1 - t) * (1 - t) * (1 - t); }

// opacity for something that came at `start` and went at `end` (0 = still up)
qreal FadeAlpha(qint64 now, qint64 start, qint64 end)
{
    qreal a = Ease(qreal(now - start) / FadeInMs);
    if (end) a = std::min(a, 1 - qreal(now - end) / FadeOutMs);
    return std::clamp<qreal>(a, 0, 1);
}

// The canvas unit: the window is a 1024 x 576 desk canvas or a 1280 x 576 phone one (MENUS.md)
qreal Unit(QSizeF full, bool phone)
{
    return std::max<qreal>(0.1, std::min(full.width() / (phone ? 1280.0 : 1024.0), full.height() / 576.0));
}

bool Phone()
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

// the free band for a popup: between the speech box at the top (if any) and the one at the bottom
void FreeBand(const QRectF& area, const std::vector<QRectF>& msgs, qreal& top, qreal& bottom, bool& msgAtTop, bool& msgAtBottom)
{
    top = area.top();
    bottom = area.bottom();
    msgAtTop = msgAtBottom = false;
    for (const QRectF& r : msgs)
    {
        if (r.center().y() < area.center().y()) { top = std::max(top, r.bottom()); msgAtTop = true; }
        else { bottom = std::min(bottom, r.top()); msgAtBottom = true; }
    }
}

void Font(QPainter& p, qreal px)
{
    QFont f = p.font();
    // (a phone: the menus' text rule, MenuStyle::FontPx: bigger, never under the minimum)
    if (Phone()) px = std::max(MenuStyle::PhoneTextMin(), px * MenuStyle::PhoneTextScale());
    PanelStyle::SetGameFont(f, std::max(1, int(px + 0.5)));
    p.setFont(f);
}

// the shadow under a popup (as MenuStyle::Panel's, all round)
void Shadow(QPainter& p, const QRectF& r, qreal rad, qreal k)
{
    for (int i = 5; i >= 1; i--)
    {
        QPainterPath sh;
        const qreal g = 5 * k * i;
        sh.addRoundedRect(r.adjusted(-g, -g * 0.4, g, g * 1.2), rad + g, rad + g);
        p.fillPath(sh, QColor(0, 0, 0, 13));
    }
}

// A key hint chip ("A", "B") at the left of a label
void KeyChip(QPainter& p, const QRectF& r, const QString& k, qreal u, const MenuStyle::Theme& t)
{
    QPainterPath path;
    path.addRoundedRect(r, 6 * u, 6 * u);
    p.fillPath(path, QColor(0, 0, 0, 90));
    Font(p, 12 * u);
    p.setPen(t.textDim);
    p.drawText(r, Qt::AlignCenter, k);
}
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
    healPage.clear();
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
    // the nurse's line (story text, a/0/0/3): its last page, as plain text
    if (const u8* narc = ps.romFile("a/0/0/3", n))
    {
        const std::vector<std::vector<u16>> lines = GameData::TextFile(narc, n, HealTextFile);
        if (HealTextLine < int(lines.size()))
        {
            // pages split at F000 BE01 (a form feed here); codes dropped; a new line is a space
            const QString text = GameData::Plain(lines[HealTextLine], ' ', [](u16 code, const u16*, int) {
                return code == 0xBE01 ? QString('\f') : QString();
            });
            for (const QString& pg : text.split('\f')) if (!Simple(pg).isEmpty()) healPage = Simple(pg);
        }
    }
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
    int party = 0;
    if (gd)
    {
        const u32 pp = Rd32(nds, gd + GameDataParty);
        if (InRam(pp) && Rd32(nds, pp) == 6) party = int(std::min<u32>(6, Rd32(nds, pp + 4)));
    }

    std::lock_guard<std::mutex> g(lock);
    dropStaleNote(now);   // (also where nothing paints the popups: a long bag or shop)
    rosa = sx ? std::atoi(sx) == 1 : r;
    this->playerState = playerState;
    if (in.shop || in.bag) shopCool = 0;
    else if (shopCool < 1000) shopCool++;
    const bool anyMessage = !in.messages.isEmpty();
    std::vector<bool> hides(in.messages.size(), false);

    // an item got: a count that rose (the biggest rise; a TM / key item rises by one)
    if (haveNow && enabled)
    {
        if (!fresh && shopCool > 60)
        {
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

    if (card.on)
    {
        card.age++;
        if (anyMessage)
        {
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

    // the nurse's last line: the party healed
    // (and the dev room's nurse, src/events/dev_room.py: "Your Pokémon are fully healed!")
    bool healLine = false;
    {
        // Bianca's lesson question (src/events/bianca_lesson.py ASK_WORDS)
        bool ask = false;
        for (const QString& m : in.messages) ask |= Simple(m).contains(AskWords);
        // (the lock is already held: frame() took it above)
        if (ask && !askWasUp) asksShown++;
        askWasUp = ask;
        askBianca = ask && enabled;
    }
    for (const QString& m : in.messages)
    {
        const QString s = Simple(m);
        if ((!healPage.isEmpty() && s.size() >= 8 && healPage.startsWith(s.left(std::max<int>(8, s.size() - 1))))
            || s.contains("are fully healed", Qt::CaseInsensitive))
        { healLine = true; break; }
    }
    if (healLine && enabled)
    {
        if (!heal.on)
        {
            heal = Heal();
            heal.on = true;
            heal.startMs = now;
            healsShown++;
        }
        heal.party = party;
        heal.quiet = 0;
    }
    else if (heal.on && ++heal.quiet > 8)
    {
        heal.on = false;
        heal.endMs = now;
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
    static const char* const names[TimeParts] = {"rays", "card", "card text", "heal", "yes/no", "list"};
    if (timing && paintN[part] % 60 == 0)
        fprintf(stderr, "popup paint %s: avg %.2f ms max %.2f ms (%d paints)\n", names[part], paintSum[part] / paintN[part], paintMax[part], paintN[part]);
}

bool FieldPopups::showsCards() const
{
    std::lock_guard<std::mutex> g(lock);
    const qint64 now = clock.nowMs();
    auto live = [&](bool on, qint64 start, qint64 end) { return on || (end && now - end < FadeOutMs && end > start); };
    return live(card.on && card.messageSeen, card.startMs, card.endMs) || live(heal.on, heal.startMs, heal.endMs)
           || (heal.on && now - heal.startMs < 1200) || noteUp(now);
}

bool FieldPopups::noteUp(qint64 now) const
{
    if (!note.on || !enabled) return false;
    return note.startMs ? now - note.startMs < NoteMs + FadeOutMs : now - note.cameMs < NotePendingMs;
}

void FieldPopups::boxNote(const QString& title, const QString& line)
{
    if (!enabled) return;
    std::lock_guard<std::mutex> g(lock);
    const qint64 now = clock.nowMs();
    dropStaleNote(now);
    if (note.on && !note.startMs) noteDropped("another came before it was drawn");
    note = Note{title, line, true, now, 0};
    notesShown++;
}

void FieldPopups::dropStaleNote(qint64 now)
{
    if (!note.on || noteUp(now)) return;
    if (!note.startMs) noteDropped(enabled ? "not drawn in time" : "the popups were turned off");
    note.on = false;
}

void FieldPopups::noteDropped(const char* why)
{
    notesDropped++;
    // (analyze.py --latest and the tests read it: a warning the player never saw)
    fprintf(stderr, "Duotone: pocket note dropped (%s): %s\n", why, note.line.toUtf8().constData());
}

namespace { thread_local bool PartialPaint = false; }
void FieldPopups::SetPartialPaint(bool on) { PartialPaint = on; }

// which card and note are up (0 = none): their start times
qint64 FieldPopups::cardsKey(qint64 now) const
{
    const bool cardUp = card.item && (card.on ? card.messageSeen : (card.endMs > card.startMs && now - card.endMs < FadeOutMs));
    const bool healUp = heal.on || (heal.endMs && now - heal.endMs < FadeOutMs);
    return (cardUp ? card.startMs : 0) * 3 + (healUp ? heal.startMs : 0) + (noteUp(now) ? note.startMs * 7 + 1 : 0);
}

bool FieldPopups::animating() const
{
    std::lock_guard<std::mutex> g(lock);
    const qint64 now = clock.nowMs();
    const bool cardShown = card.on && card.messageSeen;
    const bool cardFading = !card.on && card.endMs > card.startMs && now - card.endMs < FadeOutMs;
    // (the heal note stands still once its balls are lit (~1.1 s) until its line closes)
    const bool healMoving = (heal.on && now - heal.startMs < 1300) || (!heal.on && heal.endMs && now - heal.endMs < FadeOutMs);
    // (the Pocket Dimension's note: its first paint, its fade in, its fade out)
    const qint64 noteAge = note.startMs ? now - note.startMs : 0;
    const bool noteMoving = noteUp(now) && (!note.startMs || noteAge < FadeInMs || noteAge >= NoteMs);
    const bool visible = cardShown || cardFading || heal.on || healMoving || noteUp(now);
    return cardShown || cardFading || healMoving || noteMoving || (paintedVisible && !visible);
}

QRect FieldPopups::animRect(int w, int h) const
{
    std::lock_guard<std::mutex> g(lock);
    // only for the card / note painted last (a new one, or one gone: painted whole)
    return paintedDev == QSize(w, h) && paintedVisible && cardsKey(clock.nowMs()) == paintedKey ? paintedRect : QRect();
}

std::vector<QRectF> FieldPopups::paintMenu(QPainter& p, const QRectF& area, QSizeF full, const MenuView& m,
                                           const std::vector<QRectF>& msgs)
{
    std::vector<QRectF> rects;
    QElapsedTimer tm;
    tm.start();
    bool isRosa;
    { std::lock_guard<std::mutex> g(lock); isRosa = rosa; }
    const MenuStyle::Theme t = MenuStyle::ForPlayer(isRosa);
    const bool phone = Phone();
    const qreal u = Unit(full, phone);
    qreal bandTop, bandBottom;
    bool msgTop, msgBottom;
    FreeBand(area, msgs, bandTop, bandBottom, msgTop, msgBottom);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing, PanelStyle::GameFontFamily().isEmpty());

    bool ask;
    QImage bianca;
    { std::lock_guard<std::mutex> g(lock); ask = askBianca; bianca = biancaPic; }
    if (IsYesNo(m.items) && ask)
    {
        rects = paintAsk(p, area, full, m, msgs, bianca, isRosa);
        p.restore();
        std::lock_guard<std::mutex> g(lock);
        lastRects = rects;
        lastCursor = m.cursor - m.top;
        lastPaintMs = RealMs();
        rectsFresh = true;
        lastKind = "bianca_ask";
        return rects;
    }
    if (IsYesNo(m.items))
    {
        yesNoSideways = phone;
        QRectF yes, no;
        if (phone)
        {
            // side by side in the middle of the free band, clear of the controls (the safe area)
            const qreal w = std::min(220 * u, (area.width() - 48 * u) / 2), h = 72 * u, gap = 32 * u;
            const qreal y = std::clamp((bandTop + bandBottom - h) / 2, bandTop + 12 * u, std::max(bandTop + 12 * u, bandBottom - h - 12 * u));
            const qreal x = area.center().x() - w - gap / 2;
            yes = QRectF(x, y, w, h);
            no = QRectF(x + w + gap, y, w, h);
        }
        else
        {
            // stacked on the right, above a box at the bottom / towards the bottom under one at the top
            const qreal w = 240 * u, h = 64 * u, gap = 16 * u;
            qreal bottom = msgBottom ? bandBottom - 24 * u : area.bottom() - 100 * u;
            if (bottom - (2 * h + gap) < bandTop + 24 * u) bottom = std::min(area.bottom() - 12 * u, bandTop + 24 * u + 2 * h + gap);
            const qreal x = area.right() - 20 * u - w;
            no = QRectF(x, bottom - h, w, h);
            yes = QRectF(x, no.top() - gap - h, w, h);
        }
        const QRectF btn[2] = {yes, no};
        for (int i = 0; i < 2; i++)
        {
            const QRectF& r = btn[i];
            const bool focus = m.cursor == m.top + i;
            const qreal rad = 14 * u;
            Shadow(p, r, rad, u);
            QPainterPath edge;
            edge.addRoundedRect(r.adjusted(-3 * u, -3 * u, 3 * u, 3 * u), rad + 3 * u, rad + 3 * u);
            p.fillPath(edge, t.edge);
            QPainterPath path;
            path.addRoundedRect(r, rad, rad);
            QLinearGradient fill(r.topLeft(), r.bottomLeft());
            if (focus)
            {
                // the primary button: the player's colour (STYLE.md "GameButton", primary)
                fill.setColorAt(0, t.you);
                fill.setColorAt(1, QColor::fromRgbF(t.you.redF() * 0.6, t.you.greenF() * 0.6, t.you.blueF() * 0.6));
            }
            else { fill.setColorAt(0, t.surfaceHigh); fill.setColorAt(0.55, t.surfaceRaised); fill.setColorAt(1, t.surfaceBand); }
            p.fillPath(path, fill);
            {
                // a faint light along the top
                p.save();
                p.setClipPath(path);
                p.fillRect(QRectF(r.left(), r.top(), r.width(), r.height() * 0.22), QColor(255, 255, 255, 14));
                p.restore();
            }
            if (focus) MenuStyle::DrawSelection(p, path, std::max<qreal>(1.5, 3 * u), t, true);
            else
            {
                p.setPen(QPen(t.frame, std::max<qreal>(1, 3 * u)));
                p.setBrush(Qt::NoBrush);
                p.drawPath(path);
            }
            const QString label = Label(m.items[i]);
            Font(p, 20 * u);
            QFontMetricsF fm(p.font());
            const qreal tw = fm.horizontalAdvance(label);
            const qreal chipW = phone ? 0 : 26 * u, chipGap = phone ? 0 : 10 * u;
            const qreal x0 = r.center().x() - (tw + chipW + chipGap) / 2;
            if (!phone) KeyChip(p, QRectF(x0, r.center().y() - 11 * u, chipW, 22 * u), i == 0 ? "A" : "B", u, t);
            Font(p, 20 * u);
            PanelStyle::OutlinedText(p, QRect(int(x0 + chipW + chipGap), int(r.top()), int(tw + 4 * u), int(r.height())),
                                     Qt::AlignVCenter | Qt::AlignLeft, label, focus ? t.onAccent : t.text, QColor(24, 26, 36));
            rects.push_back(r);
        }
    }
    else
    {
        yesNoSideways = false;
        const int n = m.items.size();
        const int rows = std::clamp(m.rows, 1, std::max(1, n - m.top));
        const qreal head = 46 * u, foot = 34 * u, pad = 14 * u;
        qreal pitch = 60 * u, rowH = 52 * u;
        qreal w = phone ? std::min(360 * u, area.width() - 24 * u) : 300 * u;
        // the longest row decides a wider card
        Font(p, 18 * u);
        {
            QFontMetricsF fm(p.font());
            qreal longest = 0;
            for (const QString& s : m.items) longest = std::max(longest, fm.horizontalAdvance(Label(s)));
            w = std::clamp(longest + 2 * pad + 96 * u, w, std::max(w, area.width() * 0.6));
        }
        qreal top = msgTop ? bandTop + 20 * u : area.top() + 20 * u;
        qreal bottom = msgBottom ? bandBottom - 20 * u : area.bottom() - 20 * u;
        qreal h = head + rows * pitch + foot;
        if (h > bottom - top)
        {
            // fit: shorter rows (never under 44 units: a finger)
            pitch = std::max(46 * u, (bottom - top - head - foot) / rows);
            rowH = pitch - 6 * u;
            h = head + rows * pitch + foot;
        }
        const qreal x = phone ? area.center().x() - w / 2 : area.right() - 20 * u - w;
        if (phone) top = std::max(top, (top + bottom - h) / 2);
        const QRectF card(x, top, w, h);
        MenuStyle::Canvas c;
        c.k = u;
        c.area = area;
        c.phone = phone;
        MenuStyle::Panel(p, c, card, t);
        Font(p, 12 * u);
        p.setPen(t.textDim);
        p.drawText(QRectF(card.left() + 20 * u, card.top() + 14 * u, w - 40 * u, 24 * u), Qt::AlignLeft | Qt::AlignVCenter, "CHOOSE ONE");
        if (m.top > 0)
            p.drawText(QRectF(card.left() + 20 * u, card.top() + 14 * u, w - 40 * u, 24 * u), Qt::AlignRight | Qt::AlignVCenter,
                       QString::fromUtf8("▲ %1 MORE").arg(m.top));
        for (int i = 0; i < rows; i++)
        {
            const int idx = m.top + i;
            const QRectF r(card.left() + pad, card.top() + head + i * pitch, w - 2 * pad, rowH);
            const bool focus = idx == m.cursor;
            MenuStyle::Tile(p, c, r, 12 * u, t, true, focus);
            Font(p, 18 * u);
            p.setPen(t.text);
            p.drawText(r.adjusted(16 * u, 0, -64 * u, 0), Qt::AlignLeft | Qt::AlignVCenter, Label(m.items[idx]));
            Font(p, 12 * u);
            p.setPen(focus ? t.text : t.textDim);
            p.drawText(r.adjusted(0, 0, -16 * u, 0), Qt::AlignRight | Qt::AlignVCenter, QString("%1 / %2").arg(idx + 1).arg(n));
            rects.push_back(r);
        }
        const int below = n - (m.top + rows);
        if (below > 0)
        {
            Font(p, 12 * u);
            p.setPen(t.textDim);
            p.drawText(QRectF(card.left(), card.bottom() - foot, w, foot - 6 * u), Qt::AlignCenter, QString::fromUtf8("▼ %1 MORE").arg(below));
        }
    }
    p.restore();
    notePaint(IsYesNo(m.items) ? 4 : 5, tm.nsecsElapsed() / 1e6);
    std::lock_guard<std::mutex> g(lock);
    lastRects = rects;
    lastCursor = m.cursor - m.top;
    lastPaintMs = RealMs();
    rectsFresh = true;
    lastKind = IsYesNo(m.items) ? "yesno" : "list";
    return rects;
}

QRectF FieldPopups::paintCards(QPainter& p, const QRectF& area, QSizeF full, const std::vector<QRectF>& msgs,
                               const std::function<QImage(int)>& icon, const std::function<QString(int)>& name)
{
    QRectF cardRect;
    Card cd;
    Heal hl;
    Note nt;
    bool isRosa;
    const qint64 now = clock.nowMs();
    {
        std::lock_guard<std::mutex> g(lock);
        cd = card;
        hl = heal;
        // the note's time starts at its first whole paint over the map (it waits meanwhile; one
        // that waited too long, or is over, is dropped first)
        dropStaleNote(now);
        if (note.on && !note.startMs && !PartialPaint) note.startMs = now;
        nt = note;
        isRosa = rosa;
    }
    const bool phone = Phone();
    const qreal u = Unit(full, phone);
    const MenuStyle::Theme t = MenuStyle::ForPlayer(isRosa);
    MenuStyle::Canvas c;
    c.k = u;
    c.area = area;
    c.phone = phone;
    qreal bandTop, bandBottom;
    bool msgTop, msgBottom;
    FreeBand(area, msgs, bandTop, bandBottom, msgTop, msgBottom);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing, PanelStyle::GameFontFamily().isEmpty());
    QRectF drawn;   // what this paint covers (logical): animRect()

    // ---- the item card: shown once its message is up, out when the message closes
    const bool cardUp = cd.item && (cd.on ? cd.messageSeen : (cd.endMs > cd.startMs && now - cd.endMs < FadeOutMs));
    if (cardUp)
    {
        const qreal a = FadeAlpha(now, cd.startMs, cd.on ? 0 : cd.endMs);
        const qreal w = std::min((phone ? 520 : 460) * u, area.width() - 24 * u), h = (phone ? 140 : 132) * u;
        qreal y = msgTop ? bandTop + 40 * u : area.top() + 140 * u;
        if (msgBottom && y + h > bandBottom - 24 * u) y = std::max(area.top() + 12 * u, bandBottom - 24 * u - h);
        const QRectF r(area.center().x() - w / 2, y, w, h);
        cardRect = r;
        p.save();
        p.setOpacity(a);
        QElapsedTimer tm;
        tm.start();
        // the glow's rays, turning slowly. They fade out at 0.62 of the old 280-unit radius, so
        // they're drawn only that far (the same picture). Filling the 20 wedges with the radial
        // gradient took ~64 ms a paint in a 3456 x 2234 window (card fqe2x193), so they're drawn
        // once into a half-resolution picture (soft and faint: no visible loss) that is turned
        // and drawn scaled each frame. IRON_NO_RAYS_CACHE=1 = the wedges filled every paint.
        {
            const QPointF ctr(r.center().x(), r.center().y() + 66 * u);
            const qreal R = 280 * u * 0.62;
            drawn |= QRectF(ctr.x() - R, ctr.y() - R, 2 * R, 2 * R);
            const qreal turn = std::fmod((now - cd.startMs) / 1000.0 * 8.0, 18.0);
            auto wedges = [](QPainter& q, QPointF c, qreal rad, qreal deg) {
                QRadialGradient rg(c, rad);
                rg.setColorAt(0, QColor(255, 198, 110, 46));
                rg.setColorAt(0.35 / 0.62, QColor(255, 198, 110, 30));
                rg.setColorAt(1, QColor(255, 198, 110, 0));
                QPainterPath rays;
                for (int k = 0; k < 20; k++)
                {
                    const qreal a0 = (k * 18 + deg) * M_PI / 180, a1 = a0 + 6 * M_PI / 180;
                    rays.moveTo(c);
                    rays.lineTo(c + QPointF(std::cos(a0), std::sin(a0)) * rad);
                    rays.lineTo(c + QPointF(std::cos(a1), std::sin(a1)) * rad);
                    rays.closeSubpath();
                }
                q.fillPath(rays, rg);
            };
            static const bool noCache = getenv("IRON_NO_RAYS_CACHE") != nullptr;
            if (noCache) wedges(p, ctr, R, turn);
            else
            {
                const qreal dv = PanelStyle::DeviceScale(p);
                const qreal down = 2;                      // the picture's pixel = 2 device pixels
                const qreal k = dv / down;                 // picture pixels per painter unit
                QImage pic;
                {
                    std::lock_guard<std::mutex> g(raysLock);
                    if (raysPic.isNull() || std::abs(raysKey - R * k) > 0.01)
                    {
                        const int side = int(std::ceil(2 * R * k)) + 2;
                        QImage img(side, side, QImage::Format_ARGB32_Premultiplied);
                        img.fill(Qt::transparent);
                        QPainter q(&img);
                        q.setRenderHint(QPainter::Antialiasing);
                        wedges(q, QPointF(side / 2.0, side / 2.0), R * k, 0);
                        q.end();
                        raysPic = img;
                        raysKey = R * k;
                    }
                    pic = raysPic;
                }
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.translate(ctr);
                p.rotate(turn);
                p.scale(1 / k, 1 / k);
                p.drawImage(QPointF(-pic.width() / 2.0, -pic.height() / 2.0), pic);
                p.restore();
            }
        }
        notePaint(0, tm.nsecsElapsed() / 1e6);
        tm.start();
        drawn |= r.adjusted(-40 * u, -30 * u, 40 * u, 50 * u);   // (+ the panel's shadow)
        MenuStyle::Panel(p, c, r, t);
        // the item's picture in a soft amber ring
        const QRectF ring(r.left() + 22 * u, r.center().y() - 42 * u, 84 * u, 84 * u);
        QRadialGradient glow(ring.center(), ring.width() / 2);
        glow.setColorAt(0, QColor(255, 198, 110, 90));
        glow.setColorAt(1, QColor(255, 198, 110, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(ring);
        p.setBrush(Qt::NoBrush);
        const QImage& img = icon(cd.item);
        if (!img.isNull())
        {
            // as big as fits the ring by its drawing (an item sits small in its 32 x 32), whole pixels
            const QRect vis = MenuIcons::Visible(img);
            const qreal dv = PanelStyle::DeviceScale(p);
            const int sc = std::max(1, int(std::floor(52 * u * dv / std::max(1, std::max(vis.width(), vis.height())))));
            MenuIcons::DrawCentred(p, ring.center(), sc, img);
        }
        notePaint(1, tm.nsecsElapsed() / 1e6);
        tm.start();
        const qreal tx = r.left() + 124 * u, tw = r.right() - 20 * u - tx;
        Font(p, 12 * u);
        p.setPen(PanelStyle::Duo::Amber);
        p.drawText(QRectF(tx, r.top() + 22 * u, tw, 20 * u), Qt::AlignLeft | Qt::AlignVCenter,
                   cd.kind == 0 ? "YOU FOUND" : cd.kind == 1 ? "YOU RECEIVED" : "YOU GOT");
        Font(p, 26 * u);
        const QString nm = name(cd.item);
        QFontMetricsF fm(p.font());
        const qreal nw = std::min(tw, fm.horizontalAdvance(nm));
        p.setPen(PanelStyle::Duo::Pastel);
        p.drawText(QRectF(tx, r.top() + 42 * u, nw + 2, 34 * u), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(nm, Qt::ElideRight, tw));
        Font(p, 20 * u);
        p.setPen(t.textDim);
        p.drawText(QRectF(tx + nw + 8 * u, r.top() + 46 * u, 80 * u, 30 * u), Qt::AlignLeft | Qt::AlignVCenter,
                   QString::fromUtf8("×%1").arg(cd.count));
        // the pocket chip, and how many there are now
        qreal cx = tx;
        if (cd.pocket >= 0)
        {
            Font(p, 12 * u);
            QFontMetricsF cm(p.font());
            const QString pk = QString(PocketNames[cd.pocket]).toUpper();
            const QRectF chip(tx, r.top() + 88 * u, cm.horizontalAdvance(pk) + 20 * u, 22 * u);
            QPainterPath cp;
            cp.addRoundedRect(chip, 8 * u, 8 * u);
            QColor bg = PanelStyle::Duo::Amber;
            bg.setAlpha(46);
            p.fillPath(cp, t.surfaceBand);
            p.fillPath(cp, bg);
            p.setPen(PanelStyle::Duo::Amber);
            p.drawText(chip, Qt::AlignCenter, pk);
            cx = chip.right() + 10 * u;
        }
        if (cd.total > cd.count)
        {
            Font(p, 12 * u);
            p.setPen(t.textDim);
            p.drawText(QRectF(cx, r.top() + 88 * u, 120 * u, 22 * u), Qt::AlignLeft | Qt::AlignVCenter,
                       QString::fromUtf8("now ×%1").arg(cd.total));
        }
        if (cd.on && cd.standsIn && cd.waiting)
        {
            // it stands in for the game's message, which waits for A: say so (the game's red
            // arrow's job): "A  OK" on a desk, "TAP" on a phone
            Font(p, 12 * u);
            QFontMetricsF km(p.font());
            const QString label = phone ? "TAP" : "OK";
            const qreal lw = km.horizontalAdvance(label);
            const qreal chipW = phone ? 0 : 22 * u, gap = phone ? 0 : 8 * u;
            const qreal x1 = r.right() - 18 * u, y0 = r.bottom() - 32 * u;
            if (!phone) KeyChip(p, QRectF(x1 - lw - gap - chipW, y0, chipW, 20 * u), "A", u, t);
            Font(p, 12 * u);
            p.setPen(t.text);
            p.drawText(QRectF(x1 - lw - 2, y0, lw + 4, 20 * u), Qt::AlignRight | Qt::AlignVCenter, label);
        }
        notePaint(2, tm.nsecsElapsed() / 1e6);
        p.restore();
    }

    // ---- the heal note: the party's balls light up one by one
    const bool healUp = hl.on || (hl.endMs && now - hl.endMs < FadeOutMs);
    if (healUp)
    {
        const qreal a = FadeAlpha(now, hl.startMs, hl.on ? 0 : hl.endMs);
        const qreal w = std::min(360 * u, area.width() - 24 * u), h = 96 * u;
        qreal y = msgTop ? bandTop + 34 * u : area.top() + 150 * u;
        if (msgBottom && y + h > bandBottom - 24 * u) y = std::max(area.top() + 12 * u, bandBottom - 24 * u - h);
        const QRectF r(area.center().x() - w / 2, y, w, h);
        QElapsedTimer tm;
        tm.start();
        drawn |= r.adjusted(-40 * u, -30 * u, 40 * u, 50 * u);
        p.save();
        p.setOpacity(a);
        MenuStyle::Panel(p, c, r, t);
        Font(p, 12 * u);
        p.setPen(PanelStyle::Duo::Green);
        p.drawText(QRectF(r.left() + 22 * u, r.top() + 16 * u, w - 44 * u, 20 * u), Qt::AlignLeft | Qt::AlignVCenter, "PARTY HEALED");
        p.setPen(t.textDim);
        p.drawText(QRectF(r.left(), r.top() + 46 * u, w - 22 * u, 26 * u), Qt::AlignRight | Qt::AlignVCenter,
                   QString::fromUtf8("HP · PP · STATUS"));
        const qint64 since = now - hl.startMs;
        for (int i = 0; i < 6; i++)
        {
            const QRectF b(r.left() + 22 * u + i * 36 * u, r.top() + 46 * u, 26 * u, 26 * u);
            const bool full = i < hl.party;
            const qreal lit = full ? Ease(qreal(since - 120 - i * 110) / 220) : 0;
            QPainterPath ball;
            ball.addEllipse(b);
            if (full && lit > 0)
            {
                // a glow, then the ball: green over pastel (a Poke Ball's halves)
                for (int g = 3; g >= 1; g--)
                {
                    QPainterPath gp;
                    gp.addEllipse(b.adjusted(-g * 2.5 * u, -g * 2.5 * u, g * 2.5 * u, g * 2.5 * u));
                    QColor gc = PanelStyle::Duo::Green;
                    gc.setAlphaF(0.10 * lit);
                    p.fillPath(gp, gc);
                }
                QPainterPath edge;
                edge.addEllipse(b.adjusted(-2 * u, -2 * u, 2 * u, 2 * u));
                p.fillPath(edge, PanelStyle::Duo::Edge);
                p.save();
                p.setClipPath(ball);
                p.fillRect(QRectF(b.left(), b.top(), b.width(), b.height() / 2), PanelStyle::Duo::Green);
                p.fillRect(QRectF(b.left(), b.center().y(), b.width(), b.height() / 2), PanelStyle::Duo::Pastel);
                p.restore();
                if (lit < 1) p.fillPath(ball, QColor(t.surfaceRaised.red(), t.surfaceRaised.green(), t.surfaceRaised.blue(), int(255 * (1 - lit))));
            }
            else
            {
                p.fillPath(ball, t.surfaceRaised);
                p.setPen(QPen(t.frame, std::max<qreal>(1, 2 * u)));
                p.drawPath(ball);
            }
        }
        p.restore();
        notePaint(3, tm.nsecsElapsed() / 1e6);
    }

    // ---- the Pocket Dimension's note: a Pokemon went to the PC instead (PocketWarnings.h)
    const bool noteShown = nt.on && nt.startMs;
    if (noteShown)
    {
        const qreal a = std::min(FadeAlpha(now, nt.startMs, 0), std::clamp<qreal>(1 - qreal(now - nt.startMs - NoteMs) / FadeOutMs, 0, 1));
        const qreal w = std::min((phone ? 560 : 480) * u, area.width() - 24 * u), pad = 20 * u;
        Font(p, 15 * u);
        const qreal lineH = p.fontMetrics().boundingRect(QRectF(0, 0, w - 2 * pad, 1e5).toRect(), Qt::TextWordWrap, nt.line).height();
        const qreal h = pad + 20 * u + 8 * u + lineH + pad;
        const qreal y = msgTop ? bandTop + 16 * u : area.top() + 24 * u;
        const QRectF r(area.center().x() - w / 2, y, w, h);
        drawn |= r.adjusted(-30 * u, -20 * u, 30 * u, 40 * u);
        p.save();
        p.setOpacity(a);
        MenuStyle::Panel(p, c, r, t);
        Font(p, 12 * u);
        p.setPen(PanelStyle::Duo::Amber);
        p.drawText(QRectF(r.left() + pad, r.top() + pad, w - 2 * pad, 20 * u), Qt::AlignLeft | Qt::AlignVCenter, nt.title);
        Font(p, 15 * u);
        p.setPen(t.text);
        p.drawText(QRectF(r.left() + pad, r.top() + pad + 28 * u, w - 2 * pad, lineH + 2), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, nt.line);
        p.restore();
    }
    p.restore();
    {
        std::lock_guard<std::mutex> g(lock);
        if (PartialPaint) return cardRect;   // (a part of the picture: nothing to record)
        const bool vis = !drawn.isEmpty();
        paintedKey = (cardUp ? cd.startMs : 0) * 3 + (healUp ? hl.startMs : 0) + (noteShown ? nt.startMs * 7 + 1 : 0);
        const QSize sz0 = p.device() ? QSize(p.device()->width(), p.device()->height()) : QSize();
        // the last rect stays the one to clear once the cards have gone (one more paint, then
        // animating() stops); a picture of another size with nothing on it (a screenshot) leaves
        // the window's record alone
        if (!vis && sz0 != paintedDev) return cardRect;
        if (vis || paintedVisible)
        {
            QRect dev = vis ? p.worldTransform().mapRect(drawn).toAlignedRect().adjusted(-2, -2, 2, 2) : QRect();
            if (p.device()) dev &= QRect(0, 0, p.device()->width(), p.device()->height());
            const QSize sz = p.device() ? QSize(p.device()->width(), p.device()->height()) : QSize();
            paintedRect = sz == paintedDev ? (vis ? paintedRect.united(dev) : paintedRect) : dev;
            if (vis && !paintedVisible) paintedRect = dev;   // (a new card: its own rect)
            paintedDev = sz;
        }
        paintedVisible = vis;
    }
    return cardRect;
}

// Bianca's question before her lesson (mock-up build/mockups/bianca/png/B-ask-pc.png, the lead's
// pick, 2026-12-03): two tall cards under her speech box, Yes = "Watch Bianca" (her standing
// battle front, whole pixels), No = "I know how" (a Poke Ball). Side by side on a desk and a phone
// (Left / Right walk the game's cursor: yesNoSideways); the picked one in the player's colour with
// the moving selection rim, the other a dark Duo card. The map behind is dimmed a little.
std::vector<QRectF> FieldPopups::paintAsk(QPainter& p, const QRectF& area, QSizeF full, const MenuView& m,
                                          const std::vector<QRectF>& msgs, const QImage& bianca, bool rosa)
{
    std::vector<QRectF> rects;
    const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
    const bool phone = Phone();
    const qreal u = Unit(full, phone);
    yesNoSideways = true;
    qreal bandTop, bandBottom;
    bool msgTop, msgBottom;
    FreeBand(area, msgs, bandTop, bandBottom, msgTop, msgBottom);
    {
        // the map dimmed round the cards (the speech box stays bright: drawn before this, so
        // its rect is left out of the dim)
        QPainterPath dim;
        dim.addRect(area);
        for (const QRectF& r : msgs) { QPainterPath h; h.addRoundedRect(r, 8 * u, 8 * u); dim = dim.subtracted(h); }
        p.fillPath(dim, QColor(10, 12, 18, 110));
    }
    const qreal hint = phone ? 0 : 26 * u;
    const qreal top = (msgTop ? bandTop : area.top()) + 22 * u;
    const qreal bottom = (msgBottom ? bandBottom : area.bottom()) - 18 * u - hint;
    const qreal h = std::clamp(bottom - top, 160 * u, 320 * u);
    const qreal w = std::min(phone ? 280 * u : 250 * u, (area.width() - 80 * u) / 2);
    const qreal gap = phone ? 48 * u : 40 * u;
    const qreal y = top + std::max<qreal>(0, (bottom - top - h) / 2);
    const QRectF card[2] = {QRectF(area.center().x() - gap / 2 - w, y, w, h), QRectF(area.center().x() + gap / 2, y, w, h)};
    static const char* const Title[2] = {"Watch Bianca", "I know how"};
    static const char* const Sub[2] = {"She catches one and shows you how.", "Skip her catch: just the tips."};
    const qreal rad = 20 * u;
    for (int i = 0; i < 2; i++)
    {
        const QRectF& r = card[i];
        const bool focus = m.cursor == m.top + i;
        Shadow(p, r, rad, u);
        QPainterPath edge;
        edge.addRoundedRect(r.adjusted(-3 * u, -3 * u, 3 * u, 3 * u), rad + 3 * u, rad + 3 * u);
        p.fillPath(edge, t.edge);
        QPainterPath path;
        path.addRoundedRect(r, rad, rad);
        QLinearGradient fill(r.topLeft(), r.bottomLeft());
        if (focus)
        {
            const QColor you = t.you;
            fill.setColorAt(0, QColor::fromRgbF(you.redF() * 0.42, you.greenF() * 0.42, you.blueF() * 0.42));
            fill.setColorAt(1, QColor::fromRgbF(you.redF() * 0.22, you.greenF() * 0.22, you.blueF() * 0.24));
        }
        else { fill.setColorAt(0, t.surfaceHigh); fill.setColorAt(0.5, t.surfaceRaised); fill.setColorAt(1, t.surfaceBand); }
        p.fillPath(path, fill);
        p.save();
        p.setClipPath(path);
        p.fillRect(QRectF(r.left(), r.top(), r.width(), r.height() * 0.18), QColor(255, 255, 255, focus ? 18 : 10));
        p.restore();
        if (focus) MenuStyle::DrawSelection(p, path, std::max<qreal>(1.5, 3.5 * u), t, true);
        else
        {
            p.setPen(QPen(t.frame, std::max<qreal>(1, 3 * u)));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        // the picture: the upper part of the card
        const qreal textH = 74 * u;
        const QRectF pic(r.left() + 16 * u, r.top() + 18 * u, r.width() - 32 * u, r.height() - textH - 26 * u);
        p.setOpacity(focus ? 1.0 : 0.72);
        if (i == 0 && !bianca.isNull())
        {
            // whole pixels, as large as fits (the DS sprite is ~80 px tall)
            const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1;
            const qreal fit = std::min(pic.width() * dpr / bianca.width(), pic.height() * dpr / bianca.height());
            const qreal sc = (fit >= 1 ? std::floor(fit) : fit) / dpr;
            const QSizeF sz(bianca.width() * sc, bianca.height() * sc);
            const QRectF dst(std::round((pic.center().x() - sz.width() / 2) * dpr) / dpr, std::round((pic.bottom() - sz.height()) * dpr) / dpr,
                             sz.width(), sz.height());
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform, fit < 1);
            p.drawImage(dst, bianca);
            p.restore();
        }
        else if (i == 1)
        {
            // a Poke Ball: red top, white bottom, the black band and button
            const qreal d = std::min(pic.width(), pic.height()) * 0.62;
            const QRectF b(pic.center().x() - d / 2, pic.center().y() - d / 2, d, d);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(20, 20, 26));
            p.drawEllipse(b.adjusted(-d * 0.05, -d * 0.05, d * 0.05, d * 0.05));
            QPainterPath topHalf;
            topHalf.moveTo(b.center());
            topHalf.arcTo(b, 0, 180);
            topHalf.closeSubpath();
            p.setBrush(QColor(226, 66, 62));
            p.drawPath(topHalf);
            QPainterPath botHalf;
            botHalf.moveTo(b.center());
            botHalf.arcTo(b, 180, 180);
            botHalf.closeSubpath();
            p.setBrush(QColor(246, 246, 248));
            p.drawPath(botHalf);
            p.setBrush(QColor(20, 20, 26));
            p.drawRect(QRectF(b.left(), b.center().y() - d * 0.05, b.width(), d * 0.1));
            const qreal br = d * 0.17;
            p.drawEllipse(b.center(), br, br);
            p.setBrush(QColor(246, 246, 248));
            p.drawEllipse(b.center(), br * 0.58, br * 0.58);
            p.setBrush(QColor(255, 255, 255, 70));   // a shine on the red
            p.drawEllipse(QRectF(b.left() + d * 0.2, b.top() + d * 0.12, d * 0.22, d * 0.12));
        }
        p.setOpacity(1);
        const QRectF tr(r.left() + 10 * u, r.bottom() - textH - 6 * u, r.width() - 20 * u, 30 * u);
        Font(p, 22 * u);
        PanelStyle::OutlinedText(p, tr.toRect(), Qt::AlignCenter, Title[i], focus ? t.onAccent : t.text, QColor(24, 26, 36));
        Font(p, 13 * u);
        p.setPen(focus ? t.text : t.textDim);
        p.drawText(QRectF(r.left() + 12 * u, tr.bottom() + 2 * u, r.width() - 24 * u, 36 * u), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, Sub[i]);
        rects.push_back(r);
    }
    if (!phone)
    {
        Font(p, 12 * u);
        p.setPen(t.textDim);
        p.drawText(QRectF(area.left(), card[0].bottom() + 8 * u, area.width(), 20 * u), Qt::AlignCenter,
                   QString::fromUtf8("◀ ▶ choose · A pick"));
    }
    return rects;
}

QJsonObject FieldPopups::state() const
{
    std::lock_guard<std::mutex> g(lock);
    QJsonObject o;
    o["on"] = enabled.load();
    o["menu"] = lastKind;
    o["sideways"] = yesNoSideways.load();
    QJsonArray rs;
    for (const QRectF& r : lastRects) rs.append(QJsonArray{r.x(), r.y(), r.width(), r.height()});
    o["rects"] = rs;
    o["cursor"] = lastCursor;
    o["menu_ms"] = lastPaintMs ? qint64(RealMs() - lastPaintMs) : qint64(-1);   // since the last popup menu was drawn
    const bool noteOn = noteUp(clock.nowMs());
    o["pocket_note"] = QJsonObject{{"on", noteOn}, {"shown", noteOn && note.startMs != 0}, {"title", note.title},
                                   {"line", note.line}, {"count_shown", notesShown}, {"dropped", notesDropped}};
    o["card"] = QJsonObject{{"on", card.on}, {"shown", card.on && card.messageSeen}, {"item", card.item}, {"count", card.count},
                            {"total", card.total}, {"pocket", card.pocket}, {"kind", card.kind}, {"count_shown", cardsShown},
                            {"stands_in", card.on && card.standsIn}, {"waiting", card.waiting}};
    o["heal"] = QJsonObject{{"on", heal.on}, {"party", heal.party}, {"count_shown", healsShown}, {"line", healPage}};
    o["ask"] = QJsonObject{{"up", askBianca}, {"count_shown", asksShown}, {"bianca_sprite", !biancaPic.isNull()}};   // Bianca's lesson question
    o["rosa"] = rosa;
    o["player_state"] = qint64(playerState);
    {
        // paint time per part: sums (ms) + counts (a test divides two readings' differences)
        static const char* const names[TimeParts] = {"rays", "card", "card_text", "heal", "yesno", "list"};
        QJsonObject pm, pn, px;
        for (int i = 0; i < TimeParts; i++) { pm[names[i]] = paintSum[i]; pn[names[i]] = paintN[i]; px[names[i]] = paintMax[i]; }
        o["paint_ms"] = QJsonObject{{"sum", pm}, {"n", pn}, {"max", px}};
    }
    return o;
}
