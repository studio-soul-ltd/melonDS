// Duotone: EV training mini-games (see StatTraining.h).
//
// Party data (found in save state RAM, 2026-11-16): the party is a u32 capacity (6), u32 count,
// then 220-byte Pokemon. A Pokemon is u32 PID, u16 0, u16 checksum, four 32-byte blocks A-D
// shuffled by ((PID & 0x3E000) >> 13) % 24 and XORed with an LCG keyed by the checksum (sum of
// the 64 decrypted u16s), then an 84-byte battle-stats part XORed with an LCG keyed by the
// PID. A: species @0, EVs @0x10 (HP, Atk, Def, Spe, SpA, SpD). B: IVs u32 @0x10 (5 bits each,
// same order), nature @0x19. C: nickname @0 (11 u16, 0xFFFF ends). Stats part: level @4,
// current HP @6, max HP @8, Atk, Def, Spe, SpA, SpD. RAM holds two identical copies of the
// party; every copy is edited.

#include <cmath>
#include <cstring>
#include <QFont>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainterPath>

#include "StatTraining.h"
#include "MenuScreens.h"
#include "PanelStyle.h"
#include "NDS.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
const u32 BtnA = 1 << 0, BtnB = 1 << 1, BtnSelect = 1 << 2, BtnRight = 1 << 4, BtnLeft = 1 << 5,
          BtnUp = 1 << 6, BtnDown = 1 << 7, BtnR = 1 << 8, BtnL = 1 << 9;
const u32 DirBits[4] = {BtnUp, BtnRight, BtnDown, BtnLeft};   // 0 up, 1 right, 2 down, 3 left

const int PartyEntry = 220;
const char* Orders[24] = {"ABCD", "ABDC", "ACBD", "ACDB", "ADBC", "ADCB", "BACD", "BADC",
                          "BCAD", "BCDA", "BDAC", "BDCA", "CABD", "CADB", "CBAD", "CBDA",
                          "CDAB", "CDBA", "DABC", "DACB", "DBAC", "DBCA", "DCAB", "DCBA"};

const char* StatNames[6] = {"HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def"};
const char* GameNames[6] = {"Endurance", "Power Strike", "Guard", "Sprint", "Focus", "Calm Mind"};
const QColor StatColors[6] = {QColor(240, 80, 80), QColor(240, 150, 60), QColor(232, 200, 64),
                              QColor(240, 110, 160), QColor(96, 136, 240), QColor(96, 184, 80)};
const char* Instructions[6] = {
    "Wind pushes the marker around.\nKeep it inside the green zone: hold the left or\nright half of the screen (or Left / Right).\nThe zone shrinks over 20 seconds.",
    "A needle swings across the bar.\nTap the screen (or A) when it's in the middle.\n5 strikes, each one faster.",
    "Attacks come from all sides.\nTap toward the side they come from (or the\nD-pad) before they hit. 16 attacks.",
    "Tap the left and right halves of the screen in\nturn (or L and R) as fast as you can for 10 seconds.",
    "Watch the pattern, then repeat it by tapping\nthe arrows (or the D-pad). It gets longer each\nround. One mistake ends the game.",
    "Rings close in on the circle.\nTap the screen (or A) as each ring meets it.\n12 rings, keep the rhythm."};

const int EnduranceFrames = 1200, PowerRounds = 5, GuardAttacks = 16, SprintFrames = 600,
          FocusRounds = 7, CalmBeats = 12, CalmFirst = 90;   // the rest is tuned per game: tune()
const int MinPercent = 40;   // below this, no EVs
const int MaxEVs = 64;       // at a 100% score (multiples of 8 from 8)
// Held items that double the gain: the stat's Power item (IDs checked against the game's item
// names), or Macho Brace for every stat. Order HP, Atk, Def, Spe, SpA, SpD.
const int PowerItem[6] = {294 /* Weight */, 289 /* Bracer */, 290 /* Belt */, 293 /* Anklet */,
                          291 /* Lens */, 292 /* Band */};
const int MachoBrace = 215;
bool DoublesEVs(int item, int stat) { return item == MachoBrace || item == PowerItem[stat]; }

u32 Rd32(const u8* p) { u32 v; memcpy(&v, p, 4); return v; }
u16 Rd16(const u8* p) { u16 v; memcpy(&v, p, 2); return v; }

void Crypt(u16* w, int n, u32 seed)
{
    u32 x = seed;
    for (int i = 0; i < n; i++) { x = x * 0x41C64E6D + 0x6073; w[i] ^= x >> 16; }
}

// Decrypt one party Pokemon: blocks in A,B,C,D order + the stats part. False if invalid.
bool Decode(const u8* pk, u8 abcd[128], u16 ext[42])
{
    u32 pid = Rd32(pk);
    u16 chk = Rd16(pk + 6);
    u16 w[64];
    memcpy(w, pk + 8, 128);
    Crypt(w, 64, chk);
    u16 sum = 0;
    for (u16 v : w) sum += v;
    if (sum != chk || chk == 0) return false;
    const char* o = Orders[((pid & 0x3E000) >> 13) % 24];
    for (int j = 0; j < 4; j++) memcpy(abcd + 32 * (o[j] - 'A'), (u8*)w + 32 * j, 32);
    memcpy(ext, pk + 0x88, 84);
    Crypt(ext, 42, pid);
    return true;
}

void Encode(u8* pk, const u8 abcd[128], const u16 ext[42])
{
    u32 pid = Rd32(pk);
    const char* o = Orders[((pid & 0x3E000) >> 13) % 24];
    u16 w[64];
    for (int j = 0; j < 4; j++) memcpy((u8*)w + 32 * j, abcd + 32 * (o[j] - 'A'), 32);
    u16 sum = 0;
    for (u16 v : w) sum += v;
    memcpy(pk + 6, &sum, 2);
    Crypt(w, 64, sum);
    memcpy(pk + 8, w, 128);
    u16 e[42];
    memcpy(e, ext, 84);
    Crypt(e, 42, pid);
    memcpy(pk + 0x88, e, 84);
}

std::vector<u32> FindParties(NDS* nds)
{
    std::vector<u32> out;
    u8* ram = nds->MainRAM;
    u32 size = nds->MainRAMMask + 1;
    u8 abcd[128];
    u16 ext[42];
    for (u32 o = 0; o + 8 + 6 * PartyEntry <= size; o += 4)
    {
        if (Rd32(ram + o) != 6) continue;
        u32 n = Rd32(ram + o + 4);
        if (n < 1 || n > 6) continue;
        bool ok = true;
        for (u32 i = 0; i < n && ok; i++) ok = Decode(ram + o + 8 + i * PartyEntry, abcd, ext);
        if (ok) out.push_back(o);
    }
    return out;
}

