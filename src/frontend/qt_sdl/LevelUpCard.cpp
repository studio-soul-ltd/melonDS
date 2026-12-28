/*
    Duotone: the level-up card (GPL-3.0, same as melonDS). LevelUpCard.h.
*/
#include "LevelUpCard.h"
#include "BattleLayers.h"

#include <algorithm>
#include <cstring>

#include <QJsonArray>

#include "AffixStats.h"
#include "AppScreen.h"
#include "BattleDraw.h"
#include "DsRam.h"
#include "GameData.h"
#include "GPU.h"
#include "IronDebug.h"
#include "LevelUpLook.h"
#include "MenuIcons.h"
#include "NDS.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace BattleDraw;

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
bool PartyStats(NDS* nds, u32 pk, bool affixesOn, int& level, int st[6])
{
    DuoMon m;
    if (!GameData::Record(nds, pk, m)) return false;
    level = m.level;
    // as the battle has them, its affixes in (AffixStats.h). HP (max), Atk, Def, SpA, SpD, Spe (the
    // card's order; the record's is Atk, Def, Spe, SpA, SpD)
    const auto shown = AffixStats::Of(m, affixesOn).shown;
    st[0] = shown[0]; st[1] = shown[1]; st[2] = shown[2]; st[3] = shown[4]; st[4] = shown[5]; st[5] = shown[3];
    return level >= 1 && level <= 100 && st[0] > 0 && st[0] < 1000;
}

// The clients' PokeCon: +0 the main module, +4 the four parties; the main module: +0x10 the four
// clients (docs/BATTLE_ENGINE.md). A client: the command it runs now (its function; its
// step, which the function counts up itself), written by the client's dispatcher (0x21B6F18).
constexpr u32 ConMain = 0, ConParties = 4, PartyBytes = 0x1C, MainClients = 0x10;
constexpr u32 ClientCommand = 0x184, ClientStep = 0x188;
constexpr u32 LevelUpCommand = 0x021B7E19;   // BtlClient_LevelUp
// its steps while the box is up: each waits for A, B or a touch once its page is drawn; 11 = it closes
constexpr u32 StepGains = 9, StepTotals = 10;

bool InRam(u32 a) { return a >= 0x02000000 && a < 0x02400000; }

// The page of the game's box: 1 the gains, 2 the totals, 0 neither
int BoxPage(NDS* nds, u32 pokeCon, int me)
{
    const u32 main = pokeCon ? Rd32(nds, pokeCon + ConMain) : 0;
    const u32 client = InRam(main) ? Rd32(nds, main + MainClients + 4 * me) : 0;
    if (!InRam(client) || Rd32(nds, client + ClientCommand) != LevelUpCommand) return 0;
    const u32 step = Rd32(nds, client + ClientStep);
    return step == StepGains ? 1 : step == StepTotals ? 2 : 0;
}
}

