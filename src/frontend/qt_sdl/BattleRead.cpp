/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): reading the battle from RAM.
    The battle mailboxes (IRONBATL, IRONVIEW), the battle's records and targets, its messages,
    the printer and credit sprites, the rarity and Mega effects' watches, the faint switch.
    Members of BattlePanel (BattlePanel.h), in their own file since Refactor 6, branch 5b.
*/

#include <QJsonArray>
#include <QJsonDocument>
#include "IronDebug.h"
#include "IronControl.h"
#include <set>
#include <functional>
#include <QFile>
#include <QDateTime>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

#include <QApplication>
#include <QDir>
#include <QFont>
#include <QMetaObject>
#include <QPainterPath>
#include <QLinearGradient>

#include "TouchControls.h"
#include "TouchFrame.h"
#include "BattlePanel.h"
#include "MenuOptions.h"
#include "MenuTownMap.h"

#include <QClipboard>
#include <QRegularExpression>
#include <QThread>
#include <QGuiApplication>
#include <QScreen>
#include "IronStickGame.h"
#include "IronEngine.h"
#include "IronFx.h"
#include "IronLeave.h"
#include "PanelStyle.h"
#include "SpriteCredits.h"
#include "GameData.h"
#include "MenuIcons.h"
#include "MenuGadgets.h"
#include "EmuInstance.h"
#include "Window.h"
#include "NDS.h"
#include "IRONBATL_reader.h"
#include "IRONDIRC_reader.h"
#include "IRONVIEW_reader.h"
#include "BattlePanelParts.h"


// a move's facts from the game data reader (GameData.h: battle_data.tsv's M lines)
std::optional<BattlePanel::MoveInfo> BattlePanel::moveOf(int id)
{
    GameData::MoveInfo m;
    if (!GameData::Move(id, m)) return std::nullopt;
    MoveInfo mi;
    mi.name = m.name.toStdString();
    mi.type = m.type;
    mi.target = m.target.toStdString();
    mi.category = m.category.toStdString();
    mi.desc = m.description.toStdString();
    mi.power = m.power;
    mi.accuracy = m.accuracy;
    mi.pp = m.pp;
    mi.priority = m.priority;
    return mi;
}

// First of a run of at least two valid records, RecordStride apart, before the chooser byte.
// (loose: the engine's records, whose PP may be above the game's maximum: ValidRecord)
u32 FindRecords(NDS* nds, u32 chooserAddr, bool loose = false)
{
    for (u32 r = chooserAddr - RecordsSearchFrom; r < chooserAddr - RecordsSearchTo; r += 4)
        if (ValidRecord(nds, r, loose) && ValidRecord(nds, r + RecordStride, loose) && !ValidRecord(nds, r - RecordStride, loose))
            return r;
    return 0;
}

bool BattlePanel::locate(NDS* nds)
{
    if (Rd32(nds, HandlerMain & ~1u) != HandlerMainCode) { slot = 0; rec0 = 0; return false; }

    // the chooser byte: 0 / 1 (left / right) in a double; in a battle with four trainers it can be
    // more (6 on the partner's game of a link battle): fine when the mailbox says whose Pokemon is ours
    auto chooserOk = [&](u8 v) { return v <= 3 || (mbPokeCon && v < 24); };
    if (slot && rec0 && chooserOk(Rd8(nds, slot - ChooserFromSlot)) && ValidRecord(nds, rec0, engineMons)) return true;
    auto valid = [&](u32 s) {
        u32 chooserAddr = s - ChooserFromSlot;
        if (!chooserOk(Rd8(nds, chooserAddr))) return false;
        rec0 = FindRecords(nds, chooserAddr, engineMons);
        // a tag or link battle can lay the records out differently: our first Pokemon from the
        // battle code's mailbox will do (the active Pokemon come from there too)
        // (only a real UI slot: not the battle code's own copy of the handler address, ov167
        // 0x21998c0-0x21db000, and with a small sub-state after it)
        if (!rec0 && mbPokeCon && !(s >= 0x021998C0 && s < 0x021DB000) && Rd32(nds, s + 4) < 32)
        {
            u32 p = mailboxFront(nds, mbMyClient, 0);
            if (p) rec0 = p + RecStartFromSpecies;
        }
        return rec0 != 0;
    };
    slot = 0;
    rec0 = 0;

    if (scanCooldown-- > 0) return false;
    scanCooldown = 30;
    for (u32 a = 0x02000000; a < 0x02400000; a += 4)
    {
        if (KnownHandler(Rd32(nds, a)) && valid(a)) { slot = a; return true; }
    }
    return false;
}

// The battle code's mailbox: found by its magic words; the live copy is the one whose client
// step counter (+0x88) moves (the code module is loaded again for each battle and leaves copies).
// The 3D fills the screen whatever its shape: the game's IRONVIEW mailbox (field code module,
// src/code/field/widescreen.cpp: "IRONVIEW", then the top and bottom screens' shown width / height
// in 16.16) is found by scanning RAM (again every 2 s while it isn't there) and written every
// frame; its 3D cameras read it when they set up their projection.
void BattlePanel::writeViewMailbox(NDS* nds)
{
    auto valid = [&](u32 a) { return Rd32(nds, a) == View::MagicA && Rd32(nds, a + 4) == View::MagicB; };
    if (viewMailbox && !valid(viewMailbox)) viewMailbox = 0;
    if (!viewMailbox)
    {
        if (viewScan > 0) { viewScan--; return; }
        viewScan = 120;
        u32 size = nds->MainRAMMask + 1;
        for (u32 o = 0; o + View::Size <= size; o += 4)
            if (valid(0x02000000 + o)) { viewMailbox = 0x02000000 + o; break; }
        if (!viewMailbox) return;
    }
    float top, bottom;
    {
        std::lock_guard<std::mutex> lock(mutex);
        top = topAspectShown;
        bottom = bottomAspectShown;
    }
    auto fixed = [](float a) -> u32 { return a > 0 ? u32(a * 65536.f + 0.5f) : 0u; };
    u32 v[2] = {fixed(top), fixed(bottom)};
    memcpy(&nds->MainRAM[(viewMailbox + View::OffTopAspect) & nds->MainRAMMask], v, sizeof v);   // (and bottomAspect)
    // topNarrow / bottomNarrow: (4/3) / shown, how much narrower battle sprites drawn in the flat camera are
    // squeezed (the game has no division of its own)
    u32 n[2] = {top > 0 ? fixed((4.f / 3.f) / top) : 0u, bottom > 0 ? fixed((4.f / 3.f) / bottom) : 0u};
    memcpy(&nds->MainRAM[(viewMailbox + View::OffTopNarrow) & nds->MainRAMMask], n, sizeof n);
    // portraitFocus: portrait, where the player should be from the top of the screen: 40% on the map (60%
    // up from the bottom, the user's choice 2026-11-25); 0 in battle (the DS's view at the top: the
    // battle buttons and the controls fill the lower half)
    bool inBattle;
    {
        std::lock_guard<std::mutex> lock(mutex);
        inBattle = state.inBattle || state.battleLoaded;
    }
    u32 focus = (top > 0 && top < 4.f / 3.f && !inBattle) ? fixed(0.40f) : 0u;
    memcpy(&nds->MainRAM[(viewMailbox + View::OffPortraitFocus) & nds->MainRAMMask], &focus, sizeof focus);
    // panX: the X menu beside the player: the picture slides sideways (screen half-widths, 16.16
    // signed, - = left) so the player stands in the middle of the space left of our list. Written
    // only when the mailbox says it has the field (size = the whole layout, widescreen.cpp since
    // 2026-12-03): an older ROM's mailbox ends at panX, and the word there isn't ours
    if (Rd32(nds, viewMailbox + View::OffSize) != View::Size) { std::lock_guard<std::mutex> lock(mutex); viewPanNow = 0; menus.setAppliedPan(0); return; }
    float pan = 0;
    {
        std::lock_guard<std::mutex> lock(mutex);
        pan = inBattle || top <= 0 || top < 4.f / 3.f ? 0.f : menus.fieldPan();
        viewPanNow = pan;
        menus.setAppliedPan(pan);
    }
    const s32 pv = s32(std::lround(pan * 65536.f));
    memcpy(&nds->MainRAM[(viewMailbox + View::OffPanX) & nds->MainRAMMask], &pv, sizeof pv);
}

