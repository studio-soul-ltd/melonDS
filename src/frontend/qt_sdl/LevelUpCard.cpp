/*
    Duotone: the level-up card (GPL-3.0, same as melonDS). LevelUpCard.h.
*/
#include "LevelUpCard.h"

#include <algorithm>
#include <cstring>

#include <QJsonArray>

#include "BattleDraw.h"
#include "GameData.h"
#include "GPU.h"
#include "IronDebug.h"
#include "MenuIcons.h"
#include "NDS.h"

using namespace melonDS;
using namespace BattleDraw;

namespace
{
u32 Rd32(NDS* nds, u32 addr) { u32 v = 0; memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 4); return v; }
u16 Rd16(NDS* nds, u32 addr) { u16 v = 0; memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 2); return v; }
u8 Rd8(NDS* nds, u32 addr) { return nds->MainRAM[addr & nds->MainRAMMask]; }
}

// --- reading (emulator thread, under the shell's lock) --------------------------------------------
//
// The game's level-up is the client's work (command 45 -> BtlClient_LevelUp 0x21B7E18 ->
// MainModule_LevelUpParty 0x219CBB0, docs/BATTLE_ENGINE.md): the party record's level and stats
// change first, then "X grew to Lv. N!", then the stats box (a BG window at the top screen's top
// right: the gains, A, the new totals, A). Found 2026-12-02 in a test window (a double, two
// Pokemon one EXP point short): the record's battle stats part (level, max HP, Atk, Def, Spe,
// SpA, SpD), read by the game data reader.
namespace
{
// the game's stats box in tiles (top screen, a BG window; columns 20-31, rows 4-17)
const int LvBoxX0 = 20, LvBoxX1 = 32, LvBoxY0 = 4, LvBoxY1 = 18;
bool PartyStats(NDS* nds, u32 pk, int& level, int st[6])
{
    DuoMon m;
    if (!GameData::Record(nds, pk, m)) return false;
    level = m.level;
    // HP (max), Atk, Def, SpA, SpD, Spe (the card's order; the record's is Atk, Def, Spe, SpA, SpD)
    st[0] = m.stats[0]; st[1] = m.stats[1]; st[2] = m.stats[2]; st[3] = m.stats[4]; st[4] = m.stats[5]; st[5] = m.stats[3];
    return level >= 1 && level <= 100 && st[0] > 0 && st[0] < 1000;
}
}

