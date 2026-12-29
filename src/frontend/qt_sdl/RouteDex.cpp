// Duotone: route Pokedex overlay (see RouteDex.h).

#include "RouteDex.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <fstream>
#include <QApplication>
#include <QMetaObject>
#include "GameData.h"
#include "NDS.h"
#include "IRONSAVE_reader.h"
#include "IRONZONE_reader.h"
#include "PanelStyle.h"
#include "UnovaMap.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
const u32 BtnSelect = 1 << 2, BtnL = 1 << 9;
const int ToastFrames = 330;   // about 5.5 seconds
const int ToastDelay = 24, ToastSlide = 14;   // frames before it slides in; frames of a slide (in, then out)
// Our own dungeons on the map, by their entrances (src/areas/<name>.json "join"): the Woods'
// steps are at the Ranch's west edge, the Grotto's mouth on Route 20's riverbank.
// Their trainers come back with each badge, which clears the beaten flags: revealedFlag is set by
// the game's code (run_reopen.h) when all of them had been beaten (src/areas/<name>.json "revealed_flag").
struct OurPlace { int zone, nearZone, dx, dy, revealedFlag; };
const OurPlace OurPlaces[] = {{220, 444, -11, -8, 0x248}, {221, 446, 6, 9, 0x254}};

u32 Rd32(NDS* nds, u32 a) { u32 v; memcpy(&v, nds->MainRAM + (a & nds->MainRAMMask), 4); return v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; memcpy(&v, nds->MainRAM + (a & nds->MainRAMMask), 2); return v; }
bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }

// Gen 5 seasons follow the month: Jan / May / Sep spring, then summer, autumn, winter.
int CurrentSeason()
{
    std::time_t t = std::time(nullptr);
    std::tm* lt = std::localtime(&t);
    return lt ? lt->tm_mon % 4 : 0;
}
}

void RouteDex::sync()
{
    zones.clear();
    placeFiles.clear();
    zoneTrainers.clear();
    encounters.clear();
    const std::vector<int32_t> zl = GameData::List(DUO_LIST_ZONES);   // (zone, encounter file) per Z line
    for (size_t i = 0; i + 1 < zl.size(); i += 2)
    {
        const int zone = zl[i], encFile = zl[i + 1];
        const std::string name = GameData::Text(DUO_TEXT_ZONE_PLACE, zone).toStdString();
        zones[zone] = {encFile, name};
        if (encFile >= 0) placeFiles[name].insert(encFile);
        std::vector<int32_t> ids = GameData::List(DUO_LIST_ZONE_TRAINERS, zone);
        if (!ids.empty()) zoneTrainers[zone] = std::vector<int>(ids.begin(), ids.end());
    }
    for (int32_t file : GameData::List(DUO_LIST_ENCOUNTER_FILES))
    {
        std::vector<DuoEncounter> es(duo_data_encounters(u16(file), nullptr, 0));
        es.resize(std::min(es.size(), duo_data_encounters(u16(file), es.data(), es.size())));
        for (const DuoEncounter& e : es)
            if (e.method < 7) encounters[file].push_back({e.season, e.method, e.species, e.min_level, e.max_level, e.chance});
    }
}

void RouteDex::setSaveFile(const std::string& path)
{
    saveFile = path;
    loadSeen();
}

void RouteDex::loadSeen()
{
    seenLoaded = true;
    std::ifstream f(saveFile);
    std::string line;
    while (std::getline(f, line))
    {
        if (line.empty()) continue;
        // "@name" = a place walked through that has no wild Pokemon (a town): only the map lights
        // it. An older build reads it as a place it doesn't know and leaves it alone.
        if (line[0] == '@') visited.insert(line.substr(1));
        else { seen.insert(line); visited.insert(line); }
    }
}

void RouteDex::saveSeen() const
{
    if (saveFile.empty()) return;
    std::ofstream f(saveFile, std::ios::trunc);
    for (const std::string& s : seen) f << s << "\n";
    for (const std::string& s : visited) if (!seen.count(s)) f << "@" << s << "\n";
}

std::vector<RouteDex::Entry> RouteDex::entriesFor(int encFile) const
{
    std::vector<Entry> out;
    auto it = encounters.find(encFile);
    if (it == encounters.end()) return out;
    int season = CurrentSeason();
    bool seasonal = false;
    for (const Entry& e : it->second) if (e.season > 0) seasonal = true;
    if (!seasonal) season = 0;
    for (const Entry& e : it->second) if (e.season == season) out.push_back(e);
    std::stable_sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        return a.method != b.method ? a.method < b.method : a.chance > b.chance;
    });
    return out;
}