void BattlePanel::readBattleMailbox(NDS* nds)
{
    const u32 Magic0 = Batl::MagicA, Magic1 = Batl::MagicB, Frames = Batl::OffClientFrames;
    mbPokeCon = 0;
    if (Rd32(nds, HandlerMain & ~1u) != HandlerMainCode) { btlMb = 0; btlMbCandidates.clear(); return; }   // no battle
    if (btlMb && (Rd32(nds, btlMb) != Magic0 || Rd32(nds, btlMb + 4) != Magic1)) btlMb = 0;
    if (btlMb)
    {
        u32 f = Rd32(nds, btlMb + Frames);
        if (f != btlMbFrames) { btlMbFrames = f; btlMbStill = 0; }
        else if (++btlMbStill > 60) btlMb = 0;
    }
    if (!btlMb)
    {
        for (auto& c : btlMbCandidates)
            if (Rd32(nds, c.first) == Magic0 && Rd32(nds, c.first + Frames) != c.second) { btlMb = c.first; break; }
        if (btlMb) { btlMbCandidates.clear(); btlMbFrames = Rd32(nds, btlMb + Frames); btlMbStill = 0; }
        else
        {
            if (btlMbScan-- > 0) return;
            btlMbScan = 20;
            btlMbCandidates.clear();
            for (u32 a = 0x02000000; a < 0x02400000 - Batl::Size; a += 4)
            {
                if (Rd32(nds, a) != Magic0 || Rd32(nds, a + 4) != Magic1) continue;
                if (Rd32(nds, a + Batl::OffVersion) == Batl::Version)   // (also matches older copies)
                    btlMbCandidates.push_back({a, Rd32(nds, a + Frames)});
                else IronDebug::MailboxRefused(Batl::Magic, Rd32(nds, a + Batl::OffVersion), Batl::Version);
            }
            return;
        }
    }
    u32 pc = Rd32(nds, btlMb + Batl::OffPokeCon);
    if (pc >= 0x02000000 && pc < 0x02400000) { mbPokeCon = pc; mbMyClient = Rd32(nds, btlMb + Batl::OffMyClient) & 3; mbStyle = Rd32(nds, btlMb + Batl::OffStyle); }
}

// A battle on the engine (IronEngine.h): the field Pokemon come from the clients' PokeCon the relay
// keeps right (main module +0xC8: what the game's screens show), our client = the player's (main
// +0x46C), the style from the setup. Used in place of the battle mailbox's (the same PokeCon, but
// only while the AI module's client hook runs) and with the looser record check (ValidRecord).
void BattlePanel::readEngineMons(NDS* nds)
{
    unsigned pc = 0, me = 0, style = 0;
    engineMons = IronEngine::ClientPokeCon(nds, pc, me, style);
    if (engineMons) { mbPokeCon = pc; mbMyClient = int(me & 3); mbStyle = int(style); }
}

// Client `client`'s k-th Pokemon on the field (its record start), or 0. PokeCon +4: BattleParty
// party[4] (0x1C each: 6 BattleMon*, u8 count +0x18, u8 Pokemon on the field +0x19).
u32 BattlePanel::mailboxFront(NDS* nds, int client, int k) const
{
    u32 party = mbPokeCon + 4 + PartySize * client;
    u8 count = Rd8(nds, party + 24);
    // on the field: one in a single battle or when another trainer shares the side (tag, link),
    // else two in a double (PW2Code's numCoverPos byte reads 0 here)
    bool shared = Rd8(nds, mbPokeCon + 4 + PartySize * (client ^ 2) + 24) > 0;
    int cover = (mbStyle == 0 || shared) ? 1 : mbStyle == 1 ? 2 : 3;
    if (k >= count || k >= cover || count > 6) return 0;
    u32 p = Rd32(nds, party + 4 * k);
    return (p >= 0x02000000 && p < 0x02400000 && ValidRecord(nds, p + RecStartFromSpecies, engineMons)) ? p : 0;
}

// One Pokemon on the field (its record start; 0 = none) into the panel's Mon.
void BattlePanel::readMon(NDS* nds, u32 p, Mon& m) const
{
    if (!p) return;
    u32 rec = p + RecStartFromSpecies;
    m = {true, Rd16(nds, rec), Rd16(nds, rec + 4), Rd16(nds, rec + 2), Rd8(nds, rec + RecLevel), Rd8(nds, rec + RecStatus)};
    readNickname(nds, p, m.nick);
    m.ptr = p;   // (direct battle controls: the target's BattleMon, matched to the game's field list)
    m.id = Rd8(nds, p + 0x19);   // BattleMon +0x19: its ID in this battle (Engine 9's rarity is looked up by it)
    for (int k = 0; k < 2; k++) m.types[k] = Rd8(nds, rec + RecTypes + k);
    for (int k = 0; k < 7; k++) { u8 v = Rd8(nds, rec + RecStages + k); m.stages[k] = v <= 12 ? v : 6; }
}

