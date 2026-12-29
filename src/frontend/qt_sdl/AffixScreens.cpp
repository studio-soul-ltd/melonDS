/*
    Duotone: a Pokemon's rarity and affixes on the summary and party screens (GPL-3.0, same as
    melonDS). What, why and the RAM facts: AffixScreens.h.
*/
#include "AffixScreens.h"
#include "AffixStats.h"

#include <QFontMetricsF>
#include <QJsonArray>
#include <QPainterPath>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "AffixHelp.h"
#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "MenuScreens.h"
#include "DsRam.h"
#include "PanelStyle.h"
#include "SpriteCredits.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "Wardrobe.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
// --- RAM ------------------------------------------------------------------------------------
// The game's heap: a block in use has the u16 0x5544 at its header, its source file's name 0x14
// after it, and its data 0x18 or 0x1C after the name (as TextUI's HeapBlockUsed).
const u32 HeapNameToData[2] = {0x1C, 0x18}, HeapNameFromHeader = 0x14;
const u16 HeapUsed = 0x5544;
const char ProcsysName[] = "procsys.c", StaSubName[] = "p_sta_sub.c", PlateName[] = "plist_plate.c";
const char BoxSeqName[] = "box2_seq.c", BoxSaveName[] = "box_savedata.c";
// the PC's box screen (AffixScreens.h): proc +0x00 set-up, +0x2C work, u8 +0x14 the box shown;
// set-up +0x04 box_savedata.c, +0x08 the party; work u8 +0xA548 the cursor's cell
const u32 BoxProcSetup = 0x00, BoxProcWork = 0x2C, BoxProcShown = 0x14, BoxSetupSave = 0x04, BoxSetupParty = 0x08,
          BoxCursor = 0xA548, BoxesAt = 0x400, BoxSize = 0x1000;
const int BoxCount = 24;
const int TripScan = 4;   // frames between two looks for the summary, on the way to it (else 15)
// summary work (a procsys.c block): +0x08 its set-up data, u8 +0x18 the Pokemon shown
const u32 SumData = 0x08, SumPos = 0x18;
// the party: u32 capacity (6), u32 count, then 220-byte records
const u32 PartyRecord = 220;
// the save's data, kept whole in RAM: the party at save 0x18E00, the badges at save 0x21104
const u32 SaveParty = 0x18E00, SaveBadges = 0x21104;
const u32 GameDataFromPlayerState = 0x114, GameDataParty = 0x194;
// a plate (plist_plate.c): +0x00 its party record, u8 +0x04 its place
const u32 PlateRecord = 0x00, PlatePlace = 0x04;
// the party screen's work (procsys.c): +0x164 the six plates, u8 +0x30 the cursor, u8 +0x08 touch mode
const u32 PartyWorkPlates = 0x164, PartyCursor = 0x30, PartyTouchMode = 0x08;

bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }

bool HeapBlockUsed(NDS* nds, u32 data, const char* name)
{
    if (!InRAM(data)) return false;
    for (u32 d : HeapNameToData)
    {
        u32 at = data - d;
        if (memcmp(&nds->MainRAM[at & nds->MainRAMMask], name, strlen(name)) == 0)
            return Rd16(nds, at - HeapNameFromHeader) == HeapUsed;
    }
    return false;
}

}

// --- data -------------------------------------------------------------------------------------

QString AffixScreens::TierName(int rarity)
{
    switch (rarity)
    {
    case 1: return "Trained";
    case 2: return "Gifted";
    case 3: return "Champion";
    case 4: return "Legendary";
    default: return QString();
    }
}

QColor AffixScreens::TierColor(int rarity)
{
    switch (rarity)
    {
    case 1: return Duo::Green;
    case 2: return Duo::Blue;
    case 3: return Duo::Pink;
    case 4: return Duo::Amber;
    default: return Duo::Line;
    }
}

void AffixScreens::load(const std::string& romDir)
{
    if (loaded || romDir.empty()) return;
    loaded = true;
    GameData::Open(romDir);
    GameData::SpriteForms(sprites);
    clock.start();
    holdClock.start();
}

std::optional<AffixScreens::Affix> AffixScreens::affixOf(int id)
{
    const QString kind = GameData::Text(DUO_TEXT_AFFIX_KIND, id);
    if (kind.isEmpty()) return std::nullopt;
    return Affix{id, kind == "prefix", GameData::Text(DUO_TEXT_AFFIX_WEIGHT, id), GameData::Text(DUO_TEXT_AFFIX_NAME, id),
                 GameData::Text(DUO_TEXT_AFFIX_TEXT, id), GameData::Text(DUO_TEXT_AFFIX_SUBTITLE, id)};
}

QString AffixScreens::NameOf(int id) { return GameData::Text(DUO_TEXT_AFFIX_NAME, id); }

std::optional<AffixScreens::Affix> AffixScreens::affixByName(const QString& name)
{
    for (int id : GameData::List(DUO_LIST_AFFIXES))
    {
        const QString n = GameData::Text(DUO_TEXT_AFFIX_NAME, id);
        const int at = n.indexOf("%type%");
        bool match = n == name;
        if (!match && at >= 0)
        {
            const QString head = n.left(at), tail = n.mid(at + 6);
            match = name.startsWith(head) && name.endsWith(tail) && name.size() > head.size() + tail.size();
        }
        if (match) return affixOf(id);
    }
    return std::nullopt;
}