StatTraining::Mon ReadMon(const u8* pk, const u8 abcd[128], const u16 ext[42])
{
    StatTraining::Mon m;
    m.pid = Rd32(pk);
    const u8* A = abcd;
    const u8* B = abcd + 32;
    const u8* C = abcd + 64;
    m.species = Rd16(A);
    m.item = Rd16(A + 2);
    for (int i = 0; i < 6; i++) m.evs[i] = A[0x10 + i];
    u32 iv = Rd32(B + 0x10);
    for (int i = 0; i < 6; i++) m.ivs[i] = (iv >> (5 * i)) & 31;
    m.nature = B[0x19] % 25;
    m.level = ((const u8*)ext)[4];
    for (int i = 0; i < 11; i++)
    {
        u16 c = Rd16(C + 2 * i);
        if (c == 0xFFFF || c == 0) break;
        m.nickname.push_back(c);
    }
    return m;
}

// Stats from base / IV / EV / level / nature (Gen 5 formulas). Order HP, Atk, Def, Spe, SpA, SpD.
void CalcStats(const std::array<int, 6>& base, const StatTraining::Mon& m, int out[6])
{
    int L = m.level;
    for (int k = 0; k < 6; k++)
    {
        int core = (2 * base[k] + m.ivs[k] + m.evs[k] / 4) * L / 100;
        if (k == 0) { out[0] = m.species == 292 ? 1 : core + L + 10; continue; }   // 292 Shedinja
        int s = core + 5;
        int inc = m.nature / 5, dec = m.nature % 5;   // natures raise/lower Atk, Def, Spe, SpA, SpD
        if (inc != dec)
        {
            if (k - 1 == inc) s = s * 110 / 100;
            if (k - 1 == dec) s = s * 90 / 100;
        }
        out[k] = s;
    }
}
}

std::vector<u32> StatTraining::FindPartiesInRAM(NDS* nds)
{
    return FindParties(nds);
}

float StatTraining::rnd()
{
    seed = seed * 1103515245 + 12345;
    return ((seed >> 8) & 0xFFFF) / 65536.0f;
}

void StatTraining::open(NDS* nds)
{
    party.clear();
    auto parties = FindParties(nds);
    if (!parties.empty())
    {
        u8* base = nds->MainRAM + parties[0];
        u32 n = Rd32(base + 4);
        for (u32 i = 0; i < n; i++)
        {
            u8 abcd[128];
            u16 ext[42];
            const u8* pk = base + 8 + i * PartyEntry;
            if (Decode(pk, abcd, ext)) party.push_back(ReadMon(pk, abcd, ext));
        }
    }
    phase = PickMon;
    if (monCursor >= (int)party.size()) monCursor = 0;
}

// Harder for a Pokemon that already has a high value in the stat, and when its held item
// doubles the EVs. The hardest settings are still beatable: the wind never outpaces the
// marker, Guard always leaves 0.3 s to react, Sprint asks for 8 presses a second at most.
void StatTraining::tune()
{
    diff = 0; statValue = 0; itemHarder = false;
    if (monCursor < (int)party.size())
    {
        const Mon& m = party[monCursor];
        auto it = baseStats.find(m.species);
        if (it != baseStats.end())
        {
            int st[6];
            CalcStats(it->second, m, st);
            statValue = st[stat];
        }
        // about 0 at level 5, about 0.5 for a strong stat at level 50, 1 near the top at 100
        float lo = stat == 0 ? 30 : 20, span = stat == 0 ? 330 : 280;
        float s = std::max(0.f, std::min(1.f, (statValue - lo) / span));
        itemHarder = DoublesEVs(m.item, stat);
        diff = std::min(1.f, 0.75f * s + (itemHarder ? 0.25f : 0));
    }
    float d = diff;
    windAccel = 0.0012f + 0.0010f * d;           // gusts change faster
    windMax = 0.0090f + 0.0005f * d;             // < the marker's 0.010 per frame
    zoneStart = 0.20f - 0.03f * d;               // green zone half-width
    zoneEnd = 0.07f - 0.02f * d;
    powerSpeed = 1 + 0.2f * d;                   // needle speed (the last strike is already fast)
    powerTol = 0.26f - 0.03f * d;                // how close to the middle counts
    guardStart = int(56 - 12 * d);               // frames to react to an attack
    guardMin = int(22 - 4 * d);
    sprintTarget = int(60 + 22 * d);             // presses in 10 s for 100%
    focusShow = int(34 - 10 * d);                // frames each step of the pattern is shown
    focusExtra = d >= 0.6f ? 1 : 0;              // patterns one step longer
    calmGap = int(54 - 12 * d);                  // rings come faster
    calmTol = 1 - 0.3f * d;                      // tighter timing
}

void StatTraining::startGame()
{
    tune();
    t = round = flash = hits = count = feedback = feedbackTimer = seqShown = seqInput = 0;
    pos = 0.5f; vel = wind = score = 0; lastSide = -1;
    showing = waiting = false;
    seq.clear();
    beatJudged.assign(CalmBeats, 0);
    seed ^= frameCount * 2654435761u;
    if (stat == 2) for (int i = 0; i < GuardAttacks; i++) seq.push_back(int(rnd() * 4) & 3);
    if (stat == 4) { for (int i = 0; i < 3 + FocusRounds; i++) seq.push_back(int(rnd() * 4) & 3); showing = true; }
    if (stat == 2) t = -30;
    phase = Play;
}

// Tests: what the overlay shows and the game's numbers, so a test can play each game by its rules
QJsonObject StatTraining::controlState() const
{
    static const char* Phases[] = {"off", "pick_mon", "pick_stat", "intro", "play", "result"};
    QJsonArray sq, judged, evs, mons;
    for (int v : seq) sq.append(v);
    for (int v : beatJudged) judged.append(v);
    for (const Mon& m : party)
    {
        QJsonArray e;
        for (int k = 0; k < 6; k++) e.append(m.evs[k]);
        mons.append(QJsonObject{{"species", m.species}, {"level", m.level}, {"item", m.item}, {"evs", e}});
    }
    const float half = zoneStart - (zoneStart - zoneEnd) * t / EnduranceFrames;
    return QJsonObject{{"phase", Phases[phase]}, {"stat", stat}, {"mon", monCursor}, {"stat_cursor", statCursor},
                       {"t", t}, {"round", round}, {"pos", pos}, {"wind", wind}, {"half", half}, {"hits", hits}, {"count", count},
                       {"score", score}, {"feedback", feedback}, {"feedback_timer", feedbackTimer},
                       {"seq", sq}, {"seq_input", seqInput}, {"showing", showing}, {"judged", judged},
                       {"power_speed", powerSpeed}, {"guard_window", std::max(guardMin, guardStart - round * 2)},
                       {"focus_len", 3 + focusExtra + round}, {"calm_first", CalmFirst}, {"calm_gap", calmGap}, {"calm_tol", calmTol},
                       {"sprint_target", sprintTarget}, {"pct", pct}, {"gained", gained}, {"note", QString::fromStdString(resultNote)},
                       {"difficulty", diff}, {"party", mons}};
}