void BattlePanel::readTargets(NDS* nds, u32 rec0, State& s)
{
    // each side's party balls (the sideways battle screen): the BattleParty members in order
    // (PartySize apart: 6 BattleMon*, u8 count +0x18), both trainers' when two share a side
    auto balls = [&](int side, std::initializer_list<u32> parties) {
        int k = 0;
        for (u32 party : parties)
        {
            if (!party) continue;
            const u8 n = Rd8(nds, party + 24);
            for (int i = 0; i < n && n <= 6 && k < 6; i++)
            {
                const u32 p = Rd32(nds, party + 4 * i);
                if (p < 0x02000000 || p >= 0x02400000 || !ValidRecord(nds, p + RecStartFromSpecies, engineMons)) continue;
                const u32 rec = p + RecStartFromSpecies;
                const u8 st = Rd8(nds, rec + RecStatus);
                s.balls[side][k++] = Rd16(nds, rec + 4) == 0 ? 2 : (st >= 1 && st <= 5) ? u8(0x10 | st) : 1;
            }
        }
    };
    if (mbPokeCon)
    {
        // Our side: our own Pokemon first, then our partner's (a tag or link battle: the other
        // client on our side) or our own second (a double). Their side the same way.
        auto exists = [&](int c) { return Rd8(nds, mbPokeCon + 4 + PartySize * c + 24) > 0; };
        int me = mbMyClient, ally = me ^ 2, foeA = (me & 1) ^ 1, foeB = foeA ^ 2;
        bool tag = exists(ally);
        auto partyOf = [&](int c) { return exists(c) ? mbPokeCon + 4 + PartySize * c : 0u; };
        balls(0, {partyOf(me), tag ? partyOf(ally) : 0u});
        balls(1, {partyOf(foeA), partyOf(foeB)});
        // a triple battle (style 2, one trainer a side): three each. PokeCon's party order = field
        // positions; ours 0 left, 1 centre, 2 right as we see them, the foe's 0 on the right,
        // 1 centre, 2 left (mirrored, as in a double; checked in the forest boss's triple)
        tripleBattle = mbStyle == 2 && !tag && !exists(foeB);
        s.triple = tripleBattle;
        if (tripleBattle)
        {
            u32 ours3[3], foes3[3];
            for (int k = 0; k < 3; k++) { ours3[k] = mailboxFront(nds, me, k); foes3[k] = mailboxFront(nds, foeA, k); }
            // panel order: foe left, foe right, ally left, ally right, foe centre, ally centre
            const u32 front[6] = {foes3[2], foes3[0], ours3[0], ours3[2], foes3[1], ours3[1]};
            // chooser positions 0 left, 1 right, 2 centre (TripleChooser maps the game's byte)
            ourActive[0] = ours3[0]; ourActive[1] = ours3[2]; ourActive[2] = ours3[1];
            ourParty = mbPokeCon + 4 + PartySize * me;
            singleBattle = false;
            tagLayout = false;
            frontTable = mbPokeCon;
            for (int i = 0; i < Targets6; i++) readMon(nds, front[i], s.targets[i]);
            return;
        }
        ourActive[2] = 0;
        u32 ours[2] = {mailboxFront(nds, me, 0), tag ? mailboxFront(nds, ally, 0) : mailboxFront(nds, me, 1)};
        u32 foes[2] = {mailboxFront(nds, foeA, 0), exists(foeB) ? mailboxFront(nds, foeB, 0) : mailboxFront(nds, foeA, 1)};
        // panel order = the game's target buttons: foe left (the foes' 2nd), foe right (their 1st),
        // ally left, ally right. The game places them by battle position: client 0 (the host of a
        // battle together) left, client 2 right, so on the partner's game (client 2) our own is the
        // right one (2026-11-22: Helping Hand from the partner's Cottonee tapped its own button)
        bool oursRight = tag && me == 2;
        const u32 front[4] = {foes[1], foes[0], oursRight ? ours[1] : ours[0], oursRight ? ours[0] : ours[1]};
        tagSelf = oursRight ? 3 : 2;
        // only our own Pokemon choose here (in a tag battle the partner chooses theirs)
        ourActive[0] = ours[0];
        ourActive[1] = tag ? ours[0] : ours[1];
        ourParty = mbPokeCon + 4 + PartySize * me;
        singleBattle = tag || !ours[1];   // how many of our own are on the field (fainting)
        tagLayout = tag;
        frontTable = mbPokeCon;           // (marks the active Pokemon as known)
        for (int i = 0; i < 4; i++) readMon(nds, front[i], s.targets[i]);
        return;
    }
    tripleBattle = false;
    ourActive[2] = 0;
    u32 start0 = rec0 - RecStartFromSpecies;
    // record index of a pointer in the run of battle records (-1 = not a record start). The
    // run is our party, then the foe's (no fixed split), and in some battles a second copy.
    auto recIndex = [&](u32 p) {
        if (p < start0 || (p - start0) % RecordStride) return -1;
        u32 i = (p - start0) / RecordStride;
        return i < 24 ? int(i) : -1;
    };
    auto isRec = [&](u32 p) { return recIndex(p) >= 0 && ValidRecord(nds, p + RecStartFromSpecies); };
    // The table holds each side's party in battle order: at the start of a battle its first
    // entry is our first record. After a switch it's another one, so a table found earlier is
    // kept while its entries are still records.
    auto keep = [&](u32 a) { return isRec(Rd32(nds, a)) && isRec(Rd32(nds, a + FoeFrontOffset)); };
    auto fresh = [&](u32 a) {
        u32 q = Rd32(nds, a + FoeFrontOffset);
        return Rd32(nds, a) == start0 && q >= 0x02000000 && q < 0x02400000 && ValidRecord(nds, q + RecStartFromSpecies);
    };
    if (frontTable && (frontRec0 != rec0 || !keep(frontTable))) frontTable = 0;
    if (!frontTable)
    {
        for (u32 a = 0x02000000; a < 0x02400000 && !frontTable; a += 4)
            if (Rd32(nds, a) == start0 && fresh(a)) frontTable = a;
        // opened mid-battle after a switch: first table whose entry is one of our first records
        for (u32 a = 0x02000000; a < 0x02400000 && !frontTable; a += 4)
        {
            int i = recIndex(Rd32(nds, a));
            if (i > 0 && i < 6 && keep(a) && recIndex(Rd32(nds, a + FoeFrontOffset)) > i) frontTable = a;
        }
        frontRec0 = rec0;
    }
    ourActive[0] = ourActive[1] = 0;
    ourParty = 0;
    tagLayout = false;
    if (!frontTable) return;

    // frontTable is PokeCon's Pokemon-by-ID table (our IDs 0-5, the foe's at +0x30): it never
    // changes order. PokeCon's BattleParty array sits PartyFromIdTable before it (one per client,
    // PartySize apart: 6 member pointers, then u8 count). The game reorders the members on a
    // switch, and the first ones are the Pokemon on the field (checked against states 2/4/6).
    u32 party = frontTable - PartyFromIdTable;
    auto validParty = [&](u32 b) {
        u8 n = Rd8(nds, b + 24);
        if (n < 1 || n > 6) return false;
        for (int i = 0; i < n; i++)
            if (!isRec(Rd32(nds, b + 4 * i))) return false;
        return true;
    };
    bool useParty = validParty(party) && validParty(party + PartySize);
    if (useParty) { balls(0, {party}); balls(1, {party + PartySize}); }
    // panel order: foe left (foe's 2nd), foe right (foe's 1st), ally left (our 1st), ally right (our 2nd)
    u32 ours = useParty ? party : frontTable, foes = useParty ? party + PartySize : frontTable + FoeFrontOffset;
    const u32 frontPtrs[4] = {foes + 4, foes, ours, ours + 4};
    // In a single battle our 2nd entry is a Pokemon on the bench. A foe without a 2nd Pokemon
    // means a single (wild) battle.
    bool single = Rd32(nds, frontTable + FoeFrontOffset + 4) == 0;
    ourActive[0] = Rd32(nds, frontPtrs[2]);
    if (!single) ourActive[1] = Rd32(nds, frontPtrs[3]);
    ourParty = useParty ? party : 0;
    singleBattle = single;
    for (int i = 0; i < 4; i++)
    {
        if (single && i == 3) continue;
        u32 p = Rd32(nds, frontPtrs[i]);
        if (p < 0x02000000 || p >= 0x02400000) continue;
        u32 rec = p + RecStartFromSpecies;
        if (!ValidRecord(nds, rec)) continue;
        s.targets[i] = {true, Rd16(nds, rec), Rd16(nds, rec + 4), Rd16(nds, rec + 2),
                        Rd8(nds, rec + RecLevel), Rd8(nds, rec + RecStatus)};
        readNickname(nds, p, s.targets[i].nick);
        for (int k = 0; k < 2; k++) s.targets[i].types[k] = Rd8(nds, rec + RecTypes + k);
        for (int k = 0; k < 7; k++) { u8 v = Rd8(nds, rec + RecStages + k); s.targets[i].stages[k] = v <= 12 ? v : 6; }
    }
}

// A battle record starts with pointers to its party Pokemon (+0) and, under Illusion, the one
// it's disguised as (+4); show the disguise's name, as the game does.
void BattlePanel::readNickname(NDS* nds, u32 recStart, u16 out[11]) const
{
    out[0] = 0;
    u32 pk = Rd32(nds, recStart + 4);
    if (pk < 0x02000000 || pk + 220 > 0x02400000) pk = Rd32(nds, recStart);
    DuoMon m;
    if (GameData::Record(nds, pk, m)) GameData::Nickname(m, out);
}

QString BattlePanel::displayName(u16 species, const u16* nick) const
{
    if (nick && nick[0])
    {
        int n = 0;
        while (n < 10 && nick[n]) n++;
        return QString::fromUtf16(reinterpret_cast<const char16_t*>(nick), n);
    }
    return SpeciesNamed(species);
}

void BattlePanel::queueTap(const int* xy) { script.push_back({1, 0, 0, xy[0], xy[1], 0}); }
void BattlePanel::queueWait(u32 handler, u32 sub) { script.push_back({0, handler, sub, 0, 0, 0}); }