QString AffixScreens::speciesName(int sp) const
{
    const QString n = GameData::SpeciesName(sp);
    return n.isEmpty() ? QString("#%1").arg(sp) : n;
}

QString AffixScreens::affixName(const Mon& m, int id) const
{
    return WithType(GameData::Text(DUO_TEXT_AFFIX_NAME, id), m.veteranType);
}

QString AffixScreens::WithType(QString words, int veteranType)
{
    if (!words.contains("%type%")) return words;
    QString type = veteranType >= 0 ? GameData::TypeName(veteranType) : QString();
    if (type.isEmpty()) type = veteranType == 17 ? "Fairy" : "?";   // (tables without a Fairy line)
    return words.replace("%type%", type);
}

// "Touched by Dialga Lillipup the Swift": its first prefix, the species, its first suffix
QString AffixScreens::fullName(const Mon& m) const
{
    QString s = speciesName(m.species);
    if (!m.prefixes.empty()) s = affixName(m, m.prefixes.front()) + " " + s;
    if (!m.suffixes.empty()) s += " " + affixName(m, m.suffixes.front());
    return s;
}

// The record at `at` read by the game data reader (a box's has its level and stats worked out
// from the tables there); the screen keeps its own view of it (Mon).
bool AffixScreens::readMon(NDS* nds, u32 at, bool boxForm, Mon& m) const
{
    m = Mon();
    DuoMon d;
    return InRAM(at) && GameData::Record(nds, at, d, !boxForm) && fill(d, boxForm, m);
}

bool AffixScreens::fill(DuoMon d, bool boxForm, Mon& m) const
{
    m.valid = true;
    m.boxForm = boxForm;
    m.pid = d.pid;
    m.species = d.species;
    m.item = d.item;
    m.tid = d.tid;
    m.sid = d.sid;
    m.shiny = d.shiny;
    m.exp = d.experience;
    m.banked = d.banked_exp;   // the level cap's banked EXP (docs/SAVE_BLOCK.md "Banked EXP")
    m.ability = d.ability;
    for (int i = 0; i < 4; i++) { m.moves[i] = d.moves[i]; m.pp[i] = d.pp[i]; m.ppUps[i] = d.pp_ups[i]; }
    for (int i = 0; i < 6; i++) { m.evs[i] = d.evs[i]; m.ivs[i] = d.ivs[i]; m.stats[i] = d.stats[i]; }
    m.egg = d.egg;
    m.nicknamed = d.nicknamed;
    m.gender = d.gender;
    m.form = d.form;
    m.nature = d.nature % 25;
    // Engine 9 (docs/SAVE_BLOCK.md): rarity, Veteran type and the affixes this build knows
    m.rarity = d.rarity;
    m.veteranType = GameData::Signed(d.veteran_type);
    m.prefixes.assign(d.prefixes, d.prefixes + std::min<int>(d.prefix_count, 4));
    m.suffixes.assign(d.suffixes, d.suffixes + std::min<int>(d.suffix_count, 4));
    if (!affixesOn)   // (the new-game settings: affixes off)
    {
        m.rarity = d.rarity = 0;
        d.prefix_count = d.suffix_count = 0;
        m.prefixes.clear();
        m.suffixes.clear();
    }
    m.record = d;
    m.nickname = GameData::Name(d.nickname, 11);
    m.ot = GameData::Name(d.ot_name, 8);
    m.metPlace = d.met_place;
    m.metLevel = d.met_level;
    // the Trainer Memo and the rest (AffixScreens.h Mon)
    for (int i = 0; i < 3; i++) { m.eggDate[i] = d.egg_date[i]; m.metDate[i] = d.met_date[i]; }
    m.eggPlace = d.egg_place;
    m.pokerus = d.pokerus;
    m.ball = d.ball;
    m.otFemale = d.ot_female;
    m.fateful = d.fateful;
    m.markings = d.markings;
    m.ribbons = d.ribbons;
    m.level = d.level;
    m.hp = d.hp;
    return m.species > 0 && m.level > 0 && m.level <= 100;
}

// --- finding the screens ------------------------------------------------------------------

void AffixScreens::scan(NDS* nds)
{
    procsys.clear();
    staSub.clear();
    plates.clear();
    boxSeq.clear();
    struct Target { const char* name; u32 len; u32 key; std::vector<u32>* out; };
    Target targets[] = {{ProcsysName, (u32)strlen(ProcsysName), 0, &procsys},
                        {StaSubName, (u32)strlen(StaSubName), 0, &staSub},
                        {PlateName, (u32)strlen(PlateName), 0, &plates},
                        {BoxSeqName, (u32)strlen(BoxSeqName), 0, &boxSeq}};
    for (Target& t : targets) memcpy(&t.key, t.name, 4);
    const u8* ram = nds->MainRAM;
    const u32 size = std::min<u32>(nds->MainRAMMask + 1, 0x400000);
    for (u32 o = 0; o + 16 <= size; o += 4)
    {
        if (ram[o] != 'p' && ram[o] != 'b') continue;   // every name starts with 'p' or 'b': one compare rules out nearly every word
        u32 v;
        memcpy(&v, ram + o, 4);
        for (Target& t : targets)
        {
            if (v != t.key || o + t.len + 1 > size || memcmp(ram + o, t.name, t.len) != 0 || ram[o + t.len] != 0) continue;
            for (u32 d : HeapNameToData)
                if (HeapBlockUsed(nds, 0x02000000 + o + d, t.name)) t.out->push_back(0x02000000 + o + d);
            break;
        }
    }
}