// One frame of the current game. pressed / held: DS button bits (1 = pressed).
void StatTraining::tickGame(u32 pressed, u32 held)
{
    bool done = false;
    if (feedbackTimer > 0) feedbackTimer--;
    switch (stat)
    {
    case 0:   // Endurance (HP)
    {
        wind += (rnd() - 0.5f) * windAccel;
        wind = std::max(-windMax, std::min(windMax, wind));
        float in = ((held & BtnRight) ? 0.010f : 0) - ((held & BtnLeft) ? 0.010f : 0);
        pos += wind + in;
        if (pos < 0 || pos > 1) { pos = std::max(0.f, std::min(1.f, pos)); wind = -wind * 0.5f; }
        float half = zoneStart - (zoneStart - zoneEnd) * t / EnduranceFrames;
        if (std::fabs(pos - 0.5f) <= half) hits++;
        if (++t >= EnduranceFrames) { pct = hits * 100 / EnduranceFrames; done = true; }
        break;
    }
    case 1:   // Power Strike (Atk)
    {
        if (feedbackTimer > 0) break;
        if (feedback == 1)   // a strike was just shown: next round
        {
            feedback = 0;
            if (++round >= PowerRounds) { pct = int(score / PowerRounds); done = true; break; }
            t = 0;
        }
        float speed = (0.040f + round * 0.013f) * powerSpeed;
        pos = 0.5f + 0.5f * std::sin(t * speed);
        t++;
        if ((pressed & BtnA) || t > 600)
        {
            float d = std::fabs(pos - 0.5f);
            float s = t > 600 ? 0 : std::max(0.f, 1 - d / powerTol) * 100;
            score += s;
            flash = int(s);
            feedback = 1;
            feedbackTimer = 45;
        }
        break;
    }
    case 2:   // Guard (Def)
    {
        int W = std::max(guardMin, guardStart - round * 2);
        if (t >= 0 && round < GuardAttacks)
        {
            int got = -1;
            for (int d = 0; d < 4; d++) if (pressed & DirBits[d]) got = d;
            bool timeout = t >= W;
            if (got >= 0 || timeout)
            {
                bool ok = got == seq[round];
                if (ok) hits++;
                feedback = ok ? 1 : -1;
                feedbackTimer = 18;
                round++;
                t = -18;
                if (round >= GuardAttacks) { pct = hits * 100 / GuardAttacks; done = true; }
                break;
            }
        }
        t++;
        break;
    }
    case 3:   // Sprint (Spe)
    {
        int side = -1;
        if (pressed & (BtnL | BtnLeft)) side = 0;
        if (pressed & (BtnR | BtnRight)) side = 1;
        if (side >= 0 && side != lastSide) { count++; lastSide = side; }
        if (++t >= SprintFrames) { pct = std::min(100, count * 100 / sprintTarget); done = true; }
        break;
    }
    case 4:   // Focus (SpA)
    {
        int len = 3 + focusExtra + round;
        if (feedbackTimer > 0) break;
        if (feedback == 1) { feedback = 0; round++; if (round >= FocusRounds) { pct = 100; done = true; break; }
                             showing = true; t = 0; seqInput = 0; break; }
        if (showing)
        {
            t++;
            if (t >= 20 + len * focusShow) { showing = false; t = 0; }
            break;
        }
        for (int d = 0; d < 4; d++)
        {
            if (!(pressed & DirBits[d])) continue;
            flash = 12;
            seqShown = d;
            if (d != seq[seqInput]) { pct = round * 100 / FocusRounds; done = true; break; }
            if (++seqInput >= len) { feedback = 1; feedbackTimer = 40; }
            break;
        }
        if (flash > 0) flash--;
        break;
    }
    case 5:   // Calm Mind (SpD)
    {
        if (pressed & BtnA)
        {
            int best = -1, bestErr = 99;
            for (int k = 0; k < CalmBeats; k++)
            {
                if (beatJudged[k]) continue;
                int err = std::abs(t - (CalmFirst + k * calmGap));
                if (err < bestErr) { bestErr = err; best = k; }
            }
            if (best >= 0 && bestErr <= int(14 * calmTol))
            {
                int s = bestErr <= int(3 * calmTol + 0.5f) ? 100 : bestErr <= int(6 * calmTol) ? 70
                      : bestErr <= int(10 * calmTol) ? 40 : 0;
                score += s;
                beatJudged[best] = 1;
                flash = s;
                feedbackTimer = 30;
            }
        }
        for (int k = 0; k < CalmBeats; k++)
            if (!beatJudged[k] && t > CalmFirst + k * calmGap + int(14 * calmTol)) { beatJudged[k] = 1; flash = 0; feedbackTimer = 30; }
        if (++t > CalmFirst + (CalmBeats - 1) * calmGap + 40) { pct = int(score / CalmBeats); done = true; }
        break;
    }
    }
    if (done) phase = Result;
}