void BattlePanel::handle(int r)
{
    if (state.direct) { directHandle(r); return; }   // direct battle controls: straight into the battle
    if (!slot || !script.empty()) return;   // one action at a time
    if (r >= ReqMega)   // the Mega button: on / off, sent to the engine with the next move picked
    {
        if (state.mode == Moves && state.canMega) { megaOn = !megaOn; state.megaOn = megaOn; stateVersion++; }
        return;
    }
    if (r >= ReqShift)
    {
        if (state.mode == Moves && state.canShift) { queueWait(HandlerMoves, SubMovesReady); queueTap(TapShift); }
        return;
    }
    if (r >= ReqBack)
    {
        if (state.mode == Actions) backAction();
        else if (state.mode == Moves) { queueWait(HandlerMoves, SubMovesReady); queueTap(TapMovesBack); }
        else if (state.mode == Targets) { queueWait(HandlerMoves, SubTarget); queueTap(TapTargetsBack); }
    }
    else if (r >= ReqAction)
    {
        int a = r - ReqAction;
        if (state.mode != Actions) return;
        if (state.vs && a == 1) return;   // a VS battle: no Bag
        // the wide battle screen: our own Bag / Pokemon panels (they drive the game's screens)
        // (tests that tap the game's own screens ask for them: control `panel` without `side`)
        const bool gameScreens = gameScreensOnce.exchange(false);
        if (!battleUpright && !gameScreens && (a == 1 || a == 2) && (a == 1 ? state.bagKnown : state.partyKnown) && !driveHidden)
        {
            sideOpen(a == 1 ? 1 : 2);
            return;
        }
        queueWait(HandlerMain, SubMainReady); queueTap(TapAction[a]);
        // Bag / Pokemon are touch screens: the window switches once the game shows them (frame())
        if (a == 1 || a == 2) { overlayShownByPanel = true; overlayVisible = false; overlayScreen = 0; overlayWait = 0; pressWatch.reset(); }
    }
    else if (r >= ReqTarget)
    {
        int t = r - ReqTarget;
        if (state.mode != Targets || !state.allowed[t]) return;
        lastTarget[state.chooser & 3] = t;
        queueWait(HandlerMoves, SubTarget); queueTap(state.triple ? TapTarget3[t] : TapTarget[t]);
    }
    else
    {
        if (state.mode != Moves || !state.moves[r].id) return;
        lastMove[state.chooser & 3] = r;
        chosenMove = state.moves[r].id;
        const bool mega = megaOn && state.canMega;
        if (mega)   // this Pokemon Mega Evolves before its move (the engine's host)
        {
            IronEngine::SetMega(inst ? inst->getNDS() : nullptr, unsigned(state.chooser & 1), true);
            megaUsed = true;
        }
        noteSent(mega);
        megaOn = false;
        queueWait(HandlerMoves, SubMovesReady); queueTap(TapMove[r]);
    }
}

int BattlePanel::effectiveness(int moveType, const Mon& target) const
{
    // the types it has in battle (the record), else its species' types
    // (the game data reader's Y and C lines: GameData.h)
    std::pair<int, int> types(target.types[0], target.types[1]);
    if (types.first > 17)
    {
        DuoSpeciesFacts sp;
        if (!duo_data_species(u16(target.species), &sp)) return -1;
        types = {sp.types[0], sp.types[1]};
    }
    if (moveType < 0 || moveType > 17 || types.first < 0) return -1;
    const int a = duo_data_effectiveness(u8(moveType), u8(types.first));
    const int b = (types.second == types.first || types.second > 17 || types.second < 0) ? 4 : duo_data_effectiveness(u8(moveType), u8(types.second));
    return a * b / 4;   // x4 units: 16 = x4, 8 = x2, 4 = x1, 2 = x1/2, 1 = x1/4, 0 = none
}

void BattlePanel::runScript(EmuInstance* inst, NDS* nds)
{
    if (script.empty()) return;
    Step& s = script.front();
    if (s.kind == 0)   // wait until that screen is ready for input
    {
        if (slot && Rd32(nds, slot) == s.handler && Rd32(nds, slot + 4) == s.sub) script.pop_front();
        else if (++s.timer > 180) script.clear();   // ~3 s: give up
        return;
    }
    // tap: hold 4 frames, then let go. The game sometimes misses a tap made right after its
    // screen became ready (2026-11-28: a move picked ~15 frames after Fight did nothing), so the
    // screen is watched: once it changes (handler or sub-state) the tap is done; unchanged after
    // 40 frames, it's made again (twice at most)
    if (s.timer == 0 && slot) { s.handler = Rd32(nds, slot); s.sub = Rd32(nds, slot + 4); }
    if (s.timer < 4) inst->touchScreen(s.x, s.y);
    else inst->releaseScreen();
    ++s.timer;
    const bool changed = !slot || Rd32(nds, slot) != s.handler || Rd32(nds, slot + 4) != s.sub;
    if (s.timer >= 8 && changed) script.pop_front();
    else if (s.timer >= 40) { if (++s.tries > 2) script.pop_front(); else s.timer = 0; }
}

bool BattlePanel::hideGameUI(NDS* nds, bool inBattle, bool ballOut)
{
    // POWCNT1 bit 15: engine A drives the top screen (see GPU::AssignFramebuffers)
    bool aOnTop = nds->PowerControl9 & (1 << 15);
    GPU2D::Unit& top = aOnTop ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
    GPU2D::Unit& bottom = aOnTop ? nds->GPU.GPU2D_B : nds->GPU.GPU2D_A;
    // A thrown Poke Ball (2026-12-03, the lead: "the Pokemon on the floor after the throwing
    // animation goes away"): once it has swallowed the Pokemon and closed, Black 2 draws the ball
    // falling, shaking and its shadow as top-screen OBJs (32 x 32, palettes 10 / 11, seen in OAM
    // in a single and on vanilla Black 2), not in 3D like its flight. Hiding the whole OBJ layer
    // (the game's HP boxes) hid the ball with them, so while a ball is out the layer stays on and
    // only palettes 0-7 are left out: the HP boxes' (one per Pokemon, 0-3 in a double; a triple's
    // six stay under 8).
    // (on the engine the game's ability pop-ups too: BG2 / BG3, ours are drawn: abilityTabs)
    const u32 hide = inBattle ? (HideInBattle & ~(ballOut ? LayerOBJ : 0u)) | (abilityTabsOn ? LayerBG2 | LayerBG3 : 0u) : 0u;
    top.HideLayers = (top.HideLayers & ~(HideInBattle | LayerBG2 | LayerBG3)) | hide;
    top.HideObjPalettes = inBattle && ballOut ? 0x00FF : 0;
    bottom.HideLayers &= ~(HideInBattle | LayerBG2 | LayerBG3);
    bottom.HideObjPalettes = 0;
    return top.DispCnt & LayerBG1;   // the game's own setting, before our mask
}

void BattlePanel::readMessage(NDS* nds, u32 rec0, State& s)
{
    u32 start0 = rec0 - RecStartFromSpecies;
    // the field after the message points at the Pokemon currently choosing (any of our records)
    // (or one of ours on the field from the PokeCon: a run of records found from the middle, e.g.
    // after a strict check refused the first ones, missed the second chooser's, 2026-11-30)
    auto ourRecord = [&](u32 ptr) {
        if (ptr && frontTable && (ptr == ourActive[0] || ptr == ourActive[1] || ptr == ourActive[2])) return true;
        return ptr >= start0 && (ptr - start0) % RecordStride == 0 && (ptr - start0) / RecordStride < 12;
    };
    auto validHolder = [&](u32 a) {
        u32 sb = Rd32(nds, a);
        return ourRecord(Rd32(nds, a + MessageFromRecordPtr)) && sb >= 0x02000000 && sb < 0x02400000
            && Rd32(nds, sb + 4) == StrbufMagic && Rd16(nds, sb) == MessageCapacity;
    };
    if (!messageHolder || !validHolder(messageHolder))
    {
        messageHolder = 0;
        for (u32 a = 0x02000000; a < 0x02400000 - MessageFromRecordPtr; a += 4)
            if (ourRecord(Rd32(nds, a + MessageFromRecordPtr)) && validHolder(a)) { messageHolder = a; break; }
    }
    if (!messageHolder) return;
    u32 sb = Rd32(nds, messageHolder);
    int len = std::min<int>(Rd16(nds, sb + 2), 255);
    for (int i = 0; i < len; i++) s.message[i] = Rd16(nds, sb + 8 + 2 * i);
    s.messageLen = len;
    readPrinter(nds, s, sb);   // (the text speed: how far the game has printed it)
}