// The Pokemon a summary work shows: its set-up data's list at the work's place (the party's
// 220-byte records, else a box's 136-byte ones). false = not a summary work / nothing readable.
bool AffixScreens::readShown(NDS* nds, u32 work, u32& record, Mon& m) const
{
    const u32 data = Rd32(nds, work + SumData);
    if (!InRAM(data) || (data & 3)) return false;
    const u32 list = Rd32(nds, data);
    const u32 pos = Rd8(nds, work + SumPos);
    if (!InRAM(list) || (list & 3)) return false;
    if (Rd32(nds, list) == 6 && Rd32(nds, list + 4) >= 1 && Rd32(nds, list + 4) <= 6)
    {
        if (pos >= Rd32(nds, list + 4)) return false;
        record = list + 8 + PartyRecord * pos;
        return readMon(nds, record, false, m);
    }
    if (pos >= 30) return false;
    record = list + BoxRecord * pos;
    return readMon(nds, record, true, m);
}

bool AffixScreens::update(NDS* nds, bool inBattle, u32 playerState, bool cap, int capNow, bool affixesNow)
{
    gameCap = capNow;
    affixesOn = affixesNow;
    const Summary oldSum = summary;
    const bool oldParty = party.valid;
    const size_t oldCount = party.mons.size();
    capOn = cap;
    const bool oldBox = pcBox.valid;
    if (steps.leaves() && !trip.leaving() && !trip.closing()) steps = {};
    if (trip.closing()) steps.leave();
    if (trip.moves()) scanWait = std::min(scanWait, TripScan);
    standing = false;
    if (inBattle || !nds)
    {
        summary = Summary();
        party = Party();
        pcBox = Box();
        return oldSum.valid || oldParty || oldBox;
    }
    // still the same screens? (cheap checks every frame; a scan only when nothing is up)
    bool sumLive = summary.valid && HeapBlockUsed(nds, summary.block, StaSubName) && HeapBlockUsed(nds, summary.work, ProcsysName);
    bool partyLive = party.valid && !party.plates.empty() && HeapBlockUsed(nds, party.plates[0], PlateName);
    const bool boxLive = pcBox.valid && HeapBlockUsed(nds, pcBox.proc, ProcsysName) && HeapBlockUsed(nds, pcBox.work, BoxSeqName)
                         && Rd32(nds, pcBox.proc + BoxProcWork) == pcBox.work;
    if (!boxLive) pcBox.valid = false;
    if (!sumLive && !partyLive)   // (with the box screen up too: a summary opened from it is looked for)
    {
        if (--scanWait <= 0)
        {
            scanWait = 15;
            scan(nds);
            summary = Summary();
            party = Party();
            if (!staSub.empty())
            {
                // the summary's work: a procsys block whose set-up data starts with a Pokemon list
                // (the first procsys block whose Pokemon reads as one: the others' +0x08 is no list)
                for (u32 w : procsys)
                {
                    u32 rec = 0;
                    Mon m;
                    if (!readShown(nds, w, rec, m)) continue;
                    summary.valid = true;
                    summary.work = w;
                    summary.block = staSub.front();
                    break;
                }
            }
            // the PC's box screen: a procsys block (its proc) whose work is a box2_seq.c block and
            // whose set-up holds the box data and the party (the summary opened from it wins)
            // (old plist_plate.c blocks may still read as used: the box screen is looked for first)
            if (!summary.valid && !boxSeq.empty())
            {
                for (u32 w : procsys)
                {
                    const u32 work = Rd32(nds, w + BoxProcWork), setup = Rd32(nds, w + BoxProcSetup);
                    if (std::find(boxSeq.begin(), boxSeq.end(), work) == boxSeq.end() || !InRAM(setup)) continue;
                    if (!HeapBlockUsed(nds, Rd32(nds, setup + BoxSetupSave), BoxSaveName)) continue;
                    const u32 partyAt = Rd32(nds, setup + BoxSetupParty);
                    if (!InRAM(partyAt) || Rd32(nds, partyAt) != 6) continue;
                    if (!pcBox.valid || pcBox.proc != w) pcBox = Box();
                    pcBox.valid = true;
                    pcBox.proc = w;
                    pcBox.work = work;
                    pcBox.base = partyAt - SaveParty;
                    break;
                }
            }
            else pcBox = Box();
            if (!summary.valid && !pcBox.valid && !plates.empty())
            {
                party.valid = true;
                party.plates = plates;
            }
        }
        else { summary = Summary(); party = Party(); }
    }
    if (summary.valid)
    {
        // what the player changed here (moves swapped, markings) goes into the record first
        // (SummaryExtras.cpp), so the card reads it back this frame
        if (!edits.empty()) { readShown(nds, summary.work, summary.record, summary.mon); applyEdits(nds); }
        // the Pokemon shown: the list's record at the work's place (the party, else a box)
        Mon m;
        u32 rec = summary.record;
        const bool ok = readShown(nds, summary.work, rec, m);
        if (ok) { summary.record = rec; summary.mon = m; readMiss = 0; }
        else if (oldSum.valid && summary.work == oldSum.work && HeapBlockUsed(nds, summary.work, ProcsysName) && ++readMiss <= ReadMissHold)
            summaryHeld = true;   // (the game stepping to the next Pokemon: the last picture stays)
        else { summary.valid = false; readMiss = 0; }
    }
    if (!summary.valid && oldSum.valid && trip.leaving()) summaryHeld = standing = true;
    if (summaryHeld)
    {
        // The Pokemon the game steps to doesn't read for a frame (2026-12-03: on the frame its place
        // u8 +0x18 changes, Up / Down / the strip, its record fails its checksum: the game has it
        // open), and the card wasn't drawn then: the game's own summary flashed. The card and all of
        // it (place, strip) stay as they were until the new one reads (ReadMissHold frames at most).
        summary = oldSum;
        summaryHeld = false;
    }
    else if (summary.valid)
    {
        // the set-up data, the list and the place (SummaryExtras: the party strip); the party's
        // Pokemon for the strip's icons
        summary.setup = Rd32(nds, summary.work + SumData);
        for (u32 i = 0; i < summary.setupBytes.size(); i++) summary.setupBytes[i] = Rd8(nds, summary.setup + i);
        summary.list = Rd32(nds, summary.setup);
        summary.pos = Rd8(nds, summary.work + SumPos);
        std::vector<int> strip;
        if (!summary.mon.boxForm)
        {
            summary.count = int(Rd32(nds, summary.list + 4));
            for (int k = 0; k < summary.count && k < 6; k++)
            {
                Mon o;
                strip.push_back(readMon(nds, summary.list + 8 + PartyRecord * k, false, o) ? (o.egg ? -1 : o.species) : 0);
            }
        }
        else summary.count = 0;
        if (strip != summary.strip) { summary.strip = strip; ver++; }
        if (summary.mon.pid != oldSum.mon.pid || !oldSum.valid)
            { moveMode = markMode = false; grab = -1; moveFocus = markFocus = 0; touch = Touch(); flipOnLift = false; hideTip(); asked.reset(); }
        if (summary.mon.markings != oldSum.mon.markings || memcmp(summary.mon.moves, oldSum.mon.moves, sizeof summary.mon.moves)
            || memcmp(summary.mon.pp, oldSum.mon.pp, sizeof summary.mon.pp)) ver++;
    }
    else { edits.clear(); keyQueue.clear(); steps = {}; moveMode = markMode = false; grab = -1; asked.reset(); }
    // the card's battle sprite: read from the ROM the emulator runs (PokeSprite.h). Taken before
    // anything reads it: a second ROM opened over the game freed the one these still point at
    // (a player's crash, report 20261226-083742-apemey)
    auto* cart = nds->NDSCartSlot.GetCart();
    const u8* rom = cart ? cart->GetROM() : nullptr;   // (ejected: none, not the one that's gone)
    const u32 romLen = cart ? cart->GetROMLength() : 0;
    sprites.setRom(rom, romLen);
    outfits.setRom(rom, romLen);
    loadRomText();
    if (nds->GetNDSSaveLength() > 0x19421) rosa = nds->GetNDSSave()[0x19421] == 1;   // (the save's player block +0x21: the card's colours)
    // the player as the game has them now (docs/MENUS.md: player state +0x20 -> the player's info,
    // u8 +0x1D sex, 1 = Rosa), which a new game has before its first save; IRON_PANEL_SEX (tests)
    if (playerState && InRAM(playerState) && InRAM(Rd32(nds, playerState + 0x20))) rosa = Rd8(nds, Rd32(nds, playerState + 0x20) + 0x1D) == 1;
    if (const char* sx = getenv("IRON_PANEL_SEX")) rosa = std::atoi(sx) == 1;
    if (holdStart >= 0 && !creditsShown && holdClock.elapsed() - holdStart >= SpriteCredits::HoldMs) showCredits();
    tickTip();   // a type's name: a picture every frame while it fades, gone after its time
    if (creditsShown && (!summary.valid || summary.mon.species != oldSum.mon.species || summary.mon.pid != oldSum.mon.pid))
        { hideCredits(); holdStart = -1; }
    look = summary.valid ? UiLook::For(UiLook::Screen::Summary, Phone()) : nullptr;
    if (look) readLook();
    if (!look) evsButton = QRectF();
    if (summary.valid != oldSum.valid) newPage();
    if (scrolls())
    {
        if (scroll.moving()) ver++;
        // a move held long enough lifts: it can be dragged onto another
        if (touch.on && touch.kind == 1 && !touch.dragging && holdClock.elapsed() - touch.ms >= SpriteCredits::HoldMs) { touch.dragging = true; scroll.letGo(); ver++; }
    }
    if (summary.valid)
    {
        spriteFor(nds, summary.mon);
        const qreal f = flipProgress();
        if (flipStart >= 0 && f < 0) { flipStart = -1; showBack = !showBack; ver++; }   // the flip is over: on the other side
        else if (f >= 0) ver++;                                   // the hop: a picture every frame
        const PokeSprite::Anim& a = showBack ? back : front;
        const int step = spriteOk && a.ok ? a.frameAt(spriteStep()) : -1;
        if (step != shownStep) { shownStep = step; ver++; }
    }
    else if (spriteKey != std::make_tuple(-1, -1, false, false, false))
    {
        spriteKey = {-1, -1, false, false, false};
        front = back = PokeSprite::Anim();
        worn.reset();
        spriteOk = false;
        showBack = false;
        flipStart = -1;
    }
    if (party.valid)
    {
        // its work: the procsys block whose six plate pointers are all plates (a block's data is
        // 0x18 or 0x1C past its name, so both are tried: only one has all six); looked for every
        // frame until found (the screen may still be being built)
        if (!party.work)
            for (u32 w : procsys)
            {
                bool all = true;
                for (u32 k = 0; k < 6 && all; k++) all = HeapBlockUsed(nds, Rd32(nds, w + PartyWorkPlates + 4 * k), PlateName);
                if (all) { party.work = w; break; }
            }
        // the plates from the screen's work when it's known (a scan made while the screen was
        // being built may have found only some of them)
        if (party.work && HeapBlockUsed(nds, party.work, ProcsysName))
        {
            std::vector<u32> pl;
            for (u32 k = 0; k < 6; k++)
            {
                const u32 a = Rd32(nds, party.work + PartyWorkPlates + 4 * k);
                if (HeapBlockUsed(nds, a, PlateName)) pl.push_back(a);
            }
            if (!pl.empty()) party.plates = pl;
        }
        party.mons.clear();
        party.places.clear();
        std::vector<std::pair<int, u32>> order;
        for (u32 pl : party.plates)
        {
            const u32 rec = Rd32(nds, pl + PlateRecord);
            if (rec && HeapBlockUsed(nds, pl, PlateName)) order.push_back({Rd8(nds, pl + PlatePlace), rec});
        }
        std::sort(order.begin(), order.end());
        for (const auto& [place, rec] : order)
        {
            Mon m;
            if (readMon(nds, rec, false, m)) { party.mons.push_back(m); party.places.push_back(place); }
        }
        if (party.mons.empty()) party.valid = false;
        // the game's cursor (none while the screen is in touch mode)
        int cur = -1;
        if (party.work && HeapBlockUsed(nds, party.work, ProcsysName) && !Rd8(nds, party.work + PartyTouchMode))
        {
            const int c = Rd8(nds, party.work + PartyCursor);
            if (c < 6) cur = c;
        }
        if (cur != party.cursor) { party.cursor = cur; ver++; }
    }
    // the PC's box screen: the box shown, the cursor, each cell's rarity
    if (pcBox.valid)
    {
        const int b = Rd8(nds, pcBox.proc + BoxProcShown);
        if (b >= BoxCount) pcBox.valid = false;
        else
        {
            if (b != pcBox.box) { if (pcBox.box >= 0) pcBox.quiet = 30; pcBox.box = b; ver++; }   // (the grid slides over)
            else if (pcBox.quiet > 0 && --pcBox.quiet == 0) ver++;
            const int cur = Rd8(nds, pcBox.work + BoxCursor);
            if (cur != pcBox.cursor) { pcBox.cursor = cur; ver++; }
            for (int k = 0; k < 30; k++)
            {
                Mon m;
                const int r = readMon(nds, pcBox.base + BoxesAt + BoxSize * u32(b) + BoxRecord * u32(k), true, m) ? m.rarity : 0;
                if (r != pcBox.rarity[k]) { pcBox.rarity[k] = r; ver++; }
                if (k == cur) pcBox.shown = m;
            }
            if (cur >= 30) pcBox.shown = Mon();
        }
    }
    if (pcBox.valid != oldBox) ver++;
    ownParty = trip.door().open || trip.leaving();
    // the badges (the level cap): the save's data in RAM, found from the party's place in it
    if (playerState && InRAM(playerState))
    {
        const u32 partyAt = Rd32(nds, playerState - GameDataFromPlayerState + GameDataParty);
        ownParty |= summary.valid && !summary.mon.boxForm && summary.list == partyAt;
        if (InRAM(partyAt) && InRAM(partyAt - SaveParty + SaveBadges))
        {
            const u8 bits = Rd8(nds, partyAt - SaveParty + SaveBadges);
            int n = 0;
            for (int b = 0; b < 8; b++) n += (bits >> b) & 1;
            badges = n;
        }
    }
    if (trip.backAt(summary.valid))   // (it shows from this frame on, as it was left)
    {
        scroll.put(placeKept);
        trip.end();
        ver++;
    }
    // a gap in the card (state flashes: the frames the game's own summary showed between two of
    // ours, a gap of up to 30 frames; the test wants 0 through Up / Down / the strip)
    {
        const bool now = summaryShown();
        updFrames++;
        if (wasShown && !now) gapFrom = updFrames;
        if (!wasShown && now && gapFrom >= 0 && updFrames - gapFrom <= 30) { flashes++; flashFrames += int(updFrames - gapFrom); }
        if (now) gapFrom = -1;
        wasShown = now;
    }
    const bool changed = summary.valid != oldSum.valid || party.valid != oldParty || party.mons.size() != oldCount
                         || (summary.valid && (summary.mon.pid != oldSum.mon.pid || summary.mon.hp != oldSum.mon.hp
                                               || summary.mon.rarity != oldSum.mon.rarity || summary.mon.exp != oldSum.mon.exp));
    if (changed) ver++;
    return changed;
}