std::set<int> RouteDex::speciesIn(const std::string& place) const
{
    std::set<int> out;
    auto it = placeFiles.find(place);
    if (it == placeFiles.end()) return out;
    for (int f : it->second)
        for (const Entry& e : entriesFor(f)) out.insert(e.species);
    return out;
}

std::set<int> RouteDex::kindsIn(const std::string& place, const std::vector<u8>& flags) const
{
    std::set<int> out;
    auto it = placeFiles.find(place);
    if (it == placeFiles.end()) return out;
    const bool locked = !revealed(place, flags);
    for (int f : it->second)
        for (const Entry& e : entriesFor(f))
            if (!(e.method == 2 && locked)) out.insert(e.species);   // (method 2 = shaking grass / dust clouds)
    return out;
}

int RouteDex::readDex(NDS* nds, u32 ps, std::bitset<2048>& caught, std::bitset<2048>& seen)
{
    // (as MenuRouteDex::readDex.) The game's arrays: the Pokedex block = the event work + 0x1500;
    // +8 caught, then seen male / female x normal / shiny, 84 bytes each
    std::bitset<2048> gameCaught, gameSeen;
    bool game = false;
    const u32 ew = InRAM(ps) ? Rd32(nds, ps - 0x114 + 0x1AC) : 0;
    auto rd8 = [&](u32 a) { return nds->MainRAM[a & nds->MainRAMMask]; };
    if (InRAM(ew))
    {
        game = true;
        const u32 dex = ew + 0x1500;
        static const u32 SeenAt[4] = {0x5C, 0x104, 0xB0, 0x158};
        for (u32 b = 0; b < 84; b++)
        {
            const u8 cb = rd8(dex + 8 + b);
            u8 sb = 0;
            for (u32 at : SeenAt) sb |= rd8(dex + at + b);
            for (int k = 0; k < 8; k++)
            {
                if (cb >> k & 1) gameCaught[b * 8 + k + 1] = true;
                if (sb >> k & 1) gameSeen[b * 8 + k + 1] = true;
            }
        }
    }
    // our record: the mailbox "IRONSAVE" (state, block: src/mailboxes/IRONSAVE.json), records from +40
    // ({u16 id, u16 version, u32 length} + data, 4-aligned; +0x14 = bytes used); record 1 = caught,
    // then seen male / male shiny / female / female shiny, 256 bytes each
    auto live = [&](u32 a) { return InRAM(a) && Rd32(nds, a) == IronMailbox::Save::MagicA && Rd32(nds, a + 4) == IronMailbox::Save::MagicB && Rd32(nds, a + IronMailbox::Save::OffState) != 0; };
    if (!live(saveBox))
    {
        saveBox = 0;
        if (--saveScan <= 0)
        {
            saveScan = 120;
            const u32 size = nds->MainRAMMask + 1;
            for (u32 o = 0; o + IronMailbox::Save::Size <= size; o += 4)
                if (nds->MainRAM[o] == 'I' && live(0x02000000 + o)) { saveBox = 0x02000000 + o; break; }
        }
    }
    if (saveBox)
    {
        const u32 block = Rd32(nds, saveBox + IronMailbox::Save::OffBlock), used = InRAM(block) ? Rd32(nds, block + 0x14) : 0;
        for (u32 at = 40; used <= 0x10000 && at + 8 <= used;)
        {
            const u32 id = Rd16(nds, block + at), len = Rd32(nds, block + at + 4);
            if (id == 1 && len >= 5 * 256)
            {
                for (int bit = 0; bit < 2047; bit++)
                {
                    if (rd8(block + at + 8 + (bit >> 3)) >> (bit & 7) & 1) caught[bit + 1] = true;
                    for (int k = 1; k <= 4; k++) if (rd8(block + at + 8 + k * 256 + (bit >> 3)) >> (bit & 7) & 1) seen[bit + 1] = true;
                }
                return 1;
            }
            at += 8 + ((len + 3) & ~3u);
        }
    }
    if (!game) return 0;
    caught = gameCaught;
    seen = gameSeen;
    return 2;
}