// The battle message is the only STRBUF with capacity MessageCapacity; find it directly (used
// before the battle menu exists, e.g. while the Pokemon are sent out).
// Mega Evolution's screen effect (IronFx.h, shaders/mega_burst.glsl), on the engine's battles.
// The engine's Mega Evolution reaches the game as 5B 1228 (the message "X's <stone> is reacting
// to ...!"), 4F ChangeForm (the client's BattleMon form +0x141 becomes the Mega form and the
// sprite swaps), ..., 5B 1231 "X has Mega Evolved into Mega X!" (docs/BATTLE_ENGINE.md). The
// build-up starts with the first message at the Pokemon whose stone fits it and waits; when its
// form byte turns into the Mega form (the game's change animation starts: the old sprite mosaics
// out) the build-up runs on so the flash lands as the new sprite appears (IronFx::SwapDelay);
// failing that, the "has Mega Evolved" message bursts it. A Mega form seen without the message
// starts the build-up then.
void BattlePanel::megaFxWatch(NDS* nds, const State& s)
{
    if (!s.battleLoaded || !engineMons || !mbPokeCon || tripleBattle)
    {
        for (auto& f : fxSeen) f = FxSeen();
        fxPending = 0;
        fxReacting = false;
        return;
    }
    u32 field[4];
    bool singleSide[2];
    fieldRecords(nds, field, singleSide);
    const std::vector<int32_t> megas = GameData::List(DUO_LIST_MEGAS);   // (item, species, form) per G line
    auto isMega = [&](u16 species, u8 form) {
        for (size_t i = 0; i + 2 < megas.size(); i += 3) if (megas[i + 1] == species && megas[i + 2] == form) return true;
        return false;
    };
    // a type's colour (the battle panel's move colours), 0xRRGGBB
    static const int TypeRGB[18] = {0x9FA19F, 0xFF8000, 0x81B9EF, 0x9141CB, 0x915121, 0xAFA981, 0x91A119, 0x704170, 0x60A1B8,
                                    0xE62829, 0x2980EF, 0x3FA129, 0xFAC000, 0xEF4179, 0x3DCEF3, 0x5060E1, 0x624D4E, 0xEF70EF};
    auto start = [&](int i, bool hold) {
        u32 p = field[i];
        u8 t = Rd8(nds, p + RecStartFromSpecies + RecTypes);
        int side = i >= 2, slot = i == 0 || i == 2 ? 0 : 1;
        IronFx::StartMega(side, slot, singleSide[side], hold, t < 18 ? TypeRGB[t] : -1);
        IronDebug::Event(inst ? inst->getInstanceID() : 0, "fx", "mega burst: %s %s, %s", side ? "foe" : "ours",
                         singleSide[side] ? "alone" : slot ? "right" : "left", hold ? "waiting for the form change" : "now");
        fprintf(stderr, "Duotone fx: mega burst start (%s %s, %s)\n", side ? "foe" : "ours", singleSide[side] ? "alone" : slot ? "right" : "left",
                hold ? "build-up waits for the form change" : "at once");
    };

    // the message "... is reacting to ...": the build-up at the Pokemon holding a fitting stone
    QString text;
    for (int i = 0; i < s.messageLen && i < 256; i++) text += QChar(s.message[i] < 0xF000 ? s.message[i] : ' ');
    bool reacting = s.messageLen > 0 && text.contains("reacting to");
    if (reacting && !fxReacting && !fxPending)
    {
        for (int i = 0; i < 4; i++)
        {
            u32 p = field[i];
            if (!p) continue;
            u32 pk = Rd32(nds, p);
            DuoMon pm;
            if (!GameData::Record(nds, pk, pm)) continue;
            u16 species = Rd16(nds, p + RecStartFromSpecies), megaSpecies = 0;
            u8 megaForm = 0;
            if (!duo_data_mega(pm.item, &megaSpecies, &megaForm) || megaSpecies != species || Rd8(nds, p + 0x141) == megaForm) continue;
            start(i, true);
            fxPending = p;
            break;
        }
    }
    fxReacting = reacting;

    // the form change: a Mega form where last frame the same Pokemon had another form
    for (int i = 0; i < 4; i++)
    {
        u32 p = field[i];
        FxSeen now;
        if (p) now = {p, Rd16(nds, p + RecStartFromSpecies), Rd8(nds, p + 0x141)};
        const FxSeen& was = fxSeen[i];
        if (p && was.rec == p && was.species == now.species && was.form != now.form && isMega(now.species, now.form))
        {
            if (fxPending != p) start(i, true);
            IronFx::Swap(IronFx::SwapDelay);   // the flash when the game's new sprite shows
            IronDebug::Event(inst ? inst->getInstanceID() : 0, "fx", "mega burst: form %u -> %u (the flash)", was.form, now.form);
            fprintf(stderr, "Duotone fx: mega form %u -> %u: the flash in %d frames\n", was.form, now.form, IronFx::SwapDelay);
            fxPending = 0;
        }
        fxSeen[i] = now;
    }
    // the swap wasn't seen (another record took its place): the next message bursts it
    if (fxPending && s.messageLen > 0 && text.contains("Mega Evolved")) { IronFx::Swap(1); fxPending = 0; }
}

// The field Pokemon as we see them: [0] ours left (or alone), [1] ours right, [2] foe left,
// [3] foe right (or alone) — the same order rules as readTargets. Battles on the engine only.
bool BattlePanel::fieldRecords(NDS* nds, u32 field[4], bool singleSide[2]) const
{
    for (int i = 0; i < 4; i++) field[i] = 0;
    singleSide[0] = singleSide[1] = true;
    if (!engineMons || !mbPokeCon) return false;
    auto exists = [&](int c) { return Rd8(nds, mbPokeCon + 4 + PartySize * c + 24) > 0; };
    int me = mbMyClient, ally = me ^ 2, foeA = (me & 1) ^ 1, foeB = foeA ^ 2;
    bool tag = exists(ally);
    u32 ours[2] = {mailboxFront(nds, me, 0), tag ? mailboxFront(nds, ally, 0) : mailboxFront(nds, me, 1)};
    u32 foes[2] = {mailboxFront(nds, foeA, 0), exists(foeB) ? mailboxFront(nds, foeB, 0) : mailboxFront(nds, foeA, 1)};
    bool oursRight = tag && me == 2;
    field[0] = oursRight ? ours[1] : ours[0];
    field[1] = oursRight ? ours[0] : ours[1];
    field[2] = foes[1];
    field[3] = foes[0];
    singleSide[0] = !ours[1];
    singleSide[1] = !foes[1];
    return true;
}

// The rarity flashes (docs/BATTLE_ENGINE.md "Rarity flashes"; Engine 8's card, decided 2026-11-29):
// when a Pokemon with a rarity appears (wild, a trainer's, sent in later, or our own) its tier's
// effect plays on it: Trained a glint, Gifted a flash, Champion a burst + SEQ_SE_W248_TIKIRIN (Future
// Sight's rising chime), Legendary the screen dims in a shower of light + SEQ_SE_W234_HIKARI (Morning
// Sun's shimmering arpeggio). Ours play at 70%. The appearance = a record new at its place on the
// field (a switch, a replacement) and then a send-out message naming it (the tier word already put
// in by applyAffixes): "appeared" = the wild Pokemon is on screen already (RareWildDelay); "sent
// out" / "Go! ..." = the ball is thrown first, so the flash waits for its sprite to be drawn (a
// battle sprite slot first drawn after the message: spriteBoxes), at most RareSendWait frames.
// The flash sits on the sprite's box and follows it while it plays (the opening's camera pans, a
// sent-out Pokemon drops in); no sprite found = its usual place (IronFx's spots). Several in one
// message play together. Frames are emulated frames (fast forward: sooner); IronFx caps the
// effect's own speed. The new-game setting "Affixes off" makes every Pokemon plain (no rarity,
// nothing plays); Settings, Video "Battle effects" off: neither the effect nor its sound.
namespace
{
constexpr int RareWildDelay = 4;     // frames after "A wild X appeared!"
constexpr int RareSendWait = 480;    // after a send-out message: its sprite, or this many frames (the
                                     // opening's throw takes ~110-160 frames to the sprite, a switch less;
                                     // a trainer's triple ~260: the Woods boss, 2026-12-03)
constexpr int RareLateWait = 120;    // past RareSendWait, while sprites born after the message are still
                                     // in their ball's burst (younger than RareBornFrames): wait for them
constexpr int RareBornFrames = 40;   // a new sprite drawn this long first: it comes out of the ball in a
                                     // white burst (~40 frames) before it shows
const char* RareSounds[5] = {nullptr, nullptr, nullptr, "SEQ_SE_W248_TIKIRIN", "SEQ_SE_W234_HIKARI"};
}