// Tests only (the control port's boost_party): every party Pokemon in RAM to `level`, with EVs in
// HP / Def / SpD (252 / 252 / 6) so it takes hits well, stats recalculated, HP full. With `expFor`
// the EXP (block A +8) is set to the level's start by the species' growth rate (the battle panel's
// W lines): with the level byte alone the next battle's EXP levelled it from its old EXP again (a
// long chain of level-up screens, or "stays at 13", 2026-12-02). Nothing is saved unless the game saves.
int StatTraining::boostParty(NDS* nds, int level, int lead, const std::function<u32(int, int)>& expFor)
{
    level = std::max(1, std::min(100, level));
    int edited = 0;
    for (u32 o : FindParties(nds))
    {
        u8* base = nds->MainRAM + o;
        u32 n = Rd32(base + 4);
        // `lead`: that party member goes first (swapped with the first; the records are moved whole)
        if (lead > 0 && (u32)lead < n && n <= 6)
        {
            u8 tmp[PartyEntry];
            memcpy(tmp, base + 8, PartyEntry);
            memcpy(base + 8, base + 8 + lead * PartyEntry, PartyEntry);
            memcpy(base + 8 + lead * PartyEntry, tmp, PartyEntry);
        }
        for (u32 i = 0; i < n && i < 6; i++)
        {
            u8* pk = base + 8 + i * PartyEntry;
            u8 abcd[128];
            u16 ext[42];
            if (!Decode(pk, abcd, ext)) continue;
            Mon cur = ReadMon(pk, abcd, ext);
            auto it = baseStats.find(cur.species);
            if (it == baseStats.end() || !cur.species) continue;
            const int evs[6] = {252, 0, 252, 0, 0, 6};
            for (int k = 0; k < 6; k++) { cur.evs[k] = evs[k]; abcd[0x10 + k] = u8(evs[k]); }
            cur.level = level;
            ((u8*)ext)[4] = u8(level);
            if (expFor)
            {
                const u32 exp = expFor(cur.species, level);
                memcpy(abcd + 8, &exp, 4);
            }
            int st[6];
            CalcStats(it->second, cur, st);
            ext[3] = ext[4] = u16(st[0]);
            for (int k = 1; k < 6; k++) ext[4 + k] = u16(st[k]);
            Encode(pk, abcd, ext);
            edited++;
        }
    }
    return edited;
}

void StatTraining::finishGame(NDS* nds)
{
    gained = 0;
    resultNote.clear();
    if (monCursor >= (int)party.size()) return;
    Mon& m = party[monCursor];
    int want = 0;
    if (pct >= MinPercent)
        want = 8 * int(std::lround((8 + (pct - MinPercent) * (MaxEVs - 8.0) / (100 - MinPercent)) / 8));
    if (want > 0 && DoublesEVs(m.item, stat)) want *= 2;
    int total = 0;
    for (int e : m.evs) total += e;
    int add = std::max(0, std::min({want, 255 - m.evs[stat], 510 - total}));
    if (want > 0 && add < want)
        resultNote = add == 0 ? "This Pokemon can't gain more EVs here." : "Capped: 255 per stat, 510 in total.";
    if (add <= 0) return;

    auto it = baseStats.find(m.species);
    int edited = 0;
    for (u32 o : FindParties(nds))
    {
        u8* base = nds->MainRAM + o;
        u32 n = Rd32(base + 4);
        for (u32 i = 0; i < n; i++)
        {
            u8* pk = base + 8 + i * PartyEntry;
            if (Rd32(pk) != m.pid) continue;
            u8 abcd[128];
            u16 ext[42];
            if (!Decode(pk, abcd, ext)) continue;
            Mon cur = ReadMon(pk, abcd, ext);
            cur.evs[stat] = std::min(255, cur.evs[stat] + add);
            abcd[0x10 + stat] = u8(cur.evs[stat]);
            if (it != baseStats.end())   // the game only recalculates on level-up; do it now
            {
                int st[6];
                CalcStats(it->second, cur, st);
                int oldMax = ext[4], hp = ext[3];
                ext[4] = u16(st[0]);
                if (hp > 0) ext[3] = u16(std::max(1, std::min<int>(st[0], hp + st[0] - oldMax)));
                for (int k = 1; k < 6; k++) ext[4 + k] = u16(st[k]);
            }
            Encode(pk, abcd, ext);
            edited++;
        }
    }
    if (edited)
    {
        gained = add;
        m.evs[stat] += add;
    }
    else resultNote = "Couldn't find this Pokemon in memory; no EVs added.";
}

// What a finger at `pt` presses on the current screen. fresh = it just touched down (picks
// and buttons happen on touch-down; held zones count while it stays).
u32 StatTraining::touchButtons(QPointF pt, bool fresh, int* pick) const
{
    // (the X is drawn small: on a phone it's hit within at least 48 units round its centre)
    const int grow = std::max(0, (48 - closeRect.width()) / 2);
    if (closeRect.adjusted(-grow, -grow, grow, grow).contains(pt.toPoint())) return fresh ? BtnB : 0;
    switch (phase)
    {
    case PickMon:
    case PickStat:
        for (int i = 0; i < (int)pickRects.size(); i++)
            if (pickRects[i].contains(pt.toPoint())) { if (fresh) *pick = i; return 0; }
        return 0;
    case Intro:
        return (fresh && startRect.contains(pt.toPoint())) ? BtnA : 0;
    case Result:
        return fresh ? BtnA : 0;
    case Play:
    {
        if (!playRect.contains(pt.toPoint())) return 0;
        QPointF c = playRect.center();
        auto dirFromCentre = [&]() -> u32 {
            qreal dx = pt.x() - c.x(), dy = pt.y() - c.y();
            if (std::fabs(dx) > std::fabs(dy)) return dx > 0 ? BtnRight : BtnLeft;
            return dy > 0 ? BtnDown : BtnUp;
        };
        switch (stat)
        {
        case 0: return pt.x() < c.x() ? BtnLeft : BtnRight;                 // Endurance: hold a side
        case 3: return fresh ? (pt.x() < c.x() ? BtnL : BtnR) : 0;          // Sprint: tap sides in turn
        case 2: case 4: return fresh ? dirFromCentre() : 0;                // Guard / Focus: tap a direction
        default: return fresh ? BtnA : 0;                                  // Power Strike / Calm Mind: tap
        }
    }
    default:
        return 0;
    }
}

void StatTraining::touch(const std::vector<std::pair<int, QPointF>>& points)
{
    u32 held = 0, fresh = 0;
    int pick = -1;
    std::set<int> ids;
    for (const auto& [id, pt] : points)
    {
        ids.insert(id);
        bool isNew = !touchIds.count(id);
        u32 b = touchButtons(pt, isNew, &pick);
        held |= b;
        if (isNew) fresh |= b;
    }
    touchIds = ids;
    // Endurance holds its side while the finger stays; everything else is a tap
    touchHeld = (phase == Play && stat == 0) ? held : 0;
    if (fresh) touchLatch.fetch_or(fresh);
    if (pick >= 0) pickReq = pick;
}