bool LevelUpCard::frame(NDS* nds, bool battle, u32 party, int instance)
{
    bool changed = false;
    if (!battle)
    {
        if (!seen.empty() || !queue.empty() || pageNow) { seen.clear(); lastRead.clear(); queue.clear(); pageNow = 0; boxOpen = false; changed = true; }
        return changed;
    }
    // our side's Pokemon (both trainers' parties when two share it: ours are the ones the game
    // levels up; a partner's never gain EXP here)
    if (party)
    {
        const u8 n = Rd8(nds, party + 24);
        for (int i = 0; i < n && n <= 6; i++)
        {
            const u32 bm = Rd32(nds, party + 4 * i);
            if (bm < 0x02000000 || bm >= 0x02400000) continue;
            const u32 pk = Rd32(nds, bm);   // BattleMon +0: its party record (+4 = Illusion's disguise)
            LvSeen now;
            if (!PartyStats(nds, pk, now.level, now.st)) continue;
            // the game re-encrypts the record as it levels it up: a read mid-way gives nonsense, so a
            // reading counts once two frames in a row agree (lastRead) and every stat is plausible
            bool sane = true;
            for (int k = 0; k < 6; k++) sane &= now.st[k] > 0 && now.st[k] < 1000;
            auto rd = lastRead.find(pk);
            const bool same = rd != lastRead.end() && rd->second.level == now.level && std::equal(now.st, now.st + 6, rd->second.st);
            lastRead[pk] = now;
            if (!sane || !same) continue;
            auto it = seen.find(pk);
            if (it != seen.end() && now.level > it->second.level && now.level <= it->second.level + 10)
            {
                LvUp u;
                u.species = Rd16(nds, bm + 0xC);   // (records begin 12 bytes before the species)
                if (nickname) nickname(nds, bm, u.nick);
                u.from = it->second.level;
                u.to = now.level;
                for (int k = 0; k < 6; k++) { u.before[k] = it->second.st[k]; u.after[k] = now.st[k]; }
                queue.push_back(u);
                IronDebug::Event(instance, "battle", "level-up card queued: species %d Lv %d -> %d", u.species, u.from, u.to);
            }
            seen[pk] = now;
        }
    }
    // the game's box: its tiles in a top-screen BG's map (the game's own DispCnt: our hiding isn't in it)
    const bool aOnTop = nds->PowerControl9 & (1 << 15);
    GPU2D::Unit& u = aOnTop ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
    const bool engA = &u == &nds->GPU.GPU2D_A;
    auto vram16 = [&](u32 a) { return engA ? nds->GPU.ReadVRAM_ABG<u16>(a) : nds->GPU.ReadVRAM_BBG<u16>(a); };
    int best = -1, bestN = 0;
    u32 hash = 2166136261u;
    dbg[0] = u.DispCnt;
    // a text BG's map entry under screen tile (tx, ty): its scroll and its size (256 / 512 square)
    auto entry = [&](int bg, int tx, int ty) -> u16 {
        const u16 cnt = u.BGCnt[bg];
        const u32 sb = ((cnt >> 8) & 31) * 0x800 + (engA ? ((u.DispCnt >> 27) & 7) * 0x10000 : 0);
        const int size = (cnt >> 14) & 3, wPx = (size & 1) ? 512 : 256, hPx = (size & 2) ? 512 : 256;
        const int px = (tx * 8 + u.BGXPos[bg]) & (wPx - 1), py = (ty * 8 + u.BGYPos[bg]) & (hPx - 1);
        const u32 blk = (px / 256) + (py / 256) * (wPx / 256);
        return vram16(sb + blk * 0x800 + (((py / 8) % 32) * 32 + (px / 8) % 32) * 2);
    };
    for (int bg = 1; bg < 4; bg++)
    {
        bgTiles[bg] = 0;
        if (!(u.DispCnt & (0x100 << bg)) || ((u.DispCnt & 7) > 0 && bg >= 2)) continue;   // (text BGs only: mode 0)
        dbg[bg] = u.BGCnt[bg] | u32(u.BGXPos[bg]) << 16;
        int nTiles = 0;
        for (int ty = LvBoxY0; ty < LvBoxY1; ty++)
            for (int tx = LvBoxX0; tx < LvBoxX1; tx++)
                if (entry(bg, tx, ty) & 0x3FF) nTiles++;
        bgTiles[bg] = nTiles;
        if (nTiles > bestN) { bestN = nTiles; best = bg; }
    }
    const bool open = best >= 2 && bestN >= 100;   // (BG1 = the message layer, hidden in battle anyway)
    if (open)
    {
        // the box's picture: its map entries and their tiles' pixels (4 bpp, 32 bytes each)
        const u16 cnt = u.BGCnt[best];
        const u32 cb = ((cnt >> 2) & 15) * 0x4000 + (engA ? ((u.DispCnt >> 24) & 7) * 0x10000 : 0);
        const bool bpp8 = cnt & 0x80;
        for (int ty = LvBoxY0; ty < LvBoxY1; ty++)
            for (int tx = LvBoxX0; tx < LvBoxX1; tx++)
            {
                const u16 e = entry(best, tx, ty);
                hash = (hash ^ e) * 16777619u;
                const u32 t = cb + (e & 0x3FF) * (bpp8 ? 64 : 32);
                for (u32 b = 0; b < (bpp8 ? 64u : 32u); b += 2) hash = (hash ^ vram16(t + b)) * 16777619u;
            }
    }
    if (open && !boxOpen)
    {
        openFrames = 0;
        if (!queue.empty()) { card = queue.front(); queue.pop_front(); pageNow = 1; boxHash = 0; changed = true; }
    }
    if (open && pageNow)
    {
        // the first page's picture once it has settled (drawn over a few frames), then any change = the totals
        if (++openFrames == 8) boxHash = hash;
        else if (openFrames > 8 && pageNow == 1 && hash != boxHash) { pageNow = 2; changed = true; }
    }
    if (!open && boxOpen && pageNow) { pageNow = 0; changed = true; }
    boxOpen = open;
    boxBg = open ? best : -1;
    if (open && pageNow && u.NumHideRects < GPU2D::Unit::MaxHideRects)   // the game's box goes (our card instead)
    {
        GPU2D::Unit::HideRect& r = u.HideRects[u.NumHideRects++];
        r.bg = u8(best);
        r.x0 = (LvBoxX0 - 1) * 8; r.y0 = (LvBoxY0 - 1) * 8; r.x1 = 256; r.y1 = std::min(192, (LvBoxY1 + 1) * 8);
    }
    return changed;
}