bool AffixScreens::Phone()
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

u32 AffixScreens::leavingKey(u32 mask)
{
    return summary.valid && !standing ? mask & ~steps.held(summary.pos, true) : mask;
}

u32 AffixScreens::pad(u32 mask)
{
    if (trip.moves())   // (the player's buttons are nobody's: ButtonHold)
    {
        lastMask = ownMask = mask;
        return trip.leaving() ? leavingKey(mask) : mask;
    }
    const u32 own = ~mask & ownMask;   // pressed this frame by the player (active low)
    ownMask = mask;
    if (own & (SummarySteps::Up | SummarySteps::Down | SummarySteps::B)) steps.drop();
    if (summaryShown()) mask &= ~steps.held(summary.pos, !summary.mon.boxForm);
    const u32 L = 1u << 9, R = 1u << 8;
    const u32 down = ~mask & lastMask;   // pressed this frame, for a finger too
    lastMask = mask;
    if (!summaryShown()) return mask;
    if (down & R) stepTab(1);
    if (down & L) stepTab(-1);
    padExtras(down, mask);   // the moves' / markings' modes, the strip's steps (SummaryExtras.cpp)
    const u32 Y = 1u << 11, B = 1u << 1;
    // Y: a tap flips; held HoldMs (Settings, Game "Hold a sprite to see its artists") = the
    // sprite's credits while it's held (SpriteCredits.h); B closes them (the game doesn't see it)
    const bool yHeld = !(mask & Y);
    if (look || !SpriteCredits::HoldEnabled()) { if (!(down & Y)) {} else if (hasEvsButton()) toStats(); else flip(); }   // (the new look says the artists all the time)
    else if (down & Y) yDownAt = holdClock.elapsed();
    else if (!yHeld && yDownAt >= 0)
    {
        if (creditsFromY && creditsShown) hideCredits();
        else if (!creditsShown) flip();
        yDownAt = -1;
        creditsFromY = false;
    }
    else if (yHeld && yDownAt >= 0 && !creditsShown && holdClock.elapsed() - yDownAt >= SpriteCredits::HoldMs)
        { showCredits(); creditsFromY = true; }
    if (creditsShown && (down & B)) { hideCredits(); holdStart = -1; yDownAt = -1; swallowB = true; }
    if (swallowB && (down & B)) steps.drop();   // (back only left the moves, the markings or the credits)
    if (swallowB) { if (mask & B) swallowB = false; else mask |= B; }   // (the B that closed them: never the game's)
    return mask | L | R | Y;   // (the game's summary never sees L / R / Y)
}