bool LevelUpCard::frame(NDS* nds, bool battle, bool open, u32 pokeCon, int me, bool affixesOn, int instance)
{
    bool changed = false;
    if (!battle)
    {
        if (!seen.empty() || !queue.empty() || pageNow) { seen.clear(); lastRead.clear(); queue.clear(); pageNow = gamePage = 0; boxOpen = false; changed = true; }
        hold.page(0);
        return changed;
    }
    // our side's Pokemon (both trainers' parties when two share it: ours are the ones the game
    // levels up; a partner's never gain EXP here)
    if (pokeCon)
    {
        const u32 party = pokeCon + ConParties + PartyBytes * me;
        const u8 n = Rd8(nds, party + 24);
        for (int i = 0; i < n && n <= 6; i++)
        {
            const u32 bm = Rd32(nds, party + 4 * i);
            if (bm < 0x02000000 || bm >= 0x02400000) continue;
            const u32 pk = Rd32(nds, bm);   // BattleMon +0: its party record (+4 = Illusion's disguise)
            LvSeen now;
            if (!PartyStats(nds, pk, affixesOn, now.level, now.st)) continue;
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
    const int was = pageNow, gameWas = gamePage;
    gamePage = BoxPage(nds, pokeCon, me);
    if (gamePage == 1 && gameWas != 1 && !queue.empty()) { card = queue.front(); queue.pop_front(); pageNow = 1; }
    else if (gamePage && pageNow) pageNow = gamePage;
    else if (!open) pageNow = 0;   // (it closes over a few frames, hidden to the last)
    boxOpen = open;
    hold.page(pageNow);
    changed |= pageNow != was;
    // the game's box goes, on the top screen's BG3 (our card instead)
    using namespace BattleLayers;
    GPU2D::Unit& u = Top(nds);
    if (open && pageNow && u.NumHideRects < GPU2D::Unit::MaxHideRects)
    {
        GPU2D::Unit::HideRect& r = u.HideRects[u.NumHideRects++];
        r.bg = 3;
        r.x0 = (StatsLeft - 1) * 8; r.y0 = (StatsTop - 1) * 8; r.x1 = 256; r.y1 = std::min(192, (StatsBottom + 1) * 8);
    }
    return changed;
}

void LevelUpCard::keepFromGame(u32& mask, bool& touching)
{
    constexpr u32 Buttons = DsButton::A | DsButton::B, Finger = 1u << 31;
    const u32 kept = hold.keep((~mask & Buttons) | (touching ? Finger : 0));
    mask |= kept & Buttons;
    if (kept & Finger) touching = false;
}

// --- the card (GUI thread) -----------------------------------------------------------------------

// The level-up card (the lead's mock-up build/battle_ff/mock/levelup.png): a Panel card with the
// player's top line, the Pokemon's icon, name and "Lv. N -> N+1", a STAT GAINS / NEW STATS chip
// and the six stats in a 3 x 2 grid (gained ones with a player-colour rim and light number). It
// slides up from the text box's top edge (`above`: its bottom left and width; 150 ms) and away.
void LevelUpCard::paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost&, bool)
{
    const QRectF& above = place.above;
    const qreal k = place.k;
    drawnRect = QRectF();
    isSliding = false;
    // (aimed by the window's paint; every paint shows where it is now, from the overlay clock)
    if (place.animate)
    {
        const qreal want = pageNow ? 1 : 0;
        slide.aim(want, want > slide.value(place.nowMs) ? 1 / 0.15 : 1 / 0.12, place.nowMs);
        if (slide.value(place.nowMs) != want) isSliding = true;   // (the shell keeps the window redrawing)
        else if (pageNow) hold.painted();
    }
    shownT = slide.value(place.nowMs);
    const qreal t = place.shot ? (pageNow ? 1 : 0) : shownT;
    if (t <= 0.001 || !card.to) return;
    const PanelStyle::PlayerTheme& th = place.theme ? *place.theme : PanelStyle::ThemeFor(0);
    const qreal e = 1 - (1 - t) * (1 - t) * (1 - t);   // ease out
    const bool upright = c.window.height() > c.window.width();
    if (const RomArt* art = upright ? nullptr : UiLook::For(UiLook::Screen::LevelUp, TouchControls::PhoneLayout())) { paintNew(p, *art, e); return; }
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
    const QString chip = pageNow == 2 ? "NEW STATS" : "STAT GAINS";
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

// The same in the new look (LevelUpLook.h): `e` of the way up
void LevelUpCard::paintNew(QPainter& p, const RomArt& art, qreal e)
{
    LevelUpLook::View v;
    v.name = name ? name(card.species, card.nick) : QString();
    v.icon = GameData::MonIconSheet(card.species);
    v.species = card.species;
    v.from = card.from;
    v.to = card.to;
    v.totals = pageNow == 2;
    std::copy(card.before, card.before + 6, v.before);
    std::copy(card.after, card.after + 6, v.after);
    const bool rosa = place.theme == &PanelStyle::ThemeFor(1);
    const QRectF& above = place.above;
    const QPointF shift(0, (1 - e) * 24 * PixelCanvas::Wide / 1024);
    p.save();
    p.setOpacity(p.opacity() * e);
    {
        UiPage page(p, LevelUpLook::Room(above.bottomLeft(), above.width(), place.k * 1024 / PixelCanvas::Wide), art, rosa);
        p.setClipRect(QRectF(above.left(), above.top(), above.width(), above.height()), Qt::IntersectClip);   // (comes out of the box's edge)
        LevelUpLook::Paint(page, v, rosa, shift);
        drawnRect = page.toWindow(LevelUpLook::Card);
    }
    p.restore();
}

QJsonObject LevelUpCard::state() const
{
    QJsonArray before, after;
    for (int i = 0; i < 6; i++) { before.append(card.before[i]); after.append(card.after[i]); }
    return QJsonObject{{"page", pageNow}, {"queued", int(queue.size())}, {"box_open", boxOpen},
                       {"species", card.species}, {"from", card.from}, {"to", card.to}, {"before", before}, {"after", after},
                       {"shown", shownT},
                       {"look", UiLook::For(UiLook::Screen::LevelUp, TouchControls::PhoneLayout()) != nullptr}};
}

QString LevelUpCard::act(MenuHost&, const QJsonObject& args)
{
    return QString("the level-up card has no act '%1' (the game's A turns its pages)").arg(args["act"].toString());
}
