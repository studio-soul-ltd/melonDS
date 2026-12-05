/*
    Duotone: what Black 2's own summary has and our card lacked (GPL-3.0, same as melonDS).
    Included at the end of AffixScreens.cpp (it shares that file's drawing helpers and RAM
    readers); the members are declared in AffixScreens.h ("SummaryExtras.inl").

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

namespace
{
const u32 KeyA = 1u << 0, KeyB = 1u << 1, KeyRight = 1u << 4, KeyLeft = 1u << 5, KeyUp = 1u << 6, KeyDown = 1u << 7;
// system text files (a/0/0/2) the summary's words come from: 380 the Trainer Memo (natures,
// memo lines, characteristics from line 54: 5 per stat), the met places: 109 (0+), 112 (30000+:
// link trades, other regions), 110 (40000+: events' places), 111 (60000+: people)
const int MemoFile = 380, CharacteristicLine = 54;
const int PlaceFiles[4] = {109, 112, 110, 111}, PlaceBase[4] = {0, 30000, 40000, 60000};
const char* MarkShapes[6] = {"●", "▲", "■", "♥", "★", "◆"};
const char* MarkNames[6] = {"circle", "triangle", "square", "heart", "star", "diamond"};
const char* Months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// One system text file's lines from the ROM (tools/data/text.py: each line XORed with a key that
// starts at 0x7C89 + 0x2983 * line and turns left 3 bits per unit; 0xFFFF ends a line)
std::vector<QString> SystemText(const PokeSprite& ps, int file)
{
    std::vector<QString> out;
    u32 n = 0;
    const u8* narc = ps.romFile("a/0/0/2", n);
    if (!narc) return out;
    const std::vector<u8> t = PokeSprite::NarcMember(narc, n, file);
    if (t.size() < 16) return out;
    auto u16at = [&](size_t o) { return o + 1 < t.size() ? u16(t[o] | t[o + 1] << 8) : u16(0); };
    auto u32at = [&](size_t o) { return u32(u16at(o)) | u32(u16at(o + 2)) << 16; };
    const int lines = u16at(2);
    const size_t base = u32at(12);
    for (int i = 0; i < lines; i++)
    {
        const size_t off = base + u32at(base + 4 + 8 * i);
        const int units = u16at(base + 4 + 8 * i + 4);
        u16 key = u16(0x7C89 + i * 0x2983);
        QString s;
        for (int k = 0; k < units && off + 2 * k + 1 < t.size(); k++)
        {
            const u16 ch = u16at(off + 2 * k) ^ key;
            key = u16(key << 3 | key >> 13);
            if (ch == 0xFFFF) break;
            s += NameChar(ch);
        }
        out.push_back(s.trimmed());
    }
    return out;
}

// the M line's target kinds in words (the battle panel's allowTargets kinds)
QString TargetWords(const QString& t)
{
    if (t == "self") return "the user";
    if (t == "adjacent") return "one next to it";
    if (t == "adjacent_foe") return "one foe";
    if (t == "all_adjacent_foes") return "both foes";
    if (t == "all_adjacent") return "all next to it";
    if (t == "ally") return "its ally";
    if (t == "self_or_ally") return "itself or its ally";
    if (t == "random_foe") return "a random foe";
    if (t == "foe_side") return "the foes' side";
    if (t == "user_side") return "its own side";
    if (t == "user_party") return "its party";
    if (t == "field" || t == "everyone") return "the whole field";
    if (t == "counter") return "the last attacker";
    return t;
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
    auto pl = places.find(id);   // (no ROM yet: battle_data.tsv's Q lines, 1-153)
    return pl != places.end() ? pl->second : QString("a faraway place");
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
        else { writeFails++; note = "Couldn't change it here."; noteAt = clock.elapsed(); }
    }
    edits.clear();
}

bool AffixScreens::rewrite(NDS* nds, const Edit& e)
{
    const u32 at = summary.record;
    if (!InRAM(at) || !extrasOn()) return false;
    u8 old[BoxRecord];
    for (u32 i = 0; i < BoxRecord; i++) old[i] = Rd8(nds, at + i);
    if (Get32(old) != e.pid) return false;   // (the game moved on to another Pokemon)
    // decrypt: blocks in A, B, C, D order
    const u16 chk = Get16(old + 6);
    u16 w[64];
    memcpy(w, old + 8, 128);
    Crypt(w, 64, chk);
    u16 sum = 0;
    for (u16 v : w) sum += v;
    if (sum != chk || chk == 0) return false;
    const char* o = Orders[((e.pid & 0x3E000) >> 13) % 24];
    u8 abcd[128];
    for (int j = 0; j < 4; j++) memcpy(abcd + 32 * (o[j] - 'A'), (u8*)w + 32 * j, 32);
    u8 *A = abcd, *B = abcd + 32;
    QString what;
    if (e.kind == 1)   // the game's swap: move, PP and PP Ups trade places (block B +0, +8, +0xC)
    {
        u16 ma, mb;
        memcpy(&ma, B + 2 * e.a, 2);
        memcpy(&mb, B + 2 * e.b, 2);
        if (!ma || !mb) return false;
        memcpy(B + 2 * e.a, &mb, 2);
        memcpy(B + 2 * e.b, &ma, 2);
        std::swap(B[8 + e.a], B[8 + e.b]);
        std::swap(B[0xC + e.a], B[0xC + e.b]);
        auto n = [&](int mv) { auto it = moveNames.find(mv); return it != moveNames.end() ? it->second : QString("?"); };
        what = QString("Swapped %1 and %2.").arg(n(ma)).arg(n(mb));
    }
    else if (e.kind == 2)   // markings: A +0x0E bit k
    {
        A[0x0E] ^= u8(1 << e.a);
        what = QString("%1 %2.").arg(A[0x0E] & (1 << e.a) ? "Marked" : "Unmarked").arg(MarkNames[e.a]);
    }
    else return false;
    // encrypt again: shuffle, the new checksum, XOR
    u8 neu[BoxRecord];
    memcpy(neu, old, 8);
    for (int j = 0; j < 4; j++) memcpy((u8*)w + 32 * j, abcd + 32 * (o[j] - 'A'), 32);
    sum = 0;
    for (u16 v : w) sum += v;
    memcpy(neu + 6, &sum, 2);
    Crypt(w, 64, sum);
    memcpy(neu + 8, w, 128);
    // every copy of this record in main RAM, found by its exact old bytes
    u8* ram = nds->MainRAM;
    const u32 size = std::min<u32>(nds->MainRAMMask + 1, 0x400000);
    int n = 0;
    for (u32 off = 0; off + BoxRecord <= size; off += 4)
        if (memcmp(ram + off, old, 8) == 0 && memcmp(ram + off, old, BoxRecord) == 0) { memcpy(ram + off, neu, BoxRecord); n++; }
    if (!n) return false;
    note = what;
    noteAt = clock.elapsed();
    ver++;
    return true;
}

// --- input --------------------------------------------------------------------------------------

void AffixScreens::stepTo(int place)
{
    if (summary.mon.boxForm || place < 0 || place >= summary.count || place == summary.pos) return;
    stepTarget = place;
    stepPresses = 0;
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
    // the strip: one Up / Down at a time until the game shows the place asked for (the game
    // walks its own list: Eggs, a box's empty places)
    if (stepTarget >= 0 && !pendFrames)
    {
        if (summary.pos == stepTarget || ++stepPresses > 12 || summary.mon.boxForm) stepTarget = -1;
        else { pendKey = summary.pos < stepTarget ? KeyDown : KeyUp; pendFrames = 6; }
    }
    if (!extrasOn()) { moveMode = markMode = false; grab = -1; return; }
    const int cur = tab < 0 ? (summary.mon.rarity ? 3 : 0) : tab;
    if (cur == 2)   // Moves: A = choose (the game's moves page); then the D-pad walks, A picks / swaps
    {
        if (!moveMode)
        {
            if (down & KeyA) { moveMode = true; moveFocus = firstMove(moveFocus, 1); ver++; }
        }
        else
        {
            if (down & KeyUp) { moveFocus = firstMove(moveFocus - 1, -1); ver++; }
            if (down & KeyDown) { moveFocus = firstMove(moveFocus + 1, 1); ver++; }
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
            if (down & KeyA) { markMode = true; ver++; }
        }
        else
        {
            if (down & KeyLeft) { markFocus = (markFocus + 5) % 6; ver++; }
            if (down & KeyRight) { markFocus = (markFocus + 1) % 6; ver++; }
            if (down & KeyA) queueMark(markFocus);
            if (down & KeyB) { markMode = false; swallowB = true; ver++; }
            mask |= KeyUp | KeyDown | KeyLeft | KeyRight;
        }
        mask |= KeyA;
    }
}

bool AffixScreens::pressExtras(int x, int y)
{
    touch = Touch();
    if (!extrasOn()) return false;
    const QPointF pt(x, y);
    for (int k = 0; k < 6; k++)
        if (stripRects[k].contains(pt)) { stepTo(k); ver++; return true; }
    const int cur = tab < 0 ? (summary.mon.rarity ? 3 : 0) : tab;
    if (cur == 0)
        for (int k = 0; k < 6; k++)
            if (markRects[k].contains(pt)) { markFocus = k; queueMark(k); return true; }
    if (cur == 2)
    {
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
                touch.on = true; touch.at = pt; touch.ms = clock.elapsed(); touch.kind = 1; touch.index = i; touch.over = i;
                return true;   // decided when lifted (a tap) or dragged (hold + drag)
            }
        if (detailRect.contains(pt)) return true;
    }
    // the card: a swipe across it steps to the next / previous Pokemon (decided when lifted; a
    // press on the sprite keeps its flip / credits, a swipe that starts there steps instead)
    if (cardRect.contains(pt) && !summary.mon.boxForm && summary.count > 1)
    {
        touch.on = true; touch.at = pt; touch.ms = clock.elapsed(); touch.kind = 2;
        return !spriteRect.contains(pt);
    }
    return false;
}

bool AffixScreens::drag(int x, int y)
{
    if (!touch.on || !summaryShown()) return false;
    const QPointF pt(x, y);
    if (touch.kind == 1)
    {
        const qreal unit = std::max<qreal>(8, moveRects[0].height() * 0.15);
        if (!touch.dragging && (std::abs(pt.y() - touch.at.y()) > unit || clock.elapsed() - touch.ms >= 300))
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
    if (t.kind == 2)
    {
        const qreal dx = x - t.at.x(), dy = y - t.at.y();
        const qreal need = std::max<qreal>(30, cardRect.width() * 0.18);
        if (x >= 0 && std::abs(dx) >= need && std::abs(dx) > 1.5 * std::abs(dy))
        {
            // finger left = the next one (as the phone's choice screens)
            const int n = summary.count;
            stepTo(dx < 0 ? (summary.pos + 1) % n : (summary.pos + n - 1) % n);
            ver++;
            return true;
        }
        return false;   // (a tap: the sprite's own release decides, or nothing)
    }
    return false;
}

// --- painting -----------------------------------------------------------------------------------

// The party strip at the card's foot: ▲▼, an icon per party place (the one shown ringed in the
// player's colour), "n / count". A box Pokemon: its box place instead.
void AffixScreens::paintStrip(QPainter& p, QPointF origin, qreal s, const Mon& m, bool keepRects)
{
    (void)m;
    Canvas c;
    c.o = origin;
    c.s = s;
    if (keepRects)
    {
        for (QRectF& r : moveRects) r = QRectF();
        for (QRectF& r : markRects) r = QRectF();
        for (QRectF& r : stripRects) r = QRectF();
        swapButton = detailRect = QRectF();
        cardRect = c.r(32, 22, 330, 532);
    }
    const MenuStyle::Theme th = MenuStyle::ForPlayer(rosa);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (summary.mon.boxForm || summary.count <= 0)
    {
        Text(p, c.r(46, 514, 302, 30), Qt::AlignLeft | Qt::AlignVCenter, QString("In the PC · place %1").arg(summary.pos + 1), 13, s, Duo::Dim);
        p.restore();
        return;
    }
    Text(p, c.r(44, 512, 34, 34), Qt::AlignCenter, QString::fromUtf8("▲▼"), 15, s, Duo::Dim);
    for (int k = 0; k < 6; k++)
    {
        const QRectF r = c.r(80 + k * 40, 512, 34, 34);
        const bool here = k < summary.count;
        const bool shown = k == summary.pos;
        Rounded(p, r, 17 * s, here ? th.surfaceRaised : QColor(0, 0, 0, 0), here ? (shown ? th.you : th.frame) : th.frame, shown ? 3 * s : 1.5 * s);
        if (here)
        {
            if (keepRects) stripRects[k] = r;
            const int sp = k < int(summary.strip.size()) ? summary.strip[k] : 0;
            if (sp > 0)
            {
                const QImage& ic = icon(sp);
                if (!ic.isNull()) Pixels(p, r.adjusted(-3 * s, -6 * s, 3 * s, 0), ic, QRect(0, 0, 32, 32));
            }
            else if (sp < 0) Text(p, r, Qt::AlignCenter, "Egg", 9, s, Duo::Dim);
        }
    }
    Text(p, c.r(290, 512, 58, 34), Qt::AlignRight | Qt::AlignVCenter, QString("%1 / %2").arg(summary.pos + 1).arg(summary.count), 13, s, Duo::Dim);
    p.restore();
}

// Info: two columns (the game's Info and Trainer Memo pages), the memo in one line, markings,
// Pokerus, ribbons
void AffixScreens::paintInfoTab(QPainter& p, QPointF origin, qreal s, qreal px, qreal pw, qreal y, const Mon& m, bool keepRects)
{
    Canvas c;
    c.o = origin;
    c.s = s;
    const MenuStyle::Theme th = MenuStyle::ForPlayer(rosa);
    const qreal colW = (pw - 24) / 2, labW = 108;
    auto cell = [&](int col, int rowN, const QString& label, const QString& value, const QColor& vc = Duo::Text) {
        const qreal x = px + col * (colW + 24), yy = y + rowN * 46;
        Text(p, c.r(x, yy, labW, 30), Qt::AlignLeft | Qt::AlignVCenter, label, 13, s, Duo::Dim);
        Text(p, c.r(x + labW, yy, colW - labW, 30), Qt::AlignLeft | Qt::AlignVCenter, value, 15, s, vc);
        p.save();
        p.setPen(QPen(th.frame, 1 * s));
        p.drawLine(c.r(x, yy + 38, colW, 0).topLeft(), c.r(x, yy + 38, colW, 0).topRight());
        p.restore();
    };
    cell(0, 0, QString::fromUtf8("Pokédex No."), QString::number(m.species).rightJustified(3, '0'));
    cell(0, 1, "Species", speciesName(m.species));
    {
        Text(p, c.r(px, y + 92, labW, 30), Qt::AlignLeft | Qt::AlignVCenter, "Type", 13, s, Duo::Dim);
        auto ty = speciesTypes.find(m.species);
        if (ty != speciesTypes.end())
        {
            // our type badges, 28 across, on the row's line (tap one: its name, paintTypeTip;
            // slots 2-3 = the Info tab's)
            qreal x = px + labW;
            for (int k = 0; k < (ty->second[0] == ty->second[1] ? 1 : 2); k++)
            {
                const int t = ty->second[k];
                const QRectF at = c.r(x, y + 93, 28, 28);
                typeDrawn[2 + k] = TypeHit{TypeMark(p, at.left(), at.center().y(), at.height(), t, typeIcon(t)), t};
                x += TypeMarkStep(t, 28, 10);
            }
        }
        p.save();
        p.setPen(QPen(th.frame, 1 * s));
        p.drawLine(c.r(px, y + 92 + 38, colW, 0).topLeft(), c.r(px, y + 92 + 38, colW, 0).topRight());
        p.restore();
    }
    // OT in its gender's colour, as the game's summary draws it (blue / red)
    cell(0, 3, "OT", m.ot.isEmpty() ? QString("?") : m.ot, m.otFemale ? Duo::Pink : Duo::Blue);
    cell(0, 4, "ID No.", QString("%1").arg(m.tid, 5, 10, QChar('0')));
    auto it = items.find(m.item);
    cell(0, 5, "Held item", m.item && it != items.end() ? it->second : QString("None"));
    auto ab = abilities.find(m.ability);
    cell(1, 0, "Ability", ab != abilities.end() ? ab->second : QString("?"));
    const int inc = m.nature / 5, dec = m.nature % 5;
    static const char* Raise[5] = {"Atk", "Def", "Spe", "SpA", "SpD"};
    cell(1, 1, "Nature", inc == dec ? QString("%1 (no change)").arg(Natures[m.nature])
                                    : QString("%1 (+%2 -%3)").arg(Natures[m.nature]).arg(Raise[inc]).arg(Raise[dec]));
    cell(1, 2, "Characteristic", characteristic(m));
    cell(1, 3, m.eggPlace ? "Hatched" : "Met", m.eggPlace ? placeName(m.metPlace)
                                                          : QString("%1, Lv %2").arg(placeName(m.metPlace)).arg(m.metLevel));
    cell(1, 4, m.eggPlace ? "Date hatched" : "Date met", dateText(m.metDate).isEmpty() ? QString::fromUtf8("—") : dateText(m.metDate));
    {
        const int strain = m.pokerus >> 4, days = m.pokerus & 15;
        cell(1, 5, QString::fromUtf8("Pokérus"), !strain ? QString("None") : days ? QString("Infected") : QString("Cured"),
             !strain ? Duo::Dim : days ? Duo::Amber : Duo::Green);
    }
    // the memo in the game's words (one line, wrapped)
    Text(p, c.r(px, y + 280, pw, 40), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, metLine(m), 13, s, Duo::Dim, false);
    // markings: six toggles (a tap, or A then Left / Right / A), ribbons on the right
    const qreal my = y + 332;
    Text(p, c.r(px, my, 100, 44), Qt::AlignLeft | Qt::AlignVCenter, "MARKINGS", 13, s, Duo::Dim);
    for (int k = 0; k < 6; k++)
    {
        const QRectF r = c.r(px + 104 + k * 54, my, 44, 44);
        if (keepRects) markRects[k] = r;
        const bool on = m.markings & (1 << k);
        Rounded(p, r, 10 * s, on ? th.you : th.surfaceRaised, on ? th.youLight : th.frame, 1.5 * s);
        Text(p, r, Qt::AlignCenter, QString::fromUtf8(MarkShapes[k]), 18, s, on ? QColor(255, 255, 255) : Duo::Dim);
        if (markMode && k == markFocus)
        {
            QPainterPath path;
            path.addRoundedRect(r.adjusted(-4 * s, -4 * s, 4 * s, 4 * s), 13 * s, 13 * s);
            MenuStyle::DrawSelection(p, path, 3 * s, th);
        }
    }
    Text(p, c.r(px + pw - 150, my, 100, 44), Qt::AlignRight | Qt::AlignVCenter, "RIBBONS", 13, s, Duo::Dim);
    {
        const QRectF r = c.r(px + pw - 42, my + 4, 42, 36);
        Rounded(p, r, 18 * s, th.surfaceRaised, m.ribbons ? Duo::Amber : th.frame, 1.5 * s);
        Text(p, r, Qt::AlignCenter, QString::number(m.ribbons), 15, s, m.ribbons ? Duo::Amber : Duo::Dim);
    }
    // the last write's line
    if (noteAt >= 0 && clock.elapsed() - noteAt < 2500)
        Text(p, c.r(px, y + 396, pw, 26), Qt::AlignLeft | Qt::AlignVCenter, note, 13, s, Duo::Green);
    else if (!Phone() && extrasOn() && !markMode)
        Text(p, c.r(px, y + 396, pw, 26), Qt::AlignLeft | Qt::AlignVCenter, "A: markings (or tap one)", 12, s, Duo::Dim);
}

// Moves: four pills (type, name, PP), the focused one's details, "Move" (pick up / put back)
void AffixScreens::paintMovesTab(QPainter& p, QPointF origin, qreal s, qreal px, qreal pw, qreal y, const Mon& m, bool keepRects)
{
    Canvas c;
    c.o = origin;
    c.s = s;
    const MenuStyle::Theme th = MenuStyle::ForPlayer(rosa);
    const bool on = extrasOn();
    // the order shown: a drag in progress shows the two traded already
    int order[4] = {0, 1, 2, 3};
    const bool dragging = touch.on && touch.kind == 1 && touch.dragging && touch.over >= 0 && touch.over != touch.index;
    if (dragging) std::swap(order[touch.index], order[touch.over]);
    const int focus = touch.on && touch.kind == 1 ? (touch.over >= 0 ? touch.over : touch.index) : moveFocus;
    // the phone's taller tabs (paintSummary) start the panel 16 units lower: the rows, the details
    // box and the Move button sit 18 units closer together there so the last ends inside the panel
    const bool tight = Phone();
    const qreal step = tight ? 66 : 70, boxY = y + (tight ? 268 : 284), boxH = tight ? 110 : 112, btnY = y + (tight ? 388 : 406);
    for (int slot = 0; slot < 4; slot++)
    {
        const int i = order[slot];
        const QRectF r = c.r(px, y + slot * step, pw, 60);
        if (keepRects) moveRects[slot] = r;
        const int mv = m.moves[i];
        if (!mv) { Rounded(p, r, 10 * s, Duo::Card); Text(p, r, Qt::AlignCenter, QString::fromUtf8("—"), 18, s, Duo::Dim); continue; }
        const int t = moveType.count(mv) ? moveType.at(mv) : 0;
        const bool lifted = grab == i || (dragging && i == touch.index);
        const QRectF rr = lifted ? r.translated(10 * s, 0) : r;
        GameButton(p, rr.toRect(), TypeColors[t % 18], 10 * s);
        // the move's type: our badge, 36 across, as the battle screen's move pills (tap it: its name,
        // decided when lifted; slots 4-7 = the rows as shown); the name follows it
        typeDrawn[4 + slot] = TypeHit{TypeMark(p, rr.left() + 14 * s, rr.center().y(), 36 * s, t, typeIcon(t)), t};
        const qreal nameX = (HasTypeSymbol(t) ? 62 : 92) * s;
        auto nm = moveNames.find(mv);
        Text(p, QRectF(rr.left() + nameX, rr.top(), rr.width() - 158 * s - nameX, rr.height()), Qt::AlignLeft | Qt::AlignVCenter,
             nm != moveNames.end() ? nm->second : QString("?"), 19, s, Duo::Text);
        const int base = movePP.count(mv) ? movePP.at(mv) : 0;
        const int maxPP = base * (5 + m.ppUps[i]) / 5;
        Text(p, QRectF(rr.right() - 160 * s, rr.top(), 144 * s, rr.height()), Qt::AlignRight | Qt::AlignVCenter,
             QString("PP %1/%2").arg(m.pp[i]).arg(maxPP), 17, s, Duo::Text);
        if (lifted)
            Text(p, QRectF(rr.right() - 250 * s, rr.top(), 84 * s, rr.height()), Qt::AlignRight | Qt::AlignVCenter, "MOVING", 11, s, Duo::Amber);
        if ((moveMode || touch.on || grab >= 0 || Phone()) && slot == focus && on)
        {
            QPainterPath path;
            path.addRoundedRect(rr.adjusted(-4 * s, -4 * s, 4 * s, 4 * s), 13 * s, 13 * s);
            MenuStyle::DrawSelection(p, path, 3 * s, th);
        }
    }
    // the details of the focused move (the slot's move, as shown)
    const QRectF box = c.r(px, boxY, pw, boxH);
    if (keepRects) detailRect = box;
    Rounded(p, box, 12 * s, th.surfaceRaised, th.frame, 1.5 * s);
    const int fm = m.moves[order[std::clamp(focus, 0, 3)]];
    if (fm)
    {
        auto nm = moveNames.find(fm);
        const int cat = moveCat.count(fm) ? moveCat.at(fm) : 0;
        Text(p, c.r(px + 16, boxY + 8, 240, 26), Qt::AlignLeft | Qt::AlignVCenter, nm != moveNames.end() ? nm->second : QString("?"), 17, s, Duo::Text);
        Text(p, c.r(px + 220, boxY + 8, pw - 236, 26), Qt::AlignLeft | Qt::AlignVCenter,
             cat == 1 ? "Physical" : cat == 2 ? "Special" : "Status", 13, s, Duo::Dim);
        const int pow = movePower.count(fm) ? movePower.at(fm) : 0, acc = moveAcc.count(fm) ? moveAcc.at(fm) : 0;
        const int pri = movePrio.count(fm) ? movePrio.at(fm) : 0;
        const QString facts = QString("POWER %1   ACCURACY %2   PRIORITY %3   TARGET %4")
                                  .arg(pow > 1 ? QString::number(pow) : QString::fromUtf8("—"))
                                  .arg(acc > 0 && acc <= 100 ? QString::number(acc) : QString::fromUtf8("—"))
                                  .arg(pri > 0 ? QString("+%1").arg(pri) : QString::number(pri))
                                  .arg(TargetWords(moveTarget.count(fm) ? moveTarget.at(fm) : QString()));
        Text(p, c.r(px + 16, boxY + 36, pw - 32, 22), Qt::AlignLeft | Qt::AlignVCenter, facts, 12, s, th.accent(MenuStyle::AccentPokemon));
        Text(p, c.r(px + 16, boxY + 62, pw - 32, 46), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
             moveDesc.count(fm) ? moveDesc.at(fm) : QString(), 12, s, Duo::Text, false);
    }
    // "Move" (pick the focused move up: a tap on another swaps them; again = put it back) and the
    // last write's line / a hint
    if (on)
    {
        const QRectF b = c.r(px, btnY, 200, 46);
        if (keepRects) swapButton = b;
        const QColor acc = th.accent(MenuStyle::AccentPokemon);
        GameButton(p, b.toRect(), grab >= 0 ? Duo::Amber : acc, 10 * s);
        Text(p, b, Qt::AlignCenter, grab >= 0 ? "Put back" : "Move", 16, s, Duo::Text);
        QString hint;
        if (noteAt >= 0 && clock.elapsed() - noteAt < 2500) hint = note;
        else if (grab >= 0) hint = QString("Now pick where %1 goes.").arg(moveNames.count(m.moves[grab]) ? moveNames.at(m.moves[grab]) : QString("it"));
        else hint = Phone() ? QString("Tap a move: its details. Hold and drag: reorder. Swipe the card: the next Pokémon.")
                            : QString("Tap a move for its details · drag one onto another to swap");
        Text(p, c.r(px + 214, btnY, pw - 214, 46), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, hint, 12, s,
             noteAt >= 0 && clock.elapsed() - noteAt < 2500 ? Duo::Green : Duo::Dim, false);
    }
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
    e["step_target"] = stepTarget;
    e["writes"] = writes;
    e["write_fails"] = writeFails;
    e["note"] = noteAt >= 0 && clock.elapsed() - noteAt < 2500 ? note : QString();
    e["record"] = QString::number(summary.record, 16);
    e["setup"] = QString::number(summary.setup, 16);
    QString hex;
    for (u8 b : summary.setupBytes) hex += QString("%1").arg(b, 2, 16, QChar('0'));
    e["setup_bytes"] = hex;
    e["move_rects"] = mrects;
    e["mark_rects"] = krects;
    e["strip_rects"] = srects;
    e["swap_button"] = rect(swapButton);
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
    QJsonArray cards, cardsInk;   // the Affixes tab's cards as last painted: window units (as card_rect) / text_rects' frame
    for (const QRectF& r : affixCardRects) cards.append(rect(r));
    for (const QRectF& r : affixCardsInk) cardsInk.append(rect(r));
    e["affix_cards"] = cards;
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
    auto it = typeNames.find(t);
    return it != typeNames.end() && !it->second.isEmpty() ? it->second : QString("Type %1").arg(t);
}

// The name's label: a dark pill (the menus' raised surface) with an outline in the type's colour
// and a little point toward its icon, which gets a ring in the type's colour meanwhile; fades in /
// out (tipAlpha). Placed where it covers no text (2026-12-03: above the card's icons it hid the
// full name's line): to the right of the icon (past the other type icon of the same row), below
// it, to its left, above it, each also slid sideways; the first spot inside the summary whose
// pill touches none of the text this paint drew (inkDrawn) nor another type icon wins, else the
// one covering the least text.
void AffixScreens::paintTypeTip(QPainter& p, qreal s, qreal winW, qreal winH)
{
    if (tipSlot < 0) return;
    const TypeHit& h = typeDrawn[tipSlot];
    const qreal alpha = tipAlpha();
    if (h.type != tipType || h.rect.isEmpty() || alpha <= 0) return;
    const QString name = typeName(h.type);
    const bool badge = HasTypeSymbol(h.type);   // (our round badge: a round ring, the badge's own colour)
    const QColor col = badge ? TypeColour(h.type) : h.type >= 0 && h.type < 18 ? TypeColors[h.type] : Duo::Blue;
    const qreal px = 16, pad = 14 * s, ph = 30 * s, gap = 9 * s, arrow = 6 * s;
    const qreal pw = LabelWidth(p, name, px * s) + 2 * pad + 4 * s;
    const QRectF icon = h.rect, bounds(4 * s, 4 * s, winW - 8 * s, winH - 8 * s);
    // what it mustn't cover, in this painter's coordinates: the text drawn, the other type icons
    std::vector<QRectF> ink;
    {
        bool inv = false;
        const QTransform back = p.transform().inverted(&inv);
        for (const QRectF& r : inkDrawn) ink.push_back(inv ? back.mapRect(r) : r);
    }
    std::vector<QRectF> icons;
    for (int i = 0; i < TypeSlots; i++)
        if (i != tipSlot && typeDrawn[i].type >= 0 && !typeDrawn[i].rect.isEmpty()) icons.push_back(typeDrawn[i].rect);
    auto overlap = [](const QRectF& a, const QRectF& b) { const QRectF i = a.intersected(b); return i.isEmpty() ? 0.0 : i.width() * i.height(); };
    // beside it: past any other type icon on the same row (the card's / Info's second type)
    auto beside = [&](bool right) {
        qreal x = right ? icon.right() + gap : icon.left() - gap - pw;
        for (int k = 0; k < 3; k++)
            for (const QRectF& r : icons)
                if (r.top() < icon.bottom() && r.bottom() > icon.top() && r.left() < x + pw && r.right() > x)
                    x = right ? r.right() + gap : r.left() - gap - pw;
        return QRectF(x, icon.center().y() - ph / 2, pw, ph);
    };
    auto across = [&](bool below, int slide) {   // slide: 0 centred on the icon, 1 from its left, 2 to its right
        const qreal x = slide == 0 ? icon.center().x() - pw / 2 : slide == 1 ? icon.left() : icon.right() - pw;
        return QRectF(x, below ? icon.bottom() + gap : icon.top() - gap - ph, pw, ph);
    };
    struct Spot { QRectF r; int side; };   // side 0 right, 1 below, 2 left, 3 above
    const Spot spots[] = {{beside(true), 0}, {across(true, 0), 1}, {across(true, 1), 1}, {across(true, 2), 1},
                          {beside(false), 2}, {across(false, 0), 3}, {across(false, 1), 3}, {across(false, 2), 3}};
    int best = -1;
    qreal bestCost = 0;
    for (int i = 0; i < int(std::size(spots)); i++)
    {
        const QRectF& r = spots[i].r;
        if (!bounds.contains(r)) continue;
        const QRectF room = r.adjusted(-2 * s, -2 * s, 2 * s, 2 * s);   // (a hair of space round it)
        qreal cost = 0;
        for (const QRectF& t : ink) cost += overlap(room, t);
        for (const QRectF& t : icons) cost += overlap(room, t) * 0.25;   // (an icon is no text)
        if (best < 0 || cost < bestCost) { best = i; bestCost = cost; }
        if (cost <= 0) break;
    }
    QRectF pill;
    int side = 3;
    if (best >= 0) { pill = spots[best].r; side = spots[best].side; }
    else
    {
        // (nothing fits inside: above it, kept inside the summary, as before)
        const qreal x = std::clamp(icon.center().x() - pw / 2, 4 * s, std::max(4 * s, winW - pw - 4 * s));
        const bool above = icon.top() - gap - ph >= 4 * s;
        pill = QRectF(x, std::min(above ? icon.top() - gap - ph : icon.bottom() + gap, winH - ph - 4 * s), pw, ph);
        side = above ? 3 : 1;
    }
    static const char* Sides[4] = {"right", "below", "left", "above"};
    tipSide = Sides[side];
    tipDrawn = pill;
    p.save();
    p.setOpacity(alpha);
    p.setRenderHint(QPainter::Antialiasing);
    // the icon it names: a ring in the type's colour (the label may sit past the other icon)
    p.setPen(QPen(col, 2 * s));
    p.setBrush(Qt::NoBrush);
    if (badge) p.drawEllipse(icon.center(), icon.width() / 2 + 3 * s, icon.height() / 2 + 3 * s);
    else p.drawRoundedRect(icon.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 6 * s, 6 * s);
    QColor glow = col;
    glow.setAlpha(70);
    Rounded(p, pill.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), ph / 2 + 3 * s, glow);
    // the point toward the icon (drawn under the pill's outline)
    QPainterPath tri;
    if (side == 1 || side == 3)
    {
        const qreal ax = std::clamp(icon.center().x(), pill.left() + ph / 2, pill.right() - ph / 2);
        const qreal e = side == 3 ? pill.bottom() - 1 * s : pill.top() + 1 * s, tip = side == 3 ? pill.bottom() + arrow : pill.top() - arrow;
        tri.moveTo(ax - arrow, e); tri.lineTo(ax + arrow, e); tri.lineTo(ax, tip);
    }
    else
    {
        const qreal ay = std::clamp(icon.center().y(), pill.top() + arrow, pill.bottom() - arrow);
        const qreal e = side == 0 ? pill.left() + 1 * s : pill.right() - 1 * s, tip = side == 0 ? pill.left() - arrow : pill.right() + arrow;
        tri.moveTo(e, ay - arrow); tri.lineTo(e, ay + arrow); tri.lineTo(tip, ay);
    }
    tri.closeSubpath();
    p.setPen(QPen(col, 2 * s));
    p.setBrush(QColor(24, 27, 36));
    p.drawPath(tri);
    Rounded(p, pill, ph / 2, QColor(24, 27, 36), col, 2 * s);
    p.fillPath(tri, QColor(24, 27, 36));   // (the point joins the pill: no outline across its root)
    {
        // a dot of the type's colour, then the name
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        p.drawEllipse(QPointF(pill.left() + pad * 0.75, pill.center().y()), 4 * s, 4 * s);
    }
    // (the label's own word isn't the summary's text: kept out of inkDrawn, which the control
    // port reports as text_rects for the tests' "the label covers no text"; 2026-12-05)
    std::vector<QRectF>* const noted = InkOut;
    InkOut = nullptr;
    Text(p, pill.adjusted(pad * 0.75 + 4 * s, 0, 0, 0), Qt::AlignCenter, name, px, s, Duo::Text, false);
    InkOut = noted;
    p.restore();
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