// A battle message with the game's line breaks (0xFFFE, or '\n') as spaces, the same length: words
// that wrap ("sent\nout", a name broken over two lines) are still found, at the same places.
// a flash's place for the logs: "alone", "left" / "right", a triple's "left" / "centre" / "right"
template <class Due> static const char* RarePlaceName(const Due& d)
{
    if (d.single) return "alone";
    if (d.n == 3) return d.lr == 0 ? "left" : d.lr == 1 ? "centre" : "right";
    return d.slot ? "right" : "left";
}

// The places the flashes watch (RarePlace): a double / single as fieldRecords orders them; a triple
// (the Floccesy Woods boss) three a side, PokeCon's party order = field positions (readTargets: ours
// 0 left, 1 centre, 2 right; the foe's mirrored, 0 on the right).
int BattlePanel::rarePlaces(NDS* nds, RarePlace out[RarePlaces]) const
{
    if (!engineMons || !mbPokeCon) return 0;
    // (tripleBattle is set by readTargets once the menu is found: too late for the opening's send-outs)
    auto exists = [&](int c) { return Rd8(nds, mbPokeCon + 4 + PartySize * c + 24) > 0; };
    if (mbStyle == 2 && !exists(mbMyClient ^ 2) && !exists(((mbMyClient & 1) ^ 1) ^ 2))
    {
        const int me = mbMyClient, foeA = (me & 1) ^ 1;
        for (int k = 0; k < 3; k++)
        {
            out[k] = {mailboxFront(nds, me, k), 0, k, 3};
            out[3 + k] = {mailboxFront(nds, foeA, 2 - k), 1, k, 3};
        }
        return 6;
    }
    u32 field[4];
    bool single[2];
    if (!fieldRecords(nds, field, single)) return 0;
    for (int i = 0; i < 4; i++)
    {
        const int side = i >= 2;
        out[i] = {field[i], side, (i == 0 || i == 2) ? 0 : 1, single[side] ? 1 : 2};
    }
    return 4;
}

// The field Pokemon's battle sprites as the credits see them (SpriteCredits.h): the sprites drawn
// this frame (spriteBoxes; not the opening's full-screen wipe, not specks) split into ours and the
// foe's by where they sit (ours lower left, the foe's upper right: the larger y - x / 2 is ours),
// each side's left to right = its places left to right (rarePlaces). Only when the counts agree
// (a Pokemon fainted mid-turn, a Substitute doll: nothing until they do). What each one shows:
// the record's species and form (BattleMon +0x141: a Mega shows its Mega sprite) unless under
// Illusion (record +4 = the disguise's party Pokemon: its species / form, as the game draws it);
// shiny from the party Pokemon shown.
void BattlePanel::readCreditSprites(NDS* nds, const State& s, std::vector<CreditSprite>& out)
{
    (void)s;
    out.clear();
    RarePlace place[RarePlaces];
    const int places = rarePlaces(nds, place);
    if (!places) return;
    std::vector<RarePlace> sides[2];
    for (int i = 0; i < places; i++) if (place[i].rec) sides[place[i].side].push_back(place[i]);
    for (auto& v : sides) std::sort(v.begin(), v.end(), [](const RarePlace& a, const RarePlace& b) { return a.lr < b.lr; });
    SpriteBox box[SpriteSlots];
    spriteBoxes(nds, box);
    std::vector<QRectF> drawn;
    for (const SpriteBox& b : box)
    {
        const float w = b.x1 - b.x0, h = b.y1 - b.y0;
        if (b.n <= 0 || (w > 240 && h > 180) || w < 8 || h < 8) continue;
        drawn.push_back(QRectF(b.x0, b.y0, w, h));
    }
    if (drawn.size() != sides[0].size() + sides[1].size()) return;
    std::sort(drawn.begin(), drawn.end(), [](const QRectF& a, const QRectF& b) {
        return a.center().y() - a.center().x() / 2 > b.center().y() - b.center().x() / 2; });   // ours first
    std::vector<QRectF> mine(drawn.begin(), drawn.begin() + sides[0].size()), theirs(drawn.begin() + sides[0].size(), drawn.end());
    for (int side = 0; side < 2; side++)
    {
        std::vector<QRectF>& v = side ? theirs : mine;
        std::sort(v.begin(), v.end(), [](const QRectF& a, const QRectF& b) { return a.center().x() < b.center().x(); });
        for (size_t k = 0; k < v.size(); k++)
        {
            const u32 rec = sides[side][k].rec;
            CreditSprite c;
            c.ds = v[k];
            c.ours = side == 0;
            c.species = Rd16(nds, rec + RecStartFromSpecies);
            c.form = Rd8(nds, rec + 0x141);
            u32 pk = Rd32(nds, rec + 4);
            const bool illusion = pk >= 0x02000000 && pk + 220 <= 0x02400000;
            if (!illusion) pk = Rd32(nds, rec);
            if (pk >= 0x02000000 && pk + 220 <= 0x02400000)
            {
                DuoMon pm;
                if (GameData::Record(nds, pk, pm))
                {
                    c.shiny = pm.shiny;
                    if (illusion) { c.species = pm.species; c.form = pm.form; }
                }
            }
            out.push_back(c);
        }
    }
}

void BattlePanel::spriteBoxes(NDS* nds, SpriteBox out[SpriteSlots])
{
    for (int i = 0; i < SpriteSlots; i++) out[i] = SpriteBox();
    const GPU3D& g3 = nds->GPU.GPU3D;
    const u32 n = std::min<u32>(g3.RenderNumPolygons, (u32)g3.RenderPolygonRAM.size());
    for (u32 k = 0; k < n; k++)
    {
        const melonDS::Polygon* p = g3.RenderPolygonRAM[k];
        if (!p || !p->NumVertices) continue;
        const u32 addr = (p->TexParam & 0xFFFF) << 3;
        if (addr < 0x24000 || addr >= 0x24000 + SpriteSlots * 0x4000) continue;
        SpriteBox& b = out[(addr - 0x24000) / 0x4000];
        for (u32 v = 0; v < p->NumVertices && v < 10; v++)
        {
            const float x = float(p->Vertices[v]->FinalPosition[0]), y = float(p->Vertices[v]->FinalPosition[1]);
            if (!b.n && !v) { b.x0 = b.x1 = x; b.y0 = b.y1 = y; }
            b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x);
            b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y);
        }
        b.n++;
    }
}

void BattlePanel::rarityFxPlaySound(NDS* nds, int tier)
{
    if (tier < 3 || tier > 4 || !inst || !IronFx::BattleEffects()) return;
    bool ok = inst->ironMusic.playSe(nds, RareSounds[tier], 0.9f);
    IronDebug::Event(inst->getInstanceID(), "fx", "rarity sound %s: %s", RareSounds[tier], ok ? "playing" : "not found");
    fprintf(stderr, "Duotone fx: rarity sound %s: %s\n", RareSounds[tier], ok ? "playing" : "not found");
}