bool RouteDex::dexCounts(NDS* nds, const std::function<bool(int)>& counted, int& seenCount, int& caughtCount)
{
    std::bitset<2048> caught, seenBits;
    if (!nds || !readDex(nds, playerState(nds), caught, seenBits)) return false;
    seenCount = caughtCount = 0;
    for (int sp = 1; sp < 2048; sp++)
        if ((seenBits[sp] || caught[sp]) && counted(sp)) { seenCount += seenBits[sp]; caughtCount += caught[sp]; }
    return true;
}

bool RouteDex::hasCaught(NDS* nds, int species)
{
    std::bitset<2048> caught, seenBits;
    if (!saveBox) saveScan = 0;   // (look for our record now: the game's own arrays know no species past 649)
    return nds && species > 0 && species < 2048 && readDex(nds, playerState(nds), caught, seenBits) && caught[species];
}

RouteDex::AreaStats RouteDex::areaStats(NDS* nds, const std::string& place)
{
    AreaStats s;
    const u32 ps = nds ? playerState(nds) : 0;
    std::vector<u8> flags;
    readFlags(nds, flags);
    const std::set<int> kinds = kindsIn(place, flags);
    s.kinds = int(kinds.size());
    if (kinds.empty()) return s;
    std::bitset<2048> caught, seenBits;
    s.dex = readDex(nds, ps, caught, seenBits) != 0;
    // the kinds of every other seen area (what the player may already know)
    std::set<int> elsewhere;
    for (const std::string& o : seen)
        if (o != place) for (int sp : kindsIn(o, flags)) elsewhere.insert(sp);
    for (int sp : kinds)
    {
        const bool c = sp > 0 && sp < 2048 && caught[sp];
        if (c) s.caught++;
        if (sp > 0 && sp < 2048 && (seenBits[sp] || c)) s.seen++;
        if (!c && !elsewhere.count(sp)) s.fresh++;
    }
    return s;
}

std::set<int> RouteDex::trainersOf(const std::string& place) const
{
    std::set<int> out;
    for (const auto& [zone, z] : zones)
        if (z.name == place)
        {
            auto it = zoneTrainers.find(zone);
            if (it != zoneTrainers.end()) out.insert(it->second.begin(), it->second.end());
        }
    return out;
}

std::vector<std::string> RouteDex::seenPlaces() const
{
    std::vector<std::string> out;
    for (const std::string& s : seen)
        if (placeFiles.count(s)) out.push_back(s);
    return out;
}

int RouteDex::readZone(NDS* nds)
{
    auto valid = [&](u32 a) {
        if (Rd32(nds, a) != IronMailbox::Zone::MagicA || Rd32(nds, a + 4) != IronMailbox::Zone::MagicB) return false;
        u32 ps = Rd32(nds, a + IronMailbox::Zone::OffPlayerState);
        return InRAM(ps) && zones.count(Rd16(nds, ps)) > 0;
    };
    if (mailbox && !valid(mailbox)) mailbox = 0;
    if (!mailbox)
    {
        if (scanDelay > 0) { scanDelay--; return -1; }
        scanDelay = 120;
        u32 size = nds->MainRAMMask + 1;
        for (u32 o = 0; o + IronMailbox::Zone::Size <= size; o += 4)
            if (valid(0x02000000 + o)) { mailbox = 0x02000000 + o; break; }
        if (!mailbox) return -1;
    }
    return Rd16(nds, Rd32(nds, mailbox + IronMailbox::Zone::OffPlayerState));
}

u32 RouteDex::playerState(NDS* nds) const
{
    if (!mailbox) return 0;
    u32 ps = Rd32(nds, mailbox + IronMailbox::Zone::OffPlayerState);
    return InRAM(ps) ? ps : 0;
}

void RouteDex::enterZone(int zone)
{
    auto it = zones.find(zone);
    if (it == zones.end() || it->second.encFile < 0) return;
    const std::string& place = it->second.name;
    if (seen.count(place)) return;
    std::set<int> known;
    for (const std::string& s : seen)
        for (int sp : speciesIn(s)) known.insert(sp);
    int fresh = 0;
    for (int sp : speciesIn(place)) if (!known.count(sp)) fresh++;
    seen.insert(place);
    visited.insert(place);
    saveSeen();
    if (fresh == 0) return;
    toastTitle = place;
    toastText = std::to_string(fresh) + " Pok\u00E9mon not seen in other areas";
    toastFrames = ToastFrames;
    freshCount = fresh;
    QMetaObject::invokeMethod(qApp, [] { QApplication::beep(); }, Qt::QueuedConnection);
}