int AffixScreens::tabNow() const
{
    const int now = tab < 0 ? (summary.mon.rarity ? TabAffixes : TabInfo) : tab;
    return look && now == TabStats ? TabInfo : now;
}

void AffixScreens::stepTab(int by)
{
    constexpr int Tabs = TabAffixes + 1;
    tab = (tabNow() + by + Tabs) % Tabs;
    if (look && tab == TabStats) tab = (tab + by + Tabs) % Tabs;
    scroll.reset();
    moveMode = markMode = false;
    grab = -1;
    hideTip();
    ver++;
}

bool AffixScreens::press(int x, int y)
{
    if (!summaryShown()) return false;
    if (trip.moves()) return true;
    if (look)
    {
        const QPointF at = felt(QPointF(x, y));
        x = qRound(at.x());
        y = qRound(at.y());
        flipOnLift = false;
        scroll.letGo();
        if (scrolls() && scrollView.contains(x, y)) scroll.press(QPointF(x, y), holdClock.elapsed());
    }
    // a type icon: its name (a second tap hides it); a tap anywhere else hides the name and does
    // what it does. The move rows' icons are decided when lifted (releaseExtras: a drag reorders).
    const int typeHit = typeHitAt(x, y);
    if (tipSlot >= 0 && typeHit != tipSlot) hideTip();
    if (typeHit >= 0 && typeHit < 4 && !creditsShown) { if (tipSlot == typeHit) hideTip(); else showTip(typeHit); return true; }
    for (int i = 0; i < 4; i++)
        if (tabRects[i].contains(x, y)) { if (tab != i) { moveMode = markMode = false; grab = -1; scroll.reset(); } tab = i; ver++; return true; }
    if (!creditsShown && asked.press(QPointF(x, y), AffixLines::NowMs())) { ver++; return true; }   // (an affix: its numbers while held, a click keeps them)
    if (!creditsShown && pressExtras(x, y)) return true;   // moves, markings, the strip, a swipe (SummaryExtras.cpp)
    if (creditsShown) { hideCredits(); holdStart = -1; if (!spriteRect.contains(x, y)) return true; }   // (a tap elsewhere closes the credits)
    if (spriteRect.contains(x, y))
    {
        // a tap flips (decided when lifted: release()); held HoldMs = its credits (SpriteCredits.h)
        if (!look && SpriteCredits::HoldEnabled()) holdStart = holdClock.elapsed();
        else if (look) flipOnLift = true;   // (or the finger scrolls, or swipes)
        else flip();
        return true;
    }
    if (!phoneButtons[2].isEmpty())   // (the phone; a PC window showing both screens)
    {
        for (int i = 0; i < 3; i++)
        {
            if (!phoneButtons[i].contains(x, y)) continue;
            // (past the party's ends round to the other one, as a swipe goes: the game's own key stops there)
            const int n = summary.count, from = steps.from(summary.pos);
            if (i == 2) steps.back();
            else if (!summary.mon.boxForm && n > 0) stepTo((from + (i == 0 ? n - 1 : 1)) % n);
            else steps.once(i == 0 ? SummarySteps::Up : SummarySteps::Down);
            ver++;
            return true;
        }
        return true;   // (the rest of the summary takes the touch: nothing under it)
    }
    return false;
}

