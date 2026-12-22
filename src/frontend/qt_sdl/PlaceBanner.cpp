// Duotone: the place-name banners (see PlaceBanner.h).

#include "PlaceBanner.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <QElapsedTimer>

#include <QFontMetricsF>
#include <QJsonArray>
#include <QLinearGradient>
#include <QPainterPath>
#include <QRadialGradient>

#include "DsRam.h"
#include "GameData.h"
#include "MenuScreens.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "RouteDex.h"
#include "RouteDexTier.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
// the heap block's name sits 0x1C or 0x18 bytes before its data (TextUI.cpp HeapNameToData),
// in use = 0x5544 0x14 bytes before the name
bool HeapBlockUsed(NDS* nds, u32 data, const char* name)
{
    if (!InMainRam(data)) return false;
    for (u32 d : {0x1Cu, 0x18u})
    {
        u32 at = data - d;
        if (memcmp(&nds->MainRAM[at & nds->MainRAMMask], name, strlen(name)) == 0)
            return Rd16(nds, at - 0x14) == 0x5544;
    }
    return false;
}

const char* SeasonWords[4] = {"Spring", "Summer", "Autumn", "Winter"};
// the season chips (STYLE.md "C: banners": palette only)
QPainterPath SeasonIcon(int s);   // (the season's emblem: with the season card, below)
QColor SeasonColour(int s)
{
    switch (s & 3)
    {
    case 0: return Duo::Pink;
    case 1: return Duo::Green;
    case 2: return Duo::Amber;
    default: return Duo::Blue;
    }
}
// the zone header's weather (field 14 bits 0-5). Black 2 sets it in few places: 3 Route 4 /
// Desert Resort (sandstorm), 12 the Desert Resort's inner part, 9 the Giant Chasm (its mist).
QString WeatherWord(int w)
{
    switch (w)
    {
    case 3: case 12: return "Sandstorm";
    case 9: return "Mist";
    case 1: return "Rain";
    case 2: return "Snow";
    default: return "Weather";
    }
}

// generated dungeons (src/areas/*.json: zone, the card's accent)
struct DungeonInfo { int zone; QColor accent; };
const DungeonInfo Dungeons[] = {{220, Duo::Green}, {221, Duo::Pink}};   // Floccesy Woods, Rift Grotto

const qreal BandIn = 0.22, BandOutAt = 2.82, BandOut = 0.20;
const qreal BandH = 96;     // the top band's height (canvas units: 32 / 192 of the top screen's 576)
const qreal SeasonH = 72;   // the season's band, bottom right
const qreal TierAt = 0.35, TierIn = 0.24, ChipAt = 0.52, ChipIn = 0.26;
const qreal CardIn = 0.70, CardOutAt = 3.2, CardOut = 0.60;
const int HeldFrames = 180;   // a dungeon's card waits this long for the level cap (found within 120 frames of the map)
const qreal SeasonIn = 0.5, SeasonOutAt = 2.8, SeasonOut = 0.4;
const qreal ToastIn = 0.2, ToastOutAt = 2.0, ToastOut = 0.25;
const qreal LetterIn = 0.3, LetterOutAt = 3.0, LetterOut = 0.3;   // the lettering (every route / town / ranch)
// the sea routes (the lettering's Blue outline)
bool SeaRoute(const QString& name) { return name == "Route 17" || name == "Route 21"; }

qreal Clamp01(qreal v) { return std::clamp<qreal>(v, 0, 1); }
qreal EaseOut(qreal t) { t = Clamp01(t); return 1 - std::pow(1 - t, 3); }
qreal EaseIn(qreal t) { t = Clamp01(t); return t * t * t; }
QColor Alpha(QColor c, qreal a) { c.setAlphaF(std::clamp<qreal>(c.alphaF() * a, 0, 1)); return c; }
QColor Mix(const QColor& a, const QColor& b, qreal t)   // t of a
{
    return QColor::fromRgbF(a.redF() * t + b.redF() * (1 - t), a.greenF() * t + b.greenF() * (1 - t),
                            a.blueF() * t + b.blueF() * (1 - t), a.alphaF() * t + b.alphaF() * (1 - t));
}

// The place-kind icons (24 x 24 view, white lines: the mock-up's symbols)
QPainterPath KindIcon(int kind)
{
    QPainterPath p;
    switch (kind)
    {
    case 0:   // town: a house
        p.moveTo(3, 11); p.lineTo(12, 4); p.lineTo(21, 11);
        p.moveTo(6, 10); p.lineTo(6, 20); p.lineTo(18, 20); p.lineTo(18, 10);
        p.moveTo(10, 20); p.lineTo(10, 14); p.lineTo(14, 14); p.lineTo(14, 20);
        break;
    case 1:   // route: a signpost
        p.moveTo(12, 3); p.lineTo(12, 21);
        p.moveTo(5, 6); p.lineTo(17, 6); p.lineTo(20, 9); p.lineTo(17, 12); p.lineTo(5, 12); p.closeSubpath();
        break;
    case 2:   // ranch: a fence
        p.moveTo(3, 20); p.lineTo(21, 20);
        for (int x : {5, 9, 14, 19}) { p.moveTo(x, 20); p.lineTo(x, 9); }
        p.moveTo(5, 12); p.lineTo(19, 12); p.moveTo(5, 16); p.lineTo(19, 16);
        break;
    case 3:   // woods: a tree
        p.moveTo(12, 3); p.lineTo(5, 13); p.lineTo(9, 13); p.lineTo(4, 19); p.lineTo(20, 19);
        p.lineTo(15, 13); p.lineTo(19, 13); p.closeSubpath();
        p.moveTo(12, 19); p.lineTo(12, 22);
        break;
    default:  // a place: a cave mouth / a pin
        p.moveTo(2, 20); p.lineTo(7, 9); p.lineTo(12, 5); p.lineTo(17, 9); p.lineTo(22, 20); p.closeSubpath();
        p.moveTo(9, 20); p.quadTo(12, 12, 15, 20);
        break;
    }
    return p;
}

void SetFont(QPainter& p, const MenuStyle::Canvas& c, qreal px, qreal spacing = 0)
{
    MenuStyle::Font(p, c, px);
    QFont f = p.font();   // (always set: MenuStyle::Font keeps the last spacing)
    f.setLetterSpacing(QFont::AbsoluteSpacing, spacing > 0 ? c.u(spacing) : 0);
    p.setFont(f);
}

// text with the mock-up's 2-unit drop shadow
void ShadowText(QPainter& p, QPointF at, const QString& s, const QColor& col, qreal off)
{
    p.setPen(QColor(0, 0, 0, 128));
    p.drawText(at + QPointF(off, off), s);
    p.setPen(col);
    p.drawText(at, s);
}

// A chip (STYLE.md: 20 tall, radius 8, 12 ALL CAPS, letter-spacing 1): its width at `k`
struct Chip { QString text; QColor fg, bg; bool drop = false; };
qreal ChipWidth(QPainter& p, const MenuStyle::Canvas& c, const Chip& ch)
{
    SetFont(p, c, 12, 1);
    return QFontMetricsF(p.font()).horizontalAdvance(ch.text.toUpper()) + c.u(16) + (ch.drop ? c.u(16) : 0);
}
qreal DrawChip(QPainter& p, const MenuStyle::Canvas& c, QPointF at, const Chip& ch, qreal alpha = 1)
{
    const qreal w = ChipWidth(p, c, ch), h = c.u(20);
    p.setPen(Qt::NoPen);
    p.setBrush(Alpha(ch.bg, alpha));
    p.drawRoundedRect(QRectF(at.x(), at.y(), w, h), c.u(8), c.u(8));
    qreal x = at.x() + c.u(8);
    if (ch.drop)   // the weather's drop
    {
        QPainterPath d;
        const qreal cx = x + c.u(5), top = at.y() + c.u(4), r = c.u(4);
        d.moveTo(cx, top);
        d.cubicTo(cx - r * 0.6, top + r, cx - r, top + r * 1.4, cx - r, top + r * 2);
        d.arcTo(QRectF(cx - r, top + r * 1.1, 2 * r, 2 * r), 180, 180);
        d.cubicTo(cx + r, top + r * 1.4, cx + r * 0.6, top + r, cx, top);
        p.setBrush(Alpha(ch.fg, alpha));
        p.drawPath(d);
        x += c.u(16);
    }
    SetFont(p, c, 12, 1);
    p.setPen(Alpha(ch.fg, alpha));
    p.drawText(QRectF(x, at.y(), w, h), Qt::AlignLeft | Qt::AlignVCenter, ch.text.toUpper());
    return w;
}
}

// a zone's place name (battle_data.tsv Z lines, through the game data reader: GameData.h); "" unknown
std::string PlaceBanner::PlaceOf(int zone)
{
    return zone < 0 ? std::string() : GameData::Text(DUO_TEXT_ZONE_PLACE, zone).toStdString();
}

void PlaceBanner::loadHeaders(NDS* nds)
{
    auto* cart = nds ? nds->NDSCartSlot.GetCart() : nullptr;
    if (!cart || cart->GetROM() == headersRom) return;
    headersRom = cart->GetROM();
    headers.clear();
    PokeSprite ps;
    ps.setRom(cart->GetROM(), cart->GetROMLength());
    u32 len = 0;
    if (const u8* narc = ps.romFile("a/0/1/2", len)) headers = PokeSprite::NarcMember(narc, len, 0);
}

u32 PlaceBanner::work(NDS* nds, u32 ps) const
{
    if (!InMainRam(ps)) return 0;
    const u32 gd = ps - 0x114, gsys = gd - 0xB0;
    if (Rd32(nds, gsys + 0x1C) != gd) return 0;
    const u32 field = Rd32(nds, gsys + 0x20);
    dbgField = field;
    if (!InMainRam(field)) return 0;
    const u32 w = Rd32(nds, field + 0x30);
    dbgWork = w;
    return HeapBlockUsed(nds, w, "field_place_name.c") ? w : 0;
}

QColor PlaceBanner::DungeonAccent(int zone)
{
    for (const DungeonInfo& d : Dungeons) if (d.zone == zone) return d.accent;
    return QColor();
}