bool StatTraining::update(NDS* nds, u32 mask, bool inBattle)
{
    frameCount++;
    // touch input as DS buttons (active low): held zones, plus new taps for at least 3 frames
    if (u32 l = touchLatch.exchange(0)) { latchHeld |= l; latchFrames = 3; }
    mask &= ~(touchHeld.load() | latchHeld | testHeld.load());
    if (testFrames > 0 && --testFrames == 0) testHeld = 0;   // (tests: testHold for n frames)
    if (latchFrames > 0 && --latchFrames == 0) latchHeld = 0;
    int pick = pickReq.exchange(-1);
    u32 held = ~mask & 0xFFF;
    u32 pressed = ~mask & lastMask & 0xFFF;
    lastMask = mask;

    bool toggle = toggleReq;
    toggleReq = false;
    if (phase == Off)
    {
        if (!inBattle && (toggle || ((held & BtnSelect) && (pressed & BtnR)))) { open(nds); return true; }
        return false;
    }
    if (inBattle || toggle) { phase = Off; return false; }

    int n = (int)party.size();
    if (pick >= 0)   // a row / tile tapped: choose it
    {
        if (phase == PickMon && pick < n) { monCursor = pick; pressed |= BtnA; }
        else if (phase == PickStat && pick < 6) { statCursor = pick; pressed |= BtnA; }
    }
    switch (phase)
    {
    case PickMon:
        if (pressed & BtnB) { phase = Off; return true; }
        if (n == 0) break;
        if (pressed & BtnUp) monCursor = (monCursor + n - 1) % n;
        if (pressed & BtnDown) monCursor = (monCursor + 1) % n;
        if (pressed & BtnA) phase = PickStat;
        break;
    case PickStat:
        if (pressed & BtnB) { phase = PickMon; break; }
        if (pressed & BtnLeft) statCursor = (statCursor + 5) % 6;
        if (pressed & BtnRight) statCursor = (statCursor + 1) % 6;
        if (pressed & BtnUp) statCursor = (statCursor + 3) % 6;
        if (pressed & BtnDown) statCursor = (statCursor + 3) % 6;
        if (pressed & BtnA) { stat = statCursor; phase = Intro; tune(); }
        break;
    case Intro:
        if (pressed & BtnB) { phase = PickStat; break; }
        if (pressed & BtnA) startGame();
        break;
    case Play:
        tickGame(pressed, held);
        if (phase == Result) finishGame(nds);
        break;
    case Result:
        if (pressed & (BtnA | BtnB)) phase = PickStat;
        break;
    default:
        break;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------

namespace
{
QString MonName(const StatTraining::Mon& m, const std::map<int, std::string>& names)
{
    if (!m.nickname.empty()) return QString::fromUtf16(m.nickname.data(), (int)m.nickname.size());
    auto it = names.find(m.species);
    return it != names.end() ? QString::fromStdString(it->second) : QString("#%1").arg(m.species);
}

void Arrow(QPainter& p, QPointF c, int dir, qreal size, const QColor& col)
{
    QPolygonF tri;
    tri << QPointF(0, -size) << QPointF(size * 0.8, size * 0.6) << QPointF(-size * 0.8, size * 0.6);
    p.save();
    p.translate(c);
    p.rotate(dir * 90);
    p.setPen(QPen(QColor(40, 40, 52), 3));
    p.setBrush(col);
    p.drawPolygon(tri);
    p.restore();
}
}

void StatTraining::paint(QPainter& p, int w, int h, const std::map<int, std::string>& names)
{
    if (phase == Off) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, w, h), QColor(12, 13, 19, 205));
    // (a colour direction for Duotone's own row, developer mock-ups: MenuStyle::OwnColours)
    QColor rowBtn(72, 96, 152), ring = PanelStyle::Duo::Pink, headInk = Qt::white;
    if (MenuStyle::OwnPalette() != 0)
    {
        const MenuStyle::OwnTone o = MenuStyle::OwnColours(1, MenuStyle::CurrentRosa());
        rowBtn = QColor::fromRgbF(o.dark.redF() * 0.6 + o.bright.redF() * 0.4, o.dark.greenF() * 0.6 + o.bright.greenF() * 0.4, o.dark.blueF() * 0.6 + o.bright.blueF() * 0.4);
        ring = o.bright;
        headInk = o.bright;
    }

    QRect card(w * 0.10, h * 0.07, w * 0.80, h * 0.86);
    PanelStyle::DuoCard(p, card, h * 0.03);

    QFont font = p.font();
    font.setBold(true);
    int unit = h / 22;
    QRect title(card.x(), card.y() + unit * 0.4, card.width(), unit * 1.4);
    PanelStyle::SetGameFont(font, unit);
    p.setFont(font);
    QString heading = phase == PickMon ? "TRAINING - choose a Pokemon"
                    : phase == PickStat ? "TRAINING - choose a stat"
                    : QString("%1 - %2").arg(StatNames[stat]).arg(GameNames[stat]).toUpper();
    OutlinedText(p, title, Qt::AlignCenter, heading, headInk);
    QRect body = card.adjusted(unit, unit * 2.2, -unit, -unit * 1.6);
    QRect footer(card.x(), card.bottom() - unit * 1.4, card.width(), unit);

    // tap targets of this paint (touch / mouse); X top-right goes back (B)
    pickRects.clear();
    startRect = playRect = QRect();
    closeRect = QRect(card.right() - unit * 1.9, card.y() + unit * 0.45, unit * 1.3, unit * 1.3);
    {
        QPainterPath cb;
        cb.addEllipse(closeRect);
        p.fillPath(cb, QColor(96, 104, 128));
        p.setPen(QPen(Qt::white, std::max(2, unit / 10)));
        p.drawPath(cb);
        qreal m = closeRect.width() * 0.3;
        p.drawLine(QPointF(closeRect.left() + m, closeRect.top() + m), QPointF(closeRect.right() - m, closeRect.bottom() - m));
        p.drawLine(QPointF(closeRect.right() - m, closeRect.top() + m), QPointF(closeRect.left() + m, closeRect.bottom() - m));
    }
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
    p.setFont(font);

    const Mon* mon = monCursor < (int)party.size() ? &party[monCursor] : nullptr;

    if (phase == PickMon)
    {
        OutlinedText(p, footer, Qt::AlignCenter, "Tap a Pokemon (or Up/Down + A)    X or B: close", QColor(220, 220, 230));
        if (party.empty())
            OutlinedText(p, body, Qt::AlignCenter, "No party found.");
        int rh = std::min(int(body.height() / 6.4), int(unit * 2.4));
        for (int i = 0; i < (int)party.size(); i++)
        {
            const Mon& m = party[i];
            QRect r(body.x(), body.y() + i * (rh + unit * 0.25), body.width(), rh);
            pickRects.push_back(r);
            GameButton(p, r, rowBtn, rh * 0.3);
            if (i == monCursor)
            {
                QPainterPath hp;
                hp.addRoundedRect(r.adjusted(-5, -5, 5, 5), rh * 0.3 + 5, rh * 0.3 + 5);
                p.setPen(QPen(ring, 5));
                p.drawPath(hp);
            }
            PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(rh * 0.36)));
            p.setFont(font);
            OutlinedText(p, r.adjusted(rh * 0.4, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter,
                         QString("%1   Lv%2").arg(MonName(m, names)).arg(m.level));
            int total = 0;
            QString evs;
            for (int k = 0; k < 6; k++) { total += m.evs[k]; evs += QString("%1 %2   ").arg(StatNames[k]).arg(m.evs[k]); }
            PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(8), int(rh * 0.24)));
            p.setFont(font);
            OutlinedText(p, r.adjusted(0, 0, -rh * 0.4, 0), Qt::AlignRight | Qt::AlignVCenter,
                         QString("%1  EVs %2/510").arg(evs.trimmed()).arg(total), QColor(230, 230, 240));
        }
    }
    else if (phase == PickStat)
    {
        OutlinedText(p, footer, Qt::AlignCenter, "Tap a stat (or D-pad + A)    X or B: back", QColor(220, 220, 230));
        int cols = 3, gap = unit * 0.5;
        int tw = (body.width() - gap * (cols - 1)) / cols, th = (body.height() - unit * 1.2 - gap) / 2;
        if (mon)
        {
            PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.6)));
            p.setFont(font);
            OutlinedText(p, QRect(body.x(), body.y(), body.width(), unit), Qt::AlignCenter,
                         QString("Training %1").arg(MonName(*mon, names)), QColor(255, 224, 120));
        }
        for (int k = 0; k < 6; k++)
        {
            QRect r(body.x() + (k % 3) * (tw + gap), body.y() + unit * 1.2 + (k / 3) * (th + gap), tw, th);
            pickRects.push_back(r);
            GameButton(p, r, StatColors[k], unit * 0.5);
            if (k == statCursor)
            {
                QPainterPath hp;
                hp.addRoundedRect(r.adjusted(-6, -6, 6, 6), unit * 0.5 + 6, unit * 0.5 + 6);
                p.setPen(QPen(ring, 6));
                p.drawPath(hp);
            }
            PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(unit * 0.95)));
            p.setFont(font);
            OutlinedText(p, QRect(r.x(), r.y() + th * 0.12, r.width(), th * 0.35), Qt::AlignCenter, StatNames[k]);
            PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.6)));
            p.setFont(font);
            OutlinedText(p, QRect(r.x(), r.y() + th * 0.45, r.width(), th * 0.2), Qt::AlignCenter, GameNames[k]);
            if (mon)
                OutlinedText(p, QRect(r.x(), r.y() + th * 0.68, r.width(), th * 0.2), Qt::AlignCenter,
                             QString("EVs %1/255").arg(mon->evs[k]), QColor(240, 240, 250));
        }
    }
    else if (phase == Intro)
    {
        // Start button (A) in the footer
        startRect = QRect(card.center().x() - unit * 3, card.bottom() - unit * 1.9, unit * 6, unit * 1.5);
        GameButton(p, startRect, QColor(64, 176, 72), unit * 0.5);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(unit * 0.8)));
        p.setFont(font);
        OutlinedText(p, startRect, Qt::AlignCenter, "Start");
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(unit * 0.8)));
        p.setFont(font);
        OutlinedText(p, body.adjusted(0, 0, 0, -unit * 4), Qt::AlignCenter, Instructions[stat]);
        // how hard it is, and why: the Pokemon's current stat and its held item
        static const char* levels[4] = {"Easy", "Normal", "Hard", "Very hard"};
        static const QColor levelColors[4] = {QColor(120, 230, 120), QColor(240, 240, 250),
                                              QColor(255, 180, 90), QColor(255, 110, 100)};
        int lv = std::min(3, int(diff * 4));
        QString why = QString("%1 %2").arg(StatNames[stat]).arg(statValue);
        if (itemHarder) why += ", held item";
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.7)));
        p.setFont(font);
        OutlinedText(p, QRect(body.x(), body.bottom() - unit * 3.8, body.width(), unit * 1.2), Qt::AlignCenter,
                     QString("Difficulty: %1 (%2)").arg(levels[lv]).arg(why), levelColors[lv]);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.6)));
        p.setFont(font);
        OutlinedText(p, QRect(body.x(), body.bottom() - unit * 2.5, body.width(), unit * 2), Qt::AlignCenter,
                     (mon && DoublesEVs(mon->item, stat))
                         ? QString("Score %1%+ for up to %3 %2 EVs (doubled by its item)").arg(MinPercent).arg(StatNames[stat]).arg(MaxEVs * 2)
                         : QString("Score %1%+ for up to %3 %2 EVs (x2 with a Power item)").arg(MinPercent).arg(StatNames[stat]).arg(MaxEVs),
                     QColor(255, 224, 120));
    }
    else if (phase == Play)
    {
        playRect = body;
        paintGame(p, body);
    }
    else if (phase == Result)
    {
        OutlinedText(p, footer, Qt::AlignCenter, "Tap or A: continue", QColor(220, 220, 230));
        PanelStyle::SetGameFont(font, std::max(12, int(unit * 2.2)));
        p.setFont(font);
        OutlinedText(p, QRect(body.x(), body.y() + unit, body.width(), unit * 3), Qt::AlignCenter,
                     QString("%1%").arg(pct), pct >= MinPercent ? QColor(120, 230, 120) : QColor(240, 120, 110));
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(unit * 0.9)));
        p.setFont(font);
        QString line = gained > 0 ? QString("%1 gained %2 %3 EVs!").arg(mon ? MonName(*mon, names) : "").arg(gained).arg(StatNames[stat])
                     : pct < MinPercent ? QString("Not quite - %1% needed. Try again!").arg(MinPercent)
                     : QString("No EVs gained.");
        OutlinedText(p, QRect(body.x(), body.y() + unit * 4.5, body.width(), unit * 1.5), Qt::AlignCenter, line);
        if (!resultNote.empty())
        {
            PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.6)));
            p.setFont(font);
            OutlinedText(p, QRect(body.x(), body.y() + unit * 6.2, body.width(), unit), Qt::AlignCenter,
                         QString::fromStdString(resultNote), QColor(255, 224, 120));
        }
        if (mon)
        {
            PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.6)));
            p.setFont(font);
            OutlinedText(p, QRect(body.x(), body.y() + unit * 7.6, body.width(), unit), Qt::AlignCenter,
                         QString("%1 EVs now %2/255").arg(StatNames[stat]).arg(mon->evs[stat]), QColor(230, 230, 240));
        }
    }
    p.restore();
}