bool AffixScreens::release(int x, int y)
{
    if (trip.moves()) { dropTouch(); return true; }
    if (scrolls())
    {
        const bool lost = x < 0;
        if (lost) scroll.letGo();
        else if (!touch.dragging && scroll.lift(QPointF(x, y), holdClock.elapsed())) { dropTouch(); return true; }
    }
    // (the new look's figure: turned by a tap alone. Today's: holdStart)
    if (std::exchange(flipOnLift, false) && x >= 0 && (!touch.on || std::abs(x - touch.at.x()) < cardRect.width() * 0.18)) { touch = Touch(); flip(); return true; }
    if (asked.release(x < 0, AffixLines::NowMs())) { ver++; return true; }   // (x < 0: the touch was lost)
    if (releaseExtras(x, y)) { holdStart = -1; return true; }   // (a swipe that started on the sprite: no flip)
    if (holdStart < 0) return false;
    holdStart = -1;
    if (creditsShown) hideCredits();   // (a hold: the credits go when it's let go)
    else if (x >= 0) flip();           // a tap (x < 0: the touch was lost)
    return true;
}

void AffixScreens::showCredits()
{
    if (!summaryShown() || summary.mon.egg) return;
    creditsShown = true;
    creditsBack = showBack;   // (the side shown now)
    ver++;
}