void BattlePanel::rarityFxWatch(NDS* nds, const State& s)
{
    if (const int t = rareSoundReq.exchange(0)) rarityFxPlaySound(nds, t);
    if (rareWasLoaded && !s.battleLoaded) IronFx::StopAll();   // the battle ended: nothing carries over
    rareWasLoaded = s.battleLoaded;
    RarePlace place[RarePlaces];
    const int places = s.battleLoaded ? rarePlaces(nds, place) : 0;
    if (!places)
    {
        for (auto& r : rareSeen) r = RareSeen();
        if (!s.battleLoaded) { rareDue.clear(); rareTrack.clear(); }
        return;
    }
    rareClock++;
    // the battle sprites this frame: when each slot's sprite was first drawn (born)
    SpriteBox box[SpriteSlots];
    spriteBoxes(nds, box);
    auto whole = [](const SpriteBox& b) { return b.x1 - b.x0 > 240 && b.y1 - b.y0 > 180; };   // (the opening's full-screen wipe)
    for (int i = 0; i < SpriteSlots; i++)
    {
        const bool on = box[i].n > 0 && !whole(box[i]);
        if (on && !rareSlotOn[i]) rareSlotBorn[i] = rareClock;
        rareSlotOn[i] = on;
    }
    auto centre = [&](int k, float& x, float& y) { x = (box[k].x0 + box[k].x1) * 0.5f; y = (box[k].y0 + box[k].y1) * 0.5f; };

    // new on the field: wait for the message that names it (30 s at most)
    for (int i = 0; i < RarePlaces; i++)
    {
        RareSeen& r = rareSeen[i];
        const u32 rec = i < places ? place[i].rec : 0;
        if (rec != r.rec) r = {rec, 0, rec != 0};
        else if (r.pending && ++r.age > 1800) r.pending = false;   // (30 s: a trainer's intro is long)
    }
    if (s.showMessage && s.messageLen > 0 && !affixInfo.empty())
    {
        const QString msg = FlatText(QString::fromUtf16(reinterpret_cast<const char16_t*>(s.message), s.messageLen));   // (line breaks as spaces)
        int kind = 0;   // 1 a wild one (on screen already), 2 a send-out (its sprite comes)
        if (msg.contains("appeared")) kind = 1;
        else
        {
            static const char* sendOut[] = {"sent out", "Go! ", "Go for it", "You're in charge", "Get 'em", "Hang in there", "Do it"};
            for (const char* k : sendOut) if (msg.contains(QString::fromUtf8(k))) kind = 2;
            if (msg.contains("withdrew") || msg.contains("come back")) kind = 0;
        }
        if (kind)
            for (int i = 0; i < places; i++)
            {
                RareSeen& r = rareSeen[i];
                if (!r.pending) continue;
                auto it = affixInfo.find(Rd8(nds, r.rec + 0x19));
                if (it == affixInfo.end()) continue;
                const AffixInfo& a = it->second;
                const QString name = a.nickname.isEmpty() ? displayName(a.species, nullptr) : a.nickname;
                if (name.isEmpty() || msg.indexOf(name, SendOutNamesFrom(msg)) < 0) continue;
                r.pending = false;
                if (a.rarity <= 0) continue;
                const int side = place[i].side, slot = place[i].lr;
                RareDue d;
                d.tier = std::min(a.rarity, 4);
                d.side = side;
                d.slot = std::min(slot, 1);
                d.lr = slot;
                d.n = place[i].n;
                d.single = place[i].n == 1;
                d.ours = side == 0;
                d.wild = kind == 1;
                d.since = rareClock;
                d.frames = kind == 1 ? RareWildDelay : RareSendWait;
                rareDue.push_back(d);
                IronDebug::Event(inst ? inst->getInstanceID() : 0, "fx", "rarity %d for %s (%s %s): %s", a.rarity,
                                 name.toUtf8().constData(), side ? "foe" : "ours", RarePlaceName(d),
                                 kind == 1 ? "now" : "when its sprite appears");
            }
    }

    // which sprite is whose: a wild one's sprites are drawn already when "appeared" shows (the
    // trainer's back comes after), a sent-out one's is a sprite first drawn after its message;
    // two at once go left to right as the field places do. -1 = not (yet) found.
    auto pick = [&](const RareDue& d, bool wild) {
        std::vector<int> c;
        for (int k = 0; k < SpriteSlots; k++)
            if (rareSlotOn[k] && (wild || (rareSlotBorn[k] > d.since && rareClock - rareSlotBorn[k] >= RareBornFrames))) c.push_back(k);
        std::sort(c.begin(), c.end(), [&](int p, int q) { return box[p].x0 + box[p].x1 < box[q].x0 + box[q].x1; });
        for (const RareTrack& t : rareTrack) c.erase(std::remove(c.begin(), c.end(), t.sprite), c.end());   // (already someone's)
        // two named in one message: both sprites first (they may be drawn a frame apart)
        size_t group = 0;
        for (const RareDue& o : rareDue) group += !o.wild && o.since == d.since && o.side == d.side;
        if (c.empty() || (!wild && c.size() < group)) return -1;
        if (d.single || c.size() == 1) return c.front();
        if (d.n == 3) return c[std::min<size_t>(d.lr, c.size() - 1)];   // (a triple: left, centre, right)
        return d.slot ? c.back() : c.front();
    };
    int soundTier = 0;
    for (auto it = rareDue.begin(); it != rareDue.end();)
    {
        int sprite = -1;
        if (!it->wild) sprite = pick(*it, false);
        bool due = --it->frames <= 0 || sprite >= 0;
        // (time's up but the group's sprites are coming out of their balls right now: they get
        // their flashes once out, not at the usual place. The Woods boss's three were born 260-264
        // frames after his "sent out", so at 300 two of them were still in the burst and all three
        // fell back to the usual places: Kanban wmqq92y8)
        if (due && sprite < 0 && !it->wild && it->frames > -RareLateWait)
            for (int k = 0; k < SpriteSlots; k++)
                if (rareSlotOn[k] && rareSlotBorn[k] > it->since && rareClock - rareSlotBorn[k] < RareBornFrames) due = false;
        if (!due) { ++it; continue; }
        if (it->wild) sprite = pick(*it, true);
        if (!IronFx::BattleEffects()) { it = rareDue.erase(it); continue; }   // (Settings, Video: off)
        if (sprite >= 0)
        {
            float x, y;
            centre(sprite, x, y);
            const int id = IronFx::StartRarityAt(it->tier, x, y, it->ours);
            if (id) rareTrack.push_back({id, sprite});
            fprintf(stderr, "Duotone fx: rarity %d start (%s %s) on sprite %d at (%.0f, %.0f)\n", it->tier, it->side ? "foe" : "ours",
                    RarePlaceName(*it), sprite, x, y);
        }
        else
        {
            // (no sprite found: its usual place; a triple's three places are estimated, DS pixels)
            if (it->n == 3)
            {
                static const float TripleSpot[2][3][2] = {{{30, 124}, {78, 128}, {128, 132}}, {{150, 76}, {186, 72}, {222, 68}}};
                const float* p = TripleSpot[it->side ? 1 : 0][std::clamp(it->lr, 0, 2)];
                IronFx::StartRarityAt(it->tier, p[0], p[1], it->ours);
            }
            else IronFx::StartRarity(it->tier, it->side, it->slot, it->single, it->ours);
            fprintf(stderr, "Duotone fx: rarity %d start (%s %s) at its usual place\n", it->tier, it->side ? "foe" : "ours",
                    RarePlaceName(*it));
        }
        soundTier = std::max(soundTier, it->tier);
        it = rareDue.erase(it);
    }
    if (soundTier) rarityFxPlaySound(nds, soundTier);
    // the ones playing follow their sprites (the opening's camera moves; a sent-out one drops in)
    for (auto it = rareTrack.begin(); it != rareTrack.end();)
    {
        float x, y;
        bool alive;
        if (rareSlotOn[it->sprite]) { centre(it->sprite, x, y); alive = IronFx::MoveRarity(it->id, x, y); }
        else alive = IronFx::RarityActive();
        if (alive) ++it;
        else it = rareTrack.erase(it);
    }
}