PlaceBanner::Kind PlaceBanner::kindOf(int zone, const QString& name) const
{
    for (const DungeonInfo& d : Dungeons) if (d.zone == zone) return KDungeon;
    if (name.startsWith("Route ")) return KRoute;
    if (name.endsWith(" Ranch")) return KRanch;
    if (name.endsWith(" Town") || name.endsWith(" City")) return KTown;
    return KPlace;
}

qreal PlaceBanner::elapsed() const
{
    return clock.isValid() ? clock.elapsed() / 1000.0 : 1e9;
}

void PlaceBanner::start(int zone, int season, const Frame& f, bool own)
{
    Shown s;
    s.valid = true;
    s.zone = zone;
    s.season = season & 3;
    s.name = QString::fromStdString(PlaceOf(zone));
    if (s.name.isEmpty()) return;
    s.kind = kindOf(zone, s.name);
    s.kindWord = s.kind == KRoute ? "Route" : s.kind == KRanch ? "Ranch" : s.kind == KTown ? (s.name.endsWith(" City") ? "City" : "Town")
               : s.kind == KDungeon ? "Dungeon" : "";
    if (headers.size() >= size_t(zone + 1) * 48)
    {
        u16 f14;
        memcpy(&f14, &headers[zone * 48 + 0x1C], 2);
        s.weather = f14 & 0x3F;
    }
    // the tier: a first visit with Pokemon not seen elsewhere (the route Pokedex says so)
    if (pendingFresh > 0 && QString::fromStdString(pendingPlace) == s.name) { s.fresh = pendingFresh; pendingFresh = 0; }
    // co-op: the partner here
    for (const Partner& pr : f.partners)
    {
        if (!pr.known) continue;
        if (QString::fromStdString(PlaceOf(pr.zone)) == s.name) { s.partner = QString::fromStdString(pr.name); break; }
    }
    // a dungeon's wild levels: those this party meets now (its tier, its strongest: RouteDexTier.h)
    if (f.dex && nowNds && s.kind == KDungeon)
    {
        tierView.update(nowNds, f.playerState);
        int strongest = 0;
        if (partyKnown(f))
        {
            const std::vector<DuoMon> party = GameData::Party(nowNds, GameRam::Party(nowNds, f.playerState));
            strongest = duo_party_strongest(party.data(), int(party.size()), f.levelCap);
        }
        s.levels = RouteDexTier::LevelsIn(zone, tierView.now().tier, strongest, f.dex->wildIn(zone)).chips();
    }
    // how the player is doing here (the lettering's reminder and its NEW count)
    if (f.dex && nowNds && s.kind != KDungeon)
    {
        const RouteDex::AreaStats st = f.dex->areaStats(nowNds, s.name.toStdString());
        s.kinds = st.kinds; s.seenN = st.seen; s.caughtN = st.caught; s.dexRead = st.dex;
        s.fresh = std::max(s.fresh, st.fresh);
    }
    cur = s;
    outAt = LetterOutAt;
    ownTrigger = own;
    hiddenFrames = gameBand ? 1 : 0;
    clock.start();
    shownCount++;
}

bool PlaceBanner::partyKnown(const Frame& f) const
{
    return f.levelCap > 0 && nowNds && GameRam::Party(nowNds, f.playerState) != 0;
}

void PlaceBanner::begin(int zone, int season, const Frame& f)
{
    held = Held();
    if (DungeonAccent(zone).isValid() && !partyKnown(f)) held = {zone, season, HeldFrames};
    else start(zone, season, f, false);
}

bool PlaceBanner::stepHeld(const Frame& f)
{
    if (held.zone < 0) return false;
    // a battle, a menu screen, another map or a choice: the card isn't wanted any more
    if (!on || !f.field || f.choiceUp || !f.playerState || Rd16(nowNds, f.playerState) != held.zone) { held = Held(); return false; }
    if (!partyKnown(f) && --held.frames > 0) return false;
    const Held h = held;
    held = Held();
    start(h.zone, h.season, f, false);
    return true;
}

bool PlaceBanner::update(NDS* nds, const Frame& f)
{
    bool changed = false;
    if (nds->NumFrames < nowFrame) { clock.invalidate(); seasonClock.invalidate(); toastClock.invalidate(); toastGap.invalidate(); cur.valid = false; seasonShown = false; held = Held(); }
    nowFrame = nds->NumFrames;
    nowNds = nds;
    rosa = f.rosa;
    phone = f.phone;
    loadHeaders(nds);
    const bool wasAnimating = animating();

    // the game's band
    const u32 ps = f.field ? f.playerState : 0;
    dbgPs = ps;
    dbgField = dbgWork = 0;
    const u32 w = ps ? work(nds, ps) : 0;
    if (w != workAddr)
    {
        // a map change freed the work under a showing band: ours goes too
        if (workAddr && cur.valid && elapsed() < outAt && cur.kind != KDungeon && !ownTrigger)
        {
            outAt = std::max(elapsed(), LetterIn);
            changed = true;
        }
        workAddr = w;
        lastGameState = 0;
    }
    gameState = w ? int(Rd32(nds, w + 0x44)) : 0;
    if (gameState < 0 || gameState > 6) gameState = 0;
    gameBand = on && w && gameState != 0;
    const int season = ps ? Rd8(nds, ps - 0x114 + 0x1C8) & 3 : 0;
    // the player's colours: the player's info (GameData + 0x134 = the player state + 0x20) +0x1D
    // sex, 1 = Rosa (the save's copy, which f.rosa has, is stale before the first save)
    if (ps) rosa = Rd8(nds, ps + 0x20 + 0x1D) == 1;
    static const char* sx = getenv("IRON_PANEL_SEX");   // (tests: Rosa's colours)
    if (sx) rosa = std::atoi(sx) == 1;

    // a first visit's NEW notice (the route Pokedex found Pokemon not seen in other areas)
    if (f.freshCount > 0) { pendingFresh = f.freshCount; pendingPlace = f.freshPlace; pendingFrames = 0; }
    if (on && w && gameState == 2 && lastGameState != 2)   // the game's band starts sliding in
    {
        int zone = Rd16(nds, w + 0x22);
        if (cur.valid && ownTrigger && cur.zone == zone) ownTrigger = false;   // ours came first (a NEW area): it's the game's now
        else if (!cur.valid || cur.zone != zone || elapsed() > 1.0) { begin(zone, Rd8(nds, w + 0x21), f); changed = true; }
    }
    if (stepHeld(f)) changed = true;
    lastGameState = gameState;
    namesHidden = f.namesHidden;
    // a scene hides place names: one of ours already up (begun before it) goes as at a map change
    if (namesHidden && cur.valid && cur.kind != KDungeon)
    {
        const qreal end = std::max(elapsed(), LetterIn);
        if (end < outAt) { outAt = end; changed = true; }
    }
    // a fresh area whose band the game doesn't show (or no band at all): ours on its own
    if (pendingFresh > 0)
    {
        // (counted only while the map's place-name work is idle: after a door the band comes once
        // the field has faded in, which takes longer than walking over a border; and not during a
        // scene that hides place names: back in another place at its end, the notice is dropped)
        if (!f.field || !w || gameState != 0 || namesHidden) pendingFrames = 0;
        else if (++pendingFrames > 150)
        {
            pendingFrames = 0;
            if (on && ps)
            {
                int zone = Rd16(nds, ps);
                if (!pendingPlace.empty() && PlaceOf(zone) == pendingPlace) { start(zone, season, f, true); changed = true; }
            }
            pendingFresh = 0;
        }
    }
    // a choice is up (Frame::choiceUp): ours never covers it, it just goes
    if (cur.valid && f.field && f.choiceUp) { cur.valid = false; cutForChoice++; changed = true; }
    if (!on && cur.valid) { cur.valid = false; changed = true; }
    if (!f.field && cur.valid) { cur.valid = false; changed = true; }   // a battle / a menu screen / leaving the map
    if (cur.valid && elapsed() > (cur.kind == KDungeon ? CardOutAt + CardOut : outAt + LetterOut) + 0.05) { cur.valid = false; changed = true; }
    // the season card: after a quick start, when the season differs from the one seen last
    if (f.quickStartDone && !seasonChecked && ps)
    {
        seasonChecked = true;
        int last = -1;
        if (!seasonFile.empty()) { std::ifstream in(seasonFile); in >> last; }
        if (on && last >= 0 && last <= 3 && last != season)
        {
            seasonShown = true;
            seasonForced = false;
            seasonCardSeason = season;
            seasonClock.start();
            seasonOutAt = SeasonOutAt;
            changed = true;
        }
        if (!seasonFile.empty() && last != season) { std::ofstream out(seasonFile, std::ios::trunc); out << season << "\n"; }
    }
    // tests: a season card on request (control `season_card`) or once on reaching the map
    // (IRON_SEASON_CARD=0-3; IRON_SEASON_CARD_HOLD=1 keeps it until A)
    static const char* envSeason = getenv("IRON_SEASON_CARD");
    if (envSeason && *envSeason && !seasonEnvDone && f.field && ps)
    {
        seasonEnvDone = true;
        requestSeasonCard(std::atoi(envSeason) & 3, getenv("IRON_SEASON_CARD_HOLD") != nullptr);
    }
    if (seasonReqSet)
    {
        seasonReqSet = false;
        if (seasonReq < 0) seasonShown = false;
        else
        {
            seasonShown = true;
            seasonForced = true;
            seasonCardSeason = seasonReq & 3;
            seasonClock.start();
            seasonOutAt = seasonReqHold ? 1e9 : SeasonOutAt;
        }
        changed = true;
    }
    if (seasonShown && (!on || seasonClock.elapsed() / 1000.0 > seasonOutAt + SeasonOut)) { seasonShown = false; changed = true; }

    // co-op: the partner reaching another place on their own (a toast, once every 10 s at most)
    for (const Partner& pr : f.partners)
    {
        if (!pr.known) continue;
        const std::string theirs = PlaceOf(pr.zone);
        if (theirs.empty()) continue;
        std::string& was = partnerPlace[pr.name];
        if (was == theirs) continue;
        const bool first = was.empty();
        was = theirs;
        if (first || !on || !f.field || namesHidden) continue;   // (a scene's trip: no toast)
        if (PlaceOf(ps ? int(Rd16(nds, ps)) : -1) == theirs) continue;   // they joined us: the chip says so
        if (toastGap.isValid() && toastGap.elapsed() < 10000) continue;
        toastName = QString::fromStdString(pr.name);
        toastPlace = QString::fromStdString(theirs);
        toastClock.start();
        toastGap.start();
        toastCount++;
        changed = true;
    }
    if (f.partners.empty()) partnerPlace.clear();
    if (toastClock.isValid() && toastClock.elapsed() / 1000.0 > ToastOutAt + ToastOut) { toastClock.invalidate(); changed = true; }

    return changed || wasAnimating || animating();
}