void AffixScreens::hideCredits()
{
    if (!creditsShown) return;
    creditsShown = false;
    creditsFromY = false;
    ver++;
}

// --- the card's battle sprite -------------------------------------------------------------------
// The game's summary lets you tap the Pokemon on the touch screen: it hops and cries. Here a press
// (tap, click, Y) makes it hop and turn over like a card at the top of the hop, showing its back
// (its own idle loop); another press turns it back. FlipMs long: a crouch (squash), the jump with
// the turn (across scale |cos|, the side swapping at the top), a landing squash.
namespace
{
const int FlipMs = 640;
}

void AffixScreens::flip()
{
    if (!summaryShown()) return;
    if (flipStart >= 0) return;            // (one at a time: the press during a flip is dropped)
    flipStart = clock.elapsed();
    if (summary.mon.species > 0 && !summary.mon.egg) cryReq = summary.mon.species;
    ver++;
}

qreal AffixScreens::flipProgress() const
{
    if (flipStart < 0) return -1;
    const qint64 t = clock.elapsed() - flipStart;
    return t >= FlipMs ? -1 : qreal(t) / FlipMs;
}

long long AffixScreens::spriteStep() const { return (clock.elapsed() - animStart) * 60 / 1000; }

static bool SameOutfit(const std::optional<DuoOutfit>& a, const std::optional<DuoOutfit>& b)
{
    return a.has_value() == b.has_value() && (!a || !std::memcmp(&*a, &*b, sizeof *a));   // (bytes alone: no gaps)
}

void AffixScreens::spriteFor(NDS* nds, const Mon& m)
{
    const auto key = std::make_tuple(m.species, m.form, m.gender == 1, m.shiny, m.egg);
    const int form = outfits.spriteForm(m.species, m.form);
    std::optional<DuoOutfit> outfit;
    if (outfits.props() && !m.egg) outfit = Wardrobe::Of(nds, DuoOutfitWho{m.pid, u32(m.tid) | u32(m.sid) << 16, u16(m.species), u8(form)});
    if (key == spriteKey && SameOutfit(outfit, worn)) return;
    const bool samePokemon = std::get<0>(key) == std::get<0>(spriteKey) && std::get<1>(key) == std::get<1>(spriteKey);
    spriteKey = key;
    spriteOk = sprites.hasRom() && sprites.render(m.species, m.form, m.gender == 1, m.shiny, m.egg, front, back);
    worn = outfit;
    if (worn)
    {
        front = outfits.dress(front, {m.species, form, false}, *worn);
        back = outfits.dress(back, {m.species, form, true}, *worn);
    }
    if (!samePokemon) { showBack = false; flipStart = -1; }   // a new Pokemon starts on its front
    animStart = clock.elapsed();
    shownStep = -1;
    ver++;
}

AffixScreens::Cap AffixScreens::capOf(const Mon& m) const
{
    if (!capOn) return {};
    uint32_t leader = 0;
    const int cap = GameData::LevelCapNow(gameCap, badges, &leader);
    if (cap == 0 || cap >= 100) return {};   // not known yet, or none: the Champion beaten
    const QString who = leader ? GameData::Text(DUO_TEXT_TRAINER_NAME, int(leader)) : QString();
    return {cap, m.level >= cap, who.isEmpty() ? QString() : "until " + who + " is beaten"};
}