bool StatTraining::drawIcon(QPainter& p, QPointF c, qreal size, float bounce)
{
    if (monCursor >= (int)party.size()) return false;
    int sp = party[monCursor].species;
    auto it = icons.find(sp);
    if (it == icons.end())
        it = icons.emplace(sp, QImage(QString::fromStdString(iconDir + "/" + std::to_string(sp) + ".png"))).first;
    const QImage& img = it->second;
    if (img.isNull() || img.width() < 32 || img.height() < 32) return false;
    int k = std::max(1, int(size / 32 + 0.5));   // whole pixels, like the game's sprites
    int frame = img.height() >= 64 ? (frameCount / 12) % 2 : 0;
    QRectF dst(c.x() - 16 * k, c.y() - 16 * k - bounce * 6 * k, 32 * k, 32 * k);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(dst, img, QRectF(0, frame * 32, 32, 32));
    p.restore();
    return true;
}

void StatTraining::paintGame(QPainter& p, const QRect& a)
{
    QFont font = p.font();
    font.setBold(true);
    int unit = a.height() / 14;
    QColor col = StatColors[stat];
    auto timerBar = [&](float frac) {
        QRect r(a.x(), a.bottom() - unit * 0.6, a.width(), unit * 0.4);
        p.fillRect(r, QColor(20, 20, 30));
        p.fillRect(QRect(r.x(), r.y(), int(r.width() * std::max(0.f, 1 - frac)), r.height()), col);
    };
    auto label = [&](const QRect& r, const QString& s, const QColor& c = Qt::white, qreal size = 0.8) {
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * size)));
        p.setFont(font);
        OutlinedText(p, r, Qt::AlignCenter, s, c);
    };

    switch (stat)
    {
    case 0:   // Endurance
    {
        // touch: hold either half of the screen
        label(QRect(a.x(), a.bottom() - unit * 2.4, a.width() / 2, unit * 1.2), "\u25C0 hold", QColor(200, 200, 215), 0.7);
        label(QRect(a.center().x(), a.bottom() - unit * 2.4, a.width() / 2, unit * 1.2), "hold \u25B6", QColor(200, 200, 215), 0.7);
        QRect track(a.x(), a.center().y() - unit, a.width(), unit * 2);
        p.fillRect(track, QColor(20, 20, 30));
        float half = zoneStart - (zoneStart - zoneEnd) * t / EnduranceFrames;
        int zx = track.x() + int(track.width() * (0.5f - half));
        p.fillRect(QRect(zx, track.y(), int(track.width() * 2 * half), track.height()), QColor(80, 200, 100, 200));
        int mx = track.x() + int(track.width() * pos);
        bool inZone = std::fabs(pos - 0.5f) <= half;
        p.setPen(QPen(inZone ? QColor(255, 255, 255) : QColor(255, 110, 100), 4));
        p.setBrush(QColor(20, 20, 30, 150));
        p.drawEllipse(QPoint(mx, track.center().y()), int(unit * 1.3), int(unit * 1.3));   // red ring: out of the zone
        p.setBrush(Qt::NoBrush);
        if (!drawIcon(p, QPointF(mx, track.center().y()), unit * 2.6))
        {
            p.setPen(QPen(QColor(40, 40, 52), 3));
            p.setBrush(inZone ? QColor(255, 255, 255) : QColor(255, 110, 100));
            p.drawEllipse(QPoint(mx, track.center().y()), int(unit * 0.8), int(unit * 0.8));
            p.setBrush(Qt::NoBrush);
        }
        label(QRect(a.x(), a.y(), a.width(), unit * 2), QString("In the zone: %1%").arg(t ? hits * 100 / t : 100));
        timerBar(float(t) / EnduranceFrames);
        break;
    }
    case 1:   // Power Strike
    {
        QRect bar(a.x() + a.width() * 0.05, a.center().y() - unit, a.width() * 0.9, unit * 2);
        p.fillRect(bar, QColor(20, 20, 30));
        int cx = bar.center().x(), zw = int(bar.width() * powerTol);
        p.fillRect(QRect(cx - zw, bar.y(), 2 * zw, bar.height()), QColor(240, 200, 60, 120));
        p.fillRect(QRect(cx - zw / 4, bar.y(), zw / 2, bar.height()), QColor(255, 120, 60, 200));
        int nx = bar.x() + int(bar.width() * pos);
        p.fillRect(QRect(nx - 3, bar.y() - unit * 0.5, 6, bar.height() + unit), Qt::white);
        // the Pokemon rides the needle; it hops when it strikes
        float hop = feedbackTimer > 0 ? std::sin(feedbackTimer * 3.14159f / 45) : 0;
        drawIcon(p, QPointF(nx, bar.y() - unit * 1.8), unit * 2.6, hop);
        label(QRect(a.x(), a.y(), a.width(), unit * 2), QString("Strike %1 / %2").arg(std::min(round + 1, PowerRounds)).arg(PowerRounds));
        if (feedbackTimer > 0)
            label(QRect(a.x(), bar.bottom() + unit, a.width(), unit * 2),
                  flash >= 90 ? "PERFECT!" : flash >= 60 ? "Great!" : flash >= 30 ? "Good" : "Miss", col, 1.2);
        break;
    }
    case 2:   // Guard
    {
        QPoint c = a.center();
        int R = std::min(a.width(), a.height()) * 0.42;
        p.setPen(QPen(QColor(120, 140, 200), 4));
        p.setBrush(QColor(60, 80, 140, 160));
        p.drawEllipse(c, int(unit * 1.4), int(unit * 1.4));
        p.setBrush(Qt::NoBrush);
        drawIcon(p, QPointF(c), unit * 2.4, feedbackTimer > 0 && feedback < 0 ? 0.3f : 0);   // flinches when hit
        if (t >= 0 && round < GuardAttacks)
        {
            int W = std::max(guardMin, guardStart - round * 2);
            float d = 1 - float(t) / W;
            int dir = seq[round];
            QPointF off[4] = {QPointF(0, -1), QPointF(1, 0), QPointF(0, 1), QPointF(-1, 0)};
            QPointF pt = QPointF(c) + off[dir] * (unit * 1.6 + d * (R - unit * 1.6));
            Arrow(p, pt, (dir + 2) % 4, unit * 0.9, QColor(255, 100, 80));
        }
        label(QRect(a.x(), a.y(), a.width(), unit * 2), QString("Blocked %1 / %2").arg(hits).arg(GuardAttacks));
        if (feedbackTimer > 0)
            label(QRect(a.x(), a.bottom() - unit * 3, a.width(), unit * 2), feedback > 0 ? "Blocked!" : "Hit!",
                  feedback > 0 ? QColor(120, 230, 120) : QColor(240, 120, 110), 1.1);
        break;
    }
    case 3:   // Sprint
    {
        label(QRect(a.x(), a.y() + unit, a.width(), unit * 4), QString::number(count), col, 3.5);
        QRect l(a.x() + a.width() * 0.15, a.center().y() + unit, a.width() * 0.3, unit * 3);
        QRect r(a.x() + a.width() * 0.55, a.center().y() + unit, a.width() * 0.3, unit * 3);
        GameButton(p, l, lastSide == 1 || lastSide < 0 ? QColor(240, 200, 60) : QColor(90, 90, 100), unit * 0.5);
        GameButton(p, r, lastSide == 0 || lastSide < 0 ? QColor(240, 200, 60) : QColor(90, 90, 100), unit * 0.5);
        label(l, "L", Qt::white, 1.4);
        label(r, "R", Qt::white, 1.4);
        // the Pokemon runs: it hops toward the side pressed last
        qreal ix = lastSide == 0 ? l.right() + (r.x() - l.right()) * 0.3
                 : lastSide == 1 ? l.right() + (r.x() - l.right()) * 0.7 : (l.right() + r.x()) / 2.0;
        drawIcon(p, QPointF(ix, l.center().y()), unit * 2.4, (count % 2) ? 0.5f : 0);
        label(QRect(a.x(), a.y() + unit * 5, a.width(), unit), QString("Target: %1").arg(sprintTarget), QColor(220, 220, 230), 0.6);
        timerBar(float(t) / SprintFrames);
        break;
    }
    case 4:   // Focus
    {
        QPoint c = a.center();
        int d = unit * 2.6;
        QPoint centers[4] = {c + QPoint(0, -d), c + QPoint(d, 0), c + QPoint(0, d), c + QPoint(-d, 0)};
        int lit = -1;
        int len = 3 + focusExtra + round;
        if (showing)
        {
            int k = (t - 20) / focusShow, in = (t - 20) % focusShow;
            if (t >= 20 && k < len && in < focusShow * 7 / 10) lit = seq[k];   // a gap between steps
        }
        else if (flash > 0) lit = seqShown;
        for (int i = 0; i < 4; i++)
        {
            QColor base = i == lit ? col.lighter(150) : QColor(70, 70, 90);
            Arrow(p, centers[i], i, unit * 1.1, base);
        }
        drawIcon(p, QPointF(c), unit * 2.4, flash > 0 ? 0.3f : 0);
        label(QRect(a.x(), a.y(), a.width(), unit * 2),
              feedback == 1 && feedbackTimer > 0 ? QString("Round %1 cleared!").arg(round + 1)
              : showing ? QString("Watch... (%1 long)").arg(len)
              : QString("Your turn: %1 / %2").arg(seqInput).arg(len));
        break;
    }
    case 5:   // Calm Mind
    {
        QPoint c = a.center();
        int target = unit * 1.6;
        p.setPen(QPen(Qt::white, 4));
        p.drawEllipse(c, target, target);
        drawIcon(p, QPointF(c), unit * 2.4, feedbackTimer > 0 && flash >= 40 ? 0.3f : 0);
        for (int k = 0; k < CalmBeats; k++)
        {
            if (beatJudged[k]) continue;
            int dt = CalmFirst + k * calmGap - t;
            if (dt < -14 || dt > calmGap) continue;
            int r = target + int(target * 1.6f * dt / calmGap);
            p.setPen(QPen(col, 5));
            p.drawEllipse(c, std::max(4, r), std::max(4, r));
        }
        int judged = 0;
        for (int v : beatJudged) judged += v;
        label(QRect(a.x(), a.y(), a.width(), unit * 2), QString("Ring %1 / %2").arg(std::min(judged + 1, CalmBeats)).arg(CalmBeats));
        if (feedbackTimer > 0)
            label(QRect(a.x(), a.bottom() - unit * 3, a.width(), unit * 2),
                  flash >= 100 ? "PERFECT!" : flash >= 70 ? "Great!" : flash >= 40 ? "Good" : "Miss",
                  flash >= 40 ? QColor(120, 230, 120) : QColor(240, 120, 110), 1.1);
        break;
    }
    }
}