// how far the toast is in with `left` frames to go: < 0 not shown (none, or still waiting), 0..1
// sliding in or out, 1 all in (before the ease: paintToast)
static qreal ToastProgress(int left)
{
    const int elapsed = ToastFrames - left;
    if (left <= 0 || elapsed < ToastDelay) return -1;
    return std::min({qreal(1), (elapsed - ToastDelay) / qreal(ToastSlide), left / qreal(ToastSlide)});
}

bool RouteDex::toastMoving() const
{
    // (against the last frame's: the frame a slide ends on is drawn too)
    return toastFrames > 0 && toastFrames < ToastFrames && ToastProgress(toastFrames) != ToastProgress(toastFrames + 1);
}

void RouteDex::track(NDS* nds, bool inBattle, bool namesHidden)
{
    if (toastFrames > 0) toastFrames--;

    // `namesHidden`: a scene of ours goes through other maps (GameFacts::placeNamesHidden): those
    // aren't visits (Playwright, 2026-12-17, card rt3xt7az: no seen, no fog, no beep; walking
    // there later is the first visit). The zone is taken once the scene is over.
    int z = readZone(nds);
    if (z >= 0 && z != curZone && !namesHidden)
    {
        curZone = z;
        if (!inBattle)
        {
            // every named place walked through, for the map (towns too); seen areas as before
            auto it = zones.find(z);
            if (it != zones.end() && !it->second.name.empty() && visited.insert(it->second.name).second && it->second.encFile < 0)
                saveSeen();
            enterZone(z);
        }
    }

    // The page itself is one of our menu screens now (MenuRouteDex.cpp, screen 40): P / Select + L /
    // the X menu's row only ask for it here; the shell opens it (takeOpenRequest).
    const bool toggle = toggleReq;
    toggleReq = false;
    if (!inBattle && toggle) askPage();
}

bool RouteDex::takeButtons(u32 held, u32 pressed, bool inBattle)
{
    if (inBattle || !(held & BtnSelect) || !(pressed & BtnL)) return false;
    askPage();
    return true;   // (Select + L: the game doesn't get that press)
}

void RouteDex::askPage()
{
    openReq = true;
    toastFrames = 0;
}

int RouteDex::Season() { return CurrentSeason(); }

// The new-area banner, in the style of the game's own place-name banner (save state 2 of
// 2026-11-19, Route 20): a solid black bar with a slanted edge, white text with a grey shadow
// (f8f8f8 / 707070), the tag in the season label's orange with a black outline. It sits under
// the game's top band (rows 0-31), slides in from the left after the game's banner has come
// down, and slides back out at the end. Drawn on the DS pixel grid, like the game's text.
void RouteDex::paintToast(QPainter& p, int w, int h)
{
    qreal t = ToastProgress(toastFrames);
    if (t < 0) return;
    t = 1 - (1 - t) * (1 - t);   // ease out

    const qreal sx = w / 256.0, sy = h / 192.0;
    const int unit = std::max(1, int(sy + 0.5));   // window pixels per font pixel
    QFont big = p.font(), small = p.font();
    PanelStyle::SetGameFont(big, 16 * unit);
    PanelStyle::SetGameFont(small, std::max(8, 16 * unit * 2 / 3));
    QFontMetricsF fb(big), fs(small);

    QString tag = "NEW", line = QString::fromStdString(toastText), hint = "P: Route Pokédex";
    QString place = QString::fromStdString(toastTitle);
    // width in DS pixels: tag, the text, the hint, padding, the slant
    qreal tagW = fb.horizontalAdvance(tag) / sx, lineW = fb.horizontalAdvance(line) / sx;
    qreal barW = std::min<qreal>(250, 8 + tagW + 6 + lineW + 14);
    const qreal y0 = 34, y1 = 62, slant = 10;
    qreal x0 = -barW * (1 - t);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    QPolygonF bar;
    bar << QPointF(x0 * sx, y0 * sy) << QPointF((x0 + barW) * sx, y0 * sy)
        << QPointF((x0 + barW - slant) * sx, y1 * sy) << QPointF(x0 * sx, y1 * sy);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    p.drawPolygon(bar);

    auto shadowed = [&](const QFont& f, const QString& s, QPointF pos, const QColor& c, const QColor& shade, bool outline) {
        p.setFont(f);
        if (outline)
        {
            for (int dx = -1; dx <= 1; dx++)
                for (int dy = -1; dy <= 1; dy++)
                    if (dx || dy) { p.setPen(shade); p.drawText(pos + QPointF(dx * unit, dy * unit), s); }
        }
        else { p.setPen(shade); p.drawText(pos + QPointF(unit, unit), s); }
        p.setPen(c);
        p.drawText(pos, s);
    };
    qreal base1 = (y0 + 3) * sy + fb.ascent() - fb.descent() / 2;
    qreal x = (x0 + 8) * sx;
    shadowed(big, tag, QPointF(x, base1), QColor(0xe0, 0x88, 0x40), Qt::black, true);
    x += fb.horizontalAdvance(tag) + 6 * sx;
    shadowed(big, line, QPointF(x, base1), QColor(0xf8, 0xf8, 0xf8), QColor(0x70, 0x70, 0x70), false);
    qreal base2 = (y0 + 16) * sy + fs.ascent();
    shadowed(small, place + QString::fromUtf8("  ·  ") + hint, QPointF((x0 + 8) * sx, base2),
             QColor(0xb8, 0xd0, 0xd0), QColor(0x30, 0x30, 0x30), false);
    p.restore();
}