// The text speed (Options, 2026-12-02): the game prints the message on its own (hidden) text
// box at the speed the player chose (src/patches/fast_text.json) with a GFL print task whose
// cursor points into this STRBUF (TextUI.cpp: the task function 0x02021FB5 sits 0x38 bytes
// after the cursor); our box shows the message as far as that cursor. No printer found (a
// message printed at once, the printer gone) = the whole message. Used for the intro's buffers
// (readMessageBuffer) and in battle for the message holder's STRBUF (readMessage): in battle it
// was never called, so the zeroed state said "0 printed" and the text box stayed away for every
// message after the intro (2026-12-03, the lead's Hugh battle on the phone).
void BattlePanel::readPrinter(NDS* nds, State& s, u32 shown)
{
    s.messagePrinted = -1;
    if (!shown || s.messageLen == 0) { msgPrinter = 0; return; }
    constexpr u32 PrinterTask = 0x02021FB5, TaskFromCursor = 0x38;
    const u32 lo = shown + 8, hi = shown + 8 + 2 * s.messageLen;
    auto printing = [&](u32 pr) { const u32 cur = Rd32(nds, pr); return Rd32(nds, pr + TaskFromCursor) == PrinterTask && cur >= lo && cur <= hi; };
    u32 hash = shown;
    for (int i = 0; i < s.messageLen; i++) hash = hash * 31 + s.message[i];
    // (a new message: the last printer's task, freed but still in RAM with its cursor where the
    // last message ended, isn't this one's: in the same buffer that cursor lies inside a longer new
    // message, and "What will Oshawott do?" lost its "?" to "It's super effective!"'s printer. Its
    // place and cursor are kept, and a task there with that cursor unmoved isn't taken.)
    if (hash != msgPrinterText)
    {
        msgPrinterText = hash; msgPrinterScans = 3;
        if (msgPrinter) { stalePrinter = msgPrinter; stalePrinterCur = Rd32(nds, msgPrinter); }
        msgPrinter = 0;
    }
    if (msgPrinter && !printing(msgPrinter)) msgPrinter = 0;
    if (!msgPrinter && msgPrinterScans > 0)
    {
        msgPrinterScans--;
        for (u32 a = 0x02000000 + TaskFromCursor; a < 0x02400000 - 4; a += 4)
        {
            if (Rd32(nds, a) != PrinterTask) continue;
            const u32 pr = a - TaskFromCursor;
            if (pr == stalePrinter && Rd32(nds, pr) == stalePrinterCur) continue;
            if (printing(pr)) { msgPrinter = pr; msgPrinterScans = 0; break; }
        }
    }
    if (msgPrinter) s.messagePrinted = int((Rd32(nds, msgPrinter) - lo) / 2);
}

void BattlePanel::readMessageBuffer(NDS* nds, State& s)
{
    auto valid = [&](u32 sb, u16 cap) {
        return Rd32(nds, sb + 4) == StrbufMagic && Rd16(nds, sb) == cap && Rd16(nds, sb + 2) <= cap;
    };
    auto readText = [&](u32 sb) {
        int len = std::min<int>(Rd16(nds, sb + 2), 255);
        for (int i = 0; i < len; i++) s.message[i] = Rd16(nds, sb + 8 + 2 * i);
        s.messageLen = len;
    };
    // The battle intro's send-out messages ("A wild Lillipup appeared!", "Go! Pidove!", "Cheren sent
    // out ...") are printed from a STRBUF of capacity 0x400 while the battle's 0x300 one is still
    // empty (found 2026-11-30 for Engine 9's tier word: the panel showed no intro text at all).
    constexpr u16 IntroCapacity = 0x400;
    static const char* introWords[] = {"appeared", "Go! ", "sent out", "would like to battle", "challenged"};
    auto isIntro = [&](u32 a) {
        int len = std::min<int>(Rd16(nds, a + 2), 255);
        QString t;
        for (int i = 0; i < len; i++) t += QChar(Rd16(nds, a + 8 + 2 * i));
        for (const char* k : introWords)
            if (t.contains(QString::fromUtf8(k))) return true;
        return false;
    };
    if (messageBuffer && !valid(messageBuffer, MessageCapacity)) messageBuffer = 0;
    if (introBuffer && !valid(introBuffer, IntroCapacity)) introBuffer = 0;
    if ((!messageBuffer || !introBuffer) && bufferScanDelay-- <= 0)
    {
        bufferScanDelay = 20;
        for (u32 a = 0x02000000; a < 0x02400000 - 8; a += 4)
        {
            if (Rd32(nds, a + 4) != StrbufMagic) continue;
            if (!messageBuffer && valid(a, MessageCapacity)) messageBuffer = a;
            else if (!introBuffer && valid(a, IntroCapacity) && isIntro(a)) introBuffer = a;
        }
    }
    s.messageLen = 0;
    u32 shown = 0;
    if (messageBuffer) { readText(messageBuffer); shown = messageBuffer; }
    if (s.messageLen == 0 && introBuffer) { readText(introBuffer); shown = introBuffer; }
    readPrinter(nds, s, shown);
}


// The bottom screen's picture, sampled (every 4th pixel). A touch screen (party list, bag,
// "Use next Pokemon?") is up when the picture has changed a lot from a snapshot taken when it
// was asked for, and has stopped changing (finished sliding in). The battle's bottom-screen
// wallpaper is static, so it never counts.
void BattlePanel::BottomWatch::sample(NDS* nds)
{
    const u32* fb = nds->GPU.Framebuffer[nds->GPU.FrontBuffer][1].get();
    if (!fb) { ok = false; return; }
    // every 2nd pixel of every 2nd line. With the OpenGL renderer (3D accelerated) a framebuffer
    // line is 256 * 3 + 1 words (GPU2D_Soft DrawScanline: the 2D layers for the GPU's compositor),
    // not 256 pixels: reading it as 256-wide lines (before 2026-12-01) saw only the top third of
    // the touch screen, mixed up, so a new page on the game's Bag / party screen often counted as
    // "no change" there and the panels' drive tapped again (the user's "Switch in never takes")
    const int stride = nds->GPU.GPU3D.IsRendererAccelerated() ? 256 * 3 + 1 : 256;
    int changedLast = 0, changedSnap = 0;
    for (int i = 0; i < Samples; i++)
    {
        u32 px = fb[(i / 128) * 2 * stride + (i % 128) * 2] & 0xFFFFFF;
        if (haveSnap && px != snap[i]) changedSnap++;
        if (px != last[i]) changedLast++;
        last[i] = px;
    }
    ok = true;
    if (!haveSnap) { std::memcpy(snap, last, sizeof(snap)); haveSnap = true; }
    changed = changedSnap * 100 / Samples;
    lastPct = changedLast * 100 / Samples;
    stillFrames = lastPct < 2 ? stillFrames + 1 : 0;
    quietFrames = lastPct < QuietPct ? quietFrames + 1 : 0;
}

// One of our Pokemon on the field fainted and a healthy one waits on the bench: the game is
// about to ask for a replacement on the touch screen. Once the battle message has stopped
// changing (the faint messages are over), switch the window to the bottom screen; switch back
// when no field slot is fainted any more, the action menu is back, or the battle is over.
void BattlePanel::faintSwitch(NDS* nds, bool found, const State& s)
{
    bool need = false;
    if (dirc.addr() && Rd32(nds, dirc.addr() + Dirc::OffEnabled)) found = false;   // direct controls: our own Pokemon panel asks who comes in
    if (found && ourParty)
    {
        u8 n = Rd8(nds, ourParty + 24);
        int active = singleBattle ? 1 : tripleBattle ? 3 : 2;   // the first members are on the field
        bool fainted = false, bench = false;
        for (int i = 0; i < n && i < 6; i++)
        {
            u32 rec = Rd32(nds, ourParty + 4 * i) + RecStartFromSpecies;
            if (!ValidRecord(nds, rec, engineMons)) continue;
            bool down = Rd16(nds, rec + 4) == 0;
            if (i < active) fainted |= down;
            else bench |= !down;
        }
        need = fainted && bench;
    }
    u32 msgHash = 0;
    for (int i = 0; i < s.messageLen; i++) msgHash = msgHash * 31 + s.message[i];
    if (msgHash == faintMsgHash) faintStable++; else { faintStable = 0; faintMsgHash = msgHash; }
    // wait for the party screen itself: the bottom screen changes from the battle wallpaper
    if (!need) faintWatch.reset();
    else faintWatch.sample(nds);   // first sample when the faint is seen = the wallpaper

    if (!faintShown && need && !overlayShownByPanel && faintStable >= 20 && faintWatch.up())
    {
        faintShown = true;
        overlayRequest = +1;
    }
    else if (faintShown && (!need || !found || (s.screen == HandlerMain && s.sub == SubMainReady)))
    {
        faintShown = false;
        if (!overlayShownByPanel) overlayRequest = -1;
    }
}