QString AffixScreens::capLine(const Mon& m, bool& capped) const
{
    capped = false;
    const Cap cap = capOf(m);
    if (!cap.level) return QString();
    capped = cap.reached;
    QString s = capped ? QString("Capped") : QString("Cap Lv %1").arg(cap.level);
    if (!cap.until.isEmpty()) s += " " + cap.until;
    if (m.banked) s += QString(" · %1 EXP banked").arg(m.banked);
    return s;
}

QJsonObject AffixScreens::state() const
{
    QJsonObject o;
    o["screen"] = summaryShown() ? "summary" : partyShown() ? "party" : "none";
    o["found"] = summary.valid ? "summary" : party.valid ? "party" : "none";
    o["top_only"] = topOnly;
    o["flashes"] = flashes;           // gaps of <= 30 frames in the summary's card (update)
    o["flash_frames"] = flashFrames;  // the frames in them
    auto monJson = [&](const Mon& m) {
        QJsonObject j;
        j["species"] = m.species;
        j["level"] = m.level;
        j["rarity"] = m.rarity;
        j["tier"] = TierName(m.rarity);
        QJsonArray names;
        for (int id : m.prefixes) names.append(affixName(m, id));
        for (int id : m.suffixes) names.append(affixName(m, id));
        j["affixes"] = names;
        const AffixStats with = AffixStats::Of(m.record, affixesOn);
        j["stats"] = with.shownJson();   // (tests: the Stats tab's numbers and the affix's line under each)
        j["stat_lines"] = with.linesJson();
        j["name"] = fullName(m);
        j["nickname"] = m.nickname;   // (tests: as the card draws it, GameData::Name)
        return j;
    };
    if (summary.valid)
    {
        QJsonObject s = monJson(summary.mon);
        s["tab"] = tabNow();
        s["look"] = look != nullptr;
        s["box"] = summary.mon.boxForm;
        // the card's battle sprite: "front" / "back", the frame shown, flipping
        QJsonObject sp;
        const PokeSprite::Anim& a = showBack ? back : front;
        sp["ok"] = spriteOk;
        sp["side"] = showBack ? "back" : "front";
        sp["frame"] = spriteOk && a.ok ? a.frameAt(spriteStep()) : -1;
        sp["frames"] = int(a.frames.size());
        sp["loop"] = a.total;
        sp["flipbook"] = a.flipbook;
        sp["back_ok"] = back.ok;
        sp["box"] = QJsonArray{a.box.x(), a.box.y(), a.box.width(), a.box.height()};   // (the side shown, DS pixels from the feet)
        if (worn) sp["worn"] = Wardrobe::ToJson(*worn);   // its outfit (it widens the box)
        sp["shiny"] = summary.mon.shiny;
        sp["form"] = summary.mon.form;
        sp["flipping"] = flipProgress() >= 0;
        sp["rect"] = QJsonArray{spriteRect.x(), spriteRect.y(), spriteRect.width(), spriteRect.height()};   // (window: where to hold)
        if (creditsShown)   // its credits (SpriteCredits.h), as the card says them
        {
            const SpriteCredits::Card card = SpriteCredits::CardFor(summary.mon.species, summary.mon.form, creditsBack, summary.mon.shiny, summary.mon.egg);
            sp["credits"] = QJsonObject{{"subtitle", card.subtitle}, {"lines", QJsonArray::fromStringList(card.lines)}, {"ours", card.ours}};
        }
        sp["rect"] = QJsonArray{int(spriteRect.x()), int(spriteRect.y()), int(spriteRect.width()), int(spriteRect.height())};
        s["sprite"] = sp;
        bool capped = false;
        s["cap"] = capLine(summary.mon, capped);
        stateExtras(s);
        o["summary"] = s;
    }
    if (party.valid)
    {
        QJsonArray a;
        for (const Mon& m : party.mons) a.append(monJson(m));
        o["party"] = a;
        o["party_cursor"] = party.cursor;
        o["party_work"] = int(party.work);
    }
    if (pcBox.valid)
    {
        QJsonObject b;
        b["box"] = pcBox.box;
        b["cursor"] = pcBox.cursor;
        b["quiet"] = pcBox.quiet;
        QJsonArray tiers;
        for (int k = 0; k < 30; k++) tiers.append(TierName(pcBox.rarity[k]));
        b["tiers"] = tiers;
        if (pcBox.shown.valid) b["shown"] = monJson(pcBox.shown);
        o["pc_box"] = b;
    }
    o["badges"] = badges;
    {
        QJsonArray pb;   // the phone summary's buttons (window pixels; tests)
        for (const QRectF& r : phoneButtons)
            if (!r.isEmpty()) pb.append(QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())});
        o["phone_buttons"] = pb;
    }
    // (the last RAM scan's heap blocks: procsys.c, p_sta_sub.c, plist_plate.c, box2_seq.c)
    o["scan"] = QJsonArray{int(procsys.size()), int(staSub.size()), int(plates.size()), int(boxSeq.size())};
    return o;
}
