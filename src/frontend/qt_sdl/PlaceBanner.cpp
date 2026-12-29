// Duotone: the place-name banners (see PlaceBanner.h).

#include "PlaceBanner.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>

#include "DsRam.h"
#include "GameData.h"
#include "MenuScreens.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PokeSprite.h"
#include "RouteDex.h"
#include "RouteDexTier.h"
#include "PlaceBannerParts.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
// the heap block's name sits 0x1C or 0x18 bytes before its data (TextUIShared.h HeapNameToData),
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

const char* SeasonEffect[4] = {"petals", "fireflies", "leaves", "snow"};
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
    awaited = 0;
    if (DungeonAccent(zone).isValid() && !partyKnown(f)) held = {zone, season, HeldFrames};
    else start(zone, season, f, false);
}

void PlaceBanner::awaitTitle(int zone)
{
    if (zone != lastZone)
    {
        // (a room with the name of the one before it gets no band)
        const bool entered = DungeonAccent(zone).isValid() && (lastZone < 0 || PlaceOf(zone) != PlaceOf(lastZone));
        awaited = entered ? AwaitedFrames : 0;
        lastZone = zone;
    }
    else if (awaited > 0) awaited--;
    if (namesHidden) awaited = 0;
}

bool PlaceBanner::dungeonTitleUp() const
{
    return on && ((cur.valid && cur.kind == KDungeon) || held.zone >= 0 || awaited > 0);
}

bool PlaceBanner::stepHeld(const Frame& f)
{
    if (held.zone < 0) return false;
    // a battle, a menu screen, another map, a choice or a talk: the card isn't wanted any more
    if (!on || !f.field || f.choiceUp || f.talkUp || !f.playerState || Rd16(nowNds, f.playerState) != held.zone) { held = Held(); return false; }
    if (!partyKnown(f) && --held.frames > 0) return false;
    const Held h = held;
    held = Held();
    start(h.zone, h.season, f, false);
    return true;
}

bool PlaceBanner::update(NDS* nds, const Frame& f)
{
    bool changed = false;
    if (nds->NumFrames < nowFrame) { clock.invalidate(); seasonClock.invalidate(); toastClock.invalidate(); toastGap.invalidate(); cur.valid = false; seasonShown = false; held = Held(); lastZone = -1; awaited = 0; }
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

    if (ps) awaitTitle(Rd16(nds, ps));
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
        // scene that hides place names: back in another place at its end, the notice is dropped; nor
        // during a talk, which would cut it)
        if (!f.field || !w || gameState != 0 || namesHidden || f.talkUp) pendingFrames = 0;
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
    if (cur.valid && f.field && f.talkUp) { cur.valid = false; cutForTalk++; changed = true; }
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

void PlaceBanner::paint(QPainter& p, int winW, int winH, bool keep)
{
    const RomArt* art = sideways.at(QSizeF(winW, winH), phone, keep);
    tierRect = bandRect = seasonBandRect = QRectF();
    lastW = winW; lastH = winH;
    if (!on) return;
    p.save();
    if (art)
    {
        p.setRenderHint(QPainter::Antialiasing, false);
        paintLook(p, winW, winH, *art);
        p.restore();
        return;
    }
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
                  {"look", sideways.now(phone) != nullptr},
                  {"style", !cur.valid ? "" : cur.kind == KDungeon ? "dungeon" : "lettering"},
                  {"stats", QJsonArray{cur.kinds, cur.seenN, cur.caughtN, cur.fresh}}, {"dex_read", cur.dexRead},
                  {"toast", toastClock.isValid()}, {"toast_text", toastName + " -> " + toastPlace}, {"toast_count", toastCount},
                  {"phone", phone}, {"rosa", rosa}, {"own", ownTrigger}, {"names_hidden", namesHidden}, {"hidden_frames", hiddenFrames},
                  {"cut_for_choice", cutForChoice},
                  {"cut_for_talk", cutForTalk},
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