bool StatTraining::ReadPartyMon(const u8* pk, Mon& out, bool& nicknamed, bool& egg)
{
    u8 abcd[128];
    u16 ext[42];
    if (!Decode(pk, abcd, ext)) return false;
    out = ReadMon(pk, abcd, ext);
    const u32 iv = Rd32(abcd + 32 + 0x10);
    nicknamed = iv & 0x80000000u;
    egg = iv & 0x40000000u;
    return true;
}

bool StatTraining::Looks(const u8* pk, int& species, int& form, bool& shiny)
{
    u8 abcd[128];
    u16 ext[42];
    if (!Decode(pk, abcd, ext)) return false;
    const u32 pid = Rd32(pk), ids = Rd32(abcd + 4);   // block A +4 trainer ID, +6 secret ID
    species = Rd16(abcd);
    form = abcd[32 + 0x18] >> 3;
    shiny = ((ids & 0xFFFF) ^ (ids >> 16) ^ (pid >> 16) ^ (pid & 0xFFFF)) < 8;
    return true;
}

int StatTraining::HeldItem(const u8* pk)
{
    u8 abcd[128];
    u16 ext[42];
    if (!Decode(pk, abcd, ext)) return -1;
    return Rd16(abcd + 2);   // block A: species +0, held item +2
}

bool StatTraining::Nickname(const u8* pk, u16 out[11])
{
    u8 abcd[128];
    u16 ext[42];
    out[0] = 0;
    if (!Decode(pk, abcd, ext)) return false;
    if (!(Rd32(abcd + 32 + 0x10) & 0x80000000u)) return false;   // not nicknamed
    int n = 0;
    for (; n < 10; n++)
    {
        u16 c = Rd16(abcd + 64 + 2 * n);
        if (c == 0xFFFF || c == 0) break;
        out[n] = c;
    }
    out[n] = 0;
    return n > 0;
}