bool PlaceBanner::animating() const
{
    return cur.valid || seasonShown || toastClock.isValid();
}

void PlaceBanner::hide(NDS* nds)
{
    const bool aOnTop = nds->PowerControl9 & (1 << 15);
    GPU2D::Unit& u = aOnTop ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
    // ours: BG3 (the band) and OBJ (its icon and words) in the top and bottom strips
    struct R { u8 bg; u16 y0, y1; };
    static const R Rs[4] = {{3, 0, 36}, {4, 0, 36}, {3, 156, 192}, {4, 156, 192}};
    // take out what an earlier frame added (the text overlay clears the list only while it runs)
    int n = 0;
    for (int i = 0; i < u.NumHideRects; i++)
    {
        const GPU2D::Unit::HideRect& h = u.HideRects[i];
        bool mine = false;
        for (const R& r : Rs) mine |= h.bg == r.bg && h.x0 == 0 && h.x1 == 256 && h.y0 == r.y0 && h.y1 == r.y1;
        if (!mine) u.HideRects[n++] = h;
    }
    u.NumHideRects = n;
    hidingSet = false;
    if (!gameBand) return;
    for (const R& r : Rs)
    {
        if (u.NumHideRects >= GPU2D::Unit::MaxHideRects) break;
        GPU2D::Unit::HideRect& h = u.HideRects[u.NumHideRects++];
        h.bg = r.bg; h.x0 = 0; h.x1 = 256; h.y0 = r.y0; h.y1 = r.y1;
    }
    hidingSet = true;
    if (cur.valid) hiddenFrames++;
}

bool PlaceBanner::takeButtons(u32 mask)
{
    const u32 pressed = ~mask & lastMask & 0xFFF;
    lastMask = mask;
    if (!seasonShown) return false;
    if (pressed & 1) dismissSeason();   // A: on with the game
    return true;
}

void PlaceBanner::dismissSeason()
{
    if (seasonShown) seasonOutAt = std::min(seasonOutAt, std::max<qreal>(SeasonIn, seasonClock.elapsed() / 1000.0));
}

void PlaceBanner::paint(QPainter& p, int winW, int winH)
{
    tierRect = bandRect = seasonBandRect = QRectF();
    lastW = winW; lastH = winH;
    if (!on) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QElapsedTimer tm;
    if (cur.valid)
    {
        tm.start();
        if (cur.kind == KDungeon) { paintDungeon(p, winW, winH); notePaint(PaintedDungeon, tm.nsecsElapsed() / 1e6); }
        else { paintLettering(p, winW, winH); notePaint(PaintedLettering, tm.nsecsElapsed() / 1e6); }
    }
    if (toastClock.isValid()) paintToast(p, winW, winH);
    if (seasonShown) { tm.start(); paintSeason(p, winW, winH); notePaint(PaintedSeason, tm.nsecsElapsed() / 1e6); }
    p.restore();
}

double PlaceBanner::avgPaint(PaintKind kind) const
{
    return paintN[kind] ? paintSum[kind] / paintN[kind] : 0.0;
}

void PlaceBanner::notePaint(PaintKind kind, double ms) const
{
    paintSum[kind] += ms; paintN[kind]++; paintMax[kind] = std::max(paintMax[kind], ms);
    static const bool timing = getenv("IRON_BANNER_TIMING") != nullptr;
    if (timing && paintN[kind] % 60 == 0)
        fprintf(stderr, "banner paint kind %d: avg %.2f ms max %.2f ms (%d paints)\n", kind, paintSum[kind] / paintN[kind], paintMax[kind], paintN[kind]);
}

void PlaceBanner::paintDungeon(QPainter& p, int winW, int winH)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone);
    const qreal e = elapsed();
    QColor accent = Duo::Green;
    for (const DungeonInfo& d : Dungeons) if (d.zone == cur.zone) accent = d.accent;
    const qreal fade = EaseOut(e / CardIn) * (1 - Clamp01((e - CardOutAt) / CardOut));
    if (fade <= 0) return;
    p.save();
    p.setOpacity(fade);
    const qreal top = c.area.top() + c.u(phone ? 70 : 96), mid = c.area.center().x();
    // the dark veil from the window's top, its whole width (Bg 0.75 -> 0, gone 300 units below the
    // area's top; a phone's area is inset from the window: the veil stopped short of its edges)
    {
        const qreal vb = c.area.top() + c.u(300);
        QLinearGradient g(0, c.screen.top(), 0, vb);
        g.setColorAt(0, QColor(10, 12, 18, 191)); g.setColorAt(0.6, QColor(10, 12, 18, 89)); g.setColorAt(1, QColor(10, 12, 18, 0));
        p.fillRect(QRectF(c.screen.left(), c.screen.top(), c.screen.width(), vb - c.screen.top()), g);
    }
    // two rules fading out from a 14-unit diamond, growing from it over 0.9 s
    const qreal grow = EaseOut(e / 0.9), ruleW = c.u(phone ? 110 : 170) * grow, gap = c.u(18);
    const qreal ry = top + c.u(8);
    {
        QLinearGradient l(mid - gap - ruleW, 0, mid - gap, 0);
        l.setColorAt(0, Alpha(accent, 0)); l.setColorAt(1, accent);
        p.fillRect(QRectF(mid - gap - ruleW, ry - c.u(1), ruleW, c.u(2)), l);
        QLinearGradient rr(mid + gap, 0, mid + gap + ruleW, 0);
        rr.setColorAt(0, accent); rr.setColorAt(1, Alpha(accent, 0));
        p.fillRect(QRectF(mid + gap, ry - c.u(1), ruleW, c.u(2)), rr);
        QPainterPath gem;
        const qreal d = c.u(10);
        gem.moveTo(mid, ry - d); gem.lineTo(mid + d, ry); gem.lineTo(mid, ry + d); gem.lineTo(mid - d, ry); gem.closeSubpath();
        p.setPen(QPen(accent, c.u(2)));
        p.setBrush(QColor(0, 0, 0, 102));
        p.drawPath(gem);
    }
    // the name: 32 ALL CAPS, letters closing in from 16 to 6 over 1.1 s, a glow in the accent
    const qreal track = EaseOut(e / 1.1);
    const qreal spacing = 16 - 10 * track;
    SetFont(p, c, 32, spacing);
    const QString title = cur.name.toUpper();
    QFontMetricsF fm(p.font());
    const qreal tw = fm.horizontalAdvance(title);
    const qreal ty = ry + c.u(10) + c.u(14);
    const QRectF trc(mid - tw / 2 - c.u(40), ty, tw + c.u(80), c.u(36));
    p.save();
    p.setOpacity(p.opacity() * Clamp01(track * 1.5));
    for (int i = 0; i < 8; i++)   // the glow: the accent spread round the letters
    {
        const qreal a = i * M_PI / 4, rad = c.u(3);
        p.setPen(Alpha(accent, 0.22));
        p.drawText(trc.translated(std::cos(a) * rad, std::sin(a) * rad), Qt::AlignCenter, title);
    }
    p.setPen(QColor(0, 0, 0, 153));
    p.drawText(trc.translated(c.u(2), c.u(2)), Qt::AlignCenter, title);
    p.setPen(Duo::Pastel);
    p.drawText(trc, Qt::AlignCenter, title);
    p.restore();
    // one row of chips: season, wild levels (the accent), what's new, the partner
    std::vector<Chip> chips;
    chips.push_back({SeasonWords[cur.season], SeasonColour(cur.season), QColor(18, 20, 28, 204)});
    for (const QString& words : cur.levels) chips.push_back({words, accent, Mix(accent, Duo::Card, 0.2)});
    if (cur.fresh > 0) chips.push_back({QString("%1 new Pokémon").arg(cur.fresh), MenuStyle::ForPlayer(rosa).you, QColor(18, 20, 28, 204)});
    if (!cur.partner.isEmpty()) chips.push_back({cur.partner + " is here", MenuStyle::ForPlayer(!rosa).you, QColor(18, 20, 28, 204)});
    qreal total = 0;
    for (const Chip& ch : chips) total += ChipWidth(p, c, ch) + c.u(6);
    qreal x = mid - (total - c.u(6)) / 2;
    const qreal cy = trc.bottom() + c.u(12);
    for (const Chip& ch : chips) x += DrawChip(p, c, QPointF(x, cy), ch) + c.u(6);
    p.restore();
    bandRect = trc;   // (the title card keeps its season chip: no season band)
}