// --- the card (GUI thread) -----------------------------------------------------------------------

// The level-up card (the lead's mock-up build/battle_ff/mock/levelup.png): a Panel card with the
// player's top line, the Pokemon's icon, name and "Lv. N -> N+1", a STAT GAINS / NEW STATS chip
// and the six stats in a 3 x 2 grid (gained ones with a player-colour rim and light number). It
// slides up from the text box's top edge (`above`: its bottom left and width; 150 ms) and away.
void LevelUpCard::paint(QPainter& p, const MenuStyle::Canvas&, MenuHost&, bool)
{
    const QRectF& above = place.above;
    const qreal k = place.k;
    drawnRect = QRectF();
    isSliding = false;
    if (place.animate)
    {
        const qreal want = pageNow ? 1 : 0;
        const qreal dt = clock.isValid() ? std::min<qreal>(1 / 30.0, clock.restart() / 1000.0) : 0;
        if (!clock.isValid()) clock.start();
        shownT = want > shownT ? std::min(want, shownT + dt / 0.15) : std::max(want, shownT - dt / 0.12);
        if (shownT != want) isSliding = true;   // (the shell keeps the window redrawing)
        else clock.invalidate();
    }
    const qreal t = place.shot ? (pageNow ? 1 : 0) : shownT;
    if (t <= 0.001 || !card.to) return;
    const PanelStyle::PlayerTheme& th = place.theme ? *place.theme : PanelStyle::ThemeFor(0);
    const qreal e = 1 - (1 - t) * (1 - t) * (1 - t);   // ease out
    const qreal W = std::min<qreal>(452 * k, above.width()), H = 140 * k;
    const QRectF r(above.left(), above.bottom() - H + (1 - e) * 24 * k, W, H);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(p.opacity() * e);
    p.setClipRect(QRectF(r.left() - 8 * k, r.top() - 8 * k, W + 16 * k, above.bottom() - r.top() + 8 * k));   // (comes out of the box's edge)
    QPainterPath cardPath;
    cardPath.addRoundedRect(r, 16 * k, 16 * k);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(PanelStyle::Duo::Bg, 2 * k + 6 * k));
    p.drawPath(cardPath);
    QColor fill = PanelStyle::Duo::Panel;
    fill.setAlpha(245);
    p.fillPath(cardPath, fill);
    p.save();
    p.setClipPath(cardPath, Qt::IntersectClip);
    QLinearGradient top(r.topLeft(), r.topRight());
    top.setColorAt(0, th.dark);
    top.setColorAt(0.45, th.you);
    top.setColorAt(1, th.light);
    p.fillRect(QRectF(r.x(), r.y(), r.width(), 4 * k), top);
    p.restore();
    p.setPen(QPen(PanelStyle::Duo::Line, 2 * k));
    p.drawPath(cardPath);
    // header: icon, name, Lv. from -> to, the chip
    const QRectF in = r.adjusted(14 * k, 10 * k, -14 * k, -10 * k);
    const QPointF ic(in.x() + 16 * k, in.y() + 18 * k);
    p.setPen(Qt::NoPen);
    p.setBrush(PanelStyle::Duo::Card2);
    p.drawEllipse(ic, 16 * k, 16 * k);
    const QImage& icon = GameData::MonIconSheet(card.species);
    if (!icon.isNull())   // the PC icon's first frame (32 x 32 of 32 x 64), whole device pixels
    {
        // (its drawing centred in the disc: MenuIcons::DrawCentred)
        const int sc = std::max(1, int(32 * k * PanelStyle::DeviceScale(p) / 32));
        MenuIcons::DrawCentred(p, ic, sc, icon, QRect(0, 0, 32, 32));
    }
    qreal x = ic.x() + 26 * k;
    const QRectF row(x, in.y() + 4 * k, in.right() - x, 28 * k);
    const QString shownName = name ? name(card.species, card.nick) : QString();
    const qreal nw = WTextWidth(p, shownName, 20 * k);
    WText(p, QRectF(x, row.y(), nw + 2, row.height()), Qt::AlignLeft | Qt::AlignVCenter, shownName, 20 * k, PanelStyle::Duo::Text);
    x += nw + 10 * k;
    const QString from = QString::fromUtf8("Lv. %1 → ").arg(card.from);
    const qreal fw = WTextWidth(p, from, 16 * k);
    WText(p, QRectF(x, row.y(), fw + 2, row.height()), Qt::AlignLeft | Qt::AlignVCenter, from, 16 * k, PanelStyle::Duo::Dim);
    WText(p, QRectF(x + fw, row.y(), 40 * k, row.height()), Qt::AlignLeft | Qt::AlignVCenter, QString::number(card.to), 20 * k, th.light);
    const QString chip = pageNow == 2 || (!pageNow && false) ? "NEW STATS" : "STAT GAINS";
    const qreal cw = WTextWidth(p, chip, 12 * k) + 18 * k;
    const QRectF cr(in.right() - cw, row.center().y() - 10 * k, cw, 20 * k);
    QPainterPath cp;
    cp.addRoundedRect(cr, 8 * k, 8 * k);
    p.fillPath(cp, Mix(PanelStyle::Duo::Card, th.you, 0.2));
    WText(p, cr, Qt::AlignCenter, chip, 12 * k, th.light, false);
    // the six stats, 3 x 2
    static const char* labels[6] = {"HP", "ATK", "DEF", "SPA", "SPD", "SPE"};
    const qreal gx = 6 * k, gy = 6 * k, top0 = in.y() + 40 * k;
    const qreal cellW = (in.width() - 2 * gx) / 3, cellH = (in.bottom() - top0 - gy) / 2;
    for (int i = 0; i < 6; i++)
    {
        const int gain = card.after[i] - card.before[i];
        const QRectF c(in.x() + (i % 3) * (cellW + gx), top0 + (i / 3) * (cellH + gy), cellW, cellH);
        QPainterPath pp;
        pp.addRoundedRect(c, 10 * k, 10 * k);
        p.fillPath(pp, PanelStyle::Duo::Card);
        p.setPen(QPen(pageNow != 2 && gain > 0 ? th.you : PanelStyle::Duo::Line, 2 * k));
        p.setBrush(Qt::NoBrush);
        p.drawPath(pp);
        const QRectF ci = c.adjusted(10 * k, 0, -10 * k, 0);
        WText(p, ci, Qt::AlignLeft | Qt::AlignVCenter, labels[i], 12 * k, PanelStyle::Duo::Dim, false);
        const QString g = QString("+%1").arg(gain);
        if (pageNow != 2)
            WText(p, ci, Qt::AlignRight | Qt::AlignVCenter, g, 20 * k, gain > 0 ? th.light : PanelStyle::Duo::Dim);
        else
        {
            const qreal gw = 26 * k;
            WText(p, QRectF(ci.right() - gw, ci.y(), gw, ci.height()), Qt::AlignRight | Qt::AlignVCenter, g, 12 * k, gain > 0 ? th.light : PanelStyle::Duo::Dim, false);
            WText(p, QRectF(ci.x(), ci.y(), ci.width() - gw - 6 * k, ci.height()), Qt::AlignRight | Qt::AlignVCenter, QString::number(card.after[i]), 20 * k, PanelStyle::Duo::Text);
        }
    }
    p.restore();
    drawnRect = r;
}

QJsonObject LevelUpCard::state() const
{
    QJsonArray tiles;
    for (int b = 0; b < 4; b++) tiles.append(bgTiles[b]);
    QJsonArray before, after;
    for (int i = 0; i < 6; i++) { before.append(card.before[i]); after.append(card.after[i]); }
    return QJsonObject{{"page", pageNow}, {"queued", int(queue.size())}, {"box_open", boxOpen}, {"bg", boxBg}, {"tiles", tiles},
                       {"species", card.species}, {"from", card.from}, {"to", card.to}, {"before", before}, {"after", after},
                       {"shown", shownT}, {"dispcnt", QString::number(dbg[0], 16)},
                       {"bgcnt", QJsonArray{QString::number(dbg[1], 16), QString::number(dbg[2], 16), QString::number(dbg[3], 16)}}};
}

QString LevelUpCard::act(MenuHost&, const QJsonObject& args)
{
    return QString("the level-up card has no act '%1' (the game's A turns its pages)").arg(args["act"].toString());
}