// ---- the fog of war (RouteDex.h) ---------------------------------------------------------------

bool RouteDex::readFlags(NDS* nds, std::vector<u8>& out) const
{
    out.assign(FlagBytes, 0);
    const u32 ps = nds ? playerState(nds) : 0;
    const u32 ew = InRAM(ps) ? Rd32(nds, ps - 0x114 + 0x1AC) : 0;
    if (!InRAM(ew)) return false;
    for (int i = 0; i < FlagBytes; i++) out[i] = nds->MainRAM[(ew + FlagsAt + i) & nds->MainRAMMask];
    return true;
}

bool RouteDex::gameRecord(int arriveFlag, const std::string& name, const std::vector<u8>& flags) const
{
    if (FlagSet(flags, arriveFlag)) return true;
    for (int id : trainersOf(name)) if (FlagSet(flags, 0x5F0 + id)) return true;
    return revealedBefore(name, flags);
}

bool RouteDex::revealedBefore(const std::string& place, const std::vector<u8>& flags) const
{
    for (const OurPlace& o : OurPlaces)
        if (placeName(o.zone) == place && FlagSet(flags, o.revealedFlag)) return true;
    return false;
}

bool RouteDex::revealed(const std::string& place, const std::vector<u8>& flags) const
{
    if (revealedBefore(place, flags)) return true;
    for (int id : trainersOf(place)) if (!FlagSet(flags, 0x5F0 + id)) return false;
    return true;
}

void RouteDex::addOurPlaces(UnovaMap& map) const
{
    if (!map.ok()) return;
    for (const OurPlace& o : OurPlaces)
    {
        if (!zones.count(o.zone)) continue;
        bool there = false;
        for (const UnovaMap::Place& pl : map.places()) there = there || (pl.ours && pl.zone == o.zone);
        if (!there) map.addPlace(o.zone, o.nearZone, o.dx, o.dy, UnovaMap::PlaceKind);
    }
}

std::vector<bool> RouteDex::reached(const UnovaMap& map, const std::vector<std::string>& names, const std::vector<bool>& game,
                                    std::string& lastHere, int& here)
{
    const size_t n = std::min(names.size(), map.places().size());
    std::vector<bool> out(n, false);
    auto z = zones.find(curZone);
    const std::string hereName = z != zones.end() ? z->second.name : std::string();
    here = -1;
    for (size_t i = 0; i < n; i++)
    {
        const std::string& name = names[i];
        if (name.empty()) continue;
        if (i < game.size() && game[i]) noteVisited(name);
        out[i] = visited.count(name) > 0;
        if (!hereName.empty() && name == hereName) { here = int(i); out[i] = true; lastHere = name; }
    }
    for (size_t i = 0; i < n; i++)
    {
        if (names[i].empty() || out[i] || map.places()[i].kind != UnovaMap::Route) continue;
        int lit = 0;
        for (int k : map.routeEnds(int(i))) if (size_t(k) < n && out[k]) lit++;
        if (lit >= 2) out[i] = true;
    }
    if (here < 0 && !lastHere.empty())
        for (size_t i = 0; i < n; i++)
            if (names[i] == lastHere) { here = int(i); break; }
    return out;
}