namespace
{
// ---- the lettering's helpers ------------------------------------------------------------------

// Where things go on a phone held sideways (the lead, 2026-12-03): the place's lettering
// slides down from the top beside the L button (between L and the TOUCH button), the season's
// word rises at the bottom beside the right-hand buttons (left of A B X Y, Start).
// Window pixels; the same sums as TouchControls::layout (landscape).
struct PhoneSlots { QRectF top; qreal bottomRight = 0, bottom = 0; };
PhoneSlots PhoneSlotsFor(int w, int h)
{
    PhoneSlots s;
    const TouchControls::ScreenInsets in = TouchControls::Insets();
    const qreal k = TouchControls::CornerMargin(), gap = h * 0.025;
    const qreal shoulderY = std::max(h * 0.04, std::max(k, in.top));
    const qreal lRight = h * 0.03 + std::max(k, in.left) + h * 0.26;
    const qreal touchLeft = w / 2.0 - h * 0.16;
    s.top = QRectF(lRight + gap, shoulderY, std::max<qreal>(h * 0.4, touchLeft - gap - (lRight + gap)), h * 0.5);
    const qreal faceLeft = w - h * 0.19 - in.right - h * 0.115 - h * 0.068;   // the A B X Y cluster's left edge
    const qreal startLeft = w - h * 0.15 - in.right - h * 0.17;
    s.bottomRight = std::min(faceLeft, startLeft) - gap;
    s.bottom = h - std::max(k, in.bottom) - h * 0.03;
    return s;
}

QColor KindColour(int kind, const QString& name)   // towns Amber, sea routes Blue, routes / ranches Green
{
    if (kind == 0) return Duo::Amber;
    if (name == "Route 17" || name == "Route 21") return Duo::Blue;
    return Duo::Green;
}

// the logo's lettering (art/logo: pastel letters, an outline in a colour, the dark edge round
// that, a drop shadow), as a path at `at` (the baseline's left)
void PaintLettering(QPainter& p, const QPainterPath& path, qreal k, const QColor& outline, const QColor& fill, qreal shadow)
{
    p.save();
    p.setBrush(Qt::NoBrush);
    if (shadow > 0)
    {
        const QPainterPath sp = path.translated(5 * k, 6 * k);
        p.setPen(QPen(QColor(0, 0, 0, int(120 * shadow)), 8 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(sp);
        p.fillPath(sp, QColor(0, 0, 0, int(120 * shadow)));
    }
    p.setPen(QPen(Duo::Edge, 8 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
    p.setPen(QPen(outline, 4 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
    p.fillPath(path, fill);
    p.restore();
}
} // namespace

const PlaceBanner::Lettered& PlaceBanner::lettered(const QPainter& p, const QString& text, const QFont& font, qreal k,
                                                   const QColor& outline, const QColor& fill, qreal shadow) const
{
    const qreal s = std::max<qreal>(1, p.transform().m11());   // (the panel paints at the window's physical resolution)
    const QString key = text + "|" + font.family() + "|" + QString::number(font.pixelSize()) + "|" + QString::number(font.pointSizeF()) + "|" +
                        QString::number(font.letterSpacing()) + "|" + QString::number(k, 'f', 3) + "|" + QString::number(s, 'f', 3) + "|" +
                        outline.name() + "|" + fill.name() + "|" + QString::number(shadow, 'f', 2);
    auto it = letterCache.find(key);
    if (it != letterCache.end()) return it.value();
    if (letterCache.size() > 12) letterCache.clear();
    QPainterPath path;
    path.addText(QPointF(0, 0), font, text);
    const qreal m = 14 * k + 2;
    const QRectF b = path.boundingRect().adjusted(-m, -m, m + 6 * k, m + 6 * k);
    Lettered L;
    L.origin = b.topLeft();
    L.img = QImage(std::max(1, int(std::ceil(b.width() * s))), std::max(1, int(std::ceil(b.height() * s))), QImage::Format_ARGB32_Premultiplied);
    L.img.fill(Qt::transparent);
    L.img.setDevicePixelRatio(s);
    QPainter q(&L.img);
    q.setRenderHint(QPainter::Antialiasing);
    q.translate(-b.topLeft());
    PaintLettering(q, path, k, outline, fill, shadow);
    q.end();
    return letterCache.insert(key, L).value();
}

// ---- every route / town / ranch: the logo lettering (the lead's pick B, 2026-12-03) -------------
// No box: the name in the Duotone logo's lettering (pastel, an outline in the kind's colour, the
// dark edge, a drop shadow) over a soft dark veil, the kind line over it, Duotone's blue-to-pink
// line drawn in under it with a spark at its tip, and a reminder of how the player is doing
// there ("Seen 7 of 12 · Caught 3", NEW + the count not seen elsewhere); the season lettered at
// the right (phone: the name at the top beside L, the season at the bottom beside the
// right-hand buttons).
void PlaceBanner::paintLettering(QPainter& p, int winW, int winH)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone);
    const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
    const qreal e = elapsed();
    const int kindIcon = cur.kind == KTown ? 0 : cur.kind == KRoute ? 1 : cur.kind == KRanch ? 2 : 4;
    const QColor accent = KindColour(cur.kind == KTown ? 0 : (cur.kind == KRoute || cur.kind == KRanch) ? 1 : 2, cur.name);
    const qreal in = EaseOut(e / LetterIn), out = EaseIn((e - outAt) / LetterOut);
    const qreal shown = in * (1 - out);
    if (shown <= 0) return;
    auto at = [&](qreal a, qreal d) { return EaseOut((e - a) / d); };
    const qreal op = p.opacity();
    const PhoneSlots spots = phone ? PhoneSlotsFor(winW, winH) : PhoneSlots();

    // the veil (a soft dark fade from the edge the words sit on)
    {
        p.save();
        p.setOpacity(op * shown);
        if (phone)
        {
            const qreal vh = std::min<qreal>(winH * 0.42, c.u(230));
            QLinearGradient g(0, 0, 0, vh);
            g.setColorAt(0, Alpha(Duo::Bg, 0.78)); g.setColorAt(0.55, Alpha(Duo::Bg, 0.42)); g.setColorAt(1, Alpha(Duo::Bg, 0));
            p.fillRect(QRectF(0, 0, winW, vh), g);
            QLinearGradient b(0, winH, 0, winH - c.u(140));
            b.setColorAt(0, Alpha(Duo::Bg, 0.6)); b.setColorAt(1, Alpha(Duo::Bg, 0));
            p.fillRect(QRectF(0, winH - c.u(140), winW, c.u(140)), b);
        }
        else
        {
            const qreal vh = c.u(250);
            QLinearGradient g(0, c.window.bottom(), 0, c.window.bottom() - vh);
            g.setColorAt(0, Alpha(Duo::Bg, 0.85)); g.setColorAt(0.45, Alpha(Duo::Bg, 0.52)); g.setColorAt(1, Alpha(Duo::Bg, 0));
            p.fillRect(QRectF(c.window.left(), c.window.bottom() - vh, c.window.width(), vh), g);
        }
        p.restore();
    }

    // the words and their sizes
    const QString kind = (SeaRoute(cur.name) ? QString("SEA ROUTE") : cur.kindWord.toUpper());
    const QString over = (kind.isEmpty() ? QString() : kind + "  ·  ") + "UNOVA";
    qreal nameSize = phone ? 56 : 64;
    QString name = cur.name;
    SetFont(p, c, nameSize, 1);
    qreal nameW = QFontMetricsF(p.font()).horizontalAdvance(name);
    const qreal maxW = phone ? spots.top.width() - c.u(10) : c.area.width() * 0.62;
    if (phone && nameW > maxW && !cur.kindWord.isEmpty())   // (a phone: the kind is in the line over it)
    {
        QString b = name;
        if (b.startsWith(cur.kindWord + " ")) b = b.mid(cur.kindWord.size() + 1);
        else if (b.endsWith(" " + cur.kindWord)) b.chop(cur.kindWord.size() + 1);
        if (!b.trimmed().isEmpty()) name = b;
        nameW = QFontMetricsF(p.font()).horizontalAdvance(name);
    }
    while (nameW > maxW && nameSize > 28)
    {
        nameSize -= 4;
        SetFont(p, c, nameSize, 1);
        nameW = QFontMetricsF(p.font()).horizontalAdvance(name);
    }
    const QFont nameFont = p.font();
    QFontMetricsF nfm(nameFont);
    // the reminder: "Seen 7 of 12 · Caught 3" (+ NEW n), a tap / P opens the route Pokedex
    QString stats;
    if (cur.kinds > 0 && cur.dexRead) stats = QString("Seen %1 of %2 · Caught %3").arg(cur.seenN).arg(cur.kinds).arg(cur.caughtN);
    else if (cur.kinds > 0) stats = QString("%1 kinds of Pokémon here").arg(cur.kinds);
    const bool withPill = !stats.isEmpty() || cur.fresh > 0;

    // where: the block (over line, name, line, pill) from its top-left
    const qreal overH = c.u(16), gap1 = c.u(6), nameH = c.u(nameSize), gap2 = c.u(10), lineH = c.u(4), gap3 = c.u(12), pillH = c.u(phone ? 40 : 30);
    const qreal blockH = overH + gap1 + nameH + gap2 + lineH + (withPill ? gap3 + pillH : 0);
    QPointF tl = phone ? QPointF(spots.top.left() + c.u(4), spots.top.top() + c.u(2))
                       : QPointF(c.area.left() + c.u(44), c.area.bottom() - c.u(24) - blockH);
    const QPointF motion = phone ? QPointF(0, -c.u(36) * (1 - in) - c.u(16) * out) : QPointF(0, c.u(14) * out);
    p.save();
    p.translate(motion);
    p.setOpacity(op * Clamp01(shown * 1.3));
    // the kind line: icon + "ROUTE · UNOVA" (the kind in its colour), sliding in from the left
    {
        const qreal la = at(0.05, 0.3);
        p.save();
        p.setOpacity(p.opacity() * la);
        p.translate(-c.u(16) * (1 - la), 0);
        const QRectF ib(tl.x(), tl.y(), overH, overH);
        p.save();
        p.translate(ib.topLeft());
        p.scale(overH / 24.0, overH / 24.0);
        p.setPen(QPen(accent, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(KindIcon(kindIcon));
        p.restore();
        SetFont(p, c, 14, 4);
        QFontMetricsF lfm(p.font());
        const QRectF lr(ib.right() + c.u(8), tl.y() - c.u(2), c.u(400), overH + c.u(4));
        const QString k1 = kind.isEmpty() ? QString() : kind;
        p.setPen(QColor(0, 0, 0, 150));
        p.drawText(lr.translated(c.u(2), c.u(2)), Qt::AlignLeft | Qt::AlignVCenter, over);
        p.setPen(Duo::Pastel);
        p.drawText(lr, Qt::AlignLeft | Qt::AlignVCenter, over);
        if (!k1.isEmpty()) { p.setPen(accent); p.drawText(lr, Qt::AlignLeft | Qt::AlignVCenter, k1); }
        p.restore();
    }
    // the name: lettered, wiped in left to right while it rises
    const qreal nameTop = tl.y() + overH + gap1;
    {
        const qreal wipe = at(0.12, 0.38), rise = c.u(10) * (1 - at(0.12, 0.45));
        const QPointF base(tl.x(), nameTop + nfm.ascent() * (nameH / nfm.height()) + rise);
        p.save();
        const qreal wx = tl.x() - c.u(10) + (nameW + c.u(40)) * wipe;
        p.setClipRect(QRectF(tl.x() - c.u(14), nameTop - c.u(24), wx - (tl.x() - c.u(14)), nameH + c.u(48)), Qt::IntersectClip);
        if (getenv("IRON_NO_LETTER_CACHE"))
        {
            QPainterPath path;
            path.addText(base, nameFont, name);
            PaintLettering(p, path, c.k, accent, Duo::Pastel, 1);
        }
        else
        {
            const Lettered& L = lettered(p, name, nameFont, c.k, accent, Duo::Pastel, 1);
            p.drawImage(base + L.origin, L.img);
        }
        p.restore();
    }
    // the line under it: blue to pink, drawn in, with a spark riding its tip (then twinkling at the end)
    const qreal lineY = nameTop + nameH + gap2;
    const qreal lineW = std::max(nameW + c.u(30), phone ? spots.top.width() * 0.75 : c.u(420));
    {
        const qreal g = at(0.3, 0.55);
        const qreal lw = lineW * g;
        QLinearGradient lg(tl.x(), 0, tl.x() + lineW, 0);
        lg.setColorAt(0, Duo::Blue); lg.setColorAt(1, Duo::Pink);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 122, 168, 60));
        p.drawRoundedRect(QRectF(tl.x() - c.u(2), lineY - c.u(3), lw + c.u(4), lineH + c.u(6)), c.u(5), c.u(5));
        p.setBrush(lg);
        p.drawRoundedRect(QRectF(tl.x(), lineY, std::max<qreal>(1, lw), lineH), c.u(2), c.u(2));
        if (g > 0)
        {
            const QPointF tip(tl.x() + lw, lineY + lineH / 2);
            const qreal tw = e > 0.85 ? 0.75 + 0.25 * std::sin((e - 0.85) * 7) : 1;
            const qreal r = c.u(8) * tw;
            QRadialGradient glow(tip, r * 3.2);
            glow.setColorAt(0, QColor(255, 255, 255, 170)); glow.setColorAt(0.35, QColor(255, 122, 168, 90)); glow.setColorAt(1, QColor(255, 122, 168, 0));
            p.setBrush(glow);
            p.drawEllipse(tip, r * 3.2, r * 3.2);
            QPainterPath d;
            d.moveTo(tip.x(), tip.y() - r); d.lineTo(tip.x() + r, tip.y()); d.lineTo(tip.x(), tip.y() + r); d.lineTo(tip.x() - r, tip.y()); d.closeSubpath();
            p.setBrush(Duo::Pastel);
            p.drawPath(d);
        }
    }
    // the reminder pill
    QRectF pr;
    if (withPill)
    {
        const qreal pa = at(0.6, 0.3);
        p.save();
        p.setOpacity(p.opacity() * pa);
        p.translate(0, c.u(6) * (1 - pa));
        SetFont(p, c, 12, 1);
        const qreal tagW = QFontMetricsF(p.font()).horizontalAdvance("NEW 99") + c.u(12);
        SetFont(p, c, 16);
        QFontMetricsF fm(p.font());
        const QString key = phone ? QString("· tap") : QString("Route Pokédex");
        const qreal sw = stats.isEmpty() ? 0 : fm.horizontalAdvance(stats);
        const qreal kw = fm.horizontalAdvance(key) + (phone ? 0 : c.u(24));
        const qreal pw = c.u(8) + (cur.fresh > 0 ? tagW + c.u(10) : 0) + sw + c.u(14) + kw + c.u(14);
        pr = QRectF(tl.x(), lineY + lineH + gap3, pw, pillH);
        p.setPen(QPen(Duo::Line, c.u(2)));
        p.setBrush(Alpha(Duo::Bg, 0.88));
        p.drawRoundedRect(pr, pillH / 2, pillH / 2);
        qreal x = pr.left() + c.u(8);
        if (cur.fresh > 0)
        {
            const QRectF tag(x, pr.center().y() - c.u(9), tagW, c.u(18));
            p.setPen(Qt::NoPen);
            p.setBrush(t.you);
            p.drawRoundedRect(tag, c.u(9), c.u(9));
            SetFont(p, c, 12, 1);
            p.setPen(Duo::Bg);
            p.drawText(tag, Qt::AlignCenter, QString("NEW %1").arg(cur.fresh));
            x = tag.right() + c.u(10);
            SetFont(p, c, 16);
        }
        if (!stats.isEmpty())
        {
            p.setPen(Duo::Text);
            p.drawText(QRectF(x, pr.top(), sw + c.u(4), pillH), Qt::AlignLeft | Qt::AlignVCenter, stats);
            x += sw + c.u(14);
        }
        if (!phone)
        {
            const QRectF kb(x, pr.center().y() - c.u(10), c.u(20), c.u(20));
            p.setPen(QPen(Duo::Line, std::max<qreal>(1, c.u(1))));
            p.setBrush(Duo::Card2);
            p.drawRoundedRect(kb, c.u(6), c.u(6));
            p.setPen(Duo::Text);
            p.drawText(kb, Qt::AlignCenter, "P");
            x = kb.right() + c.u(4);
        }
        p.setPen(Duo::Dim);
        p.drawText(QRectF(x, pr.top(), kw + c.u(4), pillH), Qt::AlignLeft | Qt::AlignVCenter, key);
        p.restore();
    }
    bandRect = QRectF(tl.x(), tl.y(), std::max(lineW, pr.width()), blockH).translated(motion);
    tierRect = pr.isEmpty() ? QRectF() : pr.translated(motion);
    p.restore();

    // the season (or the weather), lettered: desk = at the right, level with the name; phone = at the
    // bottom beside the right-hand buttons. Slides in from the right / rises.
    {
        const QString word = cur.weather ? WeatherWord(cur.weather).toUpper() : QString(SeasonWords[cur.season & 3]).toUpper();
        const QColor sc = cur.weather ? Duo::Blue : SeasonColour(cur.season);
        const qreal sa = at(0.2, 0.35);
        SetFont(p, c, 32, 4);
        const QFont sf = p.font();
        QFontMetricsF sfm(sf);
        const qreal ww = sfm.horizontalAdvance(word), icon = c.u(30);
        const qreal total = icon + c.u(12) + ww;
        QPointF base = phone ? QPointF(spots.bottomRight - total, spots.bottom - c.u(8))
                             : QPointF(c.area.right() - c.u(48) - total, nameTop + nameH * 0.5 + c.u(16));
        p.save();
        p.setOpacity(op * sa * (1 - out));
        p.translate(phone ? QPointF(0, c.u(24) * (1 - sa) + c.u(14) * out) : QPointF(c.u(60) * (1 - sa), c.u(14) * out));
        const QRectF ib(base.x(), base.y() - c.u(26), icon, icon);
        p.save();
        p.translate(ib.topLeft());
        p.scale(icon / 24.0, icon / 24.0);
        p.setPen(QPen(Duo::Edge, 5.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(SeasonIcon(cur.season));
        p.setPen(QPen(sc, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush((cur.season & 3) == 1 ? Alpha(sc, 0.5) : QBrush(Qt::NoBrush));
        p.drawPath(SeasonIcon(cur.season));
        p.restore();
        if (getenv("IRON_NO_LETTER_CACHE"))
        {
            QPainterPath sp;
            sp.addText(QPointF(ib.right() + c.u(12), base.y()), sf, word);
            PaintLettering(p, sp, c.k * 0.75, sc, Duo::Pastel, 0.8);
        }
        else
        {
            const Lettered& L = lettered(p, word, sf, c.k * 0.75, sc, Duo::Pastel, 0.8);
            p.drawImage(QPointF(ib.right() + c.u(12), base.y()) + L.origin, L.img);
        }
        seasonBandRect = QRectF(ib.left(), base.y() - c.u(32), total, c.u(40));
        p.restore();
    }
    p.setOpacity(op);
}

namespace
{
// The season card's overlay animation (the lead, 2026-11-25: "autumn = leaves blowing round,
// winter = snow, spring = petals, summer = sunbeams / heat shimmer / fireflies"). Every particle is
// a fixed seed (made once); its place at time t is worked out from the seed alone (wrapping
// round the window), so nothing is kept per frame and a paint costs a few hundred small shapes.
const char* SeasonEffect[4] = {"petals", "fireflies", "leaves", "snow"};

struct Seed { qreal r[8]; };
const std::vector<Seed>& Seeds()
{
    static std::vector<Seed> s = [] {
        std::vector<Seed> v(160);
        u32 x = 0x2F6E2B1u;   // a fixed LCG: the same picture every run
        for (Seed& sd : v)
            for (qreal& r : sd.r) { x = x * 1664525u + 1013904223u; r = (x >> 8) / qreal(1 << 24); }
        return v;
    }();
    return s;
}
// how many particles a season draws behind the card / over it
const int BackCount[4] = {30, 26, 26, 90};
const int FrontCount[4] = {9, 8, 9, 26};

// wrap v into [-m, 1 + m)
qreal Wrap(qreal v, qreal m) { const qreal span = 1 + 2 * m; return std::fmod(std::fmod(v + m, span) + span, span) - m; }

// shapes in a unit box round (0, 0), drawn scaled to a particle's size
const QPainterPath& LeafPath()   // a maple-ish leaf, point up, its stem down
{
    static QPainterPath p = [] {
        QPainterPath l;
        l.moveTo(0, -1.0);
        l.lineTo(0.22, -0.55); l.lineTo(0.58, -0.70); l.lineTo(0.46, -0.30); l.lineTo(0.95, -0.18);
        l.lineTo(0.60, 0.10); l.lineTo(0.72, 0.40); l.lineTo(0.18, 0.32); l.lineTo(0.06, 0.62);
        l.lineTo(-0.06, 0.62); l.lineTo(-0.18, 0.32); l.lineTo(-0.72, 0.40); l.lineTo(-0.60, 0.10);
        l.lineTo(-0.95, -0.18); l.lineTo(-0.46, -0.30); l.lineTo(-0.58, -0.70); l.lineTo(-0.22, -0.55);
        l.closeSubpath();
        return l;
    }();
    return p;
}
const QPainterPath& PetalPath()   // a cherry petal: a rounded drop with a notch at its wide end
{
    static QPainterPath p = [] {
        QPainterPath l;
        l.moveTo(0, 1.0);
        l.cubicTo(-0.75, 0.55, -0.70, -0.55, -0.32, -0.95);
        l.lineTo(0, -0.70);
        l.lineTo(0.32, -0.95);
        l.cubicTo(0.70, -0.55, 0.75, 0.55, 0, 1.0);
        l.closeSubpath();
        return l;
    }();
    return p;
}

// the season's emblem (24 x 24 view, white lines like the place-kind icons)
QPainterPath SeasonIcon(int s)
{
    QPainterPath p;
    switch (s & 3)
    {
    case 0:   // spring: a five-petal blossom
        for (int i = 0; i < 5; i++)
        {
            const qreal a = -M_PI / 2 + i * 2 * M_PI / 5;
            const QPointF c(12 + std::cos(a) * 5.2, 12 + std::sin(a) * 5.2);
            p.addEllipse(c, 3.6, 3.6);
        }
        p.addEllipse(QPointF(12, 12), 1.8, 1.8);
        break;
    case 1:   // summer: a sun
        p.addEllipse(QPointF(12, 12), 4.6, 4.6);
        for (int i = 0; i < 8; i++)
        {
            const qreal a = i * M_PI / 4;
            p.moveTo(12 + std::cos(a) * 7.4, 12 + std::sin(a) * 7.4);
            p.lineTo(12 + std::cos(a) * 10.4, 12 + std::sin(a) * 10.4);
        }
        break;
    case 2:   // autumn: a leaf and its stem
    {
        QTransform t;
        t.translate(12, 11);
        t.scale(9.5, 9.5);
        p.addPath(t.map(LeafPath()));
        p.moveTo(12, 16.9); p.lineTo(12, 21.5);
        p.moveTo(12, 16.9); p.lineTo(12, 6.5);
        break;
    }
    default:  // winter: a snowflake
        for (int i = 0; i < 3; i++)
        {
            const qreal a = M_PI / 2 + i * M_PI / 3;
            const qreal cx = std::cos(a), sy = std::sin(a);
            p.moveTo(12 - cx * 10, 12 - sy * 10); p.lineTo(12 + cx * 10, 12 + sy * 10);
            for (int e : {-1, 1})
            {
                const QPointF b(12 + e * cx * 6, 12 + e * sy * 6);
                for (int side : {-1, 1})
                {
                    const qreal ba = a + (e < 0 ? M_PI : 0) + side * M_PI / 4;
                    p.moveTo(b); p.lineTo(b + QPointF(std::cos(ba) * 3.4, std::sin(ba) * 3.4));
                }
            }
        }
        break;
    }
    return p;
}

// the particles' own tints (the only colours here not from Duo::)
const QColor LeafTints[4] = {QColor(222, 120, 46), QColor(196, 70, 44), QColor(232, 174, 64), QColor(158, 98, 52)};
const QColor PetalTints[4] = {QColor(255, 184, 206), QColor(246, 156, 188), QColor(255, 216, 228), QColor(255, 238, 244)};
const QColor SnowTints[2] = {QColor(236, 243, 255), QColor(192, 216, 255)};
const QColor Firefly(206, 242, 120), FireflyCore(244, 255, 200), Sunbeam(255, 214, 124);
}

int PlaceBanner::paintSeasonParticles(QPainter& p, int winW, int winH, qreal k, qreal t, bool front, qreal a, const QRectF& card)
{
    // the front layer goes faint over the card's words (it drifts across them, never hides them)
    auto over = [&](qreal x, qreal y) { return front && card.contains(x, y) ? 0.45 : 1.0; };
    const int s = seasonCardSeason & 3;
    const std::vector<Seed>& seeds = Seeds();
    const int n = front ? FrontCount[s] : BackCount[s];
    const int base = front ? 100 : 0;   // (the front layer's own seeds)
    const qreal W = winW, H = winH;
    static const bool cacheOn = !getenv("IRON_NO_SEASON_CACHE");
    int drawn = 0;
    p.save();
    p.setPen(Qt::NoPen);

    if (s == 1 && !front)
    {
        // summer: a warm glow in the top-left corner (in the backdrop's picture when cached) and
        // five slow sunbeams from above it
        if (!cacheOn)
        {
            QRadialGradient sun(QPointF(W * 0.12, -H * 0.08), std::max(W, H) * 0.55);
            sun.setColorAt(0, Alpha(Sunbeam, 0.30 * a)); sun.setColorAt(0.5, Alpha(Sunbeam, 0.08 * a)); sun.setColorAt(1, Alpha(Sunbeam, 0));
            p.fillRect(QRectF(0, 0, W, H), sun);
        }
        const QPointF o(W * 0.10, -H * 0.25);
        const qreal len = std::hypot(W, H) * 1.3;
        // cached: the rays are soft light, so they're filled into a picture a quarter of the
        // window's size and drawn scaled up (filled at full size the five wedges were ~16 of the
        // summer card's ~20 ms a paint at 1920 x 1080, card xenqv9jg; gradient type didn't matter)
        QPainter rq;
        QPainter* rp = &p;
        const qreal rs = 0.25;
        if (cacheOn)
        {
            const QSize sz(std::max(1, int(std::ceil(W * rs))), std::max(1, int(std::ceil(H * rs))));
            if (sunRays.size() != sz) sunRays = QImage(sz, QImage::Format_ARGB32_Premultiplied);
            sunRays.fill(Qt::transparent);
            rq.begin(&sunRays);
            rq.setRenderHint(QPainter::Antialiasing);
            rq.scale(rs, rs);
            rq.setPen(Qt::NoPen);
            rp = &rq;
        }
        for (int i = 0; i < 5; i++)
        {
            const Seed& sd = seeds[150 + i];
            const qreal ang = (22 + i * 13 + 4 * std::sin(t * 0.35 + sd.r[0] * 6.28)) * M_PI / 180;
            const qreal half = (2.2 + 2.6 * sd.r[1]) * M_PI / 180;
            const qreal glow = (0.10 + 0.06 * std::sin(t * (0.8 + sd.r[2]) + sd.r[3] * 6.28)) * a;
            QPainterPath ray;
            ray.moveTo(o);
            ray.lineTo(o + QPointF(std::cos(ang - half) * len, std::sin(ang - half) * len));
            ray.lineTo(o + QPointF(std::cos(ang + half) * len, std::sin(ang + half) * len));
            ray.closeSubpath();
            QRadialGradient g(o, len * 0.75);
            g.setColorAt(0.15, Alpha(Sunbeam, glow)); g.setColorAt(1, Alpha(Sunbeam, 0));
            rp->fillPath(ray, g);
            drawn++;
        }
        if (cacheOn)
        {
            rq.end();
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(QRectF(0, 0, W, H), sunRays);
            p.restore();
        }
        // heat shimmer: faint wavy lines rising off the bottom
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 4; i++)
        {
            const Seed& sd = seeds[155 + i];
            const qreal rise = std::fmod(t * 0.05 + sd.r[0], 1.0);
            const qreal y = H * (0.98 - 0.22 * rise);
            QPainterPath w;
            const int steps = 24;
            for (int j = 0; j <= steps; j++)
            {
                const qreal x = W * j / steps;
                const qreal yy = y + k * 3 * std::sin(j * 0.9 + t * (2.4 + sd.r[1]) + sd.r[2] * 6.28);
                if (j == 0) w.moveTo(x, yy); else w.lineTo(x, yy);
            }
            p.setPen(QPen(Alpha(Sunbeam, 0.11 * a * std::sin(rise * M_PI)), std::max<qreal>(1, k * 1.5)));
            p.drawPath(w);
            drawn++;
        }
        p.setPen(Qt::NoPen);
    }

    for (int i = 0; i < n; i++)
    {
        const qreal* r = seeds[base + i].r;
        switch (s)
        {
        case 2:   // autumn: leaves blown round, left to right, spinning and flipping over
        case 0:   // spring: petals drifting down and to the right, fluttering
        {
            const bool leaf = s == 2;
            const qreal vx = leaf ? 0.09 + 0.09 * r[1] : 0.04 + 0.05 * r[1];   // window widths a second
            const qreal vy = leaf ? 0.05 + 0.06 * r[2] : 0.05 + 0.04 * r[2];   // heights a second
            // gusts: the whole wind swells and drops, each leaf swirls on a loop of its own
            const qreal gust = (leaf ? 0.05 : 0.025) * std::sin(t * 0.9 + r[6] * 6.28) + (leaf ? 0.035 : 0.02) * std::sin(t * (1.6 + r[3]) + r[4] * 6.28);
            const qreal x = Wrap(r[0] + vx * t + gust, 0.08);
            const qreal y = Wrap(r[5] + vy * t + (leaf ? 0.04 : 0.025) * std::cos(t * (1.3 + r[4]) + r[3] * 6.28), 0.08);
            const qreal size = k * (front ? (leaf ? 17 + 9 * r[7] : 11 + 5 * r[7]) : (leaf ? 8 + 6 * r[7] : 6 + 4 * r[7]));
            const qreal spin = (r[2] > 0.5 ? 1 : -1) * (leaf ? 70 + 110 * r[1] : 40 + 60 * r[1]);
            const qreal flip = std::cos(t * (1.6 + 2.2 * r[3]) + r[0] * 6.28);
            p.save();
            p.translate(x * W, y * H);
            p.rotate(r[4] * 360 + spin * t);
            p.scale(size * (0.25 + 0.75 * std::abs(flip)), size);
            QColor col = leaf ? LeafTints[int(r[6] * 4) & 3] : PetalTints[int(r[6] * 4) & 3];
            if (flip < 0) col = col.darker(leaf ? 125 : 108);   // its back
            const qreal op = (front ? 0.92 : 0.62) * a * over(x * W, y * H);
            p.setBrush(Alpha(col, op));
            p.drawPath(leaf ? LeafPath() : PetalPath());
            if (leaf && front)   // the midrib
            {
                p.setPen(QPen(Alpha(col.darker(150), op), 0.07));
                p.drawLine(QPointF(0, 0.62), QPointF(0, -0.75));
                p.setPen(Qt::NoPen);
            }
            p.restore();
            drawn++;
            break;
        }
        case 3:   // winter: snow falling, swaying, the big flakes over the card turning slowly
        {
            const qreal vy = front ? 0.09 + 0.07 * r[2] : 0.04 + 0.06 * r[2];
            const qreal x = Wrap(r[0] - 0.015 * t + 0.02 * std::sin(t * (0.6 + 0.8 * r[3]) + r[4] * 6.28), 0.03);
            const qreal y = Wrap(r[5] + vy * t, 0.03);
            const QColor col = SnowTints[r[6] < 0.7 ? 0 : 1];
            const QPointF at(x * W, y * H);
            if (front && i < 10)   // a crystal
            {
                const qreal size = k * (6 + 5 * r[7]);
                p.save();
                p.translate(at);
                p.rotate(r[1] * 60 + (r[2] > 0.5 ? 1 : -1) * 25 * t);
                p.setPen(QPen(Alpha(col, 0.75 * a * over(at.x(), at.y())), std::max<qreal>(1, k * 1.4), Qt::SolidLine, Qt::RoundCap));
                for (int j = 0; j < 3; j++)
                {
                    p.drawLine(QPointF(-size, 0), QPointF(size, 0));
                    p.drawLine(QPointF(size * 0.55, 0), QPointF(size * 0.8, size * 0.22));
                    p.drawLine(QPointF(size * 0.55, 0), QPointF(size * 0.8, -size * 0.22));
                    p.drawLine(QPointF(-size * 0.55, 0), QPointF(-size * 0.8, size * 0.22));
                    p.drawLine(QPointF(-size * 0.55, 0), QPointF(-size * 0.8, -size * 0.22));
                    p.rotate(60);
                }
                p.restore();
            }
            else
            {
                const qreal rad = k * (front ? 2.6 + 2.2 * r[7] : 1.0 + 1.6 * r[7]);
                p.setBrush(Alpha(col, (front ? 0.55 : 0.45 + 0.35 * r[1]) * a * over(at.x(), at.y())));
                p.drawEllipse(at, rad, rad);
            }
            drawn++;
            break;
        }
        default:  // summer: fireflies wandering in the lower part, glowing on and off
        {
            const qreal x = Wrap(r[0] + 0.012 * t * (r[1] - 0.5) + 0.05 * std::sin(t * (0.35 + 0.4 * r[1]) + r[2] * 6.28), 0.02);
            const qreal y = (front ? 0.45 : 0.30) + (front ? 0.5 : 0.65) * r[3] + 0.05 * std::sin(t * (0.45 + 0.35 * r[4]) + r[5] * 6.28)
                          - 0.02 * t * r[6];
            const qreal blink = std::pow(0.5 + 0.5 * std::sin(t * (1.4 + 1.8 * r[1]) + r[0] * 20), 2.0);
            const QPointF at(x * W, Wrap(y, 0.02) * H);
            const qreal op = (0.25 + 0.75 * blink) * a * over(at.x(), at.y());
            const qreal glow = k * (front ? 16 + 8 * r[7] : 9 + 6 * r[7]);
            if (!cacheOn)
            {
                QRadialGradient g(at, glow);
                g.setColorAt(0, Alpha(Firefly, 0.55 * op)); g.setColorAt(0.35, Alpha(Firefly, 0.18 * op)); g.setColorAt(1, Alpha(Firefly, 0));
                p.setBrush(g);
                p.drawEllipse(at, glow, glow);
            }
            else   // the same glow, drawn once as a picture (a radial gradient a firefly was the summer's cost)
            {
                if (fireflyGlow.isNull())
                {
                    fireflyGlow = QImage(96, 96, QImage::Format_ARGB32_Premultiplied);
                    fireflyGlow.fill(Qt::transparent);
                    QPainter q(&fireflyGlow);
                    q.setRenderHint(QPainter::Antialiasing);
                    QRadialGradient g(QPointF(48, 48), 48);
                    g.setColorAt(0, Alpha(Firefly, 0.55)); g.setColorAt(0.35, Alpha(Firefly, 0.18)); g.setColorAt(1, Alpha(Firefly, 0));
                    q.setPen(Qt::NoPen);
                    q.setBrush(g);
                    q.drawEllipse(QPointF(48, 48), 48, 48);
                }
                const qreal o0 = p.opacity();
                p.setOpacity(o0 * std::min<qreal>(1, op));
                p.drawImage(QRectF(at.x() - glow, at.y() - glow, glow * 2, glow * 2), fireflyGlow);
                p.setOpacity(o0);
            }
            p.setBrush(Alpha(FireflyCore, op));
            const qreal core = k * (front ? 2.4 : 1.6);
            p.drawEllipse(at, core, core);
            drawn++;
            break;
        }
        }
    }
    p.restore();
    return drawn;
}

void PlaceBanner::paintSeason(QPainter& p, int winW, int winH)
{
    // the canvas: the menu screens' area, but the card's own scale (a 680 x 576 design: it keeps the
    // card big on a sideways phone and fits an upright one's width)
    MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone);
    c.k = std::max<qreal>(0.1, std::min(c.area.width() / 680.0, c.area.height() / 576.0));
    const MenuStyle::Theme th = MenuStyle::ForPlayer(rosa);
    const qreal e = seasonClock.elapsed() / 1000.0;
    const qreal a = EaseOut(e / SeasonIn) * (1 - Clamp01((e - seasonOutAt) / SeasonOut));
    if (a <= 0) { seasonParticles = 0; return; }
    const int s = seasonCardSeason & 3;
    const QColor sc = SeasonColour(s);
    static const bool cacheOn = !getenv("IRON_NO_SEASON_CACHE");
    QElapsedTimer part;
    part.start();
    double partMs[4] = {0, 0, 0, 0};
    auto lap = [&](int i) { partMs[i] = part.nsecsElapsed() / 1e6; part.restart(); };
    p.save();
    // the backdrop: the page colour with a breath of the season's colour round the middle (summer:
    // + the sun's glow in the top-left corner); cached as one picture per window size and season
    auto paintBackdrop = [&](QPainter& q, qreal alpha) {
        QRadialGradient g(QPointF(winW / 2.0, winH * 0.42), std::max(winW, winH) * 0.75);
        g.setColorAt(0, Mix(sc, QColor(29, 36, 54), 0.16)); g.setColorAt(0.65, Duo::Bg); g.setColorAt(1, Duo::Bg);
        q.fillRect(QRectF(0, 0, winW, winH), g);
        if (s == 1 && alpha > 0)
        {
            QRadialGradient sun(QPointF(winW * 0.12, -winH * 0.08), std::max(winW, winH) * 0.55);
            sun.setColorAt(0, Alpha(Sunbeam, 0.30 * alpha)); sun.setColorAt(0.5, Alpha(Sunbeam, 0.08 * alpha)); sun.setColorAt(1, Alpha(Sunbeam, 0));
            q.fillRect(QRectF(0, 0, winW, winH), sun);
        }
    };
    if (!cacheOn)
    {
        p.setOpacity(a);
        paintBackdrop(p, 0);
        p.setOpacity(1);
    }
    else
    {
        const qreal dpr = std::max<qreal>(1, p.transform().m11());
        const QString key = QString("%1x%2|%3|%4").arg(winW).arg(winH).arg(s).arg(dpr, 0, 'f', 3);
        if (key != seasonBackKey)
        {
            seasonBackKey = key;
            seasonBack = QImage(std::max(1, int(std::ceil(winW * dpr))), std::max(1, int(std::ceil(winH * dpr))), QImage::Format_ARGB32_Premultiplied);
            seasonBack.setDevicePixelRatio(dpr);
            seasonBack.fill(Duo::Bg);
            QPainter q(&seasonBack);
            q.scale(dpr, dpr);
            paintBackdrop(q, 1);
        }
        p.setOpacity(a);
        p.drawImage(QRectF(0, 0, winW, winH), seasonBack);
        p.setOpacity(1);
    }
    lap(0);
    
    // the card: rises 18 units and settles in as it fades in
    const qreal rise = 1 - EaseOut(e / 0.6);
    const qreal cw = 560, ch = 330;
    const QPointF mid = c.area.center();
    const QRectF card(mid.x() - c.u(cw) / 2, mid.y() - c.u(ch) / 2 + c.u(18) * rise, c.u(cw), c.u(ch));
    int drawn = paintSeasonParticles(p, winW, winH, c.k, e, false, a, card);
    lap(1);
    p.setOpacity(a);
    MenuStyle::Panel(p, c, card, th);
    // a soft glow of the season's colour at the card's top, under the emblem
    {
        QRadialGradient g(QPointF(card.center().x(), card.top() + c.u(10)), c.u(220));
        g.setColorAt(0, Alpha(sc, 0.16)); g.setColorAt(1, Alpha(sc, 0));
        QPainterPath clip;
        clip.addRoundedRect(card.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), c.u(18), c.u(18));
        p.save();
        p.setClipPath(clip);
        p.fillRect(card, g);
        p.restore();
    }
    const qreal cx = card.center().x(), top = card.top();
    // the emblem: a round badge in the season's colour, its icon breathing gently
    {
        const qreal pop = EaseOut((e - 0.15) / 0.5);
        const qreal r = c.u(30) * (0.85 + 0.15 * pop);
        const QPointF ec(cx, top + c.u(60));
        p.setPen(QPen(sc, std::max<qreal>(1, c.u(2))));
        p.setBrush(Mix(sc, Duo::Card, 0.18));
        p.drawEllipse(ec, r, r);
        p.save();
        p.translate(ec);
        const qreal sway = s == 1 ? e * 12 : (s == 3 ? e * 8 : 6 * std::sin(e * 2.2));   // the sun / flake turn, leaf / blossom rock
        p.rotate(sway);
        const qreal ik = c.u(1.55) * (1 + 0.04 * std::sin(e * 3));
        p.scale(ik, ik);
        p.translate(-12, -12);
        p.setPen(QPen(Duo::Pastel, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(s == 1 ? Alpha(sc, 0.6) : QBrush(Qt::NoBrush));
        p.drawPath(SeasonIcon(s));
        p.restore();
    }
    // "THE SEASON HAS CHANGED", then the word: letters closing in from 18 to 8, a glow in the colour
    SetFont(p, c, 12, 2);
    p.setPen(Duo::Dim);
    p.drawText(QRectF(card.left(), top + c.u(102), card.width(), c.u(20)), Qt::AlignCenter, "THE SEASON HAS CHANGED");
    const qreal track = EaseOut(e / 1.0);
    SetFont(p, c, 56, 18 - 10 * track);
    const QString word = QString(SeasonWords[s]).toUpper();
    const QRectF wr(card.left() - c.u(40), top + c.u(124), card.width() + c.u(80), c.u(64));
    auto paintWord = [&](QPainter& q, const QRectF& r) {
        for (int i = 0; i < 8; i++)
        {
            const qreal ang = i * M_PI / 4, rad = c.u(3.5);
            q.setPen(Alpha(sc, 0.22));
            q.drawText(r.translated(std::cos(ang) * rad, std::sin(ang) * rad), Qt::AlignCenter, word);
        }
        q.setPen(QColor(0, 0, 0, 150));
        q.drawText(r.translated(c.u(2), c.u(3)), Qt::AlignCenter, word);
        q.setPen(Duo::Pastel);
        q.drawText(r, Qt::AlignCenter, word);
    };
    if (!cacheOn || track < 1)   // (the letters still close in: drawn as they are)
        paintWord(p, wr);
    else   // settled: one picture of the word and its glow, drawn at the card's place
    {
        const qreal dpr = std::max<qreal>(1, p.transform().m11());
        const QString key = word + "|" + sc.name() + "|" + QString::number(c.k, 'f', 4) + "|" + QString::number(dpr, 'f', 3) + "|" + p.font().family();
        const qreal m = c.u(8);
        if (key != seasonWordKey)
        {
            seasonWordKey = key;
            seasonWord = QImage(std::max(1, int(std::ceil((wr.width() + 2 * m) * dpr))), std::max(1, int(std::ceil((wr.height() + 2 * m) * dpr))),
                                QImage::Format_ARGB32_Premultiplied);
            seasonWord.setDevicePixelRatio(dpr);
            seasonWord.fill(Qt::transparent);
            QPainter q(&seasonWord);
            q.setRenderHints(p.renderHints());
            q.scale(dpr, dpr);
            q.setFont(p.font());
            paintWord(q, QRectF(m, m, wr.width(), wr.height()));
        }
        p.drawImage(QPointF(wr.left() - m, wr.top() - m), seasonWord);
    }
    // the rule (Duotone's blue to pink) growing from the middle
    {
        const qreal grow = EaseOut((e - 0.2) / 0.8), rw = c.u(380) * grow;
        QLinearGradient lg(cx - rw / 2, 0, cx + rw / 2, 0);
        lg.setColorAt(0, Alpha(Duo::Blue, 0)); lg.setColorAt(0.35, Duo::Blue); lg.setColorAt(0.65, Duo::Pink); lg.setColorAt(1, Alpha(Duo::Pink, 0));
        p.fillRect(QRectF(cx - rw / 2, top + c.u(200), rw, c.u(3)), lg);
    }
    SetFont(p, c, 16);
    p.setPen(Duo::Text);
    p.drawText(QRectF(card.left(), top + c.u(218), card.width(), c.u(24)), Qt::AlignCenter, "Some wild Pokémon change with the season");
    p.setPen(Duo::Dim);
    p.drawText(QRectF(card.left(), top + c.u(242), card.width(), c.u(24)), Qt::AlignCenter,
               phone ? "The Route Pokédex shows what lives where now" : "The Route Pokédex (P) shows what lives where now");
    // the key hint, centred at the card's foot
    {
        SetFont(p, c, 12);
        const QString hint = phone ? "Continue (or tap)" : "Continue";
        const qreal hw = QFontMetricsF(p.font()).horizontalAdvance(hint);
        const qreal total = c.u(22 + 8) + hw;
        const QRectF kb(cx - total / 2, card.bottom() - c.u(44), c.u(22), c.u(20));
        p.setPen(QPen(Duo::Line, std::max<qreal>(1, c.u(1))));
        p.setBrush(Duo::Card2);
        p.drawRoundedRect(kb, c.u(6), c.u(6));
        p.setPen(Duo::Text);
        p.drawText(kb, Qt::AlignCenter, "A");
        p.setPen(Duo::Dim);
        p.drawText(QRectF(kb.right() + c.u(8), kb.top(), hw + c.u(4), kb.height()), Qt::AlignLeft | Qt::AlignVCenter, hint);
    }
    p.setOpacity(1);
    lap(2);
    drawn += paintSeasonParticles(p, winW, winH, c.k, e, true, a, card);
    lap(3);
    seasonParticles = drawn;
    for (int i = 0; i < 4; i++) seasonPartSum[s][i] += partMs[i];
    seasonPartN[s]++;
    p.restore();
}

void PlaceBanner::paintToast(QPainter& p, int winW, int winH)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone);
    const qreal e = toastClock.elapsed() / 1000.0;
    const qreal a = EaseOut(e / ToastIn) * (1 - Clamp01((e - ToastOutAt) / ToastOut));
    if (a <= 0) return;
    const QColor partner = MenuStyle::ForPlayer(!rosa).you;
    SetFont(p, c, 16);
    QFontMetricsF fm(p.font());
    const QString arrow = "  →  ";
    const qreal w = c.u(14 + 18 + 10) + fm.horizontalAdvance(toastName + arrow + toastPlace) + c.u(14), h = c.u(44);
    // desk: top right; phone: top centre under the TOUCH button (below a band if one is up)
    QRectF r = phone ? QRectF(c.area.center().x() - w / 2, c.area.top() + c.u(cur.valid ? 200 : 72), w, h)
                     : QRectF(c.area.right() - c.u(16) - w, c.area.top() + c.u(16), w, h);
    r.translate(0, -c.u(12) * (1 - EaseOut(e / ToastIn)));
    p.save();
    p.setOpacity(a);
    p.setPen(QPen(Duo::Line, c.u(2)));
    p.setBrush(Alpha(Duo::Panel, 0.94));
    p.drawRoundedRect(r.adjusted(c.u(1), c.u(1), -c.u(1), -c.u(1)), c.u(12), c.u(12));
    p.setPen(Qt::NoPen);
    p.setBrush(partner);
    p.drawEllipse(QRectF(r.left() + c.u(14), r.center().y() - c.u(9), c.u(18), c.u(18)));
    qreal x = r.left() + c.u(42);
    auto part = [&](const QString& s, const QColor& col) {
        p.setPen(col);
        p.drawText(QRectF(x, r.top(), fm.horizontalAdvance(s) + c.u(2), h), Qt::AlignLeft | Qt::AlignVCenter, s);
        x += fm.horizontalAdvance(s);
    };
    part(toastName, Duo::Text);
    part(arrow, Duo::Dim);
    part(toastPlace, Duo::Pastel);
    p.restore();
}

bool PlaceBanner::hitTier(int x, int y) const
{
    return cur.valid && cur.fresh > 0 && !tierRect.isEmpty() && tierRect.adjusted(-6, -6, 6, 6).contains(x, y);
}

QJsonObject PlaceBanner::state() const
{
    auto rect = [](const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; };
    QJsonObject o{{"enabled", on}, {"work", int(workAddr)}, {"game_state", gameState}, {"game_band", gameBand},
                  {"hiding", hidingSet}, {"shown", cur.valid}, {"zone", cur.zone}, {"name", cur.name},
                  {"kind", cur.kindWord}, {"dungeon", cur.valid && cur.kind == KDungeon}, {"season", cur.season},
                  {"weather", cur.weather}, {"fresh", cur.fresh}, {"partner", cur.partner},
                  {"levels", QJsonArray::fromStringList(cur.levels)}, {"held", held.zone},
                  {"elapsed", cur.valid ? elapsed() : -1.0}, {"count", shownCount}, {"tier", rect(tierRect)},
                  {"band", rect(bandRect)}, {"season_band", rect(seasonBandRect)}, {"window", QJsonArray{lastW, lastH}},
                  {"season_card", seasonShown}, {"season_card_season", seasonCardSeason},
                  {"season_card_elapsed", seasonShown ? seasonClock.elapsed() / 1000.0 : -1.0},
                  {"season_card_forced", seasonShown && seasonForced}, {"season_card_hold", seasonShown && seasonOutAt > 1e8},
                  {"season_particles", seasonShown ? seasonParticles : 0},
                  {"season_effect", SeasonEffect[seasonCardSeason & 3]},
                  {"style", !cur.valid ? "" : cur.kind == KDungeon ? "dungeon" : "lettering"},
                  {"stats", QJsonArray{cur.kinds, cur.seenN, cur.caughtN, cur.fresh}}, {"dex_read", cur.dexRead},
                  {"toast", toastClock.isValid()}, {"toast_text", toastName + " -> " + toastPlace}, {"toast_count", toastCount},
                  {"phone", phone}, {"rosa", rosa}, {"own", ownTrigger}, {"names_hidden", namesHidden}, {"hidden_frames", hiddenFrames},
                  {"cut_for_choice", cutForChoice},
                  {"paint_ms", QJsonObject{{"lettering", avgPaint(PaintedLettering)}, {"season", avgPaint(PaintedSeason)}, {"dungeon", avgPaint(PaintedDungeon)},
                                          {"lettering_max", paintMax[PaintedLettering]}, {"season_max", paintMax[PaintedSeason]},
                                          {"n", QJsonArray{paintN[PaintedLettering], paintN[PaintedSeason], paintN[PaintedDungeon]}},
                                          {"season_parts", [this] {   // per season: average ms of backdrop, back particles, card, front particles
                                               QJsonArray a;
                                               for (int s = 0; s < 4; s++)
                                               {
                                                   QJsonArray r;
                                                   for (int i = 0; i < 4; i++) r.append(seasonPartN[s] ? seasonPartSum[s][i] / seasonPartN[s] : 0.0);
                                                   r.append(seasonPartN[s]);
                                                   a.append(r);
                                               }
                                               return a;
                                           }()}}},
                  {"dbg_ps", int(dbgPs)}, {"dbg_field", int(dbgField)}, {"dbg_work", int(dbgWork)}};
    return o;
}
