/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS).
    See BattlePanel.h.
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
#include "BattlePanel.h"
#include "MenuOptions.h"
#include "MenuTownMap.h"

// our Pokedex screen (MenuPokedex.cpp): the cry it asks for, played here on the emulator thread
int MenuPokedexTakeCry();
void MenuPokedexCryResult(bool ok);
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
#include "MenuIcons.h"
#include "MenuGadgets.h"
#include "EmuInstance.h"
#include "Window.h"
#include "NDS.h"

using namespace melonDS;
static bool PhoneLayout();   // (below: Android, or IRON_PHONE_LAYOUT on a PC)

namespace
{
// Battle-UI screen handlers (code pointers stored in the battle client struct),
// followed by a u32 sub-state. The screen accepts touches only at the "ready" sub-state.
const u32 HandlerMain  = 0x021B3629;   // Fight / Bag / Pokemon / Run, ready at 4
const u32 HandlerMoves = 0x021B3C01;   // move list, ready at 3; 6 = choosing a target
const u32 HandlerBag   = 0x021B4025;
// The game's Bag (two handlers) and Pokemon screens, and the handlers that run a turn or show
// the battle's own messages: from a Bag / Pokemon screen the panel stays hidden until one of the
// latter (or the menus) comes up
const u32 HandlerBag2 = 0x021B4169, HandlerPokemon = 0x021B3F2D;
bool SubMenuHandler(u32 h) { return h == HandlerBag || h == HandlerBag2 || h == HandlerPokemon; }
bool TurnHandler(u32 h) { return h == HandlerMain || h == HandlerMoves || h == 0x021B4429 || h == 0x021B44F9 || h == 0x021B3461 || h == 0x021B3941; }
const u32 SubMainReady = 4, SubMovesReady = 3, SubTarget = 6;
// First bytes of the main-menu handler: proves the battle code (overlay 167) is loaded,
// so stale battle data left in RAM after a battle isn't shown in the overworld.
const u32 HandlerMainCode = 0x1c0db5f8;

const u32 ChooserFromSlot = 0x7C;       // u8 at slot - 0x7C: 0 = left, 1 = right
// The battle Pokemon records (ours first, then the foe's, RecordStride apart) lie before the
// chooser byte, but not at a fixed distance: 0x4190 in a double battle, 0x3D00 in a wild
// single battle. They are found by searching this window for the start of the run.
const u32 RecordsSearchFrom = 0x6000, RecordsSearchTo = 0x1000;
const u32 RecordStride = 0x224;
const u32 RecMoves = 0xF8, MoveSlotSize = 14;
const u32 RecStartFromSpecies = 0xC;    // records begin 12 bytes before the species
// From the species field: +0x0A ability, +0x0C level, +0x14 status condition
// (0 none, 1 paralysis, 2 sleep, 3 freeze, 4 burn, 5 poison). Seen with a paralysed Litwick.
const u32 RecLevel = 0x0C, RecStatus = 0x14;
// from the species too (PW2Code's battle_mon.h BattleMon: type[2] at +0xF8, statStageParam at +0xFC
// from the record's start): the battle types (Soak, Forest's Curse... included) and the stat
// stages Atk, Def, SpA, SpD, Spe, Acc, Eva (0-12, 6 = unchanged)
const u32 RecTypes = 0xEC, RecStages = 0xF0;
const u32 FoeFrontOffset = 0x30;        // foe's active-Pokemon pointers after ours
const u32 PartyFromIdTable = 0x80, PartySize = 0x1C;
const int SpritesShown = 3;             // this many more bottom-screen sprites = a touch screen is up   // PokeCon: BattleParty party[4] before it

// Touch-screen positions (DS pixels), measured from the game's battle screens.
const int TapAction[4][2] = {{128, 96}, {38, 167}, {218, 167}, {128, 180}};   // Fight, Bag, Pokemon, Run
const int TapMove[4][2] = {{63, 56}, {188, 56}, {63, 103}, {188, 103}};
const int TapMovesBack[2] = {210, 168};
const int TapTargetsBack[2] = {215, 165};   // target select's own Back (emulator/battle_layout.json)
// Target screen mirrors the field: foes on top (their 2nd active Pokemon on the left),
// our side below (our 1st on the left).
const int TapTarget[4][2] = {{63, 59}, {192, 59}, {63, 107}, {192, 107}};
// A triple battle's target screen (seen 2026-11-28, the Floccesy Woods boss): 3 x 2 buttons, the
// foes on top as the field shows them (left, centre, right), ours below; panel order (foe left,
// foe right, ally left, ally right, foe centre, ally centre). Its move list has SHIFT bottom left
// for the left / right Pokemon (move to the centre).
const int TapTarget3[6][2] = {{44, 59}, {211, 59}, {44, 107}, {211, 107}, {128, 59}, {128, 107}};
const int TapShift[2] = {38, 167};

// Top-screen 2D layers that hold the game's own battle UI (found with layer toggles):
// OBJ = HP boxes, BG1 = message box. Both are replaced by the panel.
const u32 LayerBG1 = 0x0200, LayerOBJ = 0x1000;
const u32 LayerBG2 = 0x0400, LayerBG3 = 0x0800;   // the game's ability pop-ups: ours BG2, the foe's BG3 (BattlePanel.h AbilityTab)
const u32 HideInBattle = LayerBG1 | LayerOBJ;

// Battle message: the only STRBUF with capacity 0x300. STRBUF = u16 capacity, u16 length,
// u32 magic, then u16 text. The battle view holds a pointer to it 0x10 bytes before a
// pointer to our first Pokemon record.
const u32 StrbufMagic = 0xB6F8D2EC, MessageCapacity = 0x300, MessageFromRecordPtr = 0x10;

const char* ActionNames[4] = {"Fight", "Bag", "Pokemon", "Run"};
const QColor ActionColors[4] = {QColor(0xE6, 0x3B, 0x3B), QColor(0xE8, 0xB0, 0x20),
                                QColor(0x4C, 0xB8, 0x48), QColor(0x3A, 0x8C, 0xE8)};

// Type order of the game; Fairy (17) exists with White 2 Upgrade (Duotone src/w2u.json).
const int TypeCount = 18;
const QColor TypeColors[TypeCount] = {
    QColor(0x9F, 0xA1, 0x9F), QColor(0xFF, 0x80, 0x00), QColor(0x81, 0xB9, 0xEF),
    QColor(0x91, 0x41, 0xCB), QColor(0x91, 0x51, 0x21), QColor(0xAF, 0xA9, 0x81),
    QColor(0x91, 0xA1, 0x19), QColor(0x70, 0x41, 0x70), QColor(0x60, 0xA1, 0xB8),
    QColor(0xE6, 0x28, 0x29), QColor(0x29, 0x80, 0xEF), QColor(0x3F, 0xA1, 0x29),
    QColor(0xFA, 0xC0, 0x00), QColor(0xEF, 0x41, 0x79), QColor(0x3D, 0xCE, 0xF3),
    QColor(0x50, 0x60, 0xE1), QColor(0x62, 0x4D, 0x4E), QColor(0xEF, 0x70, 0xEF)};

// Highest species / move id: White 2 Upgrade goes up to #721 and adds moves up to #621.
const u16 MaxSpecies = 721, MaxMove = 700;

u32 Rd32(NDS* nds, u32 addr) { u32 v; memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 4); return v; }
void Wr32(NDS* nds, u32 addr, u32 v) { memcpy(&nds->MainRAM[addr & nds->MainRAMMask], &v, 4); }
u16 Rd16(NDS* nds, u32 addr) { u16 v; memcpy(&v, &nds->MainRAM[addr & nds->MainRAMMask], 2); return v; }
u8  Rd8 (NDS* nds, u32 addr) { return nds->MainRAM[addr & nds->MainRAMMask]; }

bool KnownHandler(u32 h) { return h == HandlerMain || h == HandlerMoves || h == HandlerBag; }

// `rec` = the species field. `loose` (battles on the engine, for pointers PokeCon itself gives):
// the first move's PP may be above its maximum (up to 64, PP Max's most). The engine writes the
// PP it keeps, which can differ from the game's maximum (a move learned in battle keeps the old
// move's PP; a test party written with too many PP: 2026-11-29, PP 20 on Dragon Claw, 15 max),
// and the strict check then dropped the Pokemon on the field: no HP box, no message, and the
// chooser's record fell back to the run of records (the Pokemon on the bench's moves)
bool ValidRecord(NDS* nds, u32 rec, bool loose = false)
{
    u16 species = Rd16(nds, rec), maxHP = Rd16(nds, rec + 2), hp = Rd16(nds, rec + 4);
    if (species < 1 || species > MaxSpecies || maxHP < 1 || maxHP > 999 || hp > maxHP) return false;
    u16 move = Rd16(nds, rec + RecMoves);
    u8 pp = Rd8(nds, rec + RecMoves + 2), maxPP = Rd8(nds, rec + RecMoves + 3);
    if (loose) return move > 0 && move <= MaxMove && maxPP > 0 && pp <= 64;
    return move > 0 && move <= MaxMove && maxPP > 0 && pp <= maxPP;
}

}

void BattlePanel::load(const std::string& path)
{
    loaded = true;   // try once; without the file the panel still works with move numbers
    abHold = getenv("IRON_ABILITY_HOLD") && getenv("IRON_ABILITY_HOLD")[0] == '1';
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line))
    {
        std::stringstream ss(line);
        std::string kind, id, name, type;
        std::getline(ss, kind, '\t'); std::getline(ss, id, '\t'); std::getline(ss, name, '\t');
        if (kind == "M")   // id, name, type, category, power, target
        {
            std::string cat, power, target;
            std::getline(ss, type, '\t'); std::getline(ss, cat, '\t'); std::getline(ss, power, '\t');
            std::getline(ss, target, '\t');
            MoveInfo mi;
            mi.name = name; mi.type = std::stoi(type); mi.target = target; mi.category = cat;
            mi.power = std::atoi(power.c_str());
            // accuracy, PP, priority, description (newer battle_data.tsv)
            std::string acc, pp, prio, desc;
            std::getline(ss, acc, '\t'); std::getline(ss, pp, '\t'); std::getline(ss, prio, '\t'); std::getline(ss, desc, '\t');
            mi.accuracy = std::atoi(acc.c_str()); mi.pp = std::atoi(pp.c_str()); mi.priority = std::atoi(prio.c_str()); mi.desc = desc;
            textUI.addMove(std::stoi(id), name, mi.type);
            moveInfo[std::stoi(id)] = mi;
        }
        else if (kind == "S") { speciesNames[std::stoi(id)] = name; textUI.addSpecies(std::stoi(id), name); }
        else if (kind == "K") abilityNames[std::stoi(id)] = QString::fromStdString(name);   // (the ability tabs)
        else if (kind == "G")   // a Mega Stone: item, species, the Mega form (gen_battle_data.mega_lines)
        {
            std::string form;
            std::getline(ss, form, '\t');
            megaStones[std::stoi(id)] = {std::atoi(name.c_str()), std::atoi(form.c_str())};
        }
        else if (kind == "F")   // a form with sprites of ours (Test battles): species, form, label
        {
            std::string label;
            std::getline(ss, label, '\t');
            TestMon m;
            m.species = std::stoi(id); m.form = std::atoi(name.c_str()); m.label = label;
            testForms.push_back(m);
        }
        else if (kind == "P")   // a Pokemon / form shown from still pictures with idle motion: species, form, sides
        {
            std::string sides;
            std::getline(ss, sides, '\t');
            testStills[{std::stoi(id), std::atoi(name.c_str())}] = sides == "both" ? 3 : sides == "back" ? 2 : 1;
        }
        else if (kind == "Y")   // species types (target select's effectiveness markers)
        {
            std::stringstream ts(name);
            int a = -1, b = -1;
            ts >> a >> b;
            if (a >= 0 && b >= 0) speciesTypes[std::stoi(id)] = {a, b};
        }
        else if (kind == "C")   // the type chart, one attacking type per line
        {
            size_t a = std::stoi(id);
            if (typeChart.size() <= a) typeChart.resize(a + 1);
            std::stringstream ts(name);
            int v;
            typeChart[a].clear();
            while (ts >> v) typeChart[a].push_back(v);
        }
        else if (kind == "I")   // item id, name, description, price (shop and bag in the text overlay)
        {
            std::string desc, price, pockets;
            std::getline(ss, desc, '\t');
            std::getline(ss, price, '\t');
            std::getline(ss, pockets, '\t');
            itemB[std::stoi(id)] = {QString::fromStdString(name), QString::fromStdString(desc), pockets.empty() ? 0 : std::atoi(pockets.c_str())};
            if (itemB[std::stoi(id)].bits & 1) ballNames.push_back(QString::fromStdString(name));   // (ballMessage)
            textUI.addItem(std::stoi(id), name, desc, price.empty() ? 0 : std::atoi(price.c_str()));
            coop.addItemName(std::stoi(id), name);   // co-op: "You received ..." after a trainer battle together
        }
        else if (kind == "Z")   // zone, encounter file, place name (route Pokedex)
        {
            std::string place;
            std::getline(ss, place, '\t');
            routeDex.addZone(std::stoi(id), std::stoi(name), place);
            placeBanner.addZone(std::stoi(id), std::stoi(name), place);
        }
        else if (kind == "R")   // zone, trainer ids (comma-separated)
        {
            std::vector<int> ids;
            std::stringstream ts(name);
            std::string t;
            while (std::getline(ts, t, ',')) if (!t.empty()) ids.push_back(std::stoi(t));
            routeDex.addTrainers(std::stoi(id), ids);
        }
        else if (kind == "E")   // encounter file, season, method, species, min, max, chance
        {
            std::string method, sp, lo, hi, ch;
            std::getline(ss, method, '\t'); std::getline(ss, sp, '\t'); std::getline(ss, lo, '\t');
            std::getline(ss, hi, '\t'); std::getline(ss, ch, '\t');
            routeDex.addEncounter(std::stoi(id), std::stoi(name), method, std::stoi(sp), std::stoi(lo), std::stoi(hi), std::stoi(ch));
            placeBanner.addEncounter(std::stoi(id), std::stoi(name), std::stoi(lo), std::stoi(hi));
        }
        else if (kind == "B")   // base stats in EV order, for the stat training overlay
        {
            std::stringstream bs(name);
            std::array<int, 6> b{};
            for (int& v : b) bs >> v;
            training.baseStats[std::stoi(id)] = b;
        }
    }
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
    const u32 MagicA = 0x4E4F5249, MagicB = 0x57454956;   // "IRONVIEW"
    auto valid = [&](u32 a) { return Rd32(nds, a) == MagicA && Rd32(nds, a + 4) == MagicB; };
    if (viewMailbox && !valid(viewMailbox)) viewMailbox = 0;
    if (!viewMailbox)
    {
        if (viewScan > 0) { viewScan--; return; }
        viewScan = 120;
        u32 size = nds->MainRAMMask + 1;
        for (u32 o = 0; o + 32 <= size; o += 4)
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
    memcpy(&nds->MainRAM[(viewMailbox + 8) & nds->MainRAMMask], v, sizeof v);
    // +0x14 / +0x18: (4/3) / shown, how much narrower battle sprites drawn in the flat camera are
    // squeezed (the game has no division of its own)
    u32 n[2] = {top > 0 ? fixed((4.f / 3.f) / top) : 0u, bottom > 0 ? fixed((4.f / 3.f) / bottom) : 0u};
    memcpy(&nds->MainRAM[(viewMailbox + 0x14) & nds->MainRAMMask], n, sizeof n);
    // +0x20: portrait, where the player should be from the top of the screen: 40% on the map (60%
    // up from the bottom, the user's choice 2026-11-25); 0 in battle (the DS's view at the top: the
    // battle buttons and the controls fill the lower half)
    bool inBattle;
    {
        std::lock_guard<std::mutex> lock(mutex);
        inBattle = state.inBattle || state.battleLoaded;
    }
    u32 focus = (top > 0 && top < 4.f / 3.f && !inBattle) ? fixed(0.40f) : 0u;
    memcpy(&nds->MainRAM[(viewMailbox + 0x20) & nds->MainRAMMask], &focus, sizeof focus);
    // +0x24: the X menu beside the player: the picture slides sideways (screen half-widths, 16.16
    // signed, - = left) so the player stands in the middle of the space left of our list. Written
    // only when the mailbox says it has the field (+0x28 = its size 0x2C, widescreen.cpp since
    // 2026-12-03): an older ROM's mailbox ends at +0x24, and the word there isn't ours
    if (Rd32(nds, viewMailbox + 0x28) != 0x2C) { std::lock_guard<std::mutex> lock(mutex); viewPanNow = 0; menus.setAppliedPan(0); return; }
    float pan = 0;
    {
        std::lock_guard<std::mutex> lock(mutex);
        pan = inBattle || top <= 0 || top < 4.f / 3.f ? 0.f : menus.fieldPan();
        viewPanNow = pan;
        menus.setAppliedPan(pan);
    }
    const s32 pv = s32(std::lround(pan * 65536.f));
    memcpy(&nds->MainRAM[(viewMailbox + 0x24) & nds->MainRAMMask], &pv, sizeof pv);
}

void BattlePanel::readBattleMailbox(NDS* nds)
{
    const u32 Magic0 = 0x4E4F5249, Magic1 = 0x4C544142, Frames = 0x88;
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
            for (u32 a = 0x02000000; a < 0x02400000 - 0x90; a += 4)
                if (Rd32(nds, a) == Magic0 && Rd32(nds, a + 4) == Magic1 && Rd32(nds, a + 8) == 1)  // (also matches older copies)
                    btlMbCandidates.push_back({a, Rd32(nds, a + Frames)});
            return;
        }
    }
    u32 pc = Rd32(nds, btlMb + 0x80);
    if (pc >= 0x02000000 && pc < 0x02400000) { mbPokeCon = pc; mbMyClient = Rd32(nds, btlMb + 0x84) & 3; mbStyle = Rd32(nds, btlMb + 0x8C); }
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
    if (pk < 0x02000000 || pk + 220 > 0x02400000) return;
    if (!StatTraining::Nickname(nds->MainRAM + (pk & nds->MainRAMMask), out)) out[0] = 0;
}

QString BattlePanel::displayName(u16 species, const u16* nick) const
{
    if (nick && nick[0])
    {
        int n = 0;
        while (n < 10 && nick[n]) n++;
        return QString::fromUtf16(reinterpret_cast<const char16_t*>(nick), n);
    }
    auto it = speciesNames.find(species);
    return it != speciesNames.end() ? QString::fromStdString(it->second) : QString("#%1").arg(species);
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
    std::pair<int, int> types(target.types[0], target.types[1]);
    if (types.first > 17)
    {
        auto st = speciesTypes.find(target.species);
        if (st == speciesTypes.end()) return -1;
        types = st->second;
    }
    if (moveType < 0 || moveType >= (int)typeChart.size()) return -1;
    const std::vector<int>& row = typeChart[moveType];
    auto at = [&](int t) { return t >= 0 && t < (int)row.size() ? row[t] : -1; };
    int a = at(types.first), b = (types.second == types.first || types.second > 17) ? 4 : at(types.second);
    if (a < 0 || b < 0) return -1;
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
    auto isMega = [&](u16 species, u8 form) {
        for (auto& m : megaStones) if (m.second.first == species && m.second.second == form) return true;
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
            if (pk < 0x02000000 || pk + 220 > 0x02400000) continue;
            u8 pmon[220];
            for (int b = 0; b < 220; b++) pmon[b] = Rd8(nds, pk + b);
            auto stone = megaStones.find(StatTraining::HeldItem(pmon));
            u16 species = Rd16(nds, p + RecStartFromSpecies);
            if (stone == megaStones.end() || stone->second.first != species || Rd8(nds, p + 0x141) == stone->second.second) continue;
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

static QString FlatText(QString t)
{
    for (QChar& c : t) if (c.unicode() == 0xFFFE || c == QChar('\n')) c = QChar(' ');
    return t;
}

// Where a send-out message's Pokemon names start (a flat message): after "sent out" / "Go! " /
// "withdrew" (the trainer's name before them may hold a species' name: "Old Statue Dialga sent
// out ... Dialga"); 0 for "A wild X appeared!" and the rest.
static int SendOutNamesFrom(const QString& flat)
{
    static const char* before[] = {"sent out", "Go! ", "withdrew"};
    int from = 0;
    for (const char* k : before)
    {
        const QString w = QString::fromUtf8(k);
        const int at = flat.indexOf(w);
        if (at >= 0) from = std::max(from, int(at + w.size()));
    }
    return from;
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
                int sp = 0, form = 0;
                bool shiny = false;
                if (StatTraining::Looks(nds->MainRAM + (pk & nds->MainRAMMask), sp, form, shiny))
                {
                    c.shiny = shiny;
                    if (illusion) { c.species = sp; c.form = form; }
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
    if (dirMb && Rd32(nds, dirMb + 0x1C)) found = false;   // direct controls: our own Pokemon panel asks who comes in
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

void BattlePanel::frame(EmuInstance* inst, NDS* nds, const std::string& romDir)
{
    this->inst = inst;
    IronFx::Tick();   // the screen effects' clock: one emulated frame
    // quick start (2026-11-25, the user's wish): a save with a game in it skips the logos, the
    // title and the menu and continues it, at full speed and silent, under a "Continuing" screen.
    // Decided once, when the game has just been loaded; IRON_NO_QUICKSTART=1 turns it off.
    if (!quickChecked && inst)
    {
        quickChecked = true;
        skipTitle = inst->getGlobalConfig().GetBool("Duotone.SkipTitle");   // (Settings page, Game)
        directOn = inst->getGlobalConfig().GetBool("Duotone.DirectBattle") && !getenv("IRON_NO_DIRECT");   // (Settings page, Game)
        hpBoxSize = std::clamp(inst->getGlobalConfig().GetInt("Duotone.HpBoxSize"), 0, 4);   // (Settings page, Game)
        SpriteCredits::HoldEnabled() = inst->getGlobalConfig().GetBool("Duotone.SpriteCredits");   // (Settings page, Game)
        SpriteCredits::Load(romDir);
        creditsRomDir = romDir;
        if (getenv("IRON_HP_BOX_SIZE")) hpBoxSize = std::clamp(atoi(getenv("IRON_HP_BOX_SIZE")), 0, 4);   // (tests)
        targetsByCircle = inst->getGlobalConfig().GetBool("Duotone.TargetsByCircle")   // (Settings page, Game)
                          || qEnvironmentVariable("IRON_TARGETS_BY_CIRCLE") == "1";        // (tests)
        IronFx::SetBattleEffects(inst->getGlobalConfig().GetBool("Duotone.BattleEffects"));   // (Settings page, Video)
        MenuStyle::Selection().animated = inst->getGlobalConfig().GetBool("Duotone.AnimatedSelection");   // (Settings page, Video)
        MenuStyle::Selection().classic = inst->getGlobalConfig().GetBool("Duotone.SelectionClassic");
        placeBanner.setEnabled(inst->getGlobalConfig().GetBool("Duotone.PlaceBanners")   // (Settings page, Video)
                               && qEnvironmentVariable("IRON_PLACE_BANNERS") != "0");          // (tests: the game's own band)
        textUI.popups().setOn(inst->getGlobalConfig().GetBool("Duotone.FieldPopups") && !getenv("IRON_NO_FIELD_POPUPS"));   // (Settings page, Game)
        skipIntro = getenv("IRON_SKIP_INTRO") && *getenv("IRON_SKIP_INTRO") == '1';
        quickStart = inst->ironHasSave && skipTitle && !getenv("IRON_NO_QUICKSTART");
        bannerQuickWas = quickStart;   // (its end: the season card, PlaceBanner.h)
        quickFrames = quickOnMap = 0;
        if (quickStart) IronDebug::Event(inst->getInstanceID(), "panel", "quick start: continuing the save");
        printf("Duotone: quick start %s (save %s)\n", quickStart ? "on" : "off", inst->ironHasSave ? "has a game" : "empty");
    }
    if (!loaded && !romDir.empty())
    {
        load(romDir + "/battle_data.tsv");
        std::lock_guard<std::mutex> lock(mutex);
        // the areas seen belong to the save: route_dex_seen.txt for the first window's slot 1, else
        // route_dex_seen.slot<n>.2.txt etc. (SaveSelect.h)
        routeDex.setSaveFile(romDir + "/route_dex_seen" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
        placeBanner.setSeasonFile(romDir + "/place_season" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
        training.iconDir = romDir + "/icons";   // PC icons for the mini-games (make build)
        textUI.setFontDir(romDir + "/../assets");   // Duotone assets/: the pixel font
        textUI.setItemIconDir(romDir + "/item_icons");   // Poke Mart item icons (make build)
        fontDir = romDir + "/../assets";
        testDir = romDir + "/../src/narc/a/0/0/4";
        testFile = romDir + "/test_battles.txt";
        loadTestMons();
        typeIconDir = romDir + "/type_icons";
        dataDir = romDir;
        IronFx::SetShaderDir(romDir + "/../shaders");   // the shared shaders (shaders/README.md)
        // co-op settings: coop.txt, and coop.2.txt for a second player in this melonDS
        coopFile = romDir + (inst && inst->getInstanceID() > 0 ? "/coop." + std::to_string(inst->getInstanceID() + 1) + ".txt" : "/coop.txt");
        IronDebug::SetReportDir(romDir + "/debug");   // problem reports (IronDebug.h)
        coop.debugId = inst ? inst->getInstanceID() : 0;
    }

    {
        // Pick four (Engine 14): the team preview screen while the engine's host waits for our four
        std::lock_guard<std::mutex> lock(mutex);
        teamPreview.load(romDir);
        if (teamPreview.update(nds)) stateVersion++;
        // the new-game setup page: the game waits before the introduction (src/code/save/new_game.cpp)
        if (newGame.update(nds, routeDex.inField())) stateVersion++;
        // Duotone's menu screens (MenuScreens.h): the game's X menu asks, we attach and draw ours
        menus.load(romDir);
        // the Options screen (MenuOptions.cpp) changes Duotone's settings with this page's code
        if (!MenuOptionsBridge::change)
            MenuOptionsBridge::change = [this](int tab, int row, int dir) { const int keep = settingsTab; settingsTab = tab; changeSetting(row, dir); settingsTab = keep; };
        menus.setRouteDex(&routeDex);
        menus.setSave(inst && inst->ndsSave ? inst->ndsSave->GetPath() : std::string(), inst ? inst->ironSaveSlot : 1);   // (Save: when it was last saved)
        menus.setTopAspect(topAspectShown);
        if (menus.update(nds, routeDex.inField() && !state.inBattle && !state.battleLoaded, routeDex.playerState(nds))) stateVersion++;
        if (const int w = menus.takeTouchWant(); w > 0 && !touchOverlayUp) touchToggleReq = true;   // the game's own screen for an entry
        else if (w < 0 && touchOverlayUp) touchCloseReq = true;
        if (const int page = menus.takeDuotonePage(); page >= 0) menuActivate(page);   // a Duotone row, after the menu closed
        // this save's settings (the battle numbers are the panel's to leave out)
        const u16 gs = NewGameSetup::CurrentSettings(nds, routeDex.playerState(nds));
        if (gs != gameSettings) { gameSettings = gs; stateVersion++; }
        // Engine 9: a Pokemon's affixes on the summary and party screens (AffixScreens.h)
        affixScreens.load(romDir);
        if (affixScreens.update(nds, state.inBattle || state.battleLoaded, routeDex.playerState(nds),
                                !(gameSettings & NewGameSetup::NoLevelCap), !(gameSettings & NewGameSetup::NoAffixes)))
            stateVersion++;
        if (const int cry = affixScreens.takeCry(); cry > 0 && inst) inst->ironMusic.playCry(nds, cry);   // (the card's flip)
        if (const int cry = MenuPokedexTakeCry(); cry > 0 && inst) MenuPokedexCryResult(inst->ironMusic.playCry(nds, cry));   // (our Pokedex: MenuPokedex.cpp)
        if (const int cry = caught.takeCry(); cry > 0 && inst) inst->ironMusic.playCry(nds, cry);   // (the caught screen: CaughtScreen.h)
        // the summary opened with the touch screen overlay up: it slides away so the card shows
        // (the summary is played with buttons: Up / Down, L / R, B), and comes back afterwards
        const bool sum = affixScreens.summaryFound();
        if (sum && !affixSummaryWas && touchOverlayUp) { touchCloseReq = true; affixReopenTouch = true; }
        if (!sum && affixSummaryWas && affixReopenTouch) { if (!touchOverlayUp) touchToggleReq = true; affixReopenTouch = false; }
        affixSummaryWas = sum;
    }
    readBattleMailbox(nds);
    readDirectMailbox(nds);
    readEngineMons(nds);
    writeViewMailbox(nds);
    bool found = locate(nds);
    State s;
    std::memset(&s, 0, sizeof(s));      // zeroed padding, so states compare with memcmp
    s.messagePrinted = -1;              // (the whole message unless a printer says otherwise: memset made it 0)
    if (found)
    {
        s.screen = Rd32(nds, slot);
        s.sub = Rd32(nds, slot + 4);
        s.chooser = Rd8(nds, slot - ChooserFromSlot);
        // the choosing Pokemon: its entry in the active table (party slots change on a switch)
        readTargets(nds, rec0, s);
        // the Bag / Pokemon panels' data: our party (the game's party order: its party screen's
        // plates) and the battle's bag (BtlSetup +0x78, 614 x (u16 item, u16 count)) by category
        if (ourParty)
        {
            const u8 n = Rd8(nds, ourParty + 24);
            for (int i = 0; i < n && n <= 6; i++)
            {
                const u32 pm = Rd32(nds, ourParty + 4 * i);
                if (pm < 0x02000000 || pm >= 0x02400000 || !ValidRecord(nds, pm + RecStartFromSpecies, engineMons)) continue;
                State::Card& c = s.party[i];
                readMon(nds, pm, c.m);
                c.valid = true;
                c.out = pm == ourActive[0] || pm == ourActive[1] || pm == ourActive[2];
                s.partyKnown = true;
            }
        }
        if (const u32 bag = IronEngine::BattleBag(nds))
        {
            static const int bits[4] = {1, 4, 8, 2};   // Poke Balls, HP / PP, Status, Battle Items
            for (int k = 0; k < 614; k++)
            {
                const u16 item = Rd16(nds, bag + 4 * k), count = Rd16(nds, bag + 4 * k + 2);
                if (!item || !count) continue;
                auto it = itemB.find(item);
                if (it == itemB.end()) continue;
                for (int c = 0; c < 4; c++)
                    if ((it->second.bits & bits[c]) && s.bagCount[c] < 60) s.bag[c][s.bagCount[c]++] = {item, count};
            }
            s.bagKnown = true;
        }
        if (playerSex < 0 && nds->GetNDSSaveLength() > 0x19421)   // the save's player block: +0x21 sex (1 = Rosa)
            playerSex = nds->GetNDSSave()[0x19421] == 1 ? 1 : 0;
        if (const char* sx = getenv("IRON_PANEL_SEX")) playerSex = std::atoi(sx) == 1 ? 1 : 0;   // (tests: Rosa's colour)
        if (mbPokeCon && ourActive[0] == ourActive[1]) s.chooser = 0;   // a tag / link battle: our one Pokemon chooses
        // on the engine, one of ours on the field = it chooses: the byte read 1 in a wild single
        // after a switch (2026-11-29), which made the Mega check look at place 1 (the bench)
        if (engineMons && singleBattle && !tripleBattle) s.chooser = 0;
        // The chooser byte counts the Pokemon choosing this turn, not field positions: with our
        // left one fainted and none left to send out, the right one chooses as 0 (2026-11-23:
        // Purrloin alone on the right showed the fainted Oshawott's moves). Then it's position 1.
        auto fainted = [&](u32 p) { return p >= 0x02000000 && p < 0x02400000 && ValidRecord(nds, p + RecStartFromSpecies, engineMons)
                                           && Rd16(nds, p + RecStartFromSpecies + 4) == 0; };
        auto alive = [&](u32 p) { return p >= 0x02000000 && p < 0x02400000 && ValidRecord(nds, p + RecStartFromSpecies, engineMons)
                                         && Rd16(nds, p + RecStartFromSpecies + 4) > 0; };
        // (the byte reads 0-3 in a double: the panel takes bit 0 as the position)
        if (tripleBattle)   // (the pointer is exact once the menu is ready: main 4, or the move list)
            s.chooser = tripleChooser(nds, s.chooser, (s.screen == HandlerMain && s.sub == SubMainReady) || s.screen == HandlerMoves, alive);
        else if (frontTable && s.chooser < 4 && !(s.chooser & 1) && ourActive[0] != ourActive[1] && fainted(ourActive[0]) && alive(ourActive[1]))
            s.chooser |= 1;
        // A double from the PokeCon (the engine, tag / link battles): once the menu is ready the
        // message holder's record pointer is the choosing Pokemon itself, so it decides. The byte
        // read 3 at a Pick four battle's first choice (2026-11-30: "What will Gengar do?" with
        // Volcarona's moves, targets refused, the turn stuck); the leads were arranged by the relay
        // before command 1, which the byte's count doesn't follow.
        if (mbPokeCon && !tripleBattle && ourActive[0] != ourActive[1] && messageHolder
            && ((s.screen == HandlerMain && s.sub == SubMainReady) || s.screen == HandlerMoves))
        {
            u32 cur = Rd32(nds, messageHolder + MessageFromRecordPtr);
            if (cur && cur == ourActive[0]) s.chooser = 0;
            else if (cur && cur == ourActive[1]) s.chooser = 1;
        }
        u32 rec = rec0 + RecordStride * (s.chooser & 3);
        // on the engine the run of records is never a guess: the chooser is one of ours on the field
        // (PokeCon), or nobody (the clients' records lie before the server's copies, which keep the
        // party's order of the battle's start: rec0 + chooser was the Pokemon on the bench)
        if (engineMons) rec = 0;
        if (frontTable && ((s.chooser & 3) < 2 || mbPokeCon))   // (the mailbox: any chooser byte)
        {
            u32 p = ourActive[tripleBattle ? s.chooser : s.chooser & 1];
            if (p >= 0x02000000 && p < 0x02400000 && ValidRecord(nds, p + RecStartFromSpecies, engineMons))
                rec = p + RecStartFromSpecies;
        }
        if (rec && ValidRecord(nds, rec, engineMons))
        {
            s.inBattle = true;
            readMessage(nds, rec0, s);
            s.species = Rd16(nds, rec); s.maxHP = Rd16(nds, rec + 2); s.hp = Rd16(nds, rec + 4);
            readNickname(nds, rec - RecStartFromSpecies, s.nick);
            for (int i = 0; i < 4; i++)
            {
                u32 m = rec + RecMoves + MoveSlotSize * i;
                s.moves[i] = {Rd16(nds, m), Rd8(nds, m + 2), Rd8(nds, m + 3)};
            }
            if (s.screen == HandlerMain) s.mode = Actions;
            else if (s.screen == HandlerMoves && s.sub == SubTarget) s.mode = Targets;
            else if (s.screen == HandlerMoves) s.mode = Moves;
            if (directOn) directState(nds, s);   // the panel's own screens answer the game directly
            // Back on a later Pokemon's menu (a double / triple; docs/BATTLE_PANEL_DIRECT.md "Back"):
            // direct.cpp publishes the game's verdict with the question whether direct controls are
            // on or off (off: the game's Run button is Back there, so the panel taps it)
            if (s.mode == Actions && !s.coopPick && dirMb && s.sub == SubMainReady && Rd8(nds, dirMb + 0x20))
            {
                s.canBack = Rd8(nds, dirMb + 0x73) != 0;
                s.pokeIdx = Rd8(nds, dirMb + 0x21);
                // a new turn, or back to an earlier Pokemon: what was sent for this one and after is gone
                for (size_t i = sentThisTurn.size(); i-- > 0;)
                    if (sentThisTurn[i].pokeIdx >= s.pokeIdx) sentThisTurn.erase(sentThisTurn.begin() + i);
            }
            if (s.mode == Actions && !s.direct) chosenMove = 0;   // a new choice: forget last turn's move
            if (s.mode == Targets) allowTargets(s);
            s.canShift = s.triple && s.mode == Moves && s.chooser != 2;   // (the centre has no Shift)
            // Mega Evolution (battles on the engine only, IronEngine.h): the chooser holds the
            // stone for its own species (record: held item at species + 6, form at record +0x141)
            // and isn't Mega yet; once per battle
            // the held item: from the party Pokemon, read live through the relay
            // (IronEngine::OurHeldItem); the game's own battle code still stops at item 638, so its
            // copy in the record is wrong for our Mega Stones
            // (the chooser's own record: its +0 points at the party Pokemon, which holds the item)
            unsigned fieldSpecies = s.species;
            int item = -1;
            u8 form = 0;
            if (engineMons)
            {
                u32 bm = rec - RecStartFromSpecies, pk = Rd32(nds, bm);
                if (pk >= 0x02000000 && pk + 220 <= 0x02400000)
                {
                    u8 pmon[220];
                    for (int i = 0; i < 220; i++) pmon[i] = Rd8(nds, pk + i);
                    item = StatTraining::HeldItem(pmon);
                }
                form = Rd8(nds, bm + 0x141);   // (BattleMon +0x141: the form; Mega = the stone's form)
            }
            auto stone = megaStones.find(item);
            s.canMega = s.mode == Moves && !s.triple && !megaUsed && engineMons && IronEngine::HasKeyStone(nds)
                        && stone != megaStones.end() && stone->second.first == int(fieldSpecies) && form != stone->second.second;
            s.megaOn = megaOn && s.canMega;
            // Engine 7: the panel's numbers follow the Mega button as it is toggled (Mega
            // Evolution happens before any move): told to the engine every frame while we pick
            if (engineMons && !s.triple) IronEngine::SetPanelMega(nds, unsigned(s.chooser & 1), s.megaOn);
        }
    }

    // the game's Bag or Pokemon screen is up (opened by the panel or on the touch screen):
    // nothing of the panel is drawn over it, until the game is back on a menu or runs the turn
    if (!s.inBattle && !s.battleLoaded) { megaUsed = false; megaOn = false; sentThisTurn.clear(); }   // a new battle: Mega again
    if (!s.inBattle || TurnHandler(s.screen)) subMenuUp = false;
    if (s.inBattle && (SubMenuHandler(s.screen) || overlayShownByPanel)) subMenuUp = true;
    s.subMenu = subMenuUp;
    s.cursor = (s.mode == cursorMode) ? cursor : -1;
    // While Pokemon are sent out the battle menu doesn't exist yet (not `found`), but the battle
    // code is loaded: hide the game's HP boxes and message box from then on, and show the
    // message from the battle text buffer, found on its own.
    s.battleLoaded = Rd32(nds, HandlerMain & ~1u) == HandlerMainCode;
    if (s.battleLoaded && !s.inBattle) readMessageBuffer(nds, s);
    else if (!s.battleLoaded) introBuffer = 0;   // (a new battle looks for its own intro buffer)
    // a thrown Poke Ball on the field (the throw's message or "Gotcha!"): it lands and shakes as
    // OBJs (msgTop, hideGameUI), so those stay drawn while the game's HP boxes are hidden
    s.ballOut = (s.inBattle || s.battleLoaded) && s.messageLen > 0 && ballMessage(MessageTextOf(s, true));
    abilityTabsOn = (s.inBattle || s.battleLoaded) && engineMons;
    bool gameMessageOn = hideGameUI(nds, s.inBattle || s.battleLoaded, s.ballOut);
    watchAbilityTabs(nds, s);
    s.showMessage = (s.inBattle || s.battleLoaded) && gameMessageOn && s.messageLen > 0;
    // the engine's end request is done and the game's closing waits for A / B or a touch with the
    // last message up (BtlServer_EndSequence's last step, docs/BATTLE_ENGINE.md): a tap anywhere is
    // A there, whatever the panel could read (2026-11-29: with no message read it looked hung)
    s.engineEnding = s.battleLoaded && IronEngine::Ending(nds);
    megaFxWatch(nds, s);
    s.field = !s.inBattle && !s.battleLoaded && routeDex.inField() && !caught.shown();   // (the caught screen: still the battle's proc, CaughtScreen.h)
    // a beaten trainer leaving (Floccesy Woods / the Rift Grotto: IronLeave.h): the game's script
    // asks through story variables; the effect goes on the trainer's sprite
    IronLeave::Frame(nds, s.field ? routeDex.playerState(nds) : 0, s.field, topAspectShown);

    // Field events (saving, menus, conversations, item use...): the game system's current event
    // (+0x18) or its event flag (+0x35, GSYS_GetEventRunningFlag). The game system sits 0xB0
    // before the game data (= player state - 0x114) and points back to it at +0x1C. When an event
    // ends and stays ended for 10 frames, the touch screen closes by itself.
    if (s.field)
    {
        bool running = true;
        u32 ps = routeDex.playerState(nds);
        if (ps)
        {
            u32 gd = ps - 0x114, gsys = gd - 0xB0;
            if (Rd32(nds, gsys + 0x1C) == gd) running = Rd32(nds, gsys + 0x18) != 0 || Rd8(nds, gsys + 0x35) != 0;
        }
        if (running) { eventSeen = true; eventIdleFrames = 0; }
        else if (eventSeen && ++eventIdleFrames >= 10) { eventSeen = false; touchCloseReq = true; }
        fieldEventNow = running;
    }
    else { eventSeen = false; eventIdleFrames = 0; fieldEventNow = true; }

    // Engine 5: a battle shared with the other player's game (IronEngine.h). While our game waits
    // for theirs (the other player still choosing, or their game still showing the turn) the
    // message says so; a VS battle has no Bag and its closing says who won.
    {
        int role = 0, kind = 0;
        unsigned shared = (s.inBattle || s.battleLoaded) ? IronEngine::SharedBattle(nds, &role, &kind) : 0;
        s.vs = shared && kind == 1;
        auto say = [&](const QString& t) {
            s.messageLen = std::min<int>(t.size(), 255);
            for (int i = 0; i < s.messageLen; i++) s.message[i] = t[i].unicode();
            s.messagePrinted = -1;   // (our own words: all of them, not the game's printer's count)
            s.showMessage = true;
        };
        const QString who = sharedPartner.isEmpty() ? QString("your partner") : sharedPartner;
        if (shared && s.mode == Hidden && !s.engineEnding && IronEngine::WaitingForPartner(nds))
        {
            s.waitingPartner = true;
            say(QString("Waiting for %1\u2026").arg(who));
        }
        if (s.vs && s.engineEnding)
        {
            int w = IronEngine::SharedWinner(nds);
            if (w == 1) say("You won the VS battle!");
            else if (w == 0) say(QString("%1 won the VS battle!").arg(who));
            else if (w == -1) say("The VS battle is a draw!");
        }
    }
    applyEngine(nds, s);   // Engine 7: the engine's numbers for this choice (battles on the engine)
    applyAffixes(nds, s);  // Engine 9: tier words (HP boxes, send-out messages)
    rarityFxWatch(nds, s); // Engine 8 / 9: the rarity flashes as rare Pokemon appear
    champDemoFrame(nds, s); // Bianca's demo catch: the Champion Purrloin's show (BiancaLesson.h)
    coopPickState(s);   // a question from the co-op partner's battle: show it as our battle screen
    if (nds->GetNDSSaveLength() > 0x19421) rosaSave = nds->GetNDSSave()[0x19421] == 1;   // (the save's player block +0x21: the cards' colours)
    std::vector<CreditSprite> credSprites;   // the sprites a hold can credit (SpriteCredits.h)
    if (s.inBattle && s.mode != Hidden) readCreditSprites(nds, s, credSprites);
    std::lock_guard<std::mutex> lock(mutex);
    creditSprites = std::move(credSprites);
    if (spriteHold.on && (!s.inBattle || s.mode == Hidden)) { spriteHold = SpriteHold(); stateVersion++; }   // (only while choosing)
    else if (spriteHold.on && !spriteHold.shown
             && std::chrono::steady_clock::now() - spriteHold.at >= std::chrono::milliseconds(SpriteCredits::HoldMs))
        { spriteHold.shown = true; stateVersion++; }
    if (std::memcmp(&s, &state, sizeof(s)) != 0) stateVersion++;
    // the flight recorder (IronDebug.h): battles, the panel's screens
    {
        const int id = inst ? inst->getInstanceID() : 0;
        static const char* modes[] = {"hidden", "actions", "moves", "targets"};
        if (s.inBattle != state.inBattle) IronDebug::Event(id, "battle", "%s", s.inBattle ? "battle started" : "battle ended");
        if (s.inBattle && (s.mode != state.mode || s.subMenu != state.subMenu))
            IronDebug::Event(id, "panel", "%s%s (screen %08x sub %u chooser %u)", int(s.mode) >= 0 && int(s.mode) < 4 ? modes[int(s.mode)] : "?",
                             s.subMenu ? " + bag/party screen" : "", s.screen, s.sub, s.chooser);
        if (s.field != state.field) IronDebug::Event(id, "field", "%s", s.field ? "on the map" : "left the map");
    }
    // battle started / left the map: close the menus (the round button stays in battle, with
    // only Debug report: closed as the battle starts or ends)
    if (s.inBattle != state.inBattle || (!s.field && !s.inBattle)) menuOpen = false;
    if (!s.field) settingsOpen = coopOpen = testOpen = false;
    if (!settingsOpen) creditsOpen = false;
    // quick start: on until we've been on the map a moment (then the game is the player's), or
    // 90 s of game time (something unexpected: the normal screens show)
    if (quickStart)
    {
        quickFrames++;
        if (s.field && !s.inBattle && routeDex.inField()) quickOnMap++;
        else quickOnMap = 0;
        if (quickOnMap > 20 || quickFrames > 5400 || s.inBattle)
        {
            quickStart = false;
            // fade into the game: the cover fades out (paint), the sound fades in from silence
            quickFadeClock.start();
            if (inst) inst->ironFadeInStart = QDateTime::currentMSecsSinceEpoch();
            stateVersion++;
            IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "quick start: %s after %d frames",
                             quickOnMap > 20 ? "on the map" : "gave up", quickFrames);
            printf("Duotone: quick start %s after %d frames\n", quickOnMap > 20 ? "on the map" : "gave up", quickFrames);
        }
    }
    // fast test battles: full speed until the battle's menu is ready (or 60 s of game time)
    if (testTurbo && (++testTurboFrames > 3600 || (s.inBattle && s.mode == Actions && s.sub == 4)))
    {
        testTurbo = false;
        stateVersion++;
    }
    // "End test battle": Run at every menu, A through every message, at full speed, until we're
    // back on the map (a failed escape just runs again next turn)
    if (testEnding)
    {
        if (!s.inBattle && s.field) { testEnding = false; stateVersion++; }
        else if (s.inBattle && requests.empty())
        {
            if (s.mode == Actions && s.sub == 4) requests.push_back(s.canBack ? ReqBack : ReqAction + 3);   // Run (from the first Pokemon)
            else if (s.mode == Moves || s.mode == Targets) requests.push_back(ReqBack);
            else if (s.mode == Hidden && s.showMessage && tapA == 0) { tapA = 4; tapAOnMessage = true; tapAMsg = MessageHash(s); }
        }
    }
    // after a test battle, back on the map: the list opens again where it was
    if (testReopenIn > 0 && s.field && !s.inBattle && --testReopenIn == 0 && !testOpen && !menuOpen
        && !training.active() && !routeDex.active())
        reopenTestList();
    // "As mine": copy our real lead (the first party copy in RAM), then ask for the battle; after
    // it, once on the map for 30 frames (the game has written the battle's party back over ours
    // by then), put the lead back into every party copy
    if (testMineReq && s.field && !s.inBattle)
    {
        auto parties = StatTraining::FindPartiesInRAM(nds);
        // (offsets into main RAM: u32 capacity, u32 count, then the 220-byte Pokemon)
        if (!parties.empty() && nds->MainRAM[parties[0] + 4] > 0)
        {
            std::memcpy(testLead, nds->MainRAM + parties[0] + 8, sizeof testLead);
            // which copies are ours afterwards: the same count and the same Pokemon after the lead
            testPartyCount = nds->MainRAM[parties[0] + 4];
            for (u32 k = 1; k < 6; k++) testPartyPids[k] = k < testPartyCount ? Rd32(nds, 0x2000000 + parties[0] + 8 + k * 220) : 0;
            testLeadSaved = true;
            coop.requestTestWild(testMineReq, 30, true);
        }
        else IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "test battle as ours: party not found");
        testMineReq = 0;
    }
    if (testLeadRestoreIn > 0 && s.field && !s.inBattle && --testLeadRestoreIn == 0 && testLeadSaved)
    {
        int n = 0;
        for (u32 p : StatTraining::FindPartiesInRAM(nds))
        {
            // only copies of our party (other parties in RAM, such as a battle's leftovers, are left alone)
            bool ours = nds->MainRAM[p + 4] == testPartyCount;
            for (u32 k = 1; k < testPartyCount && ours; k++) ours = Rd32(nds, 0x2000000 + p + 8 + k * 220) == testPartyPids[k];
            if (!ours) continue;
            std::memcpy(nds->MainRAM + p + 8, testLead, sizeof testLead);
            n++;
        }
        testLeadSaved = false;
        IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "test battle as ours: lead put back (%d party copies)", n);
    }
    // a test battle: ticked off when its Pokemon faints, once the battle is over
    if (testFighting)
    {
        if (s.inBattle)
        {
            testSeenBattle = true;
            for (int k : {0, 1, int(FoeCentre)})
                if (s.targets[k].valid && s.targets[k].species == testFighting && s.targets[k].hp == 0) testWon = true;
        }
        else if (testSeenBattle)
        {
            // battled (won or not): that side's test is done (Fight = front, As mine = back); with
            // both done it's ticked off and goes to the bottom of the list
            for (TestMon& m : testMons)
                if (m.species == testFighting && m.form == testFightingForm)
                {
                    (testFightingMine ? m.back : m.front) = true;
                    m.done = m.front && m.back;
                }
            sortTestMons();
            saveTestMons();
            IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "test battle over: species %d form %d %s",
                             testFighting, testFightingForm, testWon ? "beaten" : "not beaten");
            testFighting = 0;
            testSeenBattle = testWon = false;
            if (testLeadSaved) testLeadRestoreIn = 30;   // our real lead goes back (see above)
            testReopenIn = 20;   // and the list comes back, where it was left
            stateVersion++;
        }
    }
    if (reportNoteUntil && QDateTime::currentMSecsSinceEpoch() > reportNoteUntil) { reportNoteUntil = 0; stateVersion++; }
    state = s;
    // frames since a battle message was last up with the panel hidden (click: a tap that started
    // on a message never picks from the action menu that replaces it)
    sinceMessage = (s.inBattle || s.battleLoaded) && s.mode == Hidden && s.showMessage ? 0 : std::min(sinceMessage + 1, 1 << 20);
    // outside battle, the game's text windows go to the text overlay
    // (the field popups: the bag, the party, the player; none while one of our menu screens runs:
    // our shop buys into the bag, which isn't an item found)
    textUI.setPlayerState(s.field && !menus.busy() ? routeDex.playerState(nds) : 0);
    // after a catch the game's Pokedex page and name screen run inside the battle's proc: the caught
    // screen covers them, and the text overlay reads the name screen meanwhile (CaughtScreen.h)
    caught.load(dataDir);
    // a shop's talk (TextUI::setShopTalk): from the clerk's opening line / our shop page until the
    // clerk's script ends ("Please come again!" included), the game's text layers are hidden whole
    if (s.field && (menus.shopUp() || textUI.shopOpener())) shopTalk = true;
    else if (shopTalk && (!s.field || !fieldEventNow)) shopTalk = false;
    textUI.setShopTalk(shopTalk);
    textUI.frame(nds, ((!s.inBattle && !s.battleLoaded) || caught.frameEnabled()) && !training.active() && !routeDex.active());
    {
        const u32 cv = caught.version();
        caught.frame(nds, s.inBattle, s.battleLoaded, s.field, routeDex.playerState(nds), textUI);
        if (cv != caught.version() || caught.animating()) stateVersion++;
    }
    readLevelUps(nds, s);   // the level-up card: our party's levels, the game's box hidden (after the text overlay's rects)
    {
        // the place-name banners (PlaceBanner.h): follow the game's band, cut it out (after the
        // text overlay's and the level-up card's rects), the season card after a quick start
        PlaceBanner::Frame bf;
        bf.field = s.field && !s.inBattle;
        bf.playerState = bf.field ? routeDex.playerState(nds) : 0;
        bf.rosa = playerSex == 1;
        bf.phone = PhoneLayout();
        bf.quickStartDone = bannerQuickWas && !quickStart && bf.field;
        if (!quickStart) bannerQuickWas = false;
        routeDex.takeFresh(bf.freshCount, bf.freshPlace);
        routeDex.takeFirstVisit(bf.firstVisit);   // (the arrival card)
        {
            CoopSession::Status cs = coop.status();
            if (cs.phase == CoopSession::Connected)
                for (const CoopSession::Peer& pr : cs.peers) bf.partners.push_back({pr.name, pr.zone, pr.hasState});
        }
        bf.dex = &routeDex;
        // a choice that takes input is up: the banner never covers it (PlaceBanner::Frame::choiceUp)
        bf.choiceUp = textUI.choiceUp() || menus.busy() || training.active() || routeDex.active()
                   || settingsOpen || menuOpen || testOpen || coopOpen || vsPromptShown;
        if (placeBanner.update(nds, bf)) stateVersion++;
        placeBanner.hide(nds);
        for (const auto& se : placeBanner.takeSounds())   // the postcard's stamps landing
            if (inst) inst->ironMusic.playSe(nds, se.first, se.second);
    }
    {
        // the X menu beside the player (MenuScreens.h, docs/MENUS.md "The X menu beside the player"):
        // while our list / the Save bubble is over the map, the game's own "look at the touch screen"
        // band (its 2D layers on the top screen: the white band with the arrow) and its dim (the
        // brightness effect, BLDY) under its menu buttons aren't shown; the field's 3D (BG0) is
        // A page the X menu opened (Pokemon, Pokedex, Bag, Trainer Card, Options) hides the band too
        // but keeps the game's dim (the lead, 2026-12-03); Save is the X menu's (no dim). Between
        // the X menu and a page (an answer on its way, the next screen not attached yet) the last
        // choice is kept for a few frames, so the band never flashes on the way in or out.
        const bool menuUp = menus.fieldMenuUp();
        const bool pageUp = !menuUp && menus.fieldPageUp();
        if (menuUp || pageUp || !s.field) menuPreHide = 0;
        else if (menuPreHide > 0) menuPreHide--;
        const bool field = s.field && !s.inBattle && !s.battleLoaded;
        int mode = !field ? 0 : menuUp || menuPreHide > 0 ? 1 : pageUp ? 2 : 0;
        if (mode) { menuBandMode = mode; menuBandGap = 0; }
        else if (field && menuBandSet && menus.xmenuWaiting() && menuBandGap < 30) { mode = menuBandMode; menuBandGap++; }
        const bool up = mode != 0;
        const bool aOnTop = nds->PowerControl9 & (1 << 15);
        GPU2D::Unit& top = aOnTop ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
        GPU2D::Unit& bot = aOnTop ? nds->GPU.GPU2D_B : nds->GPU.GPU2D_A;
        if (up)
        {
            top.HideLayers |= MenuBandLayers;
            bot.HideLayers &= ~MenuBandLayers;
            top.NoDim = mode == 1;
            bot.NoDim = false;
            menuBandSet = true;
        }
        else if (menuBandSet)
        {
            top.HideLayers &= ~MenuBandLayers;
            bot.HideLayers &= ~MenuBandLayers;
            top.NoDim = bot.NoDim = false;
            menuBandSet = false;
        }
    }
    {
        // the animated selection (real time, ~30 fps redraws while one was drawn in the last 0.25 s)
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (MenuStyle::Selection().animated && now - MenuStyle::Selection().drawnAt.load() < 250 && now - selBumpAt >= 33)
        { selBumpAt = now; stateVersion++; }
    }
    if (inst)   // the battle screen's >> : lit while the emulator runs fast (ours, the room's, a test's turbo)
    {
        const bool on = inst->ironFastForward.load();
        const int sp = inst->fastForwardFPS >= 999 ? 0 : int(inst->fastForwardFPS / 60.0 + 0.5);
        if (on != ffOn || sp != ffSpeed) { ffOn = on; ffSpeed = sp; stateVersion++; }
    }
    // co-op: join / leave from the menu; send our position while on a map; the status line
    // make coop-play starts both players already in co-op
    // make coop-play: the first window creates a room, the second joins it once it has a code
    if (!coopAutoJoined && qEnvironmentVariableIsSet("IRON_COOP_JOIN"))
    {
        bool second = inst && inst->getInstanceID() > 0;
        std::string room = second ? CoopSession::lastCreatedRoom() : std::string();
        if (!second || !room.empty())
        {
            coopAutoJoined = true;
            std::string address, name;
            coopConfig(address, name);
            coop.join(address, name, room);
        }
    }
    if (coopToggleReq) { coopToggleReq = false; coopToggle(); }
    // games nearby: looked for only while the page shows them (or waits for an address's answer)
    {
        const bool wantFind = (coopOpen && (coopView == 2 || coopView == 3 || (coopView == 1 && !coopManualAddr.empty())))
                              || MenuGadgets::WantsFinder();   // (the C-Gear's page counts the games nearby)
        if (wantFind != coop.finding()) { if (wantFind) coop.findStart(); else coop.findStop(); }
    }
    coop.frame(nds, s.field ? routeDex.playerState(nds) : 0);
    // the gadget screens' co-op facts (the C-Gear's status, the Pal Pad's partners: MenuGadgets.h)
    if (!dataDir.empty()) MenuGadgets::CoopFeed(coop, dataDir + "/coop_partners" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
    {
        CoopSession::BattleAsk a;
        if (coop.takeBattleAsk(a))   // a newer question replaces the one on screen
        {
            coopAsk = a; coopAskOpen = true; coopAskFrames = 0; coopPickMode = Moves; coopPickSlot = -1;
            stateVersion++;
        }
        if (coopAskOpen && (++coopAskFrames > 55 * 60 || coop.status().phase != CoopSession::Connected)) { coopAskOpen = false; stateVersion++; }
    }
    {
        CoopSession::Status cs = coop.status();
        if (!cs.peers.empty()) sharedPartner = QString::fromStdString(cs.peers[0].name);
        // a room's fast forward is its host's (CoopSession::fastForward): a guest's >> is greyed
        const bool lockFF = cs.phase == CoopSession::Connected && !cs.host && !cs.room.empty();
        if (lockFF != ffLocked) { ffLocked = lockFF; stateVersion++; }
        // the partner's VS challenge: a card on the field until it's answered (or a minute passes)
        {
            CoopSession::VsAsk vs = coop.incomingVs();
            bool show = vs.pending && s.field;
            QString text = QString("%1 wants a VS battle%2!").arg(QString::fromStdString(vs.name)).arg(vs.level50 ? " (Lv. 50)" : "");
            if (show != vsPromptShown || text != vsPromptText) { vsPromptShown = show; vsPromptText = text; stateVersion++; }
        }
        QString line;
        if (cs.phase == CoopSession::Connected)
        {
            line = QString("Co-op \u00b7 room %1%2").arg(QString::fromStdString(cs.room)).arg(cs.host ? " (host)" : "");
            // the connection's round trip (a ping every 2 s), so a slow network shows
            if (cs.reconnecting) line += " \u00b7 connection lost, reconnecting\u2026";
            else if (cs.rttMs >= 0) line += QString(" \u00b7 ping %1 ms").arg(cs.rttMs);
            for (const std::string& a : cs.away) line += QString(" \u00b7 %1: reconnecting\u2026").arg(QString::fromStdString(a));
            if (cs.peers.empty() && cs.away.empty() && !cs.reconnecting) line += " \u00b7 waiting for a partner";
            for (const CoopSession::Peer& pr : cs.peers)
            {
                line += QString(" \u00b7 %1: ").arg(QString::fromStdString(pr.name));
                if (!pr.hasState) { line += "joining"; continue; }
                std::string place = routeDex.placeName(pr.zone);
                line += QString("%1 (%2, %3)").arg(place.empty() ? QString("zone %1").arg(pr.zone) : QString::fromStdString(place)).arg(pr.x).arg(pr.z);
            }
        }
        else if (cs.phase != CoopSession::Off) line = QString::fromStdString(cs.message);
        if (line != coopLine) { coopLine = line; stateVersion++; }
        QStringList toasts;
        for (const CoopSession::Toast& t : cs.toasts) toasts << QString::fromStdString(t.text);
        if (toasts != coopToasts) { coopToasts = toasts; stateVersion++; }
        // a battle together starting: the loading card from the battle's code being loaded until its
        // first menu (once per battle)
        {
            bool loaded = s.battleLoaded || s.inBattle;
            if (!loaded) { loadingDone = false; }
            bool show = loaded && cs.battleTogether && !loadingDone && s.mode == Hidden;
            if (loaded && s.mode != Hidden) loadingDone = true;
            if (show && !loadingShown) { loadingStart = nds->NumFrames; loadingPartner = cs.peers.empty() ? QString("your partner") : QString::fromStdString(cs.peers[0].name); }
            if (show != loadingShown) { loadingShown = show; stateVersion++; }
            if (show)
            {
                // the intro takes ~1300 frames (2026-11-22): the bar heads there, slowing down, and
                // never passes 95% before the menu; a light sweeps along it so it never stands still
                int step = int((nds->NumFrames - loadingStart) / 2 % 100000);
                if (step != loadingStep) { loadingStep = step; stateVersion++; }
            }
        }
        // "Waiting for Rosa..." in a battle together, the dots counting up a few times a second
        QString waiting = s.inBattle ? QString::fromStdString(cs.waitingFor) : QString();
        int dots = waiting.isEmpty() ? 0 : int(QDateTime::currentMSecsSinceEpoch() / 400 % 4);
        if (waiting != coopWaiting || dots != coopWaitDots) { coopWaiting = waiting; coopWaitDots = dots; stateVersion++; }
        // the partner's name tag: placed from both characters' world positions every frame, so it
        // moves with the sprite; only while the game shows the partner and it's near enough to be
        // on screen (redrawn whenever it moves by 1/32 of a tile)
        bool tag = cs.tagValid && s.field && !textUI.isVisible() && std::fabs(cs.tagDx) <= 9 && cs.tagDz >= -6 && cs.tagDz <= 6;
        QString tname = QString::fromStdString(cs.tagName);
        auto q = [](double v) { return std::lround(v * 32); };
        if (tag != coopTag || tname != coopTagName || (tag && (q(cs.tagDx) != q(coopTagDx) || q(cs.tagDz) != q(coopTagDz))))
        { coopTag = tag; coopTagDx = cs.tagDx; coopTagDz = cs.tagDz; coopTagName = tname; stateVersion++; }
    }
    {
        // Bianca's starter scene: the game plays her animation (holding out the box, opening it)
        // on the bottom screen, so the window shows the bottom screen until the choice starts
        // (then the starter overlay fades in on the top screen)
        // It's shown in the window's shape like the top screen, so it fills the window.
        bool opening = !s.inBattle && textUI.starterOpening();
        bool wide = opening;
        if (opening && (!pselBottom || wide != pselWide))
        {
            overlayRequest = wide ? +2 : +1;
            pselBottom = true; pselWide = wide; stateVersion++;
        }
        else if (!opening && pselBottom) { overlayRequest = -1; pselBottom = pselWide = false; stateVersion++; }
        // the title screen: its bottom screen, in the window's shape like Bianca's scene
        bool title = !s.inBattle && !s.battleLoaded && !opening && titleScreen(nds);
        if (title && !titleBottom) { overlayRequest = +2; titleBottom = true; stateVersion++; }
        else if (!title && titleBottom) { overlayRequest = -1; titleBottom = false; stateVersion++; }
        if (titleBottom) stateVersion++;   // "PRESS START" pulses
    }
    {
        // the name screen: typed keys become taps on the game's keyboard
        int tx = 0, ty = 0, tr = textUI.touchRequest(tx, ty);
        if (tr == 1) inst->touchScreen(tx, ty);
        else if (tr == 0) inst->releaseScreen();
        // the C-Gear's page: taps on the game's own C-Gear (its power button)
        else if (const int mt = menus.takeTap(tx, ty); mt == 1) inst->touchScreen(tx, ty);
        else if (mt == 0) inst->releaseScreen();
    }
    if (!found) script.clear();
    // The Bag / Pokemon screen the panel opened. The game stays on the main menu for a few
    // frames after the tap, so wait until it has entered the new screen (remember its handler),
    // then switch back as soon as it leaves it (a Pokemon or item chosen, or Back). Give up if
    // the screen never opens.
    bool leave = false;
    if (overlayShownByPanel && script.empty())
    {
        if (!found) leave = true;
        else if (!overlayScreen)
        {
            if (s.screen && s.screen != HandlerMain && s.screen != HandlerMoves) overlayScreen = s.screen;
            else if (++overlayWait > 600) leave = true;
        }
        else if (s.screen != overlayScreen) leave = true;
    }
    // switch only once the touch screen is really up: the game has entered the new screen and
    // the bottom screen's sprites (icons, HP bars, buttons) have appeared over the wallpaper
    if (overlayShownByPanel && !overlayVisible && !leave)
    {
        pressWatch.sample(nds);   // first sample = the battle menu, before the game reacts
        if (script.empty() && overlayScreen && ((pressWatch.up()) || ++overlayShowWait > 150))
        {
            overlayVisible = true;
            overlayRequest = +1;
        }
    }
    if (leave)
    {
        if (overlayVisible) overlayRequest = -1;
        overlayScreen = 0;
        overlayShownByPanel = false;
        overlayVisible = false;
        overlayShowWait = 0;
    }
    faintSwitch(nds, found, s);
    // a request made while the last tap is still being made (runScript: until the screen changes) waits for it
    // (handle() takes one action at a time and used to drop it: a quick second press did nothing)
    if (!script.empty() && !state.coopPick) { if (++requestHeld > 150) { requests.clear(); requestHeld = 0; } }
    else
    {
        requestHeld = 0;
        while (!requests.empty()) { int r = requests.front(); requests.pop_front(); if (state.coopPick) coopHandle(r); else handle(r); }
    }
    writeDirectAnswer(inst, nds);
    runScript(inst, nds);
    if (!s.inBattle) { sidePanel = 0; drive.clear(); driveHidden = false; sideUseItem = 0; playerSex = -1; }
    else if (script.empty()) runDrive(inst, nds, s);
}

// Which of the 4 field positions the chosen move can target (the game's own target screen
// only offers these). Target kinds are the move data's, from battle_data.tsv.
void BattlePanel::allowTargets(State& s) const
{
    std::string kind;
    auto it = moveInfo.find(chosenMove);
    if (chosenMove && it != moveInfo.end()) kind = it->second.target;
    if (s.triple) { allowTargetsTriple(s, kind); return; }
    int self = 2 + (s.chooser & 1), partner = 2 + ((s.chooser & 1) ^ 1);
    // a tag / link battle: our own Pokemon's slot is tagSelf (readTargets: 2, or 3 on the partner's
    // game, as the game's buttons are laid out), the partner's the other
    if (tagLayout) { self = tagSelf; partner = 5 - tagSelf; }
    for (int i = 0; i < 4; i++)
    {
        bool ok = s.targets[i].valid;
        if (kind == "self") ok = ok && i == self;   // Growth, Swords Dance, Protect...
        else if (kind == "user_side" || kind == "user_party") ok = ok && (i == self || i == partner);   // Tailwind, Aromatherapy
        else if (kind == "ally") ok = ok && i == partner;
        else if (kind == "self_or_ally") ok = ok && (i == self || i == partner);
        // a random foe (Outrage, Thrash, Petal Dance): the game's target screen lights only the
        // user's own button, and a tap on it confirms the move (a foe's button is dead there: the
        // report "Outrage can only target the user", seen in a test window 2026-12-01, Engine 11)
        else if (kind == "random_foe") ok = ok && i == self;
        else if (kind == "adjacent_foe") ok = ok && i < 2;
        else ok = ok && i != self;   // any other Pokemon
        s.allowed[i] = ok;
    }
}

// Triple battles: which of our three is choosing (0 left, 1 right, 2 centre: ourActive). The
// game's chooser byte counts the Pokemon choosing this turn in field order (left, centre, right;
// seen 0, 1, 2 in the forest triple), so fainted ones are skipped. The battle view's field after
// the message holder points at the Pokemon whose "What will X do?" is up: exact, but only once
// the menu is ready (at a new turn's main menu sub-states 1-3 it still points at last turn's
// last Pokemon, seen 2026-11-28), so it's used then.
int BattlePanel::tripleChooser(NDS* nds, int byte, bool settled, const std::function<bool(u32)>& alive)
{
    if (messageHolder && settled)
    {
        u32 cur = Rd32(nds, messageHolder + MessageFromRecordPtr);
        for (int k = 0; k < 3; k++) if (cur && cur == ourActive[k]) return k;
    }
    static const int byOrder[3] = {0, 2, 1};   // field order -> chooser position
    int n = 0;
    for (int f = 0; f < 3; f++)
    {
        int k = byOrder[f];
        if (!alive(ourActive[k])) continue;
        if (n++ == byte) return k;
    }
    return 0;
}

// Triple battles: who can reach whom. Columns as the player sees the field (0 left, 1 centre,
// 2 right) on both sides; a Pokemon reaches the foes in its own column and the next ones (the
// centre reaches all three) and the allies next to it (left and right aren't next to each
// other). Spread moves hit exactly those (their target screen lights them all: any of them
// picks the move); moves with no choice (the user's side, the field, a random foe) leave every
// Pokemon that is there selectable, as in a double.
int BattlePanel::panelColumn(int i)
{
    static const int col[6] = {0, 2, 0, 2, 1, 1};
    return col[i];
}

void BattlePanel::allowTargetsTriple(State& s, const std::string& kind) const
{
    static const int allySlot[3] = {2, 3, AllyCentre};   // chooser position -> panel slot
    const int self = allySlot[s.chooser >= 0 && s.chooser < 3 ? s.chooser : 0];
    const int c = panelColumn(self);
    for (int i = 0; i < Targets6; i++)
    {
        const bool foe = i == 0 || i == 1 || i == FoeCentre;
        const int d = std::abs(panelColumn(i) - c);
        const bool foeNear = foe && d <= 1, allyNear = !foe && d == 1;
        bool ok = s.targets[i].valid;
        if (kind == "self") ok = ok && i == self;
        else if (kind == "user_side" || kind == "user_party") ok = ok && !foe;
        else if (kind == "ally") ok = ok && allyNear;
        else if (kind == "self_or_ally") ok = ok && (i == self || allyNear);
        else if (kind == "adjacent_foe" || kind == "all_adjacent_foes") ok = ok && foeNear;
        else if (kind == "random_foe" || kind == "foe_side") ok = ok && foe;
        else if (kind == "adjacent" || kind == "all_adjacent") ok = ok && (foeNear || allyNear);
        else ok = ok && i != self;   // the field, everyone, counter, or a move picked on the touch screen
        s.allowed[i] = ok;
    }
}

bool BattlePanel::cursorUsable(int i) const
{
    const State& s = state;
    if (i == CursorBack) return s.mode == Moves || s.mode == Targets || (s.mode == Actions && s.canBack);
    if (i == CursorShift) return s.mode == Moves && s.canShift;
    if (i == CursorMega) return s.mode == Moves && s.canMega;
    if (i < 0 || i >= (s.mode == Targets && s.triple ? Targets6 : 4)) return false;
    switch (s.mode)
    {
    case Actions: return !actionOff(i);   // (a VS battle: no Bag; direct controls: the game's verdict)
    case Moves:   return s.moves[i].id != 0 && !s.moves[i].locked;
    case Targets: return s.allowed[i];
    default:      return false;
    }
}

// --- Battles together: picking our Pokemon's move in the partner's battle -------------------
//
// The host's game sends a question (CoopSession::BattleAsk): our Pokemon, its moves, everyone on
// the field. We aren't in that battle, so the panel's battle state is made up from it: the
// panel's places are foe left (the foes' 2nd), foe right (their 1st), ally left (the host's
// side's 1st), ally right (its 2nd), as in a battle of our own; the host's side is "ours".
void BattlePanel::coopPickState(State& s)
{
    if (!coopAskOpen || s.inBattle || s.battleLoaded || training.active() || routeDex.active()) return;
    const CoopSession::BattleAsk& a = coopAsk;
    s.inBattle = true;
    s.coopPick = true;
    s.field = false;
    s.mode = coopPickMode;
    for (int i = 0; i < Targets6; i++) { s.targets[i] = Mon(); coopPanelPos[i] = i; }
    int ours = 0, foes = 0;
    for (int i = 0; i < a.fieldCount; i++)
    {
        const CoopSession::BattleMon& m = a.field[i];
        int idx;
        if (!m.foe) { if (ours >= 2) continue; idx = 2 + ours++; }
        else { if (foes >= 2) continue; idx = 1 - foes++; }
        Mon& t = s.targets[idx];
        t.valid = true; t.species = m.species; t.hp = m.hp; t.maxHP = m.maxHp; t.level = m.level; t.status = m.status;
        coopPanelPos[idx] = m.pos;
    }
    s.chooser = s.targets[3].valid && coopPanelPos[3] == a.user.pos ? 1 : 0;
    s.species = a.user.species; s.hp = a.user.hp; s.maxHP = a.user.maxHp;
    for (int i = 0; i < 4; i++)
    {
        const CoopSession::BattleMove& m = a.moves[i];
        s.moves[i] = Move();
        if (i < a.moveCount && m.id) s.moves[i] = {m.id, m.pp, m.maxPp, !m.usable};
    }
    if (s.mode == Targets) allowTargets(s);
    s.cursor = (s.mode == cursorMode) ? cursor : -1;
}

void BattlePanel::coopSend(int slot, int target)
{
    coop.sendBattleChoice(coopAsk.ask, slot, target);
    coopAskOpen = false;
    stateVersion++;
}

void BattlePanel::coopHandle(int r)
{
    if (r >= ReqBack) { if (coopPickMode == Targets) { coopPickMode = Moves; stateVersion++; } return; }
    if (r >= ReqAction) return;
    if (r >= ReqTarget)
    {
        int t = r - ReqTarget;
        if (coopPickMode != Targets || t < 0 || t > 3 || !state.allowed[t] || coopPickSlot < 0) return;
        lastTarget[state.chooser & 3] = t;
        coopSend(coopPickSlot, coopPanelPos[t]);
        return;
    }
    int i = r - ReqMove;
    if (coopPickMode != Moves || i < 0 || i > 3 || !state.moves[i].id || state.moves[i].locked) return;
    lastMove[state.chooser & 3] = i;
    chosenMove = state.moves[i].id;
    coopPickSlot = i;
    // the targets this move can go to; ask only when there's a real choice
    State t = state;
    allowTargets(t);
    auto info = moveInfo.find(chosenMove);
    std::string kind = info != moveInfo.end() ? info->second.target : "adjacent";
    bool choose = kind == "adjacent" || kind == "adjacent_foe" || kind == "ally" || kind == "self_or_ally";
    int n = 0, only = -1;
    for (int k = 0; k < 4; k++) if (t.allowed[k]) { n++; only = k; }
    if (choose && n > 1) { coopPickMode = Targets; stateVersion++; return; }
    // no choice to make: the only target, the user for moves on its own side, else a foe
    int user = 2 + (state.chooser & 1);
    bool ownSide = kind == "self" || kind == "user_side" || kind == "user_party" || kind == "counter";
    int target = choose && only >= 0 ? only : ownSide ? user : (state.targets[1].valid ? 1 : state.targets[0].valid ? 0 : user);
    coopSend(i, coopPanelPos[target]);
}

// D-pad: every screen is a 2x2 grid (0 1 / 2 3); Back sits above it on the right (Up from the
// top row), Down from Back goes back into the grid.
void BattlePanel::moveCursor(int dx, int dy)
{
    auto pick = [&](std::initializer_list<int> order) {
        for (int i : order) if (cursorUsable(i)) { cursor = i; return true; }
        return false;
    };
    int c = cursor;
    padUsed = true;   // (the move list then describes the highlighted move)
    if (!battleUpright && state.mode == Actions)
    {
        // sideways: Fight (0) the big circle in the corner, Run (3) above it, Pokemon (2) and
        // Bag (1) the bars left of it, Pokemon on top
        static const int nav[4][4] = {   // left, right, up, down
            {2, -1, 3, -1},   // Fight
            {-1, 0, 2, -1},   // Bag
            {-1, 0, 3, 1},    // Pokemon
            {2, -1, -1, 0}};  // Run
        // (Back sits in Run's place on a later Pokemon's menu: the game's Run is Back there)
        const int from = c == CursorBack ? 3 : c >= 0 && c < 4 ? c : 0, dir = dx < 0 ? 0 : dx > 0 ? 1 : dy < 0 ? 2 : 3;
        const int to = nav[from][dir];
        if (c != CursorBack && (c < 0 || c > 3)) pick({0});
        else if (to == 3 && state.canBack) cursor = CursorBack;
        else if (to >= 0 && cursorUsable(to)) cursor = to;
        else if (to == 1 && dir == 3) {}   // (Bag off in a VS battle)
        return;
    }
    if (!battleUpright && state.mode == Moves)
    {
        // sideways: the four pills in a column (top to bottom), the big circle (Mega) right of
        // them, Back (and a triple's Shift left of it) above the circle
        if (c >= 0 && c < 4)
        {
            if (dy)
            {
                for (int i = c + dy; i >= 0 && i < 4; i += dy) if (cursorUsable(i)) { cursor = i; return; }
                if (dy < 0) pick({CursorShift, CursorBack});
            }
            else if (dx > 0) pick({CursorMega, CursorBack});
            return;
        }
        if (c == CursorMega) { if (dx < 0) pick({lastMoveRow, 0, 1, 2, 3}); else if (dy < 0) pick({CursorBack}); return; }
        if (c == CursorBack) { if (dy > 0) pick({CursorMega, 0, 1, 2, 3}); else if (dx < 0) pick({CursorShift, 0, 1, 2, 3}); return; }
        if (c == CursorShift) { if (dx > 0) pick({CursorBack}); else if (dy > 0 || dx < 0) pick({0, 1, 2, 3}); return; }
        pick({0, 1, 2, 3});
        return;
    }
    if (!battleUpright && state.mode == Targets && targetsByCircle && !state.triple)
    {
        // sideways, the targets next to the circle: the pills in a column (foes, the ally), Back above
        std::vector<int> rows;
        for (int i : {0, 1, 2, 3}) if (cursorUsable(i)) rows.push_back(i);
        auto at = std::find(rows.begin(), rows.end(), c);
        if (c == CursorBack) { if ((dy > 0 || dx < 0) && !rows.empty()) cursor = rows.front(); return; }
        if (at == rows.end()) { if (!rows.empty()) cursor = rows.front(); return; }
        if (dy > 0 && at + 1 != rows.end()) cursor = *(at + 1);
        else if (dy < 0) cursor = at == rows.begin() ? CursorBack : *(at - 1);
        else if (dx > 0) cursor = CursorBack;
        return;
    }
    // the description strip's buttons, right to left: Back, Shift (a triple's side Pokemon), Mega
    if (c == CursorBack && dx < 0) { pick({CursorShift, CursorMega}); return; }
    if (c == CursorShift)
    {
        if (dx > 0) cursor = CursorBack;
        else if (dx < 0) pick({CursorMega});
        else if (dy > 0) pick({0, 1, 2, 3});
        return;
    }
    if (c == CursorMega)
    {
        if (dx > 0) pick({CursorShift, CursorBack});
        else if (dy > 0) pick({0, 1, 2, 3});
        return;
    }
    if (state.mode == Targets && state.triple)   // a triple's target grid: 3x2 like the field
    {
        static const int grid[2][3] = {{0, FoeCentre, 1}, {2, AllyCentre, 3}};
        if (c == CursorBack) { if (dy > 0) pick({1, FoeCentre, 0, 3, AllyCentre, 2}); return; }
        int row = -1, col = -1;
        for (int y = 0; y < 2; y++) for (int x = 0; x < 3; x++) if (grid[y][x] == c) { row = y; col = x; }
        if (row < 0) { pick({FoeCentre, 1, 0, AllyCentre, 2, 3}); return; }
        if (dx)   // the next usable one that way, skipping greyed-out ones
            for (int x = col + dx; x >= 0 && x < 3; x += dx) if (cursorUsable(grid[row][x])) { cursor = grid[row][x]; return; }
        if (dy > 0 && row == 0) pick({grid[1][col], grid[1][1], grid[1][0], grid[1][2]});
        if (dy < 0)
        {
            if (row == 1) { if (!pick({grid[0][col], grid[0][1], grid[0][0], grid[0][2]})) pick({CursorBack}); }
            else pick({CursorBack});
        }
        return;
    }
    if (c == CursorBack) { if (dy > 0) pick({1, 0, 3, 2}); return; }
    if (c < 0 || c > 3) { pick({0, 1, 2, 3}); return; }
    if (dx) { int o = (c / 2) * 2 + (1 - c % 2); if (cursorUsable(o)) cursor = o; }
    if (dy > 0 && c < 2) pick({c + 2, 2 + (1 - c % 2)});
    if (dy < 0)
    {
        if (c >= 2) pick({c - 2, 1 - (c - 2) % 2});
        else pick({CursorBack});
    }
}

void BattlePanel::toggleTraining()
{
    std::lock_guard<std::mutex> lock(mutex);
    menuOpen = false;
    training.requestToggle();
}

void BattlePanel::forgetPlace(const std::string& name)
{
    std::lock_guard<std::mutex> lock(mutex);
    routeDex.forget(name);
}

void BattlePanel::toggleRouteDex()
{
    std::lock_guard<std::mutex> lock(mutex);
    menuOpen = false;
    if (menus.localShown()) { menus.closeLocal(); stateVersion++; return; }   // (P again closes our page)
    routeDex.requestToggle();
}

void BattlePanel::openTownMap(bool fly)
{
    std::lock_guard<std::mutex> lock(mutex);
    menuOpen = false;
    if (menus.localShown()) { menus.closeLocal(); stateVersion++; return; }
    townMapReq = fly ? 2 : 1;
}

void BattlePanel::toggleTestBattles()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (state.inBattle && testFighting) { endTestBattle(); return; }   // in a test battle: end it
    if (testOpen) testOpen = false;
    else
    {
        if (!state.field || training.active() || routeDex.active()) return;   // on the map only
        menuOpen = false;
        reopenTestList();
    }
    stateVersion++;
}

void BattlePanel::toggleMenu()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!state.field || training.active() || routeDex.active()) return;
    // on the map the feature menu is folded into the X menu (2026-12-02, docs/MENUS.md "The
    // fold"): M opens it (closes it when it's up); in battle the round button's menu as before
    if (!state.inBattle) { openXMenu(); return; }
    setMenuOpen(!menuOpen);
    stateVersion++;
}

// The X menu from outside the game's buttons (the phone's round button, M, control "menu"): the
// DS X button held a few frames by gamepad(), as if the player pressed it, so the game's own
// field menu opens and our screen attaches to it (MenuScreens). Up already: closed. Only on the
// map with nothing running (the game ignores X then anyway). Mutex held.
void BattlePanel::openXMenu()
{
    if (menus.shown()) { menus.act(QJsonObject{{"act", "close"}}); stateVersion++; return; }
    if (state.inBattle || !state.field || fieldEventNow) return;
    menuOpen = false;
    xPressFrames = 4;
    stateVersion++;
}

// --- video settings overlay --------------------------------------------------------------

// The Settings page (feature menu): three tabs.
//   Audio  Master / Music / Sound effects volume, 0-100% in steps of 10 (global config
//          Duotone.MasterVolume / MusicVolume / EffectsVolume; EmuInstance::ironVol*: the music is
//          ours, IronMusic, and the game's own output is its effects and cries, so each has a knob)
//   Video  renderer, internal resolution, polygon splitting, fast-forward speed, VSync (PC)
//   Game   Skip the title (Duotone.SkipTitle: off = the emulator holds L + R while the game starts,
//          which src/code/save/quick_continue.cpp reads as "show the title", and no quick start)
//          Targets next to the circle (Duotone.TargetsByCircle, default off: the battle's targets
//          are tapped on the glowing HP boxes; on = pills in the move list's rows)
//          HP box size (Duotone.HpBoxSize: 0 Auto (Large on a phone), 1 Small, 2 Normal, 3 Large,
//          4 Extra large; BattlePanel::hpScaleWanted)
//          Hold a sprite to see its artists (Duotone.SpriteCredits, default on: SpriteCredits.h)
//          Duotone popups (Duotone.FieldPopups, default on: FieldPopups.h; off = the game's white menus)
//          Battles on the engine (Duotone.EngineBattles: IronEngine::UseSetting, mode 2 / 0;
//          IRON_ENGINE_BATTLES=0 / 1 in the environment wins). Engine 12 (2026-12-01): shown
//          only to developers (IRON_DEV=1 / IRON_DEV_BUILD, IronEngine::DevSwitches); players
//          always battle on the engine and never see it
//   More   (2026-12-02, the fold: what the round button's map menu had besides the X menu's
//          Duotone row) Debug report, Save battle log, Credits (a page: the sprites' artists and
//          tools/release/credits.json; SpriteCredits::PaintPage); in a developer's build (not IRON_RELEASE)
//          also Test battles, Dev room / Leave dev room, Capture frames (MoreRows)
// the Controls tab's first on-screen stick row (after the analog stick's 5 and Android's 2 controller rows)
#ifdef __ANDROID__
static constexpr int ControlsTouchRow = 7;
#else
static constexpr int ControlsTouchRow = 5;
#endif
int BattlePanel::settingRowCount() const
{
    if (settingsTab == 0) return 3;
    if (settingsTab == 4) return MoreRows;
    // Controls: the analog stick (IronStick.h), on Android + the controller's buttons, on a phone
    // (or IRON_PHONE_LAYOUT) + the on-screen stick's two rows (TouchControls)
    if (settingsTab == 3) return ControlsTouchRow + (PhoneLayout() ? 2 : 0);
    if (settingsTab == 2) return IronEngine::DevSwitches() ? 7 : 6;   // (Engine 12: the engine row is a developer's)
    return FxRow + 4;   // renderer, resolution, polygon splitting, fast-forward speed, VSync (PC), battle effects, the selection's two, place banners
}

void BattlePanel::changeSetting(int row, int dir)
{
    if (!inst) return;
    auto& cfg = inst->getGlobalConfig();
    if (settingsTab == 0)   // volumes
    {
        static const char* keys[3] = {"Duotone.MasterVolume", "Duotone.MusicVolume", "Duotone.EffectsVolume"};
        int v = std::clamp(cfg.GetInt(keys[row]) + dir * 10, 0, 100);
        cfg.SetInt(keys[row], v);
        inst->applyIronVolumes();
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (settingsTab == 4)   // More: actions (the page closes for the ones that need the map / the screen)
    {
        switch (row)
        {
        case 0: saveReport("the player picked Debug report (Settings)"); break;
        case 1: saveBattleLog(); break;
        case 2:   // Credits & licences: our menu screen 51 (MenuCredits.cpp) on the map, else the old page (SpriteCredits.h)
            if (state.field && !state.inBattle && menus.isEnabled() && menus.openLocal(51)) settingsOpen = false;
            else { creditsOpen = true; creditsScroll = 0; }
            break;
#ifndef IRON_RELEASE
        case 3: if (!state.field || state.inBattle) return; settingsOpen = false; reopenTestList(); break;
        case 4: if (!state.field || state.inBattle) return; settingsOpen = false; devRoom(!isDevRoomZone(routeDex.zone())); break;
        case 5: settingsOpen = false; captureFrames(); break;
#endif
        default: return;
        }
        stateVersion++;
        return;
    }
    if (settingsTab == 3)   // Controls (IronStick.h, docs/CONTROLLER.md)
    {
        IronStick::Settings st = IronStick::Current();
        switch (row)
        {
        case 0: st.stick = !st.stick; break;
        case 1: st.side ^= 1; break;
        case 2: st.deadzone = std::clamp(std::round(st.deadzone * 100 + dir * 5) / 100.f, 0.05f, 0.5f); break;
        case 3: st.strength = !st.strength; break;
        case 4: st.exactFF = !st.exactFF; break;
#ifdef __ANDROID__
        case 5: st.padByLabel = !st.padByLabel; break;
        case 6: st.padHidesTouch = !st.padHidesTouch; break;
#endif
        case ControlsTouchRow: st.touchStick = (st.touchStick + (dir < 0 ? 2 : 1)) % 3; break;   // D-pad / stick / stick that stays put
        case ControlsTouchRow + 1: st.touchLook ^= 1; break;
        default: return;
        }
        IronStick::Save(cfg, st);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (settingsTab == 2 && row == 2)   // direct battle controls (docs/BATTLE_PANEL_DIRECT.md)
    {
        directOn = !cfg.GetBool("Duotone.DirectBattle");
        cfg.SetBool("Duotone.DirectBattle", directOn);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (settingsTab == 2 && row == 3)   // the HP boxes' size: Auto, Small, Normal, Large, Extra large
    {
        hpBoxSize = (std::clamp(cfg.GetInt("Duotone.HpBoxSize"), 0, 4) + (dir < 0 ? 4 : 1)) % 5;
        cfg.SetInt("Duotone.HpBoxSize", hpBoxSize);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (settingsTab == 2 && row == 4)   // hold a sprite to see its artists (SpriteCredits.h)
    {
        const bool on = !cfg.GetBool("Duotone.SpriteCredits");
        cfg.SetBool("Duotone.SpriteCredits", on);
        SpriteCredits::HoldEnabled() = on;
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (settingsTab == 2 && row == 5)   // the field popups: Yes / No, lists, the item card, the heal note (FieldPopups.h)
    {
        const bool on = !cfg.GetBool("Duotone.FieldPopups");
        cfg.SetBool("Duotone.FieldPopups", on);
        textUI.popups().setOn(on);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (settingsTab == 2 && row == 6)   // battles on the engine (developers only: IronEngine::DevSwitches)
    {
        if (!IronEngine::Available()) return;   // (a build without the engine library)
        const bool on = !cfg.GetBool("Duotone.EngineBattles");
        cfg.SetBool("Duotone.EngineBattles", on);
        IronEngine::UseSetting(on);   // from the next battle on
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (settingsTab == 2 && row == 1)   // battles: targets next to the circle (else on the HP boxes)
    {
        targetsByCircle = !cfg.GetBool("Duotone.TargetsByCircle");
        cfg.SetBool("Duotone.TargetsByCircle", targetsByCircle);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (settingsTab == 2)   // Skip the title
    {
        cfg.SetBool("Duotone.SkipTitle", !cfg.GetBool("Duotone.SkipTitle"));
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (row == FxRow + 3)   // Duotone place banners (PlaceBanner.h); off = the game's own band
    {
        const bool on = !cfg.GetBool("Duotone.PlaceBanners");
        cfg.SetBool("Duotone.PlaceBanners", on);
        placeBanner.setEnabled(on);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (row == FxRow + 1 || row == FxRow + 2)   // the selection: animated / Classic colours (MenuStyle::Selection)
    {
        const char* key = row == FxRow + 1 ? "Duotone.AnimatedSelection" : "Duotone.SelectionClassic";
        const bool on = !cfg.GetBool(key);
        cfg.SetBool(key, on);
        (row == FxRow + 1 ? MenuStyle::Selection().animated : MenuStyle::Selection().classic) = on;
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (row == FxRow)   // Battle effects (IronFx.h: the Mega Evolution burst)
    {
        const bool on = !cfg.GetBool("Duotone.BattleEffects");
        cfg.SetBool("Duotone.BattleEffects", on);
        IronFx::SetBattleEffects(on);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    auto usesGL = [&]() { return cfg.GetBool("Screen.UseGL") || cfg.GetInt("3D.Renderer") != 0; };
    bool oldGL = usesGL();
    bool gl = cfg.GetInt("3D.Renderer") != 0;
    switch (row)
    {
    case 0: cfg.SetInt("3D.Renderer", gl ? 0 : 1); break;   // Software <-> OpenGL (Classic)
    case 1: if (gl) cfg.SetInt("3D.GL.ScaleFactor", std::clamp(cfg.GetInt("3D.GL.ScaleFactor") + dir, 1, 8)); break;
    case 2: if (gl) cfg.SetBool("3D.GL.BetterPolygons", !cfg.GetBool("3D.GL.BetterPolygons")); break;
    case 3:   // fast-forward speed: 2x, 3x, 4x, as fast as possible
    {
        static const double speeds[4] = {120, 180, 240, 1000};
        double cur = cfg.GetDouble("FastForwardFPS");
        int i = 3;
        for (int k = 0; k < 4; k++) if (cur <= speeds[k] + 1) { i = k; break; }
        i = std::clamp(i + dir, 0, 3);
        cfg.SetDouble("FastForwardFPS", speeds[i]);
        inst->fastForwardFPS = speeds[i];   // read by the emulator thread every frame
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    case 4: cfg.SetBool("Screen.VSync", !cfg.GetBool("Screen.VSync")); break;
    default: return;
    }
    bool glchange = oldGL != usesGL();
    // melonDS's own path for the video dialog, on the GUI thread; then save the config
    QMetaObject::invokeMethod(inst->getMainWindow(), "onUpdateVideoSettings", Qt::QueuedConnection,
                              Q_ARG(bool, glchange));
    QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
    stateVersion++;
}

const char* const BattlePanel::TestProblemNames[TestProblems] =
    {"Jitter", "Gaps", "Stray px", "Boxes", "Morph", "Colours", "Cut off", "Other"};
const char* const BattlePanel::TestProblemWords[TestProblems] =
    {"jitter", "gaps", "stray-pixels", "black-boxes", "morphs", "colours", "cut-off", "other"};
// Each problem is kept per side: bits 0-7 the front, 8-15 the back ("back-<word>" in the file).
// Older files: their ticks were made on fronts (front words), and "back-wrong" (the old catch-all
// "Back" chip) is now the back's "other".

// On a phone (or with IRON_PHONE_LAYOUT on a PC) the full-window panels (Test battles, Video
// settings, Co-op; the route Pokedex does the same) sit in the middle: 70% of the width, with a
// margin above and below (user, 2026-11-25: "centred, not stretched out")
// Our own type symbols in our battle UI (the move pills, the held move's details, the target
// circle, the upright move line): PanelStyle::TypeSymbols() (shared with the summary since
// 2026-12-03; IRON_TYPE_SYMBOLS=0 shows the game's icons)

static bool PhoneLayout()
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

static QRect PhoneCard(const QRect& area)
{
    const bool upright = area.height() > area.width();   // portrait: most of the width, less height
    int w = int(area.width() * (upright ? 0.94 : 0.70)), h = int(area.height() * (upright ? 0.80 : 0.86));
    return QRect(area.center().x() - w / 2, area.center().y() - h / 2, w, h);
}

void BattlePanel::loadTestMons()
{
    // one line per Pokemon / form: "<species>[/<form>] [front-done] [back-done] [problem words...]";
    // older files have "battled" / "beaten" (taken as the Fight test, the front) and the oldest list
    // only the beaten species
    struct Saved { bool front = false, back = false; u32 probs = 0; };
    std::map<std::string, Saved> saved;
    if (FILE* f = fopen(testFile.c_str(), "r"))
    {
        char line[512];
        while (fgets(line, sizeof line, f))
        {
            std::istringstream in(line);
            std::string key;
            if (!(in >> key) || !std::isdigit((unsigned char)key[0])) continue;
            if (key.find('/') == std::string::npos) key += "/0";
            Saved sv;
            sv.front = true;   // (the oldest files: the species alone)
            std::string w;
            bool any = false;
            u32& probs = sv.probs;
            while (in >> w)
            {
                if (!any) { sv.front = false; any = true; }
                if (w == "battled" || w == "beaten" || w == "front-done") sv.front = true;
                if (w == "back-done") sv.back = true;
                for (int k = 0; k < TestProblems; k++)
                {
                    if (w == TestProblemWords[k]) probs |= 1u << k;
                    if (w == std::string("back-") + TestProblemWords[k]) probs |= 1u << (TestProblems + k);
                }
                if (w == "back-wrong") probs |= 1u << (TestProblems + 7);
            }
            saved[key] = sv;
        }
        fclose(f);
    }
    testMons.clear();
    testScroll = 0;
    testShownCursor = -1;
    testPress = TestPress();
    auto add = [&](TestMon m) {
        auto it = saved.find(std::to_string(m.species) + "/" + std::to_string(m.form));
        if (it != saved.end())
        {
            m.front = it->second.front;
            m.back = it->second.back;
            m.done = m.front && m.back;
            m.problems = it->second.probs;
        }
        auto st = testStills.find({m.species, m.form});
        m.still = st != testStills.end() ? st->second : 0;
        testMons.push_back(m);
    };
    // every Gen 6 Pokemon: all have sprites of ours since White 2 Upgrade went (C5), and the
    // phone has no src/narc to look in
    for (int sp = 650; sp <= 721; sp++)
    {
        TestMon m;
        m.species = sp;
        add(m);
    }
    for (const TestMon& f : testForms) add(f);
    sortTestMons();
}

// not battled yet first (in number order), battled ones at the bottom
void BattlePanel::sortTestMons()
{
    std::stable_sort(testMons.begin(), testMons.end(), [](const TestMon& a, const TestMon& b) {
        if (a.done != b.done) return !a.done;
        return std::make_pair(a.species, a.form) < std::make_pair(b.species, b.form);
    });
}

void BattlePanel::saveTestMons()
{
    if (FILE* f = fopen(testFile.c_str(), "w"))
    {
        for (const TestMon& m : testMons)
        {
            if (!m.front && !m.back && !m.problems) continue;
            fprintf(f, "%d/%d", m.species, m.form);
            if (m.front) fprintf(f, " front-done");
            if (m.back) fprintf(f, " back-done");
            if (!m.front && !m.back) fprintf(f, " not-battled");
            for (int k = 0; k < 2 * TestProblems; k++)
                if (m.problems & (1u << k)) fprintf(f, " %s%s", k < TestProblems ? "" : "back-", TestProblemWords[k % TestProblems]);
            fprintf(f, "\n");
        }
        fclose(f);
    }
}

void BattlePanel::startTestBattle(int i, bool mine)
{
    if (i < 0 || i >= int(testMons.size())) return;
    // the game's mailbox takes species | form << 11 (as the encounter tables pack them)
    u16 packed = u16(testMons[i].species | testMons[i].form << 11);
    testLastSpecies = testMons[i].species;   // for "Again"
    testLastForm = testMons[i].form;
    testLastMine = mine;
    testFightingMine = mine;
    if (mine) testMineReq = packed;   // sent from frame() once our real lead is copied
    else coop.requestTestWild(packed, 30);
    testTurbo = true;                 // straight into the battle's menu
    testTurboFrames = 0;
    testFighting = testMons[i].species;
    testFightingForm = testMons[i].form;
    testSeenBattle = testWon = false;
    testOpen = menuOpen = false;
}

// The list, in two views switched by the tabs at the top (or L / R):
//   Battle    a row per Pokemon / form: its Fight button (with the STILL tag, the tick and a red
//             count of the problems ticked), then As mine (it as our lead: its back sprite);
//   Problems  its name, then a chip per problem (tap to tick / untick).
// Problems can also be ticked during the battle, in the panel at the top left (paintTestQuick).
// The list scrolls by dragging (a flick keeps it rolling, slowing down: testFling) or the wheel;
// the D-pad's row is kept in view. On a phone (or with IRON_PHONE_LAYOUT on a PC) it fills the
// window less the camera cutout (the on-screen controls are hidden meanwhile: hidesControls),
// with bigger text and, in the Problems view, each row's chips on a second line.
void BattlePanel::paintTestBattles(QPainter& p, int winW, int winH)
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    const bool phone = true;
#else
    // (IRON_PHONE_LAYOUT set: the phone layout on a PC, for checking it with panel_shot)
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
#endif
    stepTestFling();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, winW, winH), QColor(12, 13, 19, 205));
    QRect area = TouchControls::FullArea(winW, winH).toRect();
    QRect card = phone ? PhoneCard(area) : QRect(winW * 0.04, winH * 0.06, winW * 0.92, winH * 0.88);
    PanelStyle::DuoCard(p, card, winH * 0.03);
    // (upright, a phone held in portrait: smaller, by the width, and a two-line header)
    const bool upright = phone && area.height() > area.width();
    int unit = phone ? std::max(12, upright ? area.width() / 21 : area.height() / 15) : winH / 24;
    QFont font = p.font();
    int n = int(testMons.size());
    int done = 0, stills = 0;
    for (const TestMon& m : testMons) { done += m.done; stills += m.still != 0; }
    const bool problemsView = testView == 1;

    // header: title, the two views' tabs, Close
    QRect head(card.x() + unit * 0.6, card.y() + unit * 0.35, card.width() - unit * 1.2, unit * 1.5);
    testClose = QRect(head.right() - unit * 4.6, head.y(), unit * 4.6, head.height());
    PanelStyle::GameButton(p, testClose, QColor(96, 104, 128), head.height() * 0.3);
    PanelStyle::SetGameFont(font, std::max(10, int(head.height() * 0.5)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, testClose, Qt::AlignCenter, "Close");
    if (testCursor == n)
    {
        QPainterPath hl;
        hl.addRoundedRect(testClose.adjusted(-4, -4, 4, 4), head.height() * 0.3 + 4, head.height() * 0.3 + 4);
        p.setPen(QPen(PanelStyle::Duo::Pink, 4));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hl);
    }
    int tabW = int(unit * (phone ? 5.2 : 5.6));
    for (int t = 0; t < 2; t++)
    {
        testTabs[t] = upright ? QRect(head.x() + t * (tabW + unit / 4), head.bottom() + unit / 3, tabW, head.height())
                              : QRect(testClose.x() - unit / 2 - (2 - t) * (tabW + unit / 4), head.y(), tabW, head.height());
        bool on = testView == t;
        PanelStyle::GameButton(p, testTabs[t], on ? QColor(72, 136, 232) : QColor(66, 72, 96), head.height() * 0.3);
        PanelStyle::OutlinedText(p, testTabs[t], Qt::AlignCenter, t == 0 ? "Battle" : "Problems",
                                 on ? Qt::white : QColor(180, 184, 200));
    }
    // Again: the last test once more (Fight or As mine, as it was), e.g. to tick a problem forgotten
    testAgain = QRect();
    int titleRight = upright ? testClose.x() - unit / 2 : testTabs[0].x() - unit / 2;
    int lastIndex = -1;
    for (int k = 0; k < n; k++)
        if (testMons[k].species == testLastSpecies && testMons[k].form == testLastForm) { lastIndex = k; break; }
    if (lastIndex >= 0)
    {
        const TestMon& lm = testMons[lastIndex];
        auto ln = speciesNames.find(lm.species);
        QString lname = !lm.label.empty() ? QString::fromStdString(lm.label)
                        : ln != speciesNames.end() ? QString::fromStdString(ln->second) : QString("#%1").arg(lm.species);
        QString label = QString("↻ Again: %1%2").arg(lname).arg(testLastMine ? " (mine)" : "");
        PanelStyle::SetGameFont(font, std::max(9, int(head.height() * 0.42)));
        p.setFont(font);
        int w = std::min(QFontMetrics(font).horizontalAdvance(label) + int(unit * 1.2),
                         upright ? head.right() - testTabs[1].right() - unit / 2 : int(card.width() * (phone ? 0.34 : 0.3)));
        testAgain = upright ? QRect(head.right() - w, testTabs[1].y(), w, head.height()) : QRect(titleRight - w, head.y(), w, head.height());
        PanelStyle::GameButton(p, testAgain, QColor(200, 120, 40), head.height() * 0.3);
        PanelStyle::OutlinedText(p, testAgain.adjusted(unit / 3, 0, -unit / 3, 0), Qt::AlignCenter,
                                 QFontMetrics(font).elidedText(label, Qt::ElideRight, w - unit));
        if (!upright) titleRight = testAgain.x() - unit / 2;
    }
    PanelStyle::SetGameFont(font, std::max(10, int(unit * (phone ? 0.8 : 1.0))));
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(head.x(), head.y(), titleRight - head.x(), head.height()),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             phone ? QString("TESTS  %1 / %2").arg(done).arg(n)
                                   : QString("TEST BATTLES  %1 / %2  ·  %3 still").arg(done).arg(n).arg(stills));

    // the list
    int footerH = phone ? 0 : int(unit * 1.4);
    // the slider on the right (a track you can grab anywhere), the rows left of it
    const int barW = int(unit * (phone ? 1.6 : 1.1));
    const int headBottom = upright ? testTabs[0].bottom() : head.bottom();
    testBody = QRect(card.x() + unit * 0.6, headBottom + unit * 0.5, card.width() - unit * 1.2 - barW - unit / 3, 0);
    testBody.setBottom(card.bottom() - unit * 0.4 - footerH);
    testBar = QRect(testBody.right() + unit / 3, testBody.y(), barW, testBody.height());
    const int gap = std::max(4, unit / 4);
    const int rh = phone ? int(unit * 1.5) : std::min(int(unit * 2.0), testBody.height() / 10 - unit / 4);   // a button
    const bool twoLines = phone && problemsView;              // the chips under the name
    const int chipH = phone ? int(unit * 1.15) : int(rh * 0.84);
    // Problems: a line of chips for the front and one for the back (under the name on a phone)
    const int rowH = !problemsView ? rh : twoLines ? rh + 2 * (gap + chipH) : 2 * chipH + gap;
    testPitch = rowH + (problemsView ? unit * 0.6 : unit / 4);
    testMaxScroll = std::max<qreal>(0, n * testPitch - (testBody.height() + (testPitch - rowH)));
    if (testCursor != testShownCursor && testCursor < n && !testPress.on)   // the D-pad: keep its row in view
    {
        qreal top = testCursor * testPitch;
        if (top < testScroll) testScroll = top;
        if (top + rowH > testScroll + testBody.height()) testScroll = top + rowH - testBody.height();
        testFlingV = 0;
    }
    testShownCursor = testCursor;
    testScroll = std::clamp<qreal>(testScroll, 0, testMaxScroll);

    p.save();
    p.setClipRect(testBody);
    testDrawn.clear();
    auto highlight = [&](const QRect& box, qreal radius) {
        QPainterPath hl;
        hl.addRoundedRect(box.adjusted(-3, -3, 3, 3), radius + 3, radius + 3);
        p.setPen(QPen(PanelStyle::Duo::Pink, 4));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hl);
    };
    auto pill = [&](int right, int cy, const QString& text, const QColor& fill, const QColor& edge) {
        QFont tf = font;
        PanelStyle::SetGameFont(tf, std::max(9, int(rh * (phone ? 0.36 : 0.32))));
        p.setFont(tf);
        QFontMetrics tm(tf);
        int w = tm.horizontalAdvance(text) + rh / 2, h = int(rh * 0.56);
        QRect r(right - w, cy - h / 2, w, h);
        QPainterPath pp;
        pp.addRoundedRect(r, h / 2.0, h / 2.0);
        p.fillPath(pp, fill);
        p.setPen(QPen(edge, 2));
        p.drawPath(pp);
        PanelStyle::OutlinedText(p, r, Qt::AlignCenter, text, Qt::white);
        p.setFont(font);
        return r.x();
    };
    int firstRow = std::max(0, int(testScroll / testPitch));
    for (int i = firstRow; i < n; i++)
    {
        int y = testBody.y() + int(std::round(i * testPitch - testScroll));
        if (y > testBody.bottom()) break;
        const TestMon& m = testMons[i];
        TestRowRects rr;
        rr.index = i;
        bool cur = i == testCursor;
        auto it = speciesNames.find(m.species);
        QString name = !m.label.empty() ? QString::fromStdString(m.label)
                       : it != speciesNames.end() ? QString::fromStdString(it->second) : QString("#%1").arg(m.species);
        int problems = __builtin_popcount(m.problems);
        if (!problemsView)
        {
            // one button (press: the test it still needs; hold: fight again; both done: choose)
            rr.mine = QRect();
            rr.name = QRect(testBody.x(), y, testBody.width(), rh);
            // green: both tests done; cyan: one of them; blue: neither
            const QColor half(36, 128, 140);
            PanelStyle::GameButton(p, rr.name, m.done ? QColor(52, 120, 84) : (m.front || m.back) ? half : QColor(72, 96, 152), rh * 0.3);
            PanelStyle::SetGameFont(font, std::max(10, int(rh * (phone ? 0.5 : 0.42))));
            p.setFont(font);
            QRect in = rr.name.adjusted(rh * 0.4, 0, -rh * 0.4, 0);
            PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, QString("#%1  %2").arg(m.species).arg(name));
            QFontMetrics fm(font);
            // the two tests, ticked when done (the next one in yellow)
            QString mineT = m.back ? QString("✓ As mine") : QString("As mine");
            QString fightT = m.front ? QString("✓ Fight") : QString("Fight");
            int mw = fm.horizontalAdvance(mineT), fw = fm.horizontalAdvance(fightT), sp = int(rh * 0.5);
            PanelStyle::OutlinedText(p, QRect(in.right() - mw, in.y(), mw, in.height()), Qt::AlignRight | Qt::AlignVCenter, mineT,
                                     m.back ? QColor(160, 240, 170) : m.front ? QColor(255, 224, 120) : QColor(200, 190, 230));
            PanelStyle::OutlinedText(p, QRect(in.right() - mw - sp - fw, in.y(), fw, in.height()), Qt::AlignRight | Qt::AlignVCenter, fightT,
                                     m.front ? QColor(160, 240, 170) : QColor(255, 224, 120));
            int tw = mw + sp + fw;
            int right = in.right() - tw - rh / 3;
            if (m.still)
                right = pill(right, rr.name.center().y(), m.still == 3 ? "STILL" : m.still == 1 ? "STILL FRONT" : "STILL BACK",
                             QColor(214, 132, 40), QColor(255, 214, 150)) - rh / 4;
            if (problems)
                pill(right, rr.name.center().y(), QString("%1 problem%2").arg(problems).arg(problems == 1 ? "" : "s"),
                     QColor(176, 52, 52), QColor(255, 170, 170));
            PanelStyle::SetGameFont(font, std::max(9, int(rh * (phone ? 0.46 : 0.4))));
            p.setFont(font);
            if (cur) highlight(rr.name, rh * 0.3);
        }
        else
        {
            // the name (Fight), then a chip per problem: red when ticked
            int nameW = twoLines ? testBody.width() : std::max(int(testBody.width() * 0.26), int(unit * 8));
            rr.name = QRect(testBody.x(), y, nameW, twoLines ? rh : rowH);
            PanelStyle::GameButton(p, rr.name, m.done ? QColor(52, 120, 84) : (m.front || m.back) ? QColor(36, 128, 140) : QColor(72, 96, 152), rh * 0.3);
            PanelStyle::SetGameFont(font, std::max(10, int(rh * (phone ? 0.5 : 0.42))));
            p.setFont(font);
            QRect in = rr.name.adjusted(rh * 0.4, 0, -rh * 0.4, 0);
            PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, QString("#%1  %2").arg(m.species).arg(name));
            if (m.still && twoLines)
                pill(in.right(), rr.name.center().y(), m.still == 3 ? "STILL" : m.still == 1 ? "STILL FRONT" : "STILL BACK",
                     QColor(214, 132, 40), QColor(255, 214, 150));
            if (cur && testCol == 0) highlight(rr.name, rh * 0.3);
            // "Front" / "Back" labels, then each side's chips
            int labelW = int(unit * (phone ? 2.6 : 2.4));
            int chipsX = (twoLines ? testBody.x() : rr.name.right() + gap * 2) + labelW;
            double chipW = double(testBody.right() - chipsX - gap * (TestProblems - 1)) / TestProblems;
            for (int side = 0; side < 2; side++)
            {
                int chipsY = twoLines ? y + rh + gap + side * (chipH + gap) : y + side * (chipH + gap);
                PanelStyle::SetGameFont(font, std::max(9, int(chipH * 0.46)));
                p.setFont(font);
                PanelStyle::OutlinedText(p, QRect(chipsX - labelW, chipsY, labelW - gap, chipH), Qt::AlignRight | Qt::AlignVCenter,
                                         side ? "Back" : "Front", side ? QColor(220, 190, 255) : QColor(190, 220, 255));
                PanelStyle::SetGameFont(font, phone ? std::max(9, std::min(16, int(chipW / 5.6)))
                                                    : std::max(8, int(std::min(chipH * 0.42, chipW / 5.2))));
                p.setFont(font);
                for (int k = 0; k < TestProblems; k++)
                {
                    int bit = side * TestProblems + k;
                    QRect ch(chipsX + int(k * (chipW + gap)), chipsY, int(chipW), chipH);
                    rr.chips[bit] = ch;
                    bool on = m.problems & (1u << bit);
                    PanelStyle::GameButton(p, ch, on ? QColor(176, 52, 52) : QColor(58, 62, 84), chipH * 0.25);
                    PanelStyle::OutlinedText(p, ch, Qt::AlignCenter, QString(on ? "\u2717 " : "") + TestProblemNames[k],
                                             on ? QColor(255, 255, 255) : QColor(170, 174, 192));
                    if (cur && testCol == bit + 1) highlight(ch, chipH * 0.25);
                }
            }
        }
        testDrawn.push_back(rr);
    }
    p.restore();
    // the slider: a track, and a thumb as long as the share of the list shown (at least 2 units)
    if (testMaxScroll > 0)
    {
        qreal total = n * testPitch;
        testThumbH = std::max<qreal>(unit * 2.2, testBar.height() * testBar.height() / total);
        qreal thumbY = testBar.y() + (testBar.height() - testThumbH) * testScroll / testMaxScroll;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 40));
        p.drawRoundedRect(testBar, testBar.width() / 2.0, testBar.width() / 2.0);
        QRectF thumb(testBar.x() + 2, thumbY, testBar.width() - 4, testThumbH);
        p.setBrush(testPress.bar ? QColor(255, 224, 64, 230) : QColor(230, 234, 246, 210));
        p.drawRoundedRect(thumb, thumb.width() / 2, thumb.width() / 2);
        p.setPen(QPen(QColor(60, 64, 84), 2));   // grip lines
        for (int k = -1; k <= 1; k++)
        {
            qreal gy = thumb.center().y() + k * unit * 0.22;
            p.drawLine(QPointF(thumb.x() + thumb.width() * 0.3, gy), QPointF(thumb.right() - thumb.width() * 0.3, gy));
        }
    }
    else testBar = QRect();
    if (!phone)
    {
        PanelStyle::SetGameFont(font, std::max(9, int(unit * 0.55)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.3, card.width(), unit), Qt::AlignCenter,
                                 n ? (problemsView ? "Up/Down or drag: Pokemon    Left/Right: Fight / problems    A or tap: fight or tick    L/R: Battle view    B: close"
                                                   : "Up/Down or drag: Pokemon    A or tap: the next test    Y or hold: fight again    L/R: Problems view    B: close")
                                   : "No converted Pokemon yet",
                                 QColor(220, 220, 230));
    }
    // "which test?" (both done): Fight / As mine over the list
    testChooseFight = testChooseMine = testChooseBox = QRect();
    if (testChoose >= 0 && testChoose < int(testMons.size()))
    {
        const int bw = int(unit * (phone ? 6.5 : 6.0)), bh = int(unit * (phone ? 2.4 : 2.0)), pad = int(unit * 0.8);
        testChooseBox = QRect(0, 0, bw * 2 + pad * 3, bh + pad * 3 + int(unit * 1.4));
        testChooseBox.moveCenter(testBody.center());
        p.setPen(QPen(QColor(255, 255, 255, 220), std::max(2, int(unit * 0.12))));
        p.setBrush(QColor(20, 26, 40, 240));
        p.drawRoundedRect(testChooseBox, unit * 0.6, unit * 0.6);
        PanelStyle::SetGameFont(font, std::max(10, int(unit * 0.7)));
        p.setFont(font);
        const TestMon& m = testMons[testChoose];
        auto it = speciesNames.find(m.species);
        QString name = !m.label.empty() ? QString::fromStdString(m.label) : it != speciesNames.end() ? QString::fromStdString(it->second) : QString("#%1").arg(m.species);
        PanelStyle::OutlinedText(p, QRect(testChooseBox.x(), testChooseBox.y() + pad / 2, testChooseBox.width(), int(unit * 1.4)),
                                 Qt::AlignCenter, "Test " + name + " again:");
        testChooseFight = QRect(testChooseBox.x() + pad, testChooseBox.bottom() - pad - bh, bw, bh);
        testChooseMine = QRect(testChooseFight.right() + pad, testChooseFight.y(), bw, bh);
        PanelStyle::GameButton(p, testChooseFight, QColor(72, 96, 152), bh * 0.3);
        PanelStyle::GameButton(p, testChooseMine, QColor(120, 84, 160), bh * 0.3);
        PanelStyle::OutlinedText(p, testChooseFight, Qt::AlignCenter, "Fight");
        PanelStyle::OutlinedText(p, testChooseMine, Qt::AlignCenter, "As mine");
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(PanelStyle::Duo::Pink, std::max(2, int(unit * 0.15))));
        p.drawRoundedRect(testChooseSel ? testChooseMine : testChooseFight, bh * 0.3, bh * 0.3);
    }
    p.restore();
}

// a row's button: the test it still needs (Fight, then As mine); a hold fights again; with both
// done the chooser asks which
void BattlePanel::testAct(int index, bool held)
{
    if (index < 0 || index >= int(testMons.size())) return;
    const TestMon& m = testMons[index];
    if (held) startTestBattle(index, false);
    else if (!m.front) startTestBattle(index, false);
    else if (!m.back) startTestBattle(index, true);
    else { testChoose = index; testChooseSel = 0; }
    stateVersion++;
}

// the list opened (again): read afresh (ticks, problems), but where it was left: scroll, view and
// cursor kept (the Pokemon just battled has moved to the bottom)
void BattlePanel::reopenTestList()
{
#ifdef IRON_RELEASE
    return;   // the player build has no test battles
#endif
    qreal scroll = testScroll;
    int cursor = testCursor;
    loadTestMons();
    testScroll = scroll;
    testCursor = std::clamp(cursor, 0, std::max(0, int(testMons.size()) - 1));
    testShownCursor = testCursor;   // (no jump: the scroll stays as it was)
    testOpen = true;
    stateVersion++;
}

// the slider: the thumb's centre goes to the finger (top of the track = the list's start, bottom
// = its end)
void BattlePanel::testScrollToBar(int y)
{
    qreal span = testBar.height() - testThumbH;
    if (span <= 0 || testMaxScroll <= 0) return;
    qreal f = std::clamp<qreal>((y - testBar.y() - testThumbH / 2) / span, 0, 1);
    testScroll = f * testMaxScroll;
    testFlingV = 0;
    stateVersion++;
}

// a flick keeps the list rolling: its speed falls off over about a second (friction), it stops
// at the ends, at a touch, or when slow
void BattlePanel::stepTestFling()
{
    if (testFlingV == 0) return;
    auto now = std::chrono::steady_clock::now();
    qreal dt = std::min<qreal>(0.05, std::chrono::duration<qreal>(now - testFlingAt).count());
    testFlingAt = now;
    testScroll += testFlingV * dt;
    testFlingV *= std::exp(-2.6 * dt);
    if (testScroll <= 0 || testScroll >= testMaxScroll || std::abs(testFlingV) < 30) testFlingV = 0;
    testScroll = std::clamp<qreal>(testScroll, 0, testMaxScroll);
}

// a tap on the list (lifted without dragging): the tabs, Close, Fight, As mine, a problem chip
void BattlePanel::testTap(int x, int y, bool held)
{
    if (testChoose >= 0)
    {
        const int i = testChoose;
        testChoose = -1;
        if (testChooseFight.contains(x, y)) startTestBattle(i, false);
        else if (testChooseMine.contains(x, y)) startTestBattle(i, true);
        stateVersion++;
        return;   // (a tap elsewhere just closes it)
    }
    if (testClose.contains(x, y)) { testOpen = false; stateVersion++; return; }
    if (testAgain.contains(x, y))
    {
        for (int k = 0; k < int(testMons.size()); k++)
            if (testMons[k].species == testLastSpecies && testMons[k].form == testLastForm)
            {
                startTestBattle(k, testLastMine);
                break;
            }
        stateVersion++;
        return;
    }
    for (int t = 0; t < 2; t++)
        if (testTabs[t].contains(x, y)) { testView = t; testCol = 0; stateVersion++; return; }
    if (!testBody.contains(x, y)) return;
    for (const TestRowRects& rr : testDrawn)
    {
        if (rr.index < 0 || rr.index >= int(testMons.size())) continue;
        if (rr.name.contains(x, y))
        {
            if (testView == 0) testAct(rr.index, held);
            else startTestBattle(rr.index);
            stateVersion++;
            return;
        }
        for (int k = 0; k < 2 * TestProblems; k++)
            if (rr.chips[k].contains(x, y))
            {
                testCursor = testShownCursor = rr.index;   // (no jump: it's on the screen)
                testCol = k + 1;
                testMons[rr.index].problems ^= 1u << k;
                saveTestMons();
                stateVersion++;
                return;
            }
    }
}

// In a test battle: a small panel at the top left with the tested Pokemon's problem chips (tap to
// tick / untick, saved at once) and End test, so problems are noted while watching the sprite.
void BattlePanel::paintTestQuick(QPainter& p, const QRectF& safe)
{
    for (QRect& r : testQuickChips) r = QRect();
    testQuickEnd = QRect();
    if (!state.inBattle || !testFighting || testEnding || state.subMenu) return;
    if (safe.height() > safe.width() && battleRegionTop > 0) { paintTestNotch(p, safe); return; }   // upright
    TestMon* m = nullptr;
    for (TestMon& t : testMons)
        if (t.species == testFighting && t.form == testFightingForm) { m = &t; break; }
    if (!m) return;
    // upright (portrait): a wide 4 x 2 grid under the DS's view (it would cover our own Pokemon
    // at the top left), in the extra world shown below it; else the top left, 2 x 4
    const bool upright = safe.height() > safe.width();
    const qreal u = std::max<qreal>(9, (upright ? safe.width() * 1.6 : safe.height()) / 34);   // a chip's text height
    const int cols = upright ? 4 : 2, rows = TestProblems / cols, gap = std::max(3, int(u / 3));
    const int cw = upright ? int((safe.width() - u * 2.2 - (cols - 1) * gap) / cols) : int(u * 5.4), ch = int(u * 2.0);
    // (sideways: under the round button, which is top left in battle)
    const int below = upright ? 0 : std::max(24, int(safe.height() * 0.085 * 0.75)) + int(safe.height() * 0.03);
    QRect box(int(safe.x() + u * 0.6), int(safe.y() + u * 0.6) + below, cols * cw + (cols - 1) * gap + int(u),
              int(u * 1.9) + (rows + 1) * (ch + gap) + int(u * 0.5));
    testDrawerKnob = QRect();
    if (upright)
    {
        // a drawer that slides down from the top edge: closed, only its knob (top left) shows;
        // a tap on the knob opens / closes it (eased, ~0.22 s)
        qreal t = std::clamp<qreal>(testDrawerClock.isValid() ? testDrawerClock.elapsed() / 220.0 : 1.0, 0, 1);
        qreal e = 1 - (1 - t) * (1 - t) * (1 - t);
        qreal open = testDrawerOpen ? e : 1 - e;
        testDrawerMoving = t < 1;
        box.moveTop(int(safe.y() - box.height() * (1 - open)));
        int kw = int(u * 7.5), kh = int(u * 2.2);
        testDrawerKnob = QRect(box.x(), box.bottom() + 1, kw, kh);
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath bp;
    bp.addRoundedRect(box, u * 0.6, u * 0.6);
    p.fillPath(bp, QColor(14, 16, 28, 190));
    p.setPen(QPen(QColor(255, 255, 255, 160), 2));
    p.drawPath(bp);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, std::max(9, int(u * 0.95)));
    p.setFont(font);
    auto it = speciesNames.find(m->species);
    QString name = !m->label.empty() ? QString::fromStdString(m->label)
                   : it != speciesNames.end() ? QString::fromStdString(it->second) : QString("#%1").arg(m->species);
    // the side on the screen: the foe's front (Fight), or our back (As mine)
    const int side = testFightingMine ? 1 : 0;
    PanelStyle::OutlinedText(p, QRect(box.x() + u * 0.5, box.y() + u * 0.3, box.width() - u, u * 1.4),
                             Qt::AlignLeft | Qt::AlignVCenter, name + (side ? "  \u00B7 back" : "  \u00B7 front"));
    PanelStyle::SetGameFont(font, std::max(8, int(u * 0.85)));
    p.setFont(font);
    int x0 = box.x() + int(u * 0.5), y0 = box.y() + int(u * 1.9);
    for (int k = 0; k < TestProblems; k++)
    {
        QRect r(x0 + (k % cols) * (cw + gap), y0 + (k / cols) * (ch + gap), cw, ch);
        testQuickChips[k] = r;
        bool on = m->problems & (1u << (side * TestProblems + k));
        PanelStyle::GameButton(p, r, on ? QColor(176, 52, 52) : QColor(58, 62, 84), ch * 0.3);
        PanelStyle::OutlinedText(p, r, Qt::AlignCenter, QString(on ? "✗ " : "") + TestProblemNames[k],
                                 on ? Qt::white : QColor(190, 194, 210));
    }
    testQuickEnd = QRect(x0, y0 + rows * (ch + gap), cols * cw + (cols - 1) * gap, ch);
    PanelStyle::GameButton(p, testQuickEnd, QColor(150, 110, 60), ch * 0.3);
    PanelStyle::OutlinedText(p, testQuickEnd, Qt::AlignCenter, "End test (B)");
    if (!testDrawerKnob.isNull())
    {
        // the drawer's knob: a tab under its left end
        QPainterPath kp;
        kp.addRoundedRect(testDrawerKnob, testDrawerKnob.height() * 0.45, testDrawerKnob.height() * 0.45);
        p.fillPath(kp, QColor(14, 16, 28, 220));
        p.setPen(QPen(QColor(64, 200, 255), 2));
        p.drawPath(kp);
        int probs = __builtin_popcount(m->problems >> (side * TestProblems) & 0xFFu);
        PanelStyle::OutlinedText(p, testDrawerKnob, Qt::AlignCenter,
                                 QString(testDrawerOpen ? "\u25B2 Problems" : "\u25BC Problems") + (probs ? QString(" (%1)").arg(probs) : QString()),
                                 QColor(200, 236, 255));
        if (!testDrawerOpen && !testDrawerMoving)   // closed: nothing else of it is on the screen
        {
            for (QRect& r : testQuickChips) r = QRect();
            testQuickEnd = QRect();
        }
    }
    p.restore();
}

void BattlePanel::paintSettings(QPainter& p, int winW, int winH)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, winW, winH), QColor(12, 13, 19, 205));
    QRect card = PhoneLayout() ? PhoneCard(TouchControls::FullArea(winW, winH).toRect()) : QRect(winW * 0.18, winH * 0.10, winW * 0.64, winH * 0.80);
    PanelStyle::DuoCard(p, card, winH * 0.03);

    const int unit = std::max(12, std::min(card.width() / 16, winH / 22));
    QFont font = p.font();
    if (creditsOpen)   // More -> Credits: the page (SpriteCredits::PaintPage), Back to the tabs
    {
        const int hh = PhoneLayout() ? std::max(44, int(unit * 1.5)) : int(unit * 1.5);
        creditsBack = QRect(card.right() - unit * 0.6 - unit * 4.2, card.y() + unit * 0.4, unit * 4.2, hh);
        PanelStyle::GameButton(p, creditsBack, QColor(96, 104, 128), hh * 0.3);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(hh * 0.5)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, creditsBack, Qt::AlignCenter, "Back");
        PanelStyle::SetGameFont(font, unit);
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(card.x() + unit * 0.6, creditsBack.y(), card.width() / 2, hh), Qt::AlignLeft | Qt::AlignVCenter, "CREDITS");
        const QRectF body(card.x() + unit * 0.8, creditsBack.bottom() + unit * 0.6, card.width() - unit * 1.6, card.bottom() - creditsBack.bottom() - unit * 1.2);
        const qreal k = std::min(winW / 1024.0, winH / 576.0) * (PhoneLayout() ? 1.15 : 1.0);
        const qreal h = SpriteCredits::PaintPage(p, body, creditsScroll, k, rosaSave, creditsRomDir);
        creditsMax = std::max<qreal>(0, h - body.height());
        creditsPitch = body.height() * 0.8;
        if (creditsScroll > creditsMax) creditsScroll = creditsMax;
        if (creditsMax > 0)   // where in the page: a thin bar on the right
        {
            const qreal bh = std::max<qreal>(unit, body.height() * body.height() / (h > 0 ? h : 1));
            const qreal by = body.top() + (body.height() - bh) * (creditsScroll / creditsMax);
            p.fillRect(QRectF(card.right() - unit * 0.45, by, unit * 0.18, bh), PanelStyle::Duo::Dim);
        }
        p.restore();
        return;
    }
    // header: SETTINGS, the tabs, Close
    // (a phone: tabs and Close at least 44 units tall, for a finger)
    QRect head(card.x() + unit * 0.6, card.y() + unit * 0.4, card.width() - unit * 1.2, PhoneLayout() ? std::max(44, int(unit * 1.5)) : int(unit * 1.5));
    settingsClose = QRect(head.right() - unit * 4.2, head.y(), unit * 4.2, head.height());
    PanelStyle::GameButton(p, settingsClose, QColor(96, 104, 128), head.height() * 0.3);
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(head.height() * 0.5)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, settingsClose, Qt::AlignCenter, "Close");
    static const char* tabNames[SettingsTabs] = {"Audio", "Video", "Game", "Controls", "More"};
    const int tabW = int(unit * 3.0);   // (five tabs: room for the title)
    for (int t = 0; t < SettingsTabs; t++)
    {
        settingsTabs[t] = QRect(settingsClose.x() - unit / 2 - (SettingsTabs - t) * (tabW + unit / 4), head.y(), tabW, head.height());
        bool on = settingsTab == t;
        PanelStyle::GameButton(p, settingsTabs[t], on ? QColor(72, 136, 232) : QColor(66, 72, 96), head.height() * 0.3);
        PanelStyle::OutlinedText(p, settingsTabs[t], Qt::AlignCenter, tabNames[t], on ? Qt::white : QColor(180, 184, 200));
    }
    {
        // the title, smaller when the five tabs leave it less room (a narrow window)
        const int room = settingsTabs[0].x() - head.x() - unit / 2;
        int px = unit;
        for (PanelStyle::SetGameFont(font, px); px > 10 && QFontMetrics(font).horizontalAdvance("SETTINGS") > room; )
            PanelStyle::SetGameFont(font, --px);
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(head.x(), head.y(), room, head.height()), Qt::AlignLeft | Qt::AlignVCenter, "SETTINGS");
    }

    auto& cfg = inst->getGlobalConfig();
    struct Row { QString name; QString value; bool enabled; int level; };   // level: 0-100 bar, -1 none
    std::vector<Row> rows;
    if (settingsTab == 0)
    {
        rows.push_back({"Master volume", "", true, cfg.GetInt("Duotone.MasterVolume")});
        rows.push_back({"Music", "", true, cfg.GetInt("Duotone.MusicVolume")});
        rows.push_back({"Sound effects and cries", "", true, cfg.GetInt("Duotone.EffectsVolume")});
    }
    else if (settingsTab == 1)
    {
        bool gl = cfg.GetInt("3D.Renderer") != 0;
        int scale = cfg.GetInt("3D.GL.ScaleFactor");
        double ff = cfg.GetDouble("FastForwardFPS");
        QString ffText = ff > 300 ? QString("Max") : QString("%1x").arg(int(ff / 60 + 0.5));
        rows.push_back({"3D renderer", gl ? "OpenGL" : "Software", true, -1});
        rows.push_back({"Internal resolution", QString("%1x  (%2x%3)").arg(scale).arg(256 * scale).arg(192 * scale), gl, -1});
        rows.push_back({"Improved polygon splitting", cfg.GetBool("3D.GL.BetterPolygons") ? "On" : "Off", gl, -1});
        rows.push_back({"Fast forward speed", ffText, true, -1});
#ifndef __ANDROID__
        rows.push_back({"VSync", cfg.GetBool("Screen.VSync") ? "On" : "Off", true, -1});
#endif
        // screen effects with the shared shaders (IronFx.h; OpenGL only)
        rows.push_back({"Battle effects", cfg.GetBool("Duotone.BattleEffects") ? "On" : "Off", true, -1});
        // the selection (MenuStyle::DrawSelection): running round the edge or still; whose colours
        rows.push_back({"Animated selection", cfg.GetBool("Duotone.AnimatedSelection") ? "On" : "Off", true, -1});
        rows.push_back({"Selection colour", cfg.GetBool("Duotone.SelectionClassic") ? "Classic steel blue" : "My character", true, -1});
        rows.push_back({"Duotone place banners", cfg.GetBool("Duotone.PlaceBanners") ? "On" : "Off", true, -1});
    }
    else if (settingsTab == 4)
    {
        // More (the fold, 2026-12-02): a bug report for the players; a developer's tools
        rows.push_back({"Debug report (for a bug report)", "Save", true, -1});
        rows.push_back({"Battle log (the last engine battles)", "Save", true, -1});
        rows.push_back({"Credits (sprites, code, licences)", "Open", true, -1});
#ifndef IRON_RELEASE
        const bool field = state.field && !state.inBattle;
        rows.push_back({"Test battles (developer)", "Open", field, -1});
        rows.push_back({isDevRoomZone(routeDex.zone()) ? "Leave dev room (developer)" : "Dev room (developer)", "Go", field, -1});
        rows.push_back({"Capture 2 s of frames (developer)", "Start", true, -1});
#endif
    }
    else if (settingsTab == 3)
    {
        // the analog stick (IronStick.h, docs/CONTROLLER.md)
        const IronStick::Settings st = IronStick::Current();
        rows.push_back({"Analog stick (moves, walks menus)", st.stick ? "On" : "Off", true, -1});
        rows.push_back({"Stick", st.side ? "Right" : "Left", st.stick, -1});
        rows.push_back({"Dead zone", QString("%1%").arg(int(st.deadzone * 100 + 0.5f)), st.stick, -1});
        rows.push_back({"Light push turns, full push runs", st.strength ? "On" : "Off", st.stick, -1});
        rows.push_back({"Fast forward: one tap = one tile", st.exactFF ? "On" : "Off", true, -1});
#ifdef __ANDROID__
        // a controller on Android (DuotoneActivity.java; docs/CONTROLLER.md "Android"): A B X Y by
        // place like the DS (A right, B bottom) or by their letters; the on-screen buttons hidden
        // while one is in use (a touch where they were brings them back)
        rows.push_back({"Controller A B X Y", st.padByLabel ? "By letter" : "By place (like the DS)", true, -1});
        rows.push_back({"Hide on-screen buttons with a controller", st.padHidesTouch ? "On" : "Off", true, -1});
#endif
        if (PhoneLayout())
        {
            // the phone's left side: the D-pad or an on-screen stick (TouchControls, docs/CONTROLLER.md
            // "The on-screen stick")
            static const char* modes[3] = {"D-pad", "Stick (where you touch)", "Stick (stays put)"};
            rows.push_back({"On-screen left", modes[std::clamp(st.touchStick, 0, 2)], true, -1});
            rows.push_back({"Stick look", st.touchLook ? "Duo" : "Glass", st.touchStick != 0, -1});
        }
    }
    else
    {
        rows.push_back({"Skip the title (straight into the game)", cfg.GetBool("Duotone.SkipTitle") ? "On" : "Off", true, -1});
        // the battle screen's targets: on the HP boxes (tap a glowing one), or as pills next to
        // the big circle (the user's two designs, 2026-12-01)
        rows.push_back({"Targets next to the circle", cfg.GetBool("Duotone.TargetsByCircle") ? "On" : "Off", true, -1});
        // direct battle controls: the battle screen's choices go straight into the battle (off =
        // taps on the game's own touch screen, docs/BATTLE_PANEL_DIRECT.md)
        rows.push_back({"Direct battle controls", cfg.GetBool("Duotone.DirectBattle") ? "On" : "Off", true, -1});
        // the battle's HP boxes (with their bars, text and party balls): bigger on a phone
        {
            static const char* sizes[5] = {"Auto", "Small", "Normal", "Large", "Extra large"};
            const int v = std::clamp(cfg.GetInt("Duotone.HpBoxSize"), 0, 4);
            QString t = sizes[v];
            if (v == 0) t += hpScaleWanted() > 1.1 ? "  (Large)" : "  (Normal)";
            rows.push_back({"HP box size", t, true, -1});
        }
        // hold a Pokemon's sprite (summary, battle) for a card with who made it (SpriteCredits.h);
        // the Credits page (More) shows them either way
        rows.push_back({"Hold a sprite to see its artists", cfg.GetBool("Duotone.SpriteCredits") ? "On" : "Off", true, -1});
        // the map's Yes / No, choice lists, item card and heal note in the Duotone look (FieldPopups.h);
        // off = the game's own look (white menus)
        rows.push_back({"Duotone popups", cfg.GetBool("Duotone.FieldPopups") ? "On" : "Off", true, -1});
        // the battle engine (docs/BATTLE_ENGINE.md): a developer's switch since Engine 12 (players
        // always battle on the engine); off = the game's own battle code ("Game rules")
#ifndef IRON_RELEASE   // (not in the player build: tools/release/check.py DEV_STRINGS)
        if (IronEngine::DevSwitches())
            rows.push_back({"Battles on the engine (developer)", !IronEngine::Available() ? QString("Not in this build")
                            : cfg.GetBool("Duotone.EngineBattles") ? "On" : "Off", IronEngine::Available(), -1});
#endif
    }
    const int n = settingRowCount();
    QRect body = card.adjusted(unit * 0.6, unit * 2.6, -unit * 0.6, -unit * 1.6);
    int rh = std::min(int(unit * 2.4), (body.height() - unit) / std::max(5, n) - unit / 3);
    if (PhoneLayout())   // under the taller header, the rows as tall as fit (~45 units on the user's phone)
    {
        body = QRect(body.x(), head.bottom() + 1 + unit / 2, body.width(), card.bottom() - unit * 1.4 - head.bottom() - unit / 2);
        rh = std::min(int(unit * 2.6), body.height() / std::max(5, n) - unit / 3);
    }
    for (QRect& r : settingsRows) r = QRect();
    if (settingsCursor > n) settingsCursor = n;
    for (int i = 0; i < n && i < int(rows.size()); i++)
    {
        const Row& rw = rows[i];
        QRect r(body.x(), body.y() + i * (rh + unit / 3), body.width(), rh);
        settingsRows[i] = r;
        PanelStyle::GameButton(p, r, rw.enabled ? QColor(72, 96, 152) : QColor(70, 72, 84), rh * 0.3, rw.enabled);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(rh * 0.38)));
        p.setFont(font);
        QRect in = r.adjusted(rh * 0.4, 0, -rh * 0.4, 0);
        PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, rw.name, rw.enabled ? Qt::white : QColor(160, 160, 170));
        if (rw.level >= 0)
        {
            // a level bar of ten steps between the arrows, the percentage after it
            QFontMetrics fm(font);
            const int pctW = fm.horizontalAdvance("100%  ▶"), arrowW = fm.horizontalAdvance("◀  ");
            const int barW = std::min(int(in.width() * 0.42), int(unit * 9)), barH = int(rh * 0.34);
            QRect bar(in.right() - pctW - barW, r.center().y() - barH / 2, barW, barH);
            PanelStyle::OutlinedText(p, QRect(bar.x() - arrowW, in.y(), arrowW, in.height()), Qt::AlignLeft | Qt::AlignVCenter, "◀", QColor(255, 224, 120));
            const qreal step = (bar.width() - 9 * 2.0) / 10;
            p.save();   // (the brush and pen go back after: the next row's button would take them)
            for (int k = 0; k < 10; k++)
            {
                QRectF b(bar.x() + k * (step + 2), bar.y(), step, bar.height());
                bool lit = k < rw.level / 10;
                p.setPen(Qt::NoPen);
                p.setBrush(lit ? QColor(64, 200, 255) : QColor(40, 46, 66));
                p.drawRoundedRect(b, 2, 2);
            }
            p.restore();
            PanelStyle::OutlinedText(p, QRect(bar.right() + unit / 3, in.y(), pctW, in.height()), Qt::AlignLeft | Qt::AlignVCenter,
                                     QString("%1%  ▶").arg(rw.level), QColor(255, 224, 120));
        }
        else
        {
            QString v = settingsTab == 4 ? rw.value + "  ▶" : QString("◀  %1  ▶").arg(rw.value);   // (More: actions)
            PanelStyle::OutlinedText(p, in, Qt::AlignRight | Qt::AlignVCenter, v, rw.enabled ? QColor(255, 224, 120) : QColor(150, 150, 160));
        }
        if (i == settingsCursor)
        {
            QPainterPath hl;
            hl.addRoundedRect(r.adjusted(-5, -5, 5, 5), rh * 0.3 + 5, rh * 0.3 + 5);
            p.setPen(QPen(PanelStyle::Duo::Pink, 5));
            p.setBrush(Qt::NoBrush);
            p.drawPath(hl);
        }
    }
    if (settingsCursor == n)
    {
        QPainterPath hl;
        hl.addRoundedRect(settingsClose.adjusted(-4, -4, 4, 4), head.height() * 0.3 + 4, head.height() * 0.3 + 4);
        p.setPen(QPen(PanelStyle::Duo::Pink, 4));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hl);
    }
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.3, card.width(), unit), Qt::AlignCenter,
                             "Tap the left half: less, the right half: more    L / R: tabs    B: close", QColor(220, 220, 230));
    p.restore();
}

// --- the remote control for tests (IronControl.h) --------------------------------------------

// The analog stick / fast forward's movement (IronStick.h): on the map and free to walk (no field
// event: menus, talks, scripts; none of our panels or screens up), stat training's games (they
// want the D-pad as it is), or anything else (menus, battles: a held direction repeats in real time)
BattlePanel::MoveCtx BattlePanel::moveContext(NDS* nds)
{
    std::lock_guard<std::mutex> lock(mutex);
    MoveCtx m;
    if (quickStart || training.active()) { m.context = 2; return m; }
    // (the PC's feature menu leaves the buttons to the game: walking stays walking under it)
    const bool ours = menus.shown() || (menuOpen && PhoneLayout()) || settingsOpen || testOpen || coopOpen || routeDex.active() || newGame.shown()
        || teamPreview.shown() || textUI.selectionScreen() || !textUI.dialogue().isEmpty() || !textUI.menuRows().isEmpty();
    if (state.field && !fieldEventNow && !ours)
        if (u32 ps = routeDex.playerState(nds))
        {
            m.context = 0;
            m.playerState = ps;
        }
    return m;
}

BattlePanel::FieldInfo BattlePanel::fieldInfo(NDS* nds)
{
    std::lock_guard<std::mutex> lock(mutex);
    FieldInfo f;
    f.field = state.field;
    f.battle = state.inBattle;
    f.loaded = state.battleLoaded;
    if (u32 ps = state.field ? routeDex.playerState(nds) : 0)
    {
        f.zone = int(Rd16(nds, ps));
        f.x = int(s32(Rd32(nds, ps + 4)) >> 16);
        f.z = int(s32(Rd32(nds, ps + 0xC)) >> 16);
    }
    f.dialogue = !textUI.dialogue().isEmpty();
    // a fade (a door, a battle's start flash): the player can't move meanwhile
    f.fading = nds->GPU.GPU2D_A.MasterBrightness != 0 || nds->GPU.GPU2D_B.MasterBrightness != 0;
    return f;
}

// ---- "You've beaten Duotone - for now!" (MenuBeaten.cpp, screen 95) --------------------------
// The first release's story ends at Cheren's badge. Once his battle is won (trainer flag 0x5F0 +
// 156, or + 764: the event work + 0x35E, a bit per flag) and story variable 0x407A
// (src/events_vars.json) is still 0, the page opens as soon as the field has been free of events
// for BeatenIdleFrames (his after-battle lines and the badge are one script: it waits for all of
// it), and 0x407A becomes 1 in the event work, saved with the game: once per save. Nothing of
// the game changes: it goes on as Black 2 does. Not in the dev rooms; IRON_NO_BEATEN=1 = off.
namespace { const int BeatenIdleFrames = 45; const u32 BeatenVar = 0x407A; const int CherenIds[2] = {156, 764}; }

void BattlePanel::beatenForNow(NDS* nds)
{
    static const bool envOff = qEnvironmentVariableIntValue("IRON_NO_BEATEN") == 1;
    const u32 ps = (state.field && !state.inBattle) ? routeDex.playerState(nds) : 0;
    MenuBeatenSetPlayerState(ps);
    const u32 ew = ps ? Rd32(nds, ps - 0x114 + 0x1AC) : 0;
    if (!ps || ew < 0x02000000 || ew >= 0x02400000) { beaten.idle = 0; return; }
    auto flagAddr = [&](u32 f) { return ew + 0x35E + f / 8; };
    const u32 varAddr = ew + (BeatenVar - 0x4000) * 2;
    if (beaten.wantCheren)
    {
        const u32 f = 0x5F0 + CherenIds[0];
        nds->MainRAM[flagAddr(f) & nds->MainRAMMask] |= u8(1u << (f & 7));
        beaten.wantCheren = false;
    }
    if (beaten.wantReset)
    {
        nds->MainRAM[varAddr & nds->MainRAMMask] = 0;
        nds->MainRAM[(varAddr + 1) & nds->MainRAMMask] = 0;
        beaten.wantReset = false;
    }
    bool cheren = false;
    for (int id : CherenIds)
    {
        const u32 f = 0x5F0 + id;
        if (Rd8(nds, flagAddr(f)) >> (f & 7) & 1) cheren = true;
    }
    beaten.cheren = cheren;
    beaten.var = Rd16(nds, varAddr);
    const bool free = !fieldEventNow && !menus.busy() && !training.active() && !settingsOpen && !menuOpen && !testOpen && !quickStart;
    const bool due = beaten.autoOn && !envOff && cheren && beaten.var == 0 && !isDevRoomZone(routeDex.zone());
    if (!(due || beaten.wantShow) || !free) { beaten.idle = 0; return; }
    if (!beaten.wantShow && ++beaten.idle < BeatenIdleFrames) return;
    if (!menus.openLocal(95)) return;
    if (!beaten.wantShow)   // (the real trigger: once per save)
    {
        nds->MainRAM[varAddr & nds->MainRAMMask] = 1;
        nds->MainRAM[(varAddr + 1) & nds->MainRAMMask] = 0;
        beaten.var = 1;
    }
    beaten.last = beaten.wantShow ? "shown on request" : "shown after Cheren";
    IronDebug::Event(0, "menu", "beaten for now: %s", beaten.last.toUtf8().constData());
    beaten.wantShow = false;
    beaten.idle = 0;
    beaten.opened++;
    stateVersion++;
}

QString BattlePanel::beatenControl(const QJsonObject& c)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (c.contains("auto")) beaten.autoOn = c["auto"].toBool(true);
    if (c["cheren"].toBool(false)) beaten.wantCheren = true;
    if (c["reset"].toBool(false)) beaten.wantReset = true;
    if (c["show"].toBool(false)) beaten.wantShow = true;
    return {};
}

// ---- Bianca's lesson (BiancaLesson.h; MenuTierDeck.cpp, screen 96) -----------------------------
// Her demo catch: the battle's BtlSetup says "catching demo" (type 4): its Purrloin is a Champion
// (words, spotlight, ribbon, her card; the IronFx burst + chime as for a real one).
void BattlePanel::champDemoFrame(NDS* nds, State& s)
{
    static const bool envOff = qEnvironmentVariableIntValue("IRON_NO_BIANCA") == 1;
    const bool on = !envOff && !(gameSettings & NewGameSetup::NoAffixes);
    std::vector<QRectF> boxes;
    if (s.battleLoaded && (champDemo.champion() || champDemo.showing()))
    {
        SpriteBox box[SpriteSlots];
        spriteBoxes(nds, box);
        for (const SpriteBox& b : box)
            if (b.n > 0) boxes.push_back(QRectF(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0));
    }
    const QString msg = s.showMessage && s.messageLen > 0
                        ? FlatText(QString::fromUtf16(reinterpret_cast<const char16_t*>(s.message), s.messageLen)) : QString();
    const bool was = champDemo.showing();
    champDemo.frame(nds, s.battleLoaded, on, s.showMessage, msg, boxes);
    if (!was && champDemo.showing())
        IronDebug::Event(inst ? inst->getInstanceID() : 0, "fx", "bianca: the demo's Champion %d", champDemo.species());
    float x, y;
    if (champDemo.takeBurst(x, y) && IronFx::BattleEffects())
    {
        IronFx::StartRarityAt(3, x, y, false);
        rarityFxPlaySound(nds, 3);
    }
    if (was || champDemo.showing()) stateVersion++;
}

// The tier deck once per save after her lesson: story var 16547 (0x40A3: 0 before, 1 once she has
// left, 2 after Alder) seen at 0 on Route 19 in this run (so a save past her, or the Veteran start
// that sets it to 1 at once, never gets it), then 1, story var 0x407B (src/events_vars.json) 0, the
// field free for 45 frames: the deck opens and 0x407B becomes 1 (saved with the game). Not with
// "Affixes off"; not in the dev rooms; IRON_NO_BIANCA=1 = off.
namespace { const int DeckIdleFrames = 45; const u32 LessonVar = 0x40A3, DeckVar = 0x407B; const u16 LessonZone = 437; }

void BattlePanel::biancaDeck(NDS* nds)
{
    static const bool envOff = qEnvironmentVariableIntValue("IRON_NO_BIANCA") == 1;
    const u32 ps = (state.field && !state.inBattle) ? routeDex.playerState(nds) : 0;
    const u32 ew = ps ? Rd32(nds, ps - 0x114 + 0x1AC) : 0;
    if (!ps || ew < 0x02000000 || ew >= 0x02400000) { deck.idle = 0; return; }
    const u32 lessonAddr = ew + (LessonVar - 0x4000) * 2, varAddr = ew + (DeckVar - 0x4000) * 2;
    if (deck.wantReset)
    {
        nds->MainRAM[varAddr & nds->MainRAMMask] = 0;
        nds->MainRAM[(varAddr + 1) & nds->MainRAMMask] = 0;
        deck.wantReset = false;
    }
    deck.lesson = Rd16(nds, lessonAddr);
    deck.var = Rd16(nds, varAddr);
    if (deck.lesson == 0 && routeDex.zone() == LessonZone) deck.armed = true;
    const bool free = !fieldEventNow && !menus.busy() && !training.active() && !settingsOpen && !menuOpen && !testOpen && !quickStart;
    const bool affixes = !(gameSettings & NewGameSetup::NoAffixes);
    const bool due = deck.autoOn && !envOff && affixes && deck.armed && deck.lesson == 1 && deck.var == 0 && !isDevRoomZone(routeDex.zone());
    if (!(due || deck.wantShow) || !free) { deck.idle = 0; return; }
    if (!deck.wantShow && ++deck.idle < DeckIdleFrames) return;
    if (!menus.openLocal(96)) return;
    if (!deck.wantShow)   // (the real trigger: once per save)
    {
        nds->MainRAM[varAddr & nds->MainRAMMask] = 1;
        nds->MainRAM[(varAddr + 1) & nds->MainRAMMask] = 0;
        deck.var = 1;
    }
    deck.last = deck.wantShow ? "shown on request" : "shown after Bianca's lesson";
    IronDebug::Event(0, "menu", "bianca tier deck: %s", deck.last.toUtf8().constData());
    deck.wantShow = false;
    deck.idle = 0;
    deck.opened++;
    stateVersion++;
}

QString BattlePanel::biancaControl(const QJsonObject& c)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (c.contains("auto")) deck.autoOn = c["auto"].toBool(true);
    if (c["reset"].toBool(false)) deck.wantReset = true;
    if (c["arm"].toBool(false)) deck.armed = true;
    if (c["deck"].toBool(false)) deck.wantShow = true;
    if (c.contains("champion_any")) champDemo.setAnyBattle(c["champion_any"].toBool());
    return {};
}

QJsonObject BattlePanel::controlState(NDS* nds)
{
    std::lock_guard<std::mutex> lock(mutex);
    static const char* modes[] = {"hidden", "actions", "moves", "targets"};
    QJsonObject o;
    o["battle"] = state.inBattle;
    o["field"] = state.field;
    o["paint_win"] = QJsonArray{paintWin.width(), paintWin.height()};   // (the window's size as paint() last laid it out)
    o["battle_loaded"] = state.battleLoaded;
    o["ball_out"] = state.ballOut;   // a thrown Poke Ball on the field (its OBJs shown, the text box at the top)
    o["text_box_top"] = msgTop;
    o["panel"] = modes[int(state.mode) & 3];
    o["bag_or_party_screen"] = state.subMenu;
    o["engine_ending"] = state.engineEnding;   // the engine's closing: the game waits for A (tap anywhere = A)
    o["replacement"] = faintShown;   // one of our Pokemon fainted: the game's party screen asks for the next
    // direct battle controls (docs/BATTLE_PANEL_DIRECT.md): this choice is answered straight into
    // the battle; the game's verdicts; a replacement asked through our Pokemon panel
    o["direct"] = state.direct;
    o["replace"] = state.replace;
    o["can_back"] = state.canBack;   // Back on this action menu: the previous Pokemon chooses again
    o["poke_idx"] = state.pokeIdx;
    if (state.direct)
    {
        QJsonArray flags, usable;
        for (int i = 0; i < 6; i++) flags.append(int(state.partyFlags[i]));
        for (const Move& m : state.moves) usable.append(m.id && !m.locked);
        QJsonArray bag;
        for (int i = 0; i < state.dbagCount; i++)
            bag.append(QJsonObject{{"item", state.dbag[i].item}, {"count", state.dbag[i].count}, {"use", state.dbag[i].use},
                                   {"targets", state.dbag[i].targets}, {"usable", directItemUsable(state.dbag[i].item)}});
        o["direct_info"] = QJsonObject{{"party_flags", flags}, {"moves_usable", usable}, {"can_switch", state.canSwitch},
                                       {"can_run", state.canRun}, {"can_bag", state.canBag}, {"can_ball", state.canBall},
                                       {"can_back", state.canBack}, {"poke_idx", state.pokeIdx},
                                       {"struggle", state.struggle}, {"bag_ready", state.bagReady}, {"bag", bag},
                                       {"repl_count", state.replCount}, {"repl_picked", state.replPicked},
                                       {"ether_member", directEtherMember}, {"ask", int(directAsk)}, {"sent", int(directSent)},
                                       {"field", [&] { QJsonArray f; for (int i = 0; i < directFieldCount; i++)
                                           f.append(QJsonArray{QString::number(directFieldMon[i], 16), int(directFieldPos[i]), int(directFieldId[i])}); return f; }()},
                                       {"target_ids", [&] { QJsonArray f; for (int i = 0; i < Targets6; i++)
                                           f.append(QJsonArray{state.targets[i].valid, QString::number(state.targets[i].ptr, 16), int(state.targets[i].id)}); return f; }()}};
    }
    if (dirMb)   // what direct.cpp saw (debugging)
        o["direct_mb"] = QJsonObject{{"addr", QString::number(dirMb, 16)}, {"enabled", int(Rd32(nds, dirMb + 0x1C))},
                                     {"ask", int(Rd32(nds, dirMb + 0x10))}, {"done", int(Rd32(nds, dirMb + 0x18))},
                                     {"waiting", int(Rd8(nds, dirMb + 0x20))}, {"repl_ask", int(Rd32(nds, dirMb + 0x74))},
                                     {"repl_waiting", int(Rd8(nds, dirMb + 0x7C))}, {"repl_calls", int(Rd32(nds, dirMb + 0x90))},
                                     {"repl_cmd", int(Rd8(nds, dirMb + 0x96))}, {"ball_why", int(Rd8(nds, dirMb + 0xA3))}};
    QString msg;
    // the game's text as plain text: 0xFFFE = new line, 0xF000 tag count params = a control code
    // (skipped by its count, never drawn: "But it failed!" starts with one), 0xFFFF = end
    for (int i = 0; i < state.messageLen && i < 256; i++)
    {
        u16 c = state.message[i];
        if (c == 0xFFFF) break;
        if (c == 0xFFFE) { msg += QChar('\n'); continue; }
        if (c == 0xF000) { if (i + 2 >= state.messageLen) break; i += 2 + state.message[i + 2]; continue; }
        if (c == 0x2486 || c == 0x2487) { msg += c == 0x2486 ? "PK" : "MN"; continue; }
        if (c < 0x20 || (c >= 0xE000 && c < 0xF900)) continue;
        msg += QChar(c);
    }
    o["message"] = state.showMessage ? msg : QString();
    o["message_raw"] = msg;   // the battle's message buffer, shown or not (debugging)
    o["message_printed"] = state.messagePrinted;   // how far the game's printer is (-1: the whole message; the text speed)
    o["message_len"] = state.messageLen;
    // the sideways battle screen's message box fade (0 .. 1) and the buttons' dimming: also during
    // the battle's intro (Go! ...), before the menu is found
    if (state.inBattle || state.battleLoaded) { o["panel_text_alpha"] = msgAlpha; o["panel_button_alpha"] = btnAlpha; }
    if (state.inBattle || state.battleLoaded)
    {
        auto rf = [](const QRectF& r) { return QJsonArray{std::round(r.x() * 10) / 10, std::round(r.y() * 10) / 10, std::round(r.width() * 10) / 10, std::round(r.height() * 10) / 10}; };
        o["ff"] = QJsonObject{{"rect", rf(ffRect)}, {"on", ffOn}, {"locked", ffLocked}, {"speed", ffSpeed},
                              {"fps", inst ? inst->curFPS : 0.0}, {"hint", QDateTime::currentMSecsSinceEpoch() < ffHintUntil}};
        QJsonArray parts;
        for (const auto& [n, r] : drawnParts) parts.append(QJsonArray{n, rf(r)[0], rf(r)[1], rf(r)[2], rf(r)[3]});
        o["drawn_parts"] = parts;
        QJsonArray tabs;   // the ability tabs shown (also during the intro, before the menu)
        for (const AbilityTab& t : abilityTabs)
            tabs.append(QJsonObject{{"side", t.side ? "foe" : "ours"}, {"who", t.who}, {"ability", t.ability}, {"out", t.outMs != 0}});
        o["ability_tabs"] = tabs;
        QJsonArray tiles;
        for (int b = 0; b < 4; b++) tiles.append(lvBgTiles[b]);
        QJsonArray before, after;
        for (int i = 0; i < 6; i++) { before.append(lvCard.before[i]); after.append(lvCard.after[i]); }
        o["levelup"] = QJsonObject{{"page", lvPage}, {"queued", int(lvQueue.size())}, {"box_open", lvBoxOpen}, {"bg", lvBoxBg}, {"tiles", tiles},
                                   {"species", lvCard.species}, {"from", lvCard.from}, {"to", lvCard.to}, {"before", before}, {"after", after},
                                   {"shown", lvShownT}, {"dispcnt", QString::number(lvDbg[0], 16)},
                                   {"bgcnt", QJsonArray{QString::number(lvDbg[1], 16), QString::number(lvDbg[2], 16), QString::number(lvDbg[3], 16)}}};
    }
    if (state.inBattle)
    {
        o["choosing"] = displayName(state.species, state.nick);
        o["chooser"] = state.chooser;   // our field position choosing: 0 left, 1 right, 2 centre (a triple)
        o["triple"] = state.triple;
        o["cursor"] = state.cursor;   // the controller's highlight: 0-5, 6 Back, 7 Shift, 8 Mega, -1 none
        // the Mega button (battles on the engine): shown, on, where it was painted (window px)
        {
            o["mega"] = QJsonObject{{"can", state.canMega}, {"on", state.megaOn}, {"used", megaUsed},
                                    {"rect", QJsonArray{megaRect.x(), megaRect.y(), megaRect.width(), megaRect.height()}}};
        }
        // the battle panel's buttons as last painted in the window (tests tap them with panel_click):
        // the 2 x 2 grid (Fight / Bag / Pokemon / Run, the moves, or the targets; 6 in a triple), Back, Shift
        {
            auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
            QJsonArray b;
            for (const QRect& r : buttonRects) b.append(rect(r));
            o["panel_buttons"] = QJsonObject{{"grid", b}, {"back", rect(backRect)}, {"shift", rect(shiftRect)}};
            o["panel_cursor"] = state.cursor;   // the controller's highlight (grid index; -1 hidden, else Back / Shift / Mega)
            // the sideways battle screen: the message box's fade (0 .. 1), the buttons' dimming,
            // each side's party balls (0 none, 1 able, 2 fainted, 0x10 | status), the setting
            o["panel_wide"] = !battleUpright;
            o["hp_scale"] = hsShown;
            o["text_box"] = QJsonArray{wideTextRect.x(), wideTextRect.y(), wideTextRect.width(), wideTextRect.height()};   // (empty: none)   // the HP boxes' size as painted (Settings, Game "HP box size", fitted per moment)
            o["move_held"] = movePress >= 0 && moveInfoShown ? QJsonValue(movePress) : QJsonValue();   // a move held for its details
            o["targets_by_circle"] = targetsByCircle;
            o["panel_mega_rect"] = rect(megaRect);
            QJsonArray balls;
            for (int side = 0; side < 2; side++)
            {
                QJsonArray b6;
                for (int k = 0; k < 6; k++) b6.append(int(state.balls[side][k]));
                balls.append(b6);
            }
            o["balls"] = balls;
            // the Bag / Pokemon panels (tests): what's open, the parts' tap areas (window px, id), the data
            QJsonArray hits, party, bag;
            QJsonArray drawn;   // (the same parts as the window last drew them: tests check they match)
            for (const auto& [r, id] : sideHits()) hits.append(QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height()), id});
            for (const auto& [r, id] : sideDrawn) drawn.append(QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height()), id});
            for (const auto& c : state.party) party.append(c.valid ? QJsonObject{{"species", c.m.species}, {"hp", c.m.hp}, {"out", c.out}} : QJsonObject());
            for (int c = 0; c < 4; c++)
            {
                QJsonArray items;
                for (int i = 0; i < state.bagCount[c]; i++) items.append(QJsonArray{state.bag[c][i].item, state.bag[c][i].count});
                bag.append(items);
            }
            o["side_panel"] = QJsonObject{{"open", sidePanel}, {"cat", sideCat}, {"page", sidePage}, {"item", sideItem}, {"mon", sideMon},
                                          {"use_item", sideUseItem}, {"driving", int(drive.size())}, {"hidden", driveHidden}, {"sex", playerSex},
                                          {"cursor", sideCursor}, {"hits", hits}, {"drawn", drawn}, {"party", party}, {"bag", bag},
                                          // (debugging the drive: the step it's on, its frames, the touch screen's change % / still frames)
                                          {"drive", drive.empty() ? QJsonArray() : QJsonArray{drive.front().kind, drive.front().timer, drive.front().tries}},
                                          {"watch", QJsonArray{driveWatch.changed, driveWatch.stillFrames, driveWatch.quietFrames, driveWatch.lastPct}}};
        }
        if (slot) o["chooser_byte"] = int(Rd8(nds, slot - ChooserFromSlot));   // (debugging)
        o["screen"] = QString::number(state.screen, 16); o["sub"] = int(state.sub); o["script"] = int(script.size());
        if (messageHolder) o["choosing_record"] = QString::number(Rd32(nds, messageHolder + MessageFromRecordPtr), 16);
        o["our_active"] = QJsonArray{QString::number(ourActive[0], 16), QString::number(ourActive[1], 16), QString::number(ourActive[2], 16)};
        QJsonArray moves;
        for (const Move& m : state.moves)
        {
            auto it = moveInfo.find(m.id);
            moves.append(m.id ? QString::fromStdString(it != moveInfo.end() ? it->second.name : std::to_string(m.id)) : QString());
        }
        o["moves"] = moves;
        // Engine 7: the engine's numbers (tests): per move slot, per panel target slot
        o["engine_numbers"] = state.engine;   // ("engine" is the shared battle's state)
        if (state.engine)
        {
            QJsonArray cells;
            for (int k = 0; k < 4; k++)
            {
                QJsonArray row;
                for (int i = 0; i < Targets6; i++)
                {
                    const EngineCell& c = state.cells[k][i];
                    QJsonObject o2{{"reach", bool(c.flags & 2)}};
                    if (c.flags & 32) o2["eff"] = c.eff4 / 4.0;
                    if (c.flags & 1) { o2["min_pct"] = c.minPct10 / 10.0; o2["max_pct"] = c.maxPct10 / 10.0; o2["ko"] = bool(c.flags & 4); o2["can_ko"] = bool(c.flags & 8); }
                    if (c.flags & (CellSub | CellBlocked | CellDisguise)) o2["tag"] = engineTag(c);
                    row.append(o2);
                }
                cells.append(row);
            }
            o["engine_cells"] = cells;
            o["engine_field"] = QJsonArray{QString::fromUtf8(state.fieldAll), QString::fromUtf8(state.fieldOurs), QString::fromUtf8(state.fieldTheirs)};
            QJsonArray st;
            for (int i = 0; i < Targets6; i++)
            {
                QJsonArray g;
                for (int k = 0; k < 7; k++) g.append(int(state.targets[i].stages[k]) - 6);
                st.append(QJsonObject{{"valid", state.targets[i].valid}, {"types", QJsonArray{state.targets[i].types[0], state.targets[i].types[1]}},
                                      {"status", state.targets[i].status}, {"stages", g}});
            }
            o["engine_mons"] = st;
        }
        QJsonArray field;
        for (const Mon& t : state.targets)
            if (t.valid) field.append(QString("%1 %2/%3").arg(displayName(t.species, t.nick)).arg(t.hp).arg(t.maxHP));
        o["on_field"] = field;
        // Engine 9: each Pokemon on the field's tier word as the HP box shows it ("" = plain)
        QJsonArray tiers;
        for (const Mon& t : state.targets)
            if (t.valid) tiers.append(QString("%1 %2").arg(displayName(t.species, t.nick)).arg(TierName(t.rarity)).trimmed());
        o["tiers"] = tiers;
        if (state.mode == Targets)
        {
            QJsonArray allowed;
            for (int i = 0; i < (state.triple ? Targets6 : 4); i++) allowed.append(bool(state.allowed[i]));
            // panel order: foe left, foe right, ours, the partner's (a triple: foe left, foe right,
            // ally left, ally right, foe centre, ally centre)
            o["targets_allowed"] = allowed;
        }
    }
    if (u32 ps = state.field ? routeDex.playerState(nds) : 0)
    {
        o["zone"] = int(Rd16(nds, ps));
        o["x"] = int(s32(Rd32(nds, ps + 4)) >> 16);
        o["z"] = int(s32(Rd32(nds, ps + 0xC)) >> 16);
        // tests: the player's party (GameData +0x194; GameData = player state - 0x114), for byte checks
        o["party_addr"] = int(Rd32(nds, ps - 0x114 + 0x194));
    }
    CoopSession::Status cs = coop.status();
    static const char* phases[] = {"off", "connecting", "connected", "failed"};
    QJsonObject co{{"phase", phases[int(cs.phase) & 3]}, {"message", QString::fromStdString(cs.message)},
                   {"room", QString::fromStdString(cs.room)}, {"host", cs.host}, {"waiting_for", QString::fromStdString(cs.waitingFor)},
                   {"wild_together", cs.settings.wildTogether}, {"roller", cs.settings.roller},
                   {"trainers_together", cs.settings.trainersTogether}, {"fast_forward", cs.settings.fastForward}};
    QJsonArray peers;
    for (const CoopSession::Peer& p : cs.peers)
        peers.append(QJsonObject{{"name", QString::fromStdString(p.name)}, {"zone", p.zone}, {"x", p.x}, {"z", p.z}, {"smoothing_ms", p.smoothMs}});
    co["peers"] = peers;
    co["rtt_ms"] = cs.rttMs;
    // Engine 5: battles on the engine on both games, a VS challenge waiting, ours asked
    co["engine_together"] = coop.engineTogether();
    // Engine 12: how a battle together / VS could run now (coop_together_route: 1 engine, 2 waiting,
    // 3 refused (our game), 4 refused (theirs), 5 a developer's link) and the player's message
    co["together_route"] = coop.togetherRoute();
    co["together_message"] = QString::fromStdString(coop.togetherMessage());
    {
        CoopSession::VsAsk vs = coop.incomingVs();
        co["vs_incoming"] = vs.pending ? QString::fromStdString(vs.name) : QString();
        co["vs_asked"] = coop.vsAsked();
    }
    o["engine"] = IronEngine::SharedState(nds);
    o["vs_prompt"] = QJsonObject{{"shown", vsPromptShown}, {"text", vsPromptText},
                                 {"accept", QJsonArray{vsAcceptRect.x(), vsAcceptRect.y(), vsAcceptRect.width(), vsAcceptRect.height()}},
                                 {"decline", QJsonArray{vsDeclineRect.x(), vsDeclineRect.y(), vsDeclineRect.width(), vsDeclineRect.height()}}};
    o["vs"] = state.vs;
    o["waiting_partner"] = state.waitingPartner;
    QJsonArray toasts;
    for (const CoopSession::Toast& t : cs.toasts) toasts.append(QString::fromStdString(t.text));
    co["toasts"] = toasts;
    o["coop"] = co;
    o["coop_page_open"] = coopOpen;
    o["place_banner"] = placeBanner.state();   // the place banners (PlaceBanner.h; tools/debug/banners.py)
    {
        // the feature menu: where its button, tiles / rows and Close were painted (window pixels:
        // a test taps them with panel_click + panel_release)
        auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
        QJsonObject fm{{"open", menuOpen}, {"button", rect(menuButtonRect)}, {"close", rect(menuCloseRect)}, {"card", rect(menuCard)},
                       {"cursor", menuCursor}, {"scroll", menuScroll}, {"max_scroll", menuMaxScroll}, {"phone", PhoneLayout()},
                       {"settings_open", settingsOpen}, {"test_open", testOpen},
                       // Engine 12: the Settings page's tab and its row count (the Game tab has 3 rows
                       // only for a developer: "Battles on the engine")
                       {"settings_tab", settingsTab}, {"settings_rows", settingRowCount()}, {"settings_cursor", settingsCursor},
                       {"engine_setting_shown", IronEngine::DevSwitches()},
                       {"settings_more_rows", MoreRows},
                       // the fold (docs/MENUS.md): the X menu's Duotone row opens these
                       {"training_open", training.active()}, {"route_dex_open", routeDex.active()}, {"coop_open", coopOpen}};
        QJsonArray its;
        for (int i = 0; i < MenuItems; i++) its.append(rect(menuItemRects[i]));
        fm["items"] = its;
        o["feature_menu"] = fm;
    }
    o["coop_view"] = coopView;
    o["coop_addr"] = coopAddr;   // (the address keypad: what's typed / pasted)
    {
        // local co-op: what we host, the games heard nearby, and the page's items with where they
        // were painted (window pixels: a test taps them with panel_click)
        co["lan_host"] = cs.lanHost; co["host_port"] = cs.hostPort; co["lan_address"] = QString::fromStdString(cs.lanAddress); co["tail_address"] = QString::fromStdString(cs.tailAddress); co["port_moved"] = cs.portMoved;
        QJsonArray lanGames;
        for (const CoopSession::LanGame& g : coop.nearby())
            lanGames.append(QJsonObject{{"address", QString::fromStdString(g.address)}, {"name", QString::fromStdString(g.name)},
                                    {"room", QString::fromStdString(g.room)}, {"players", g.players}, {"max_players", g.maxPlayers},
                                    {"compatible", g.compatible}});
        co["nearby"] = lanGames;
        o["coop"] = co;
        QJsonArray items;
        if (coopOpen)
        {
            std::vector<CoopItem> its = coopItems();
            for (size_t i = 0; i < its.size(); i++)
            {
                QRect r = i < coopRects.size() ? coopRects[i] : QRect();
                items.append(QJsonObject{{"label", its[i].label}, {"value", its[i].value}, {"enabled", its[i].enabled},
                                         {"x", r.center().x()}, {"y", r.center().y()}, {"painted", !r.isEmpty()}});
            }
        }
        o["coop_items"] = items;
    }
    o["text_overlay"] = textUI.isVisible();
    {   // tests: the message boxes as last painted (tools/debug/text_boxes.py)
        auto rf = [](const QRectF& r) { return QJsonArray{std::round(r.x() * 10) / 10, std::round(r.y() * 10) / 10, std::round(r.width() * 10) / 10, std::round(r.height() * 10) / 10}; };
        QJsonArray boxes;
        for (const TextUI::PaintedMessage& m : textUI.paintedMessages())
        {
            QJsonArray lw;
            for (qreal w : m.lineW) lw.append(std::round(w * 10) / 10);
            boxes.append(QJsonObject{{"box", rf(m.box)}, {"game", rf(m.game)}, {"font_px", m.fontPx}, {"line_h", std::round(m.lineH * 10) / 10},
                                     {"line_w", lw}, {"style", m.style}, {"text", m.text}});
        }
        o["text_boxes"] = boxes;
    }
    o["game_menu"] = textUI.gameMenuState();   // the game's menu window (tests: bianca_scene.py, first frame hidden)
    o["overlay_ms"] = overlayTiming();   // the OpenGL view's panel rebuilds (sums, n; noteOverlay)
    o["popups"] = textUI.popupsState();   // the field popups (FieldPopups.h; tools/debug/field_popups.py)
    o["affix_screen"] = affixScreens.state();   // Engine 9: the summary / party affix screens
    {
        // sprite credits (SpriteCredits.h; tools/debug/sprite_credits_test.py): the battle sprites a
        // hold can credit (window rects through the top screen), the card shown, the setting
        QJsonObject sc;
        sc["enabled"] = SpriteCredits::HoldEnabled();
        QJsonArray spr;
        for (const CreditSprite& c : creditSprites)
        {
            const QRectF w = topScreen.mapRect(c.ds);
            spr.append(QJsonObject{{"species", c.species}, {"form", c.form}, {"shiny", c.shiny}, {"ours", c.ours},
                                   {"rect", QJsonArray{w.x(), w.y(), w.width(), w.height()}}});
        }
        sc["battle_sprites"] = spr;
        sc["holding"] = spriteHold.on;
        if (spriteHold.shown)
        {
            const SpriteCredits::Card card = SpriteCredits::CardFor(spriteHold.who.species, spriteHold.who.form, spriteHold.who.ours, spriteHold.who.shiny, false);
            sc["card"] = QJsonObject{{"species", spriteHold.who.species}, {"subtitle", card.subtitle},
                                     {"lines", QJsonArray::fromStringList(card.lines)}, {"ours", card.ours}};
        }
        sc["page_open"] = creditsOpen;
        o["sprite_credits"] = sc;
    }
    {
        // Engine 9: the HP boxes' tap areas and the open affix pop-up
        QJsonArray boxes;
        for (const auto& [r, id, ours] : hpBoxRects)
            boxes.append(QJsonObject{{"id", id}, {"ours", ours}, {"rect", QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}}});
        o["hp_boxes"] = boxes;
        o["affix_view"] = QJsonDocument::fromJson(QByteArray::fromStdString(affixJson)).array();   // (the host's view, as read)
        auto it = affixPopup >= 0 ? affixInfo.find(affixPopup) : affixInfo.end();
        if (it != affixInfo.end())
        {
            QJsonArray names;
            for (const QString& n : it->second.affixes) names.append(n);
            const QRectF r = affixPopupRect;
            o["affix_popup"] = QJsonObject{{"id", affixPopup}, {"tier", TierName(it->second.rarity)}, {"affixes", names}, {"big", affixPopupBig},
                                           {"rect", QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}}};
        }
        else o["affix_popup"] = QJsonValue();
    }
    o["team_preview"] = teamPreview.state();   // Pick four's screen (shown, picks, rects in window pixels)
    o["menus"] = menus.state();
    o["bianca"] = QJsonObject{{"auto", deck.autoOn}, {"armed", deck.armed}, {"lesson", deck.lesson}, {"var", deck.var}, {"idle", deck.idle},
                              {"opened", deck.opened}, {"last", deck.last}, {"champion", champDemo.state()},
                              {"ask", textUI.popups().state()["ask"]}};   // Bianca's lesson (BiancaLesson.h, screen 96)
    o["beaten"] = QJsonObject{{"auto", beaten.autoOn}, {"cheren", beaten.cheren}, {"var", beaten.var}, {"idle", beaten.idle},
                              {"opened", beaten.opened}, {"last", beaten.last}};   // "beaten for now" (screen 95)                // our menu screens (MenuScreens.h): the X menu's entries, rects
    o["new_game"] = newGame.state();           // the new-game setup page (shown, off, rows / start in window pixels)
    {
        // this save's (record 2 via the IRONSAVE mailbox, else variable 0x4066); addr = where the
        // panel reads them, var_addr = the variable (the game's modules read that): tests write both
        const u32 ps = routeDex.playerState(nds);
        const u32 ew = ps ? Rd32(nds, ps - 0x114 + 0x1AC) : 0;
        o["game_settings"] = QJsonObject{{"bits", int(gameSettings)}, {"chosen", (gameSettings & NewGameSetup::Chosen) != 0},
                                         {"text", NewGameSetup::Describe(gameSettings)},
                                         {"addr", int(NewGameSetup::SettingsAddress(nds, ps))},
                                         {"var_addr", int(ew >= 0x02000000 && ew < 0x02400000 ? ew + NewGameSetup::VarOffset : 0)}};
    }
    o["banner_clicks"] = bannerClicks;          // the editor's banner (debug mode): clicks so far
    o["banner_event"] = bannerClickedEvent;     // and the event the last click was for
    o["dialogue"] = textUI.dialogue();   // field messages on the screen (the event editor's debug mode)
    o["menu_rows"] = QJsonArray::fromStringList(textUI.menuRows());
    return o;
}

QString BattlePanel::controlCoop(const QJsonObject& c)
{
    std::lock_guard<std::mutex> lock(mutex);
    const QString action = c["action"].toString();
    std::string address, name;
    coopConfig(address, name);
    if (c.contains("address")) address = c["address"].toString().toStdString();
    if (c.contains("name")) name = c["name"].toString().toStdString();
    if (action == "create") coop.join(address, name, "");
    else if (action == "host") coop.host(name);   // local co-op: host on this Wi-Fi (as the page's Host a game)
    else if (action == "page_choose")   // tests: as a tap on the page's item whose label starts with `label`
    {
        std::vector<CoopItem> items = coopItems();
        const QString want = c["label"].toString();
        for (size_t i = 0; i < items.size(); i++)
            if (items[i].label.startsWith(want, Qt::CaseInsensitive))
            {
                if (!items[i].enabled) return "\"" + items[i].label + "\" is greyed out";
                coopCursor = int(i);
                coopActivate(int(i), +1);
                return QString();
            }
        return "no item \"" + want + "\" on the page";
    }
    else if (action == "page")   // tests: the co-op page, at a view (0 main, 1 code, 2 games nearby, 3 address)
    {
        coopOpen = !c.contains("open") || c["open"].toBool();
        coopView = std::clamp(c["view"].toInt(0), 0, 3); coopCursor = 0; coopGames.clear(); coopGamesAge = 0;
        stateVersion++;
    }
    else if (action == "join") coop.join(address, name, c["code"].toString().toUpper().toStdString());
    else if (action == "leave") coop.leave();
    else if (action == "paste_text") coopPaste(c["text"].toString());   // tests: Paste with this as the clipboard
    else if (action == "pretend_partner_free") coop.pretendPartnerFree = c["on"].toBool();   // tests: start battles together regardless
    else if (action == "trainer_battle") coop.testTrainer = (u16)c["trainer"].toInt();   // tests: as if this trainer spotted us
    else if (action == "wild_together")   // tests: a wild battle that becomes one together when the partner is near
        coop.requestTestWildTogether((u16)c["species"].toInt(504), (u16)c["level"].toInt(5));
    else if (action == "vs_ask") coop.askVs(!c.contains("level50") || c["level50"].toBool());   // Engine 5: as the page's VS battle
    else if (action == "vs_answer")
    {
        if (!coop.incomingVs().pending) return "no VS challenge waiting";
        coop.answerVs(c["accept"].toBool());
    }
    else if (action == "settings")
    {
        CoopSession::Status cs = coop.status();
        if (!cs.host) return "only the host changes the settings";
        CoopSession::Settings st = cs.settings;
        if (c.contains("wild_together")) st.wildTogether = c["wild_together"].toBool();
        if (c.contains("roller")) st.roller = c["roller"].toInt();
        if (c.contains("trainers_together")) st.trainersTogether = c["trainers_together"].toBool();
        coop.setSettings(st);
    }
    else return "unknown co-op action " + action;
    return QString();
}

// --- the co-op page (feature menu -> Co-op) ---------------------------------------------------
//
// Not in a room: Create room (we become its host) / Join room (type its code). In a room: its code
// and who's the host, the room's settings (only the host can change them; both games follow them:
// docs/COOP.md "Rooms"), Leave room.

static const char* const RoomCodeLetters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // coop_protocol::ROOM_CODE_LETTERS

std::vector<BattlePanel::CoopItem> BattlePanel::coopItems()
{
    std::vector<CoopItem> items;
    if (coopView == 1)
    {
        for (const char* c = RoomCodeLetters; *c; c++) items.push_back({CoopKey, QString(QChar(*c)), "", coopCode.size() < 4, QChar(*c)});
        items.push_back({CoopDelete, "Delete", "", !coopCode.isEmpty()});
        // after Join by address with nothing typed yet: Create room there (a relay at that address:
        // we become its host); with a code it's Join (2026-12-05, the lead: a relay over the internet
        // without editing coop.txt)
        const bool create = !coopManualAddr.empty() && coopCode.isEmpty();
        items.push_back({CoopDoJoin, create ? "Create room" : "Join", "", create || coopCode.size() == 4});
        items.push_back({CoopBack, "Back", ""});
        return items;
    }
    if (coopView == 3)   // the address keypad: 1-9, ".", 0, ":", then Delete / Next / Back
    {
        for (const char* c = "123456789.0:"; *c; c++) items.push_back({CoopAddrKey, QString(QChar(*c)), "", coopAddr.size() < 21, QChar(*c)});
        items.push_back({CoopAddrPaste, "Paste", ""});   // (a row of its own, the keypad's width)
        items.push_back({CoopAddrDelete, "Delete", "", !coopAddr.isEmpty()});
        items.push_back({CoopAddrNext, "Next", "", coopAddr.count('.') == 3});
        items.push_back({CoopBack, "Back", ""});
        return items;
    }
    if (coopView == 2)   // games nearby: one row each, then Join by address / Back
    {
        for (size_t i = 0; i < coopGames.size() && i < 5; i++)
        {
            const CoopSession::LanGame& g = coopGames[i];
            QString ip = QString::fromStdString(g.address).section(':', 0, 0);
            bool full = g.maxPlayers && g.players >= g.maxPlayers;
            QString value = !g.compatible ? QString("needs another version")
                          : full ? QString("full")
                          : QString("room %1  ·  %2/%3  ·  %4").arg(QString::fromStdString(g.room)).arg(g.players).arg(g.maxPlayers).arg(ip);
            CoopItem it{CoopLanJoin, QString::fromStdString(g.name) + "'s game", value, g.compatible && !full};
            it.index = int(i);
            items.push_back(it);
        }
        items.push_back({CoopAddress, "Join by address", ""});
        items.push_back({CoopBack, "Back", ""});
        return items;
    }
    CoopSession::Status cs = coop.status();
    if (cs.phase == CoopSession::Connected)
    {
        const CoopSession::Settings& st = cs.settings;
        static const char* rollers[3] = {"Host", "Partner", "Either player"};
        items.push_back({CoopWild, "Wild battles together", st.wildTogether ? "On" : "Off", cs.host});
        items.push_back({CoopRoller, "Who starts wild battles", rollers[std::clamp(st.roller, 0, 2)], cs.host && st.wildTogether});
        items.push_back({CoopTrainers, "Trainer battles together", st.trainersTogether ? "On" : "Off", cs.host});
        items.push_back({CoopFF, "Fast forward", "The host's", false});
        // Engine 5: VS battles (both games need battles on the engine; the room's host runs them)
        CoopSession::VsAsk vs = coop.incomingVs();
        if (vs.pending)
        {
            items.push_back({CoopVsAccept, QString("Accept %1's VS battle").arg(QString::fromStdString(vs.name)), vs.level50 ? "Lv. 50" : ""});
            items.push_back({CoopVsDecline, "Decline the VS battle", ""});
        }
        else if (!cs.peers.empty())
            items.push_back({CoopVs, QString("VS battle with %1").arg(QString::fromStdString(cs.peers[0].name)),
                             coop.vsAsked() ? "Asked\u2026" : coop.engineTogether() ? "Lv. 50" : coop.togetherRoute() == 2 ? "Waiting\u2026" : "Needs a game update",
                             coop.engineTogether() && !coop.vsAsked()});
        if (cs.lanHost && cs.hostPort > 0)
        {
            // copy what a friend types into Join by address (docs/COOP.md "Play over the internet")
            if (!cs.lanAddress.empty())
                items.push_back({CoopCopyWifi, "Copy Wi-Fi address", QString::fromStdString(cs.lanAddress) + ":" + QString::number(cs.hostPort)});
            if (!cs.tailAddress.empty())
                items.push_back({CoopCopyTail, "Copy Tailscale address", QString::fromStdString(cs.tailAddress) + ":" + QString::number(cs.hostPort)});
        }
        items.push_back({CoopLeave, cs.lanHost ? "Stop hosting" : "Leave room", ""});
    }
    else if (cs.phase == CoopSession::Connecting) items.push_back({CoopCancel, "Cancel", ""});
    else
    {
        // on the same Wi-Fi, no server: one hosts, the other finds it (docs/COOP.md "Local co-op")
        items.push_back({CoopHostLan, "Host a game on this Wi-Fi", ""});
        items.push_back({CoopNearby, "Games nearby", ""});
        items.push_back({CoopAddress, "Join by address", ""});
        // through a relay (coop.txt's address: over the internet, or one on this computer)
        items.push_back({CoopCreate, "Create room on the relay", ""});
        items.push_back({CoopJoin, "Join room on the relay", ""});
    }
    items.push_back({CoopClose, "Close", ""});
    return items;
}

// Joins a game found nearby: its address and room code, nothing typed.
void BattlePanel::coopJoinGame(const CoopSession::LanGame& g)
{
    std::string address, name;
    coopConfig(address, name);
    coop.join(g.address, name, g.room);
    coopView = 0; coopCursor = 0; coopManualAddr.clear();
}

// What Paste takes from the clipboard (spaces and a trailing newline trimmed): "a.b.c.d" or
// "a.b.c.d:port", each part 0-255, the port 1-65535; anything else = "" (nothing pasted).
QString BattlePanel::CoopPastedAddress(const QString& clip)
{
    const QString t = clip.trimmed();
    static const QRegularExpression re(QStringLiteral("^(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})(?::(\\d{1,5}))?$"));
    const QRegularExpressionMatch m = re.match(t);
    if (!m.hasMatch()) return {};
    for (int i = 1; i <= 4; i++)
        if (m.captured(i).toInt() > 255) return {};
    if (m.lastCapturedIndex() >= 5 && !m.captured(5).isEmpty())
    {
        const int port = m.captured(5).toInt();
        if (port < 1 || port > 65535) return {};
    }
    return t;
}

// Paste on the address keypad: the clipboard's address, or a notice (CoopPastedAddress).
void BattlePanel::coopPaste(const QString& clip)
{
    const QString addr = CoopPastedAddress(clip);
    if (addr.isEmpty()) { coop.notice("That isn't an address like 12.34.56.78:7777"); return; }
    coopAddr = addr;
    const std::vector<CoopItem> items = coopItems();
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].action == CoopAddrNext) coopCursor = int(i);   // on Next
}

void BattlePanel::coopActivate(int index, int dir)
{
    std::vector<CoopItem> items = coopItems();
    if (index < 0 || index >= int(items.size()) || !items[index].enabled) return;
    const CoopItem& it = items[index];
    CoopSession::Status cs = coop.status();
    CoopSession::Settings st = cs.settings;
    std::string address, name;
    switch (it.action)
    {
    case CoopCreate: coopConfig(address, name); coop.join(address, name, ""); coopCursor = 0; break;
    case CoopJoin: coopView = 1; coopCode.clear(); coopManualAddr.clear(); coopCursor = 0; break;
    case CoopCopyWifi: case CoopCopyTail:
        // the host's address and port, as typed into Join by address
        QGuiApplication::clipboard()->setText(it.value);
        coopCopied = it.action == CoopCopyTail ? 2 : 1;
        coopCopiedAt = QDateTime::currentMSecsSinceEpoch();
        break;
    case CoopCancel: case CoopLeave: coop.leave(); coopCursor = 0; break;
    case CoopClose: coopOpen = false; break;
    case CoopVs: coop.askVs(true); break;
    case CoopVsAccept: coop.answerVs(true); coopOpen = false; break;
    case CoopVsDecline: coop.answerVs(false); break;
    case CoopWild: st.wildTogether = !st.wildTogether; coop.setSettings(st); break;
    case CoopRoller: st.roller = (st.roller + (dir < 0 ? 2 : 1)) % 3; coop.setSettings(st); break;
    case CoopTrainers: st.trainersTogether = !st.trainersTogether; coop.setSettings(st); break;
    case CoopFF: break;
    case CoopKey: if (coopCode.size() < 4) coopCode += it.key; break;
    case CoopDelete: coopCode.chop(1); break;
    case CoopDoJoin:
        coopConfig(address, name);
        coop.join(coopManualAddr.empty() ? address : coopManualAddr, name, coopCode.toStdString());   // (no code = create)
        coopView = 0; coopCursor = 0; coopManualAddr.clear();
        break;
    case CoopBack: coopView = 0; coopCursor = 0; coopManualAddr.clear(); break;
    case CoopHostLan: coopConfig(address, name); coop.host(name); coopCursor = 0; break;
    case CoopNearby: coopView = 2; coopCursor = 0; coopGames.clear(); coopGamesAge = 0; break;
    case CoopAddress: coopView = 3; coopAddr.clear(); coopCursor = 0; break;
    case CoopLanJoin:
        if (it.index >= 0 && it.index < int(coopGames.size())) coopJoinGame(coopGames[it.index]);
        break;
    case CoopAddrKey: if (coopAddr.size() < 21) coopAddr += it.key; break;
    case CoopAddrDelete: coopAddr.chop(1); break;
    case CoopAddrPaste:
        // the clipboard, if it holds an IPv4 address with or without a port (1-65535): what a friend
        // copied from their Co-op page or sent in a message (2026-12-05, the lead). The clipboard
        // is the GUI thread's: a controller's A (the emulator thread, with the panel's lock held)
        // reads it there later, never waiting for it (that could deadlock with a paint)
        if (QThread::currentThread() == qApp->thread()) coopPaste(QGuiApplication::clipboard()->text());
        else
            QMetaObject::invokeMethod(qApp, [this]() {
                const QString text = QGuiApplication::clipboard()->text();
                std::lock_guard<std::mutex> lock(mutex);
                coopPaste(text);
                stateVersion++;
            }, Qt::QueuedConnection);
        break;
    case CoopAddrNext:
    {
        // the host's address; then its room code (filled in by itself if the game answers us)
        QString ip = coopAddr.section(':', 0, 0), port = coopAddr.section(':', 1, 1);
        coopManualAddr = (ip + ":" + (port.isEmpty() ? QString("7777") : port)).toStdString();
        coop.findStart();
        coop.probe(ip.toStdString());
        coopView = 1; coopCode.clear(); coopCursor = 0;
        break;
    }
    }
    stateVersion++;
}

// Engine 11: the last engine battles on their own (no RAM dumps): <ROM dir>/debug/<date>-<time>-battle/
// battle-N.json (docs/BATTLE_ENGINE.md "Engine 11"; analyze.py shows them, `make replay R=` plays them)
void BattlePanel::saveBattleLog()
{
    const int id = inst ? inst->getInstanceID() : 0;
    std::string dir = IronDebug::NewFolder("battle");
    int n = dir.empty() ? -1 : IronEngine::SaveBattleLogs(dir);
    IronDebug::Event(id, "engine", "battle log: %d battle(s) saved to %s", n, dir.c_str());
    coop.notice(n > 0 ? "Battle log saved" : n == 0 ? "No engine battles to save yet" : "Couldn't save the battle log");
}

void BattlePanel::saveReport(const char* why)
{
    const int id = inst ? inst->getInstanceID() : 0;
    // what the panel reads (the flight recorder's last lines): in battle, which Pokemon it thinks
    // is choosing and where it found that, for reports like "the moves were another Pokemon's"
    if (state.inBattle)
        IronDebug::Event(id, "panel", "report: choosing species %u (chooser %u, mode %d) rec0 %08x ourActive %08x %08x "
                         "frontTable %08x pokeCon %08x (client %d, style %d) battleMailbox %08x ourParty %08x moves %u %u %u %u",
                         unsigned(state.species), unsigned(state.chooser), int(state.mode), rec0, ourActive[0], ourActive[1], frontTable, mbPokeCon,
                         mbMyClient, mbStyle, btlMb, ourParty, unsigned(state.moves[0].id),
                         unsigned(state.moves[1].id), unsigned(state.moves[2].id), unsigned(state.moves[3].id));
    std::string dir = IronDebug::Report(id, "manual", why);
    coop.notice(dir.empty() ? "Couldn't save a debug report" : "Debug report saved");
    reportNoteOk = !dir.empty();
    reportNoteText = reportNoteOk ? "Report saved" : "Couldn't save the report";
    reportNoteUntil = QDateTime::currentMSecsSinceEpoch() + 2500;
    stateVersion++;
}

void BattlePanel::captureFrames()
{
    IronControl::Capture(120);   // 2 s
    reportNoteOk = true;
    reportNoteText = "Capturing 2 s of frames...";
    reportNoteUntil = QDateTime::currentMSecsSinceEpoch() + 2500;
    stateVersion++;
}

void BattlePanel::noteFrames(bool ok, int frames, const std::string& dir)
{
    std::lock_guard<std::mutex> lock(mutex);
    reportNoteOk = ok;
    const bool video = dir.size() > 4 && dir.compare(dir.size() - 4, 4, ".mp4") == 0;   // a recording (F9)
    if (video) reportNoteText = QString("Video saved (%1 s)").arg(frames / 30.0, 0, 'f', 1);
    else reportNoteText = ok ? QString("Saved %1 frames").arg(frames) : QString("Couldn't save the frames");
    reportNoteUntil = QDateTime::currentMSecsSinceEpoch() + 4000;
    stateVersion++;
}

bool BattlePanel::typeKey(const QString& text, int qtKey)
{
    if (qtKey == Qt::Key_F11)   // save a debug report (IronDebug.h)
    {
        std::lock_guard<std::mutex> lock(mutex);
        saveReport("the player pressed F11");
        return true;
    }
#ifndef IRON_RELEASE   // (the player build: no recording or frame capture; F11's report stays)
    if (qtKey == Qt::Key_F9)   // start / stop a video recording (IronControl::ToggleRecording)
    {
        std::lock_guard<std::mutex> lock(mutex);
        IronControl::ToggleRecording();
        reportNoteOk = true;
        reportNoteText = "Recording video: F9 again to stop";
        reportNoteUntil = QDateTime::currentMSecsSinceEpoch() + 2500;
        stateVersion++;
        return true;
    }
    if (qtKey == Qt::Key_F10)   // capture the next 2 s of frames (IronControl::Capture)
    {
        std::lock_guard<std::mutex> lock(mutex);
        captureFrames();
        return true;
    }
#endif
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (menus.typeKey(text, qtKey)) return true;         // our menu screens: Esc, digits
        if (newGame.typeKey(text, qtKey)) return true;       // the setup page: 1-4, arrows, Space, Enter
        if (teamPreview.typeKey(text, qtKey)) return true;   // Pick four: 1-6, Enter, Backspace
        if (caught.typeKey(text, qtKey, textUI)) return true;   // the caught screen: the nickname
        if (coopOpen && coopView == 1)
        {
            QString t = text.toUpper();
            if (qtKey == Qt::Key_Backspace) coopCode.chop(1);
            else if ((qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) && (coopCode.size() == 4 || (coopCode.isEmpty() && !coopManualAddr.empty())))
            {
                std::string address, name;
                coopConfig(address, name);
                coop.join(coopManualAddr.empty() ? address : coopManualAddr, name, coopCode.toStdString());
                coopView = 0; coopCursor = 0; coopManualAddr.clear();
            }
            else if (qtKey == Qt::Key_Escape) { coopView = 0; coopCursor = 0; coopManualAddr.clear(); }
            else if (t.size() == 1 && strchr(RoomCodeLetters, t[0].toLatin1()) && t[0].toLatin1() && coopCode.size() < 4) coopCode += t[0];
            else return false;
            stateVersion++;
            return true;
        }
        if (coopOpen && coopView == 3)   // the address: digits, dots, a colon
        {
            if (qtKey == Qt::Key_Backspace) coopAddr.chop(1);
            else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter)
            {
                std::vector<CoopItem> items = coopItems();
                for (size_t i = 0; i < items.size(); i++)
                    if (items[i].action == CoopAddrNext) coopActivate(int(i), +1);
            }
            else if (qtKey == Qt::Key_Escape) { coopView = 0; coopCursor = 0; }
            else if (text.size() == 1 && QString("0123456789.:").contains(text[0]) && coopAddr.size() < 21) coopAddr += text[0];
            else return false;
            stateVersion++;
            return true;
        }
    }
    return textUI.typeKey(text, qtKey);
}

void BattlePanel::paintCoopPage(QPainter& p, int winW, int winH)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, winW, winH), QColor(12, 13, 19, 205));
    QRect card = PhoneLayout() ? PhoneCard(TouchControls::FullArea(winW, winH).toRect()) : QRect(winW * 0.18, winH * 0.08, winW * 0.64, winH * 0.84);
    PanelStyle::DuoCard(p, card, winH * 0.03);
    // (a colour direction for Duotone's own row, developer mock-ups: MenuStyle::OwnColours)
    QColor coopRing = PanelStyle::Duo::Pink, coopMain(52, 168, 112), coopHead = Qt::white;
    if (MenuStyle::OwnPalette() != 0)
    {
        const MenuStyle::OwnTone o = MenuStyle::OwnColours(2, MenuStyle::CurrentRosa());
        coopRing = o.bright;
        coopHead = o.bright;
        coopMain = QColor::fromRgbF(o.dark.redF() * 0.6 + o.bright.redF() * 0.4, o.dark.greenF() * 0.6 + o.bright.greenF() * 0.4, o.dark.blueF() * 0.6 + o.bright.blueF() * 0.4);
    }
    const int unit = winH / 22;
    QFont font = p.font();
    PanelStyle::SetGameFont(font, unit);
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(card.x(), card.y() + unit * 0.4, card.width(), unit * 1.4), Qt::AlignCenter,
                             coopView == 1 ? "JOIN A ROOM" : coopView == 2 ? "GAMES NEARBY" : coopView == 3 ? "JOIN BY ADDRESS" : "CO-OP", coopHead);

    CoopSession::Status cs = coop.status();
    std::vector<CoopItem> items = coopItems();
    coopRects.assign(items.size(), QRect());
    if (coopCursor >= int(items.size())) coopCursor = 0;
    auto highlight = [&](const QRect& r, qreal radius) {
        QPainterPath hl;
        hl.addRoundedRect(QRectF(r).adjusted(-5, -5, 5, 5), radius + 5, radius + 5);
        p.setPen(QPen(coopRing, 5));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hl);
    };
    // the line under the title: the room, or what happened (a host: two more lines, the addresses to type and the port note)
    QString info, infoLine2, infoLine3;
    if (coopView == 1)
        info = coopManualAddr.empty() ? QString("Type the code your friend sees on their Co-op page")
                                      : QString("The room code at %1 (port %2; fills in by itself if the game answers), or Create room there").arg(QString::fromStdString(coopManualAddr)).arg(QString::fromStdString(coopManualAddr).section(':', 1, 1));
    else if (coopView == 2)
        info = coopGames.empty() ? QString("Looking for games on this Wi-Fi%1").arg(QString(".").repeated(int(1 + (QDateTime::currentMSecsSinceEpoch() / 500) % 3)))
                                 : QString("Tap a game to join it");
    else if (coopView == 3) info = "Type the address the host sees on their Co-op page";
    else if (cs.phase == CoopSession::Connected && cs.lanHost)
    {
        QString who = cs.peers.empty() ? QString("waiting for players%1").arg(QString(".").repeated(int(1 + (QDateTime::currentMSecsSinceEpoch() / 500) % 3)))
                                       : QString::fromStdString(cs.peers[0].name) + " is here";
        info = QString("Room %1  ·  %2").arg(QString::fromStdString(cs.room)).arg(who);
        // the addresses a friend types, with the port (not always 7777: a relay may hold it)
        const QString port = QString::number(cs.hostPort);
        QStringList where;
        where << (cs.lanAddress.empty() ? QString("no Wi-Fi address") : QString("Wi-Fi %1:%2").arg(QString::fromStdString(cs.lanAddress)).arg(port));
        if (!cs.tailAddress.empty()) where << QString("over the internet (Tailscale) %1:%2").arg(QString::fromStdString(cs.tailAddress)).arg(port);
        infoLine2 = where.join("  ·  ");
        if (cs.portMoved) infoLine3 = QString("Port 7777 is in use, so this game hosts on port %1").arg(port);
    }
    else if (cs.phase == CoopSession::Connected)
    {
        QString who = cs.peers.empty() ? QString("waiting for a friend to join") : QString::fromStdString(cs.peers[0].name) + " is here";
        info = QString("Room %1  ·  %2  ·  %3").arg(QString::fromStdString(cs.room))
                   .arg(cs.host ? "you're the host" : "you joined").arg(who);
    }
    else if (cs.phase != CoopSession::Off) info = QString::fromStdString(cs.message);
    else info = "Same Wi-Fi: one of you hosts, the other finds it under Games nearby";
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.62)));
    p.setFont(font);
    QRect infoRect(card.x() + unit, card.y() + unit * 1.8, card.width() - 2 * unit, unit * 1.1);
    PanelStyle::OutlinedText(p, infoRect, Qt::AlignCenter, info, QColor(200, 240, 220));
    if (!infoLine2.isEmpty())
    {
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(infoRect.x(), infoRect.bottom() - unit * 0.1, infoRect.width(), unit * 0.8), Qt::AlignCenter, infoLine2, QColor(255, 224, 120));
        if (!infoLine3.isEmpty())
            PanelStyle::OutlinedText(p, QRect(infoRect.x(), infoRect.bottom() + unit * 0.65, infoRect.width(), unit * 0.8), Qt::AlignCenter, infoLine3, QColor(255, 190, 160));
        PanelStyle::SetGameFont(font, unit);
        p.setFont(font);
    }

    QRect body = card.adjusted(unit, unit * (infoLine2.isEmpty() ? 3.2 : infoLine3.isEmpty() ? 3.7 : 4.4), -unit, -unit * 1.8);
    if ((coopView == 1 || coopView == 3) && PhoneLayout())
    {
        // a phone: the keys get the right of the card at full height (they were ~30 units tall
        // under the code), what's typed and Delete / Join / Back stacked on the left
        const int gap = std::max(6, unit / 2);
        const QRect left(body.x(), body.y(), int(body.width() * 0.32), body.height());
        const QRect right(left.right() + 1 + unit, body.y(), body.right() - left.right() - unit, body.height());
        const int eh = int(unit * 2.4);
        if (coopView == 1)   // the code so far: four boxes
        {
            const int bw = std::min(int(unit * 2.4), (left.width() - 3 * gap) / 4);
            const int x0 = left.center().x() - (4 * bw + 3 * gap) / 2;
            PanelStyle::SetGameFont(font, int(unit * 1.4));
            p.setFont(font);
            for (int k = 0; k < 4; k++)
            {
                QRect b(x0 + k * (bw + gap), left.y(), bw, eh);
                PanelStyle::GameButton(p, b, k == coopCode.size() ? QColor(90, 150, 120) : QColor(60, 72, 70), unit * 0.3);
                if (k < coopCode.size()) PanelStyle::OutlinedText(p, b, Qt::AlignCenter, QString(coopCode[k]));
            }
        }
        else   // the address so far, its text made smaller until it fits
        {
            QRect b(left.x(), left.y(), left.width(), eh);
            PanelStyle::GameButton(p, b, QColor(60, 72, 70), unit * 0.3);
            const QString t = coopAddr.isEmpty() ? QString("192.168.1.20") : coopAddr + "_";
            int px = int(unit * 1.4);
            for (; px > 10; px--)
            {
                PanelStyle::SetGameFont(font, px);
                if (QFontMetrics(font).horizontalAdvance(t) <= b.width() - unit) break;
            }
            p.setFont(font);
            PanelStyle::OutlinedText(p, b, Qt::AlignCenter, t, coopAddr.isEmpty() ? QColor(130, 140, 150) : Qt::white);
        }
        const int cols = coopView == 1 ? 8 : 3;
        const int keys = int(items.size()) - 3, rows = (keys + cols - 1) / cols;
        const int kh = std::min(int(unit * 2.8), (right.height() - (rows - 1) * gap) / rows);
        const int kw = std::min(int(unit * 5), (right.width() - (cols - 1) * gap) / cols);
        const int kx = right.center().x() - (cols * kw + (cols - 1) * gap) / 2;
        PanelStyle::SetGameFont(font, std::max(12, int(std::min(kh, kw) * 0.5)));
        p.setFont(font);
        for (int k = 0; k < keys; k++)
        {
            QRect r(kx + (k % cols) * (kw + gap), right.y() + (k / cols) * (kh + gap), kw, kh);
            if (items[k].action == CoopAddrPaste) r.setWidth(cols * kw + (cols - 1) * gap);   // (the keypad's width)
            coopRects[k] = r;
            PanelStyle::GameButton(p, r, QColor(72, 96, 152), std::min(kh, kw) * 0.25, items[k].enabled);
            PanelStyle::OutlinedText(p, r, Qt::AlignCenter, items[k].label, items[k].enabled ? Qt::white : QColor(150, 150, 160));
            if (k == coopCursor) highlight(r, std::min(kh, kw) * 0.25);
        }
        // Delete / Join (Next) / Back, under what's typed
        const int top = left.y() + eh + unit, bh2 = std::min(int(unit * 2.6), (left.bottom() - top - 2 * gap) / 3);
        static const QColor btnCols[3] = {QColor(150, 90, 80), QColor(52, 168, 112), QColor(96, 104, 128)};
        PanelStyle::SetGameFont(font, std::max(12, int(bh2 * 0.4)));
        p.setFont(font);
        for (int k = 0; k < 3; k++)
        {
            QRect r(left.x(), top + k * (bh2 + gap), left.width(), bh2);
            coopRects[keys + k] = r;
            PanelStyle::GameButton(p, r, btnCols[k], bh2 * 0.3, items[keys + k].enabled);
            PanelStyle::OutlinedText(p, r, Qt::AlignCenter, items[keys + k].label, items[keys + k].enabled ? Qt::white : QColor(150, 150, 160));
            if (keys + k == coopCursor) highlight(r, bh2 * 0.3);
        }
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.4, card.width(), unit), Qt::AlignCenter,
                                 "Tap the keys    B: back", QColor(220, 220, 230));
        p.restore();
        return;
    }
    if (coopView == 1 || coopView == 3)
    {
        const int bw = unit * 2, bh = int(unit * 2.4), gap = unit / 2;
        PanelStyle::SetGameFont(font, int(unit * 1.4));
        p.setFont(font);
        if (coopView == 1)   // the code so far: four boxes
        {
            int x0 = body.center().x() - (4 * bw + 3 * gap) / 2;
            for (int k = 0; k < 4; k++)
            {
                QRect b(x0 + k * (bw + gap), body.y(), bw, bh);
                PanelStyle::GameButton(p, b, k == coopCode.size() ? QColor(90, 150, 120) : QColor(60, 72, 70), unit * 0.3);
                if (k < coopCode.size()) PanelStyle::OutlinedText(p, b, Qt::AlignCenter, QString(coopCode[k]));
            }
        }
        else   // the address so far, in one wide box
        {
            QRect b(body.center().x() - unit * 8, body.y(), unit * 16, bh);
            PanelStyle::GameButton(p, b, QColor(60, 72, 70), unit * 0.3);
            PanelStyle::OutlinedText(p, b, Qt::AlignCenter, coopAddr.isEmpty() ? QString("192.168.1.20") : coopAddr + "_",
                                     coopAddr.isEmpty() ? QColor(130, 140, 150) : Qt::white);
        }
        // the keys: 8 a row (letters) or 3 (the number pad)
        const int cols = coopView == 1 ? 8 : 3;
        const int keys = int(items.size()) - 3, rows = (keys + cols - 1) / cols;   // (the address pad: Paste alone on its row)
        QRect grid(body.x(), body.y() + bh + unit, body.width(), body.height() - bh - unit * 2 - int(unit * 1.8));
        if (coopView == 3) grid = QRect(body.center().x() - unit * 7, grid.y(), unit * 14, grid.height());
        const int kw = (grid.width() - (cols - 1) * gap) / cols, kh = std::min(int(unit * 1.8), (grid.height() - (rows - 1) * gap) / rows);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(kh * 0.5)));
        p.setFont(font);
        for (int k = 0; k < keys; k++)
        {
            QRect r(grid.x() + (k % cols) * (kw + gap), grid.y() + (k / cols) * (kh + gap), kw, kh);
            if (items[k].action == CoopAddrPaste) r.setWidth(cols * kw + (cols - 1) * gap);   // (the keypad's width)
            coopRects[k] = r;
            PanelStyle::GameButton(p, r, QColor(72, 96, 152), kh * 0.25, items[k].enabled);
            PanelStyle::OutlinedText(p, r, Qt::AlignCenter, items[k].label, items[k].enabled ? Qt::white : QColor(150, 150, 160));
            if (k == coopCursor) highlight(r, kh * 0.25);
        }
        // Delete / Join / Back
        const int y = grid.y() + rows * (kh + gap) + unit / 2, w3 = (body.width() - 2 * gap) / 3;
        static const QColor btnCols[3] = {QColor(150, 90, 80), QColor(52, 168, 112), QColor(96, 104, 128)};
        for (int k = 0; k < 3; k++)
        {
            QRect r(body.x() + k * (w3 + gap), y, w3, kh);
            coopRects[keys + k] = r;
            PanelStyle::GameButton(p, r, btnCols[k], kh * 0.3, items[keys + k].enabled);
            PanelStyle::OutlinedText(p, r, Qt::AlignCenter, items[keys + k].label, items[keys + k].enabled ? Qt::white : QColor(150, 150, 160));
            if (keys + k == coopCursor) highlight(r, kh * 0.3);
        }
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.4, card.width(), unit), Qt::AlignCenter,
                                 coopView == 1 ? "Keyboard or tap: letters    Backspace: delete    Enter: join    B / Esc: back"
                                               : "Keyboard or tap: numbers    Backspace: delete    Enter: next    B / Esc: back", QColor(220, 220, 230));
        p.restore();
        return;
    }
    // rows (settings: value with arrows) and buttons
    const int n = int(items.size());
    int rh = std::min(int(unit * 2.2), body.height() / std::max(n, 4) - unit / 3);
    // a phone: the buttons two to a row (settings and games keep a whole row), the rows as tall as
    // fit (they were ~36 units: six rows of buttons one under another)
    std::vector<QRect> phoneRects;
    if (PhoneLayout())
    {
        auto wide = [&](const CoopItem& it) {
            return it.action == CoopWild || it.action == CoopRoller || it.action == CoopTrainers || it.action == CoopFF || it.action == CoopLanJoin
                || it.action == CoopCopyWifi || it.action == CoopCopyTail;
        };
        std::vector<std::pair<int, int>> place;   // item -> (row, column: -1 whole row, 0 / 1 half)
        int row = 0;
        for (int i = 0; i < n; i++)
        {
            if (wide(items[i])) { place.push_back({row++, -1}); continue; }
            const bool pair = i + 1 < n && !wide(items[i + 1]);
            if (pair) { place.push_back({row, 0}); place.push_back({row++, 1}); i++; }
            else place.push_back({row++, -1});
        }
        const int gap = unit / 3;
        rh = std::min(int(unit * 2.6), (body.height() - (row - 1) * gap) / std::max(1, row));
        const int hw = (body.width() - unit) / 2;
        for (int i = 0; i < n; i++)
        {
            const auto [rw, col] = place[i];
            const int y = body.y() + rw * (rh + gap);
            const bool lone = col < 0 && !wide(items[i]);
            phoneRects.push_back(col < 0 ? (lone ? QRect(body.center().x() - hw / 2, y, hw, rh) : QRect(body.x(), y, body.width(), rh))
                                         : QRect(body.x() + col * (hw + unit), y, hw, rh));
        }
    }
    for (int i = 0; i < n; i++)
    {
        const CoopItem& it = items[i];
        QRect r(body.x(), body.y() + i * (rh + unit / 3), body.width(), rh);
        bool isSetting = it.action == CoopWild || it.action == CoopRoller || it.action == CoopTrainers || it.action == CoopFF;
        const bool isGame = it.action == CoopLanJoin || it.action == CoopCopyWifi || it.action == CoopCopyTail;   // a game nearby: its host's name, then room, players, address
        if (!isSetting && !isGame) r = QRect(body.center().x() - unit * 7, r.y(), unit * 14, rh);
        if (!phoneRects.empty()) r = phoneRects[i];
        coopRects[i] = r;
        QColor col = isSetting ? QColor(72, 96, 152) : isGame ? coopMain
                   : it.action == CoopLeave || it.action == CoopCancel ? QColor(170, 80, 70)
                   : it.action == CoopClose || it.action == CoopBack ? QColor(96, 104, 128) : coopMain;
        PanelStyle::GameButton(p, r, it.enabled ? col : QColor(70, 72, 84), rh * 0.3, it.enabled);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(rh * 0.38)));
        p.setFont(font);
        QRect in = r.adjusted(rh * 0.4, 0, -rh * 0.4, 0);
        const QColor text = it.enabled ? Qt::white : QColor(170, 170, 180);
        if (isSetting)
        {
            PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, it.label, text);
            QString v = it.enabled ? QString("◀  %1  ▶").arg(it.value) : it.value;
            PanelStyle::OutlinedText(p, in, Qt::AlignRight | Qt::AlignVCenter, v, it.enabled ? QColor(255, 224, 120) : QColor(190, 190, 200));
        }
        else if (isGame)
        {
            PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, it.label, text);
            const bool copied = (it.action == CoopCopyWifi && coopCopied == 1) || (it.action == CoopCopyTail && coopCopied == 2);
            PanelStyle::OutlinedText(p, in, Qt::AlignRight | Qt::AlignVCenter, copied ? QString("Copied") : it.value,
                                     copied ? QColor(255, 224, 120) : it.enabled ? QColor(210, 240, 225) : QColor(255, 180, 160));
        }
        else PanelStyle::OutlinedText(p, r, Qt::AlignCenter, it.label, text);
        if (i == coopCursor) highlight(r, rh * 0.3);
    }
    QString hint = coopView == 2 ? "Same Wi-Fi only    Not listed? Join by address    B: back"
                 : cs.phase == CoopSession::Connected && cs.lanHost ? "Friends on this Wi-Fi find you under Games nearby    B: close"
                 : cs.phase == CoopSession::Connected && !cs.host ? "Only the host can change the room's settings    B: close"
                 : "Up/Down: choose    Left/Right or tap: change    B: close";
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.4, card.width(), unit), Qt::AlignCenter, hint, QColor(220, 220, 230));
    p.restore();
}

bool BattlePanel::takeTouchScreenClose()
{
    std::lock_guard<std::mutex> lock(mutex);
    bool r = touchCloseReq;
    touchCloseReq = false;
    return r;
}

bool BattlePanel::takeTouchScreenToggle()
{
    std::lock_guard<std::mutex> lock(mutex);
    bool r = touchToggleReq;
    touchToggleReq = false;
    return r;
}

void BattlePanel::watchMenuKey(u32 mask)
{
    // EmuThread, the buttons as they go to the game (after the panel and the control port): X on
    // the map with no event running opens the game's field menu, which ours takes over a frame or
    // more later (the IRONMENU ask comes after the game has set up its menu's white band and dim):
    // hide them from the next frame on so the band never shows (frame() keeps them hidden until
    // fieldMenuUp(), or 30 frames if no menu of ours comes)
    std::lock_guard<std::mutex> lock(mutex);
    const bool xDown = !(mask & (1u << 10));
    static const bool off = qEnvironmentVariableIsSet("IRON_NO_MENU_PREHIDE");   // (tests: the flash back)
    if (!off && xDown && !xWasDown && state.field && !fieldEventNow && menus.wantsX() && !menus.shown())
        menuPreHide = 30;
    xWasDown = xDown;
}

void BattlePanel::gamepad(NDS* nds, u32& mask)
{
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
    std::lock_guard<std::mutex> lock(mutex);
    // Skip the title off (Settings page): L + R held while the game starts, which the game's own
    // check (src/code/save/quick_continue.cpp) reads as "show the title" (it checks at ~4 s)
    if (!skipTitle && nds->NumFrames < 600) mask &= ~((1u << 8) | (1u << 9));
    // the event editor's new debug game without Professor Juniper's introduction
    // (IRON_SKIP_INTRO=1, tools/events/debug.py): Select held while the game starts, which
    // quick_continue.cpp reads as "skip the introduction" (a new game only: Nate, a boy, and Hugh)
    if (skipIntro && nds->NumFrames < 600) mask &= ~(1u << 2);
    if (quickStart)
    {
        // A every 12 frames (held 4) through the logos, the title and Continue; nothing once
        // on the map; the player's own buttons wait meanwhile
        routeDex.update(nds, 0xFFF, state.inBattle);   // (tracks the zone: how it knows we're on the map)
        mask = 0xFFF;
        if (!routeDex.inField() && quickFrames % 12 < 4) mask &= ~BtnA;
        return;
    }
    if (xPressFrames > 0)   // openXMenu(): the game's X, held 4 frames
    {
        xPressFrames--;
        mask &= ~(1u << 10);
    }
    if (caught.shown())   // the caught screen: its keyboard (the text overlay's) or nothing; its own presses
    {
        if (caught.naming()) textUI.gamepad(mask);
        caught.pad(mask);
        lastPad = 0xFFF;
        return;
    }
    menus.pad(mask);   // our menu screens: every button is the screen's while one is up
    if (menus.shown())
    {
        mask = 0xFFF;
        lastPad = 0xFFF;
        return;
    }
    newGame.pad(mask);   // the new-game setup page: every button is the page's while it's up
    if (newGame.shown())
    {
        mask = 0xFFF;
        lastPad = 0xFFF;
        return;
    }
    teamPreview.pad(mask);   // (also notes what's held while it's not shown, so a held A doesn't pick)
    if (teamPreview.shown())   // Pick four's team preview: every button is the screen's, none the game's
    {
        mask = 0xFFF;
        lastPad = 0xFFF;
        return;
    }
    mask = affixScreens.pad(mask);   // Engine 9: on the summary L / R switch its tabs (the game never sees them)
    {
        // Engine 9: in battle L walks the affix pop-ups of the Pokemon with a rarity, then closes
        const u32 L = 1u << 9;
        if (state.inBattle && !affixInfo.empty() && !state.subMenu && !overlayVisible)
        {
            if (~mask & affixPadLast & L)
            {
                std::vector<int> ids;
                for (const Mon& m : state.targets)
                    if (m.valid && affixInfo.count(m.id) && affixInfo.at(m.id).rarity > 0) ids.push_back(m.id);
                auto at = std::find(ids.begin(), ids.end(), affixPopup);
                affixPopup = ids.empty() ? -1 : at == ids.end() ? ids.front() : (at + 1 == ids.end() ? -1 : *(at + 1));
                affixPopupOurs = false;
                for (const auto& [r, id, ours] : hpBoxRects) if (id == affixPopup) affixPopupOurs = ours;
                stateVersion++;
            }
            affixPadLast = mask;
            mask |= L;   // (the battle has no use for L)
        }
        else affixPadLast = mask;
    }
    // a tap on the battle screen: A down 2 frames, up 2. A tap on a message presses only while that
    // message is up: when it ended meanwhile (the menu came, the next message) the press is
    // dropped, so a tap through a battle's last message never picks Fight on the menu after it
    if (tapA > 2 && tapAOnMessage
        && (state.mode != Hidden || !state.showMessage || state.subMenu || state.replace || MessageHash(state) != tapAMsg))
    {
        IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "tap A dropped: its message ended (mode %d)", int(state.mode));
        tapA = 0;
    }
    if (tapA > 0) { if (tapA > 2) mask &= ~BtnA; tapA--; }
    if (placeBanner.takeButtons(mask))   // the season card (after a quick start): A moves on
    {
        mask = 0xFFF;
        lastPad = 0xFFF;
        stateVersion++;
        return;
    }
    // route Pokedex: tracks the zone every frame; while open it gets every DS button
    bool hadToast = routeDex.toastVisible();
    if (!training.active() && routeDex.update(nds, mask, state.inBattle))
    {
        mask = 0xFFF;
        lastPad = 0xFFF;
        stateVersion++;
        return;
    }
    if (routeDex.toastVisible() || hadToast) stateVersion++;   // banner fades: redraw
    // the route Pokedex's page is one of our menu screens (MenuRouteDex.cpp, screen 40)
    if (routeDex.takeOpenRequest() && menus.openLocal(40)) stateVersion++;
    if (townMapReq)   // our Town Map by itself (MenuTownMap.cpp, screen 41)
    {
        TownMap::SetMode(townMapReq == 2 ? TownMap::Fly : TownMap::Browse);
        if (!state.inBattle && routeDex.inField() && menus.openLocal(TownMap::ScreenId)) stateVersion++;
        else TownMap::SetMode(TownMap::Browse);
        townMapReq = 0;
    }
    beatenForNow(nds);   // "You've beaten Duotone - for now!" once per save after Cheren (screen 95)
    biancaDeck(nds);     // Bianca's tier deck once per save after her lesson (screen 96)
    if (creditsWant > 0)   // Options -> More -> Credits: our page (screen 51) once the game's menu has closed; else the old page
    {
        if (menus.openLocal(51)) { creditsWant = 0; stateVersion++; }
        else if (--creditsWant == 0) { settingsOpen = true; settingsTab = 4; creditsOpen = true; creditsScroll = 0; stateVersion++; }
    }
    // stat training overlay: while open it gets every DS button and the game gets none
    bool wasTraining = training.active();
    if (training.update(nds, mask, state.inBattle))
    {
        mask = 0xFFF;
        lastPad = 0xFFF;
        stateVersion++;   // animated: redraw every frame
        return;
    }
    if (wasTraining) stateVersion++;
    if (coopOpen)
    {
        u32 pressedNow = lastPad & ~mask;
        lastPad = mask;
        if (coopCopied && QDateTime::currentMSecsSinceEpoch() - coopCopiedAt > 2000) { coopCopied = 0; stateVersion++; }
        // games nearby: the list as heard now (a few times a second, so rows don't jump about)
        if (coopView == 2 && --coopGamesAge <= 0)
        {
            coopGames = coop.nearby();
            coopGamesAge = 15;
        }
        // the room code typed for an address: filled in by itself once that game answers us
        if (coopView == 1 && !coopManualAddr.empty() && coopCode.isEmpty() && --coopGamesAge <= 0)
        {
            coopGamesAge = 15;
            const std::string ip = coopManualAddr.substr(0, coopManualAddr.find(':'));
            for (const CoopSession::LanGame& g : coop.nearby())
                if (g.address.substr(0, g.address.find(':')) == ip && g.compatible)
                {
                    coopManualAddr = g.address;   // its real port too
                    coopCode = QString::fromStdString(g.room).left(4);
                    coopCursor = int(coopItems().size()) - 2;   // on Join
                    break;
                }
        }
        int n = int(coopItems().size());
        if (coopView == 1 || coopView == 3)   // the keyboards: 8 keys a row (code) or 3 (address), then Delete / Join or Next / Back
        {
            const int keys = n - 3, cols = coopView == 1 ? 8 : 3, rows = (keys + cols - 1) / cols;   // (a last row may be short: Paste)
            auto move = [&](int dx, int dy) {
                if (coopCursor < keys)
                {
                    int r = coopCursor / cols, c = coopCursor % cols;
                    if (dy > 0 && r == rows - 1) { coopCursor = keys + std::min(2, c * 3 / cols); return; }
                    r = (r + dy + rows) % rows; c = (c + dx + cols) % cols;
                    coopCursor = std::min(r * cols + c, keys - 1);
                }
                else if (dy < 0) coopCursor = std::min((rows - 1) * cols + (coopCursor - keys) * cols / 3, keys - 1);
                else if (dx) coopCursor = keys + (coopCursor - keys + dx + 3) % 3;
            };
            if (pressedNow & Up) move(0, -1);
            if (pressedNow & Down) move(0, +1);
            if (pressedNow & Left) move(-1, 0);
            if (pressedNow & Right) move(+1, 0);
            if (pressedNow & BtnA) coopActivate(coopCursor, +1);
            if (pressedNow & BtnB) { coopView = 0; coopCursor = 0; coopManualAddr.clear(); }
        }
        else if (coopView == 2)
        {
            if (pressedNow & Up) coopCursor = (coopCursor + n - 1) % n;
            if (pressedNow & Down) coopCursor = (coopCursor + 1) % n;
            if (pressedNow & BtnA) coopActivate(coopCursor, +1);
            if (pressedNow & BtnB) { coopView = 0; coopCursor = 0; }
        }
        else
        {
            if (pressedNow & Up) coopCursor = (coopCursor + n - 1) % n;
            if (pressedNow & Down) coopCursor = (coopCursor + 1) % n;
            if (pressedNow & (Left | Right | BtnA)) coopActivate(coopCursor, (pressedNow & Left) ? -1 : +1);
            if (pressedNow & BtnB) coopOpen = false;
        }
        if (coopCursor >= int(coopItems().size())) coopCursor = 0;
        stateVersion++;   // (also redraws while a room is being created / joined)
        mask = 0xFFF;   // the game gets no buttons meanwhile
        return;
    }
    if (testOpen)
    {
        u32 pressedNow = lastPad & ~mask;
        lastPad = mask;
        int n = int(testMons.size());   // rows, then Close (n)
        if (pressedNow & Up) testCursor = (testCursor + n) % (n + 1);
        if (pressedNow & Down) testCursor = (testCursor + 1) % (n + 1);
        const u32 BtnL = 1 << 9, BtnR = 1 << 8;
        const u32 BtnY = 1 << 11;
        if (testChoose >= 0)   // the "which test?" chooser takes the buttons
        {
            if (pressedNow & (Left | Right)) testChooseSel ^= 1;
            if (pressedNow & BtnA) { const int i = testChoose; testChoose = -1; startTestBattle(i, testChooseSel == 1); }
            if (pressedNow & BtnB) testChoose = -1;
            if (pressedNow) stateVersion++;
            return;
        }
        if (pressedNow & (BtnL | BtnR)) { testView ^= 1; testCol = 0; }   // Battle <-> Problems
        const int cols = testView == 0 ? 1 : 2 * TestProblems + 1;   // the button | Fight, front chips, back chips
        if (pressedNow & Left) testCol = (testCol + cols - 1) % cols;
        if (pressedNow & Right) testCol = (testCol + 1) % cols;
        if (testCol >= cols) testCol = 0;
        if (pressedNow & BtnA)
        {
            if (testCursor >= n) testOpen = false;
            else if (testView == 0) testAct(testCursor, false);
            else if (testCol == 0) startTestBattle(testCursor);
            else { testMons[testCursor].problems ^= 1u << (testCol - 1); saveTestMons(); }
        }
        if ((pressedNow & BtnY) && testView == 0 && testCursor < n) testAct(testCursor, true);   // Y: fight again
        if (pressedNow & BtnB) testOpen = false;
        if (pressedNow) stateVersion++;
        mask = 0xFFF;   // the game gets no buttons meanwhile
        return;
    }
    if (settingsOpen && creditsOpen)   // the Credits page: Up / Down scroll (held: keep going), B / A back
    {
        u32 pressedNow = lastPad & ~mask;
        lastPad = mask;
        const qreal step = (~mask & Down) ? 6 : (~mask & Up) ? -6 : 0;
        if (step != 0) creditsScroll = std::clamp<qreal>(creditsScroll + step * std::max<qreal>(1, creditsPitch / 120), 0, creditsMax);
        if (pressedNow & (BtnB | BtnA)) creditsOpen = false;
        if (pressedNow || step != 0) stateVersion++;
        mask = 0xFFF;
        return;
    }
    if (settingsOpen)
    {
        u32 pressedNow = lastPad & ~mask;
        lastPad = mask;
        const u32 BtnL = 1 << 9, BtnR = 1 << 8;
        if (pressedNow & BtnL) { settingsTab = (settingsTab + SettingsTabs - 1) % SettingsTabs; settingsCursor = 0; }
        if (pressedNow & BtnR) { settingsTab = (settingsTab + 1) % SettingsTabs; settingsCursor = 0; }
        int n = settingRowCount();
        if (pressedNow & Up) settingsCursor = (settingsCursor + n) % (n + 1);
        if (pressedNow & Down) settingsCursor = (settingsCursor + 1) % (n + 1);
        if (settingsCursor < n && (pressedNow & (Left | Right | BtnA)))
            changeSetting(settingsCursor, (pressedNow & Left) ? -1 : +1);
        else if (settingsCursor == n && (pressedNow & BtnA)) settingsOpen = false;
        if (pressedNow & BtnB) settingsOpen = false;
        if (pressedNow) stateVersion++;
        mask = 0xFFF;   // the game gets no buttons meanwhile
        return;
    }
    if (menuOpen && PhoneLayout())
    {
        // the phone menu: the D-pad walks the tiles (Up from the top row: Close), A picks, B closes;
        // the game gets no buttons meanwhile (the PC's menu leaves them to the game, as before)
        u32 pressedNow = lastPad & ~mask;
        lastPad = mask;
        const int n = menuCount(), cols = std::max(1, menuCols);   // tiles 0..n-1, Close = n
        int c = std::clamp(menuCursor, 0, n);
        if (pressedNow & Left) c = c == n ? n : (c % cols == 0 ? std::min(n - 1, c + cols - 1) : c - 1);
        if (pressedNow & Right) c = c == n ? n : (c % cols == cols - 1 || c == n - 1 ? c - c % cols : c + 1);
        if (pressedNow & Up) c = c == n ? ((n - 1) / cols) * cols : c < cols ? n : c - cols;
        if (pressedNow & Down) c = c == n ? 0 : c + cols < n ? c + cols : (c / cols < (n - 1) / cols ? n - 1 : n);
        if (c != menuCursor)
        {
            menuCursor = c;
            if (c < n)   // keep its row in view
            {
                const qreal top = (c / cols) * menuPitch, bottom = top + menuPitch;
                if (top < menuScroll) menuScroll = top;
                else if (bottom > menuScroll + menuBody.height()) menuScroll = std::min(menuMaxScroll, bottom - menuBody.height());
                menuFlingV = 0;
            }
        }
        if (pressedNow & BtnA) { if (c >= n) setMenuOpen(false); else menuActivate(menuItem(c)); }
        else if (pressedNow & BtnB) setMenuOpen(false);
        if (pressedNow) stateVersion++;
        mask = 0xFFF;
        return;
    }
    textUI.gamepad(mask);   // presses for clicks / number keys on the text overlay
    u32 pressed = lastPad & ~mask;   // active low: just pressed
    lastPad = mask;
    if (state.inBattle && (sidePanel || driveHidden))   // the Bag / Pokemon panel: the D-pad, A and B are its
    {
        if (sidePanel && !driveHidden) sidePad(pressed);
        mask |= BtnA | BtnB | Right | Left | Up | Down;
        return;
    }
    if (!state.inBattle)
    {
        for (int i = 0; i < 4; i++) { lastMove[i] = lastTarget[i] = -1; lastSpecies[i] = 0; }
    }
    if (!state.inBattle || state.mode == Hidden) { cursorMode = Hidden; cursor = -1; return; }
    int who = state.chooser & 3;
    if (state.species != lastSpecies[who])   // a different Pokemon is choosing here now
    {
        lastSpecies[who] = state.species;
        lastMove[who] = lastTarget[who] = -1;
    }
    mask |= BtnA | BtnB | Right | Left | Up | Down;   // the panel owns these while it's up

    if (state.mode == Moves && cursor >= 0 && cursor < 4) lastMoveRow = cursor;
    if (state.mode != cursorMode || who != cursorChooser)   // new screen (or Back: an earlier Pokemon's): its first usable button
    {
        cursorMode = state.mode;
        cursorChooser = who;
        padUsed = false;
        cursor = -1;
        for (int i : {0, 1, 2, 3, AllyCentre}) if (cursorUsable(i)) { cursor = i; break; }
        if (state.mode == Targets)   // prefer a foe (a triple: the centre one first)
            for (int i : {1, 0, FoeCentre}) if (cursorUsable(i)) cursor = i;
        // ...or what this Pokemon picked last turn, so A, A, A repeats it
        int last = state.mode == Moves ? lastMove[who] : state.mode == Targets ? lastTarget[who] : -1;
        if (last >= 0 && cursorUsable(last) && !(state.mode == Moves && state.moves[last].pp == 0))
            cursor = last;
    }
    int before = cursor;
    if (pressed & (BtnA | Up | Down | Left | Right)) lastInputPad = true;
    if (pressed & Up) moveCursor(0, -1);
    if (pressed & Down) moveCursor(0, 1);
    if (pressed & Left) moveCursor(-1, 0);
    if (pressed & Right) moveCursor(1, 0);
    if (pressed & BtnB && (state.mode == Moves || state.mode == Targets || (state.mode == Actions && state.canBack))) requests.push_back(ReqBack);
    else if (pressed & BtnA && cursorUsable(cursor))
    {
        if (cursor == CursorBack) requests.push_back(ReqBack);
        else if (cursor == CursorShift) requests.push_back(ReqShift);
        else if (cursor == CursorMega) requests.push_back(ReqMega);
        else requests.push_back((state.mode == Actions ? ReqAction : state.mode == Targets ? ReqTarget : ReqMove) + cursor);
    }
    if (cursor != before || state.cursor != cursor) { state.cursor = cursor; stateVersion++; }
}

bool BattlePanel::isVisible()
{
    std::lock_guard<std::mutex> lock(mutex);
    return champDemo.showing() || menus.shown() || newGame.shown() || teamPreview.shown() || caught.shown() || affixScreens.shown() || state.inBattle || loadingShown || (state.battleLoaded && (state.showMessage || !abilityTabs.empty())) || training.active() || routeDex.active() || routeDex.toastVisible()
        || textUI.isVisible() || state.field || settingsOpen || testOpen || coopOpen || titleBottom || !coopLine.isEmpty() || quickStart || quickFadeClock.isValid() || bannerClock.isValid();   // (the title screen's logo and PRESS START; the quick start's cover)
}

bool BattlePanel::wantsPoint(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (teamPreview.shown() || newGame.shown() || menus.shown() || caught.shown()) return true;   // Pick four / the setup page / our menus / the caught screen: every touch is the screen's
    if (affixScreens.shown() && affixScreens.covers(x, y)) return true;   // the summary / party affix screens (tabs; the rest does nothing)
    if (touchOverlayBand().contains(x, y)) return true;   // portrait: the touch screen's top band (close)
    if (bannerClock.isValid() && bannerRect.contains(x, y)) return true;   // the editor's banner
    if (state.field && placeBanner.hitTier(x, y)) return true;   // the place banner's NEW tier (opens the route Pokedex)
    if (state.field && placeBanner.hitCard(x, y)) return true;   // the arrival card (a tap dismisses it)
    if (placeBanner.enabled() && placeBanner.seasonCardUp()) return true;   // the season card: a tap anywhere moves on
    if (vsPromptShown && (vsAcceptRect.contains(x, y) || vsDeclineRect.contains(x, y))) return true;   // Engine 5: a VS challenge
    if (coopOpen || testOpen || routeDex.active()) return true;   // the co-op page and the lists take every tap
    if (settingsOpen) return settingsClose.contains(x, y) || [&]() {
        for (const QRect& r : settingsRows) if (r.contains(x, y)) return true;
        return false; }();
    if (state.inBattle && (sidePanel || driveHidden)) return true;   // the Bag / Pokemon panel takes every touch
    if (state.inBattle)
    {
        if (menuButtonRect.contains(x, y) || menuOpen) return true;   // the round button (Debug report)
        if (hitFF(x, y)) return true;   // >> (also while a message is up)
        if (testQuickEnd.contains(x, y) || testDrawerKnob.contains(x, y)) return true;   // a test battle's panel
        for (const QRect& r : testQuickChips) if (r.contains(x, y)) return true;
        for (const auto& [r, id, ours] : hpBoxRects)   // Engine 9: an HP box with a rarity (its affix pop-up)
            if (r.contains(x, y) && affixInfo.count(id) && affixInfo.at(id).rarity > 0) return true;
        if (state.mode == Hidden || overlayVisible || faintShown || state.subMenu) return false;
        for (int i = 0; i < 6; i++) if (hitButton(i, x, y)) return true;
        return hitBack(x, y) || hitShift(x, y) || hitMega(x, y) || nearBattleButton(x, y) >= 0;
    }
    if (state.field && !training.active() && !routeDex.active())
    {
        if (menuButtonRect.contains(x, y)) return true;
        if (menuOpen) return true;   // open menu: a tap anywhere picks or closes it
    }
    return textUI.wantsPoint(x, y);
}

bool BattlePanel::tapAnywhere()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (teamPreview.shown() || newGame.shown() || menus.shown()) return false;   // (never Confirm, never A)
    if (settingsOpen || testOpen || coopOpen || menuOpen || training.active() || routeDex.active()) return false;
    if (state.engineEnding && !overlayVisible) { pressTapA(false); return true; }   // the closing's last wait
    // (the battle's opening messages, "A wild Patrat appeared!", come while the battle code is
    // loaded but before the menu is found: inBattle is still false then, and the tap went to the
    // map's text overlay, which has no message, so nothing happened: Kanban 9m4tietj, 2026-12-02)
    if (state.inBattle || (state.battleLoaded && state.showMessage))
    {
        if (state.mode != Hidden || overlayVisible || faintShown || state.subMenu || !state.showMessage) return false;
        pressTapA(true);
        return true;
    }
    return textUI.tapAnywhere();
}

// A hash of the battle message shown (pressTapA: is it still the one tapped?)
u32 BattlePanel::MessageHash(const State& s)
{
    u32 h = 2166136261u ^ u32(s.messageLen);
    for (int i = 0; i < s.messageLen && i < 256; i++) h = (h ^ s.message[i]) * 16777619u;
    return h;
}

void BattlePanel::pressTapA(bool onMessage)
{
    tapA = 4;
    tapAOnMessage = onMessage && !state.engineEnding;   // (the closing: A whatever the message)
    tapAMsg = MessageHash(state);
    if (tapAOnMessage) msgTapAt = std::chrono::steady_clock::now();
}

bool BattlePanel::turbo()
{
    std::lock_guard<std::mutex> lock(mutex);
    return testTurbo || testEnding || quickStart || controlTurbo || caught.turbo();
}

// the round button's "End test battle" (or the B key in a test battle): Run, as fast as possible
void BattlePanel::endTestBattle()
{
    if (!state.inBattle || !testFighting) return;
    testEnding = true;
    menuOpen = false;
    stateVersion++;
}

bool BattlePanel::hidesControls()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (teamPreview.shown() || newGame.shown() || caught.shown()) return true;   // Pick four's screen / the setup page / the caught screen: touch / the controller
    if (menus.shown() && PhoneLayout()) return true;            // our menu screens on a phone: touch-sized, no DS buttons
    if (testOpen || routeDex.active() || settingsOpen || coopOpen) return true;   // panels played by touch: drag, tap, Close
    if (menuOpen && PhoneLayout()) return true;   // the phone menu's card (its tiles reach over the controls)
    if (affixScreens.phoneSummary() && !state.inBattle) return true;   // Engine 9: the phone summary has its own buttons
    if (state.inBattle && affixPopup >= 0 && affixPopupBig) return true;   // Engine 9: the phone's affix card in the middle
    if (state.inBattle && topAspectShown > 0 && topAspectShown < 1.3f) return true;   // upright battles: the battle area replaces them
    // sideways battles (the user's design, 2026-12-01): the battle screen is played by touch (a
    // controller still walks its buttons); the game's own Bag / Pokemon screens keep them
    if (PhoneLayout() && (state.inBattle || (state.battleLoaded && state.showMessage)) && !overlayVisible && !faintShown && (!state.subMenu || driveHidden))
        return true;
    return !state.inBattle && !training.active() && textUI.selectionScreen();
}

bool BattlePanel::starterOpening()
{
    std::lock_guard<std::mutex> lock(mutex);
    return textUI.starterOpening();
}

bool BattlePanel::selectionScreen()
{
    std::lock_guard<std::mutex> lock(mutex);
    return !state.inBattle && !training.active() && !routeDex.active() && textUI.selectionScreen();
}

bool BattlePanel::fullOverlay()
{
    std::lock_guard<std::mutex> lock(mutex);
    return training.active() || routeDex.active() || settingsOpen || testOpen || coopOpen;
}

bool BattlePanel::trainingOpen()
{
    std::lock_guard<std::mutex> lock(mutex);
    return training.active();
}

void BattlePanel::trainingTouch(const std::vector<std::pair<int, QPointF>>& points)
{
    std::lock_guard<std::mutex> lock(mutex);
    training.touch(points);
}

bool BattlePanel::menuShown()
{
    std::lock_guard<std::mutex> lock(mutex);
    return state.inBattle && state.mode != Hidden && !overlayVisible && !faintShown;
}

// A move pill held HoldMs shows its details (and lifting then doesn't pick it). Checked from
// version() (the OpenGL view), paint(), drag() and release(): a phone's native view never calls
// version(), so on Android a held move never showed its details and lifting picked it (2026-12-03).
void BattlePanel::holdTick()
{
    if (movePress >= 0 && !moveInfoShown && state.inBattle && state.mode == Moves
        && std::chrono::steady_clock::now() - movePressAt >= std::chrono::milliseconds(HoldMs))
    {
        moveInfoShown = true;   // held long enough: show its details
        stateVersion++;
    }
    if (movePress >= 0 && !(state.inBattle && state.mode == Moves)) { movePress = -1; moveInfoShown = false; }
}

namespace
{
// the OpenGL view's panel rebuilds (noteOverlay; card fqe2x193)
struct OverlayTimes { std::mutex m; double sum[3] = {}, max = 0, partSum = 0, partMax = 0; int n = 0, w = 0, h = 0, partN = 0, partW = 0, partH = 0; };
OverlayTimes& Overlay() { static OverlayTimes o; return o; }
}

void BattlePanel::noteOverlay(double clearMs, double paintMs, double uploadMs, int w, int h)
{
    OverlayTimes& o = Overlay();
    std::lock_guard<std::mutex> g(o.m);
    o.sum[0] += clearMs; o.sum[1] += paintMs; o.sum[2] += uploadMs; o.n++;
    o.max = std::max(o.max, clearMs + paintMs + uploadMs);
    o.w = w; o.h = h;
    static const bool timing = getenv("IRON_PANEL_TIMING") != nullptr;
    if (timing && o.n % 60 == 0)
        fprintf(stderr, "panel rebuild %dx%d: clear %.2f paint %.2f upload %.2f ms (avg of %d, max %.2f)\n", w, h,
                o.sum[0] / o.n, o.sum[1] / o.n, o.sum[2] / o.n, o.n, o.max);
}

void BattlePanel::noteOverlayPart(double ms, int w, int h)
{
    OverlayTimes& o = Overlay();
    std::lock_guard<std::mutex> g(o.m);
    o.partSum += ms; o.partN++; o.partMax = std::max(o.partMax, ms); o.partW = w; o.partH = h;
    static const bool timing = getenv("IRON_PANEL_TIMING") != nullptr;
    if (timing && o.partN % 60 == 0)
        fprintf(stderr, "panel partial %dx%d: %.2f ms (avg of %d, max %.2f)\n", w, h, o.partSum / o.partN, o.partN, o.partMax);
}

QJsonObject BattlePanel::overlayTiming()
{
    OverlayTimes& o = Overlay();
    std::lock_guard<std::mutex> g(o.m);
    // sums + count: a test takes two readings and divides the differences
    return QJsonObject{{"clear", o.sum[0]}, {"paint", o.sum[1]}, {"upload", o.sum[2]}, {"n", o.n}, {"max", o.max}, {"w", o.w}, {"h", o.h},
                       {"part", o.partSum}, {"part_n", o.partN}, {"part_max", o.partMax}, {"part_w", o.partW}, {"part_h", o.partH}};
}

u32 BattlePanel::version()
{
    std::lock_guard<std::mutex> lock(mutex);
    holdTick();
    if (tickerRunning && state.inBattle && state.mode == Moves) stateVersion++;   // the description scrolls
    if (bannerClock.isValid())   // the editor's banner slides in / out
    {
        if (bannerClock.elapsed() > 6500) { bannerClock.invalidate(); bannerRect = QRect(); }
        stateVersion++;
    }
    if (testOpen && testFlingV != 0) stateVersion++;                              // the test list rolls
    if (menuOpen && menuFlingV != 0) stateVersion++;                              // so does the phone menu
    if (testDrawerMoving) stateVersion++;                                         // the problems drawer slides
    if (quickFadeClock.isValid()) stateVersion++;                                 // the quick start's cover fades
    if (routeDex.rolling() || menus.animating()) stateVersion++;                  // so does the route Pokedex
    if (msgFading || (flashOn && state.inBattle && state.mode == Targets) || sideSliding || wideAnim) stateVersion++;   // the battle's message box fades, a damage range flashes
    return stateVersion + textUI.version() + teamPreview.version() + newGame.version() + affixScreens.version() + menus.version();   // any one changing redraws
}

const QImage& BattlePanel::typeIcon(const std::string& name)
{
    auto it = typeIcons.find(name);
    if (it == typeIcons.end())
        it = typeIcons.emplace(name, QImage(QString::fromStdString(typeIconDir + "/" + name + ".png"))).first;
    return it->second;
}

void BattlePanel::drag(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (menus.shown()) { menus.drag(x, y); return; }   // (a list of ours dragged along)
    if (teamPreview.shown() || newGame.shown()) return;
    if (caught.shown()) { textUI.drag(x, y); return; }
    if (menuOpen && menuPress.on)   // the phone menu: a drag scrolls its tiles (when they don't fit)
    {
        int dy = y - menuPress.start.y();
        if (!menuPress.dragged && std::abs(dy) < std::max<qreal>(10, menuPitch * 0.2)) return;
        menuPress.dragged = true;
        qreal sc = std::clamp<qreal>(menuPress.startScroll - dy, 0, menuMaxScroll);
        if (sc != menuScroll) { menuScroll = sc; stateVersion++; }
        auto now = std::chrono::steady_clock::now();
        menuPress.samples.push_back({now, qreal(y)});
        while (menuPress.samples.size() > 2 && now - menuPress.samples.front().first > std::chrono::milliseconds(120))
            menuPress.samples.erase(menuPress.samples.begin());
        return;
    }
    if (routeDex.active()) { routeDex.touchMove(x - routeDexOff.x(), y - routeDexOff.y()); stateVersion++; return; }
    if (affixScreens.drag(x, y)) { stateVersion++; return; }   // the summary: a move held and dragged onto another (SummaryExtras.inl)
    if (creditsPress.on && creditsOpen)
    {
        creditsScroll = std::clamp<qreal>(creditsPress.scroll0 - (y - creditsPress.y0), 0, creditsMax);
        stateVersion++;
        return;
    }
    if (testOpen && testPress.on && testPress.bar) { testScrollToBar(y); return; }
    if (testOpen && testPress.on)
    {
        int dy = y - testPress.start.y();
        if (!testPress.dragged && std::abs(dy) < std::max<qreal>(10, testPitch * 0.2)) return;
        testPress.dragged = true;
        qreal s = std::clamp<qreal>(testPress.startScroll - dy, 0, testMaxScroll);
        if (s != testScroll) { testScroll = s; stateVersion++; }
        auto now = std::chrono::steady_clock::now();
        testPress.samples.push_back({now, qreal(y)});
        while (testPress.samples.size() > 2 && now - testPress.samples.front().first > std::chrono::milliseconds(120))
            testPress.samples.erase(testPress.samples.begin());
        return;
    }
    if (!state.inBattle) { textUI.drag(x, y); return; }
    if (movePress < 0) return;
    holdTick();
    const int nearBtn = battleUpright ? -1 : nearBattleButton(x, y);
    if (hitButton(movePress, x, y) || nearBtn == movePress) return;
    for (int i = 0; i < 4; i++)
        if (moveInfoShown && (hitButton(i, x, y) || nearBtn == i)) { movePress = i; stateVersion++; return; }   // slide to another move's details
    if (!moveInfoShown) movePress = -1;   // slid off before it showed: no move
}

void BattlePanel::release(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (menus.shown()) { menus.lift(x, y); return; }
    if (newGame.shown()) { newGame.lift(x, y); return; }
    if (teamPreview.shown()) { teamPreview.lift(x, y); return; }
    if (caught.shown()) { textUI.release(x, y); return; }
    if (affixScreens.release(x, y)) { stateVersion++; return; }   // the summary's sprite: a tap flips it, a hold's credits go
    if (spriteHold.on) { spriteHold = SpriteHold(); stateVersion++; return; }   // a battle sprite's credits go
    if (creditsPress.on) { creditsPress.on = false; return; }
    if (menuPress.on)
    {
        const bool tap = menuOpen && !menuPress.dragged && !menuPress.stoppedFling && x >= 0 && y >= 0;   // (x < 0: lost)
        if (menuOpen && menuPress.dragged && menuPress.samples.size() >= 2)
        {
            // a flick: keep rolling at the finger's speed over its last ~0.1 s (as the test list)
            auto& a = menuPress.samples.front();
            auto& b = menuPress.samples.back();
            qreal dt = std::chrono::duration<qreal>(b.first - a.first).count();
            bool recent = std::chrono::steady_clock::now() - b.first < std::chrono::milliseconds(80);
            if (dt > 0.01 && recent)
            {
                qreal v = -(b.second - a.second) / dt;
                if (std::abs(v) > 200) { menuFlingV = std::clamp<qreal>(v, -12000, 12000); menuFlingAt = std::chrono::steady_clock::now(); }
            }
        }
        menuPress = TestPress();
        if (tap) menuTap(x, y);
        stateVersion++;
        return;
    }
    if (routeDex.active())
    {
        routeDex.touchUp(x < 0 ? -1 : x - routeDexOff.x(), y < 0 ? -1 : y - routeDexOff.y());
        stateVersion++;
        return;
    }
    if (testPress.on)
    {
        bool tap = testOpen && !testPress.dragged && !testPress.stoppedFling && !testPress.bar && x >= 0 && y >= 0;   // (x < 0: lost)
        if (testPress.bar) { testPress = TestPress(); stateVersion++; return; }
        if (testOpen && testPress.dragged && testPress.samples.size() >= 2)
        {
            // a flick: keep rolling at the finger's speed over its last ~0.1 s
            auto& a = testPress.samples.front();
            auto& b = testPress.samples.back();
            qreal dt = std::chrono::duration<qreal>(b.first - a.first).count();
            bool recent = std::chrono::steady_clock::now() - b.first < std::chrono::milliseconds(80);
            if (dt > 0.01 && recent)
            {
                qreal v = -(b.second - a.second) / dt;   // scroll pixels a second
                if (std::abs(v) > 200) { testFlingV = std::clamp<qreal>(v, -12000, 12000); testFlingAt = std::chrono::steady_clock::now(); }
            }
        }
        const bool held = std::chrono::steady_clock::now() - testPress.at >= std::chrono::milliseconds(450);
        testPress = TestPress();
        if (tap) testTap(x, y, held);
        stateVersion++;
        return;
    }
    if (!state.inBattle) { textUI.release(x, y); return; }
    if (movePress < 0) return;
    holdTick();   // (held long enough by now: its details, never picked)
    if (!moveInfoShown && state.mode == Moves && (hitButton(movePress, x, y) || (!battleUpright && nearBattleButton(x, y) == movePress)))
        requests.push_back(ReqMove + movePress);
    if (moveInfoShown) stateVersion++;
    movePress = -1;
    moveInfoShown = false;
}

void BattlePanel::wheel(int steps)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (menus.shown()) { menus.wheel(steps); return; }
    if (routeDex.active()) { routeDex.wheel(steps); stateVersion++; return; }
    if (settingsOpen && creditsOpen)
    {
        creditsScroll = std::clamp<qreal>(creditsScroll + steps * creditsPitch * 0.25, 0, creditsMax);
        stateVersion++;
        return;
    }
    if (menuOpen && PhoneLayout())
    {
        menuScroll = std::clamp<qreal>(menuScroll + steps * menuPitch, 0, menuMaxScroll);
        stateVersion++;
        return;
    }
    if (testOpen)
    {
        testScroll = std::clamp<qreal>(testScroll + steps * testPitch, 0, testMaxScroll);
        stateVersion++;
        return;
    }
    if (!state.inBattle) textUI.wheel(steps);
}

int BattlePanel::takeOverlayRequest()
{
    std::lock_guard<std::mutex> lock(mutex);
    int r = overlayRequest;
    overlayRequest = 0;
    return r;
}

bool BattlePanel::key(int digit)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (teamPreview.shown() || newGame.shown()) return true;   // (1-6 went to typeKey; the rest do nothing there)
    if (!state.inBattle) return textUI.key(digit);   // 1-9: a row of the game's menu
    if (state.replace)   // direct controls: a replacement, 1-6 = that party member comes in (as the Pokemon panel's Switch in)
    {
        if (digit < 1 || digit > 6 || !directMonOk(digit - 1)) return false;
        if (sidePanel != 2) sideOpen(2);
        sideMon = digit - 1;
        sideAction(500);   // (SideSwitch)
        return true;
    }
    // 5 (or Backspace, sent as 0): Back on the move list and the target screen, and on a later
    // Pokemon's action menu (the previous Pokemon chooses again)
    if ((digit == 0 || digit == 5) && (state.mode == Moves || state.mode == Targets || (state.mode == Actions && state.canBack)))
    {
        requests.push_back(ReqBack);
        return true;
    }
    if (state.mode == Moves && digit == 7)   // Mega Evolution on / off (battles on the engine)
    {
        if (!state.canMega) return false;
        requests.push_back(ReqMega);
        return true;
    }
    if (state.mode == Moves && digit == 6)   // a triple's side Pokemon: Shift
    {
        if (!state.canShift) return false;
        requests.push_back(ReqShift);
        return true;
    }
    // (a triple's target screen: 1-4 as in a double, 6 / 7 the foe's / our centre)
    if (state.mode == Targets && state.triple && (digit == 6 || digit == 7))
    {
        int i = digit == 6 ? FoeCentre : AllyCentre;
        if (!state.allowed[i]) return false;
        requests.push_back(ReqTarget + i);
        return true;
    }
    if (digit < 1 || digit > 4) return false;
    int i = digit - 1;
    switch (state.mode)
    {
    case Actions: requests.push_back(ReqAction + i); return true;
    case Moves:   if (!state.moves[i].id) return false; requests.push_back(ReqMove + i); return true;
    case Targets: if (!state.allowed[i]) return false; requests.push_back(ReqTarget + i); return true;
    default:      return false;
    }
}

bool BattlePanel::click(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    lastInputPad = false;   // (a tap: a Bag / Pokemon panel it opens shows no highlight until a press)
    if (menus.shown()) { menus.press(x, y); return true; }       // our menu screens: decided when lifted
    if (newGame.shown()) { newGame.press(x, y); return true; }   // the setup page: decided when lifted
    if (teamPreview.shown()) { teamPreview.press(x, y); return true; }   // Pick four: decided when lifted
    if (caught.shown()) return caught.click(x, y, textUI);   // the caught screen (its keys: typed when lifted)
    if (affixScreens.shown() && affixScreens.covers(x, y)) { affixScreens.press(x, y); return true; }   // Engine 9: the summary's tabs
    if (touchOverlayBand().contains(x, y)) { touchToggleReq = true; return true; }   // portrait: slide the touch screen down
    if (placeBanner.enabled() && placeBanner.seasonCardUp()) { placeBanner.dismissSeason(); stateVersion++; return true; }   // the season card: a tap moves on (A on a phone sits under it)
    if (state.field && !routeDex.active() && placeBanner.hitTier(x, y)) { routeDex.requestToggle(); return true; }   // the NEW tier
    if (state.field && placeBanner.hitCard(x, y)) { placeBanner.dismissCard(); stateVersion++; return true; }   // the arrival card: a tap dismisses it
    if (state.inBattle && affixPopup >= 0 && affixPopupBig) { affixPopup = -1; stateVersion++; return true; }   // the phone's middle card: any tap closes it
    if (state.inBattle && driveHidden) return true;   // the game's screen is being driven: wait
    if (state.inBattle && sidePanel)   // the Bag / Pokemon panel: its parts; outside it closes it
    {
        const auto hits = sideHits();   // (from the window's size: never the last paint's)
        for (const auto& [r, id] : hits)
            if (id >= 0 && r.contains(x, y)) { sideAction(id); return true; }
        // a fingertip just off a part (the phone's bottom row is ~30 units tall): the nearest
        // part within touchSlop(), else the panel itself does nothing, outside it closes it
        int best = -1;
        qreal bestD = touchSlop();
        for (const auto& [r, id] : hits)
        {
            if (id < 0) continue;
            const qreal dx = std::max({r.left() - x, 0.0, x - r.right()}), dy = std::max({r.top() - y, 0.0, y - r.bottom()});
            const qreal dd = std::hypot(dx, dy);
            if (dd <= bestD) { best = id; bestD = dd; }
        }
        if (best >= 0) { sideAction(best); return true; }
        for (const auto& [r, id] : hits)
            if (id < 0 && r.contains(x, y)) return true;
        sideAction(900);   // (SideOutside: outside the panel closes it)
        return true;
    }
    // Engine 9: a tap on an HP box with a rarity opens / closes its affix pop-up, except while a
    // target is chosen by tapping the glowing HP boxes: then the box is the target (2026-12-01: a
    // Trained foe's box opened the pop-up and the move never went, so the battle waited for ever)
    if (state.inBattle && !(state.mode == Targets && !targetsByCircle && !battleUpright))
    {
        for (const auto& [r, id, ours] : hpBoxRects)
        {
            auto it = affixInfo.find(id);
            if (!r.contains(x, y) || it == affixInfo.end() || it->second.rarity <= 0) continue;
            affixPopup = affixPopup == id ? -1 : id;
            affixPopupOurs = ours;
            stateVersion++;
            return true;
        }
        if (affixPopup >= 0) { affixPopup = -1; stateVersion++; }   // (a tap elsewhere closes it and goes on as usual)
    }
    // Sprite credits (SpriteCredits.h): a press on a battle sprite while choosing (not on a button,
    // an HP box or the text box, which come first) is held: after HoldMs its card shows, and goes
    // when let go (release). Settings, Game "Hold a sprite to see its artists" off: nothing.
    if (state.inBattle && state.mode != Hidden && SpriteCredits::HoldEnabled() && !menuOpen && !settingsOpen && !testOpen
        && !coopOpen && topScreenShown && !battleUpright)
    {
        // (>> and the round button sit over the foes' corner: a tap there is theirs, 2026-12-03: the
        // first >> tap of a battle started a hold on a foe's sprite instead; an HP box only counts
        // while targets are picked on it: else a tap on it does nothing and our own back sprite,
        // under our HP boxes, could never be held)
        // (the message box only once it's half faded in: a box still fading out over our sprite took
        // the hold on Windows, where a hidden window paints, and so fades, slowly)
        const bool textBoxUp = wideTextRect.contains(x, y) && (state.mode != Actions || msgAlpha >= 0.5);
        bool onPart = nearBattleButton(x, y) >= 0 || textBoxUp || hitFF(x, y) || menuButtonRect.contains(x, y);
        if (state.mode == Targets)
            for (const auto& [r, id, ours] : hpBoxRects) onPart = onPart || r.contains(x, y);
        for (int i = 0; i < 4 && !onPart; i++) onPart = hitButton(i, x, y);
        for (const QPainterPath* sh : {&backShape, &shiftShape, &megaShape}) onPart = onPart || sh->contains(QPointF(x, y));
        bool inverted = false;
        const QPointF ds = topScreen.inverted(&inverted).map(QPointF(x, y));
        if (!onPart && inverted)
            for (const CreditSprite& c : creditSprites)
                if (c.ds.adjusted(-4, -4, 4, 4).contains(ds))
                {
                    spriteHold = SpriteHold();
                    spriteHold.on = true;
                    spriteHold.at = std::chrono::steady_clock::now();
                    spriteHold.who = c;
                    return true;
                }
    }
    if (bannerClock.isValid() && bannerRect.contains(x, y))   // the editor's banner: the editor opens its event
    {
        bannerClicks++; bannerClickedEvent = bannerEvent;
        bannerClock.invalidate(); bannerRect = QRect(); stateVersion++;
        return true;
    }
    if (vsPromptShown && !coopOpen && (vsAcceptRect.contains(x, y) || vsDeclineRect.contains(x, y)))
    {
        coop.answerVs(vsAcceptRect.contains(x, y));
        vsPromptShown = false;
        stateVersion++;
        return true;
    }
    if (coopOpen)
    {
        for (size_t i = 0; i < coopRects.size(); i++)
            if (coopRects[i].contains(x, y)) { coopCursor = int(i); coopActivate(int(i), x < coopRects[i].center().x() ? -1 : +1); break; }
        stateVersion++;
        return true;   // taps elsewhere do nothing while it's open
    }
    if (routeDex.active())
    {
        routeDex.touchDown(x - routeDexOff.x(), y - routeDexOff.y());
        stateVersion++;
        return true;
    }
    if (testOpen)
    {
        // decided when lifted (release): a tap acts, a drag scrolls the list
        testPress = TestPress();
        testPress.on = true;
        testPress.at = std::chrono::steady_clock::now();
        testPress.start = QPoint(x, y);
        testPress.startScroll = testScroll;
        testPress.stoppedFling = testFlingV != 0;   // a touch stops a roll (and isn't a tap)
        testFlingV = 0;
        testPress.samples.clear();
        testPress.samples.push_back({std::chrono::steady_clock::now(), qreal(y)});
        if (testBar.adjusted(-testBar.width() / 2, 0, testBar.width(), 0).contains(x, y))   // (a generous target)
        {
            testPress.bar = true;   // the slider: the list follows the finger along the track
            testScrollToBar(y);
        }
        return true;   // the list takes every touch while it's open
    }
    if (settingsOpen && creditsOpen)   // the Credits page: Back, else a drag scrolls it
    {
        if (creditsBack.contains(x, y)) { creditsOpen = false; stateVersion++; return true; }
        creditsPress.on = true; creditsPress.y0 = y; creditsPress.scroll0 = creditsScroll;
        return true;
    }
    if (settingsOpen)
    {
        if (settingsClose.contains(x, y)) { settingsOpen = false; stateVersion++; return true; }
        for (int t = 0; t < SettingsTabs; t++)
            if (settingsTabs[t].contains(x, y)) { settingsTab = t; settingsCursor = 0; stateVersion++; return true; }
        for (int i = 0; i < settingRowCount(); i++)
            if (settingsRows[i].contains(x, y))
            {
                settingsCursor = i;
                changeSetting(i, x < settingsRows[i].center().x() ? -1 : +1);
                return true;
            }
        return true;   // taps elsewhere do nothing while it's open
    }
    // a test battle's panel (top left): tick a problem of the tested Pokemon, or end the battle
    if (state.inBattle && testFighting && !(menuOpen && PhoneLayout()))   // (not under the phone menu's card)
    {
        if (testDrawerKnob.contains(x, y))   // upright: open / close the problems drawer
        {
            testDrawerOpen = !testDrawerOpen;
            testDrawerClock.start();
            stateVersion++;
            return true;
        }
        if (testQuickEnd.contains(x, y)) { endTestBattle(); return true; }
        for (int k = 0; k < TestProblems; k++)
            if (testQuickChips[k].contains(x, y))
            {
                for (TestMon& m : testMons)
                    if (m.species == testFighting && m.form == testFightingForm)
                        m.problems ^= 1u << ((testFightingMine ? TestProblems : 0) + k);   // the side on the screen
                saveTestMons();
                stateVersion++;
                return true;
            }
    }
    // the round button: on the map, and in battle (only Debug report there)
    if ((state.inBattle || state.field) && !training.active() && !routeDex.active())
    {
        if (menuButtonRect.contains(x, y))
        {
            // on the map (a phone: the PC has no round button there) it's a shortcut to the X
            // menu, which holds what it used to open; in battle its own small menu
            if (!state.inBattle) openXMenu();
            else setMenuOpen(!menuOpen);
            stateVersion++;
            return true;
        }
        if (menuOpen && PhoneLayout())
        {
            // the phone page: decided when lifted (release: a tap acts, a drag scrolls the tiles)
            menuPress = TestPress();
            menuPress.on = true;
            menuPress.at = std::chrono::steady_clock::now();
            menuPress.start = QPoint(x, y);
            menuPress.startScroll = menuScroll;
            menuPress.stoppedFling = menuFlingV != 0;   // a touch stops a roll (and isn't a tap)
            menuFlingV = 0;
            menuPress.samples.push_back({menuPress.at, qreal(y)});
            return true;
        }
        if (menuOpen)
        {
            for (int i = 0; i < MenuItems; i++)
            {
                if (!menuItemRects[i].contains(x, y)) continue;
                menuActivate(i);
                return true;
            }
            menuOpen = false;   // a tap anywhere else closes it
            stateVersion++;
            return true;
        }
    }
    if (!state.inBattle) return textUI.click(x, y);
    if (!sidePanel && !driveHidden && hitFF(x, y))   // >> : the same toggle as Tab / Space / the on-screen >>
    {
        if (ffLocked) ffHintUntil = QDateTime::currentMSecsSinceEpoch() + 2200;   // a co-op guest: the room's host decides
        else if (inst) inst->ironFFToggleReq = true;
        stateVersion++;
        return true;
    }
    if (state.mode == Hidden)
    {
        // a tap on the battle screen while a message is up: A (moves the text on); the engine's
        // closing: A whatever the message
        if (overlayVisible || faintShown || (!state.showMessage && !state.engineEnding)) return false;
        pressTapA(state.showMessage);
        return true;
    }
    // the message just gave way to the action menu (its buttons still fading up from dim) while
    // the player taps through messages: a tap now was meant for the message, not for Fight under
    // the finger; it does nothing (a first tap on a menu that has just come up still acts)
    if (state.mode == Actions && sinceMessage < TapAfterMessageFrames
        && std::chrono::steady_clock::now() - msgTapAt < std::chrono::milliseconds(TapStreakMs))
        return true;
    if (!battleUpright)   // the sideways screen: the button under the finger, else the nearest within a fingertip
    {
        const int b = nearBattleButton(x, y);
        if (b < 0) return false;
        if (b == 10) { requests.push_back(ReqBack); return true; }
        if (b == 11) { requests.push_back(ReqShift); return true; }
        if (b == 12) { requests.push_back(ReqMega); return true; }
        if (state.mode == Moves)
        {
            // acts when lifted (release()); held, it shows the move's details
            movePress = b;
            moveInfoShown = false;
            movePressAt = std::chrono::steady_clock::now();
            return true;
        }
        requests.push_back((state.mode == Actions ? ReqAction : ReqTarget) + b);
        return true;
    }
    if (state.mode == Moves)
        for (int i = 0; i < 4; i++)
            if (hitButton(i, x, y))
            {
                // acts when lifted (release()); held, it shows the move's details
                movePress = i;
                moveInfoShown = false;
                movePressAt = std::chrono::steady_clock::now();
                return true;
            }
    if ((state.mode == Moves || state.mode == Targets || (state.mode == Actions && state.canBack)) && hitBack(x, y)) { requests.push_back(ReqBack); return true; }
    if (state.mode == Moves && state.canShift && hitShift(x, y)) { requests.push_back(ReqShift); return true; }
    if (state.mode == Moves && state.canMega && hitMega(x, y)) { requests.push_back(ReqMega); return true; }
    for (int i = 0; i < (state.mode == Targets ? Targets6 : 4); i++)
    {
        if (!hitButton(i, x, y)) continue;
        int base = state.mode == Actions ? ReqAction : state.mode == Targets ? ReqTarget : ReqMove;
        requests.push_back(base + i);
        return true;
    }
    return false;
}

// --- drawing, in the style of the game's battle screen -------------------------------------

namespace
{
const char* TypeNames[TypeCount] = {"NORMAL", "FIGHT", "FLYING", "POISON", "GROUND", "ROCK", "BUG", "GHOST",
                                    "STEEL", "FIRE", "WATER", "GRASS", "ELECTR", "PSYCHC", "ICE", "DRAGON",
                                    "DARK", "FAIRY"};

}

using namespace PanelStyle;

namespace
{
// the selection screens' style (TextUI starter / gift screens): dark see-through boxes with a
// coloured outline, white pixel-font text with a soft shadow
void DockBox(QPainter& p, const QRectF& r, const QColor& outline, qreal s, int alpha = 200)
{
    QPainterPath path;
    path.addRoundedRect(r, 7 * s, 7 * s);
    p.fillPath(path, QColor(10, 10, 14, alpha));
    p.setPen(QPen(outline, std::max(1.5, 1.4 * s)));
    p.drawPath(path);
}
void ShadowText(QPainter& p, const QRectF& r, int flags, const QString& t, const QColor& c = QColor(248, 248, 248))
{
    qreal o = std::max(1.0, p.font().pixelSize() / 16.0);
    p.setPen(QColor(0, 0, 0, 160));
    p.drawText(r.translated(o, o), flags, t);
    p.setPen(c);
    p.drawText(r, flags, t);
}
// a 2x2 grid cell: filled rectangle (small corners) in its colour, dimmed when not usable
void DockCell(QPainter& p, const QRectF& r, const QColor& col, qreal s, bool enabled = true)
{
    QPainterPath path;
    path.addRoundedRect(r, 4 * s, 4 * s);
    p.fillPath(path.translated(0, 2 * s), QColor(0, 0, 0, 90));
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor c = enabled ? col : QColor(70, 70, 78);
    g.setColorAt(0, c.lighter(112));
    g.setColorAt(1, c.darker(118));
    p.fillPath(path, g);
    p.setPen(QPen(enabled ? c.lighter(150) : QColor(110, 110, 120), std::max(1.0, 1.0 * s)));
    p.drawPath(path);
}
}

// Upright test battles: a notch on the battle panel's top edge, at its right end. A tap slides the
// problems panel up from behind the battle panel; its End test button then sits where the notch
// was (notch, then End test: the same spot), and the notch rides on the panel's top edge (a tap
// there closes it). The chips tick the side on the screen (front for Fight, back for As mine).
void BattlePanel::paintTestNotch(QPainter& p, const QRectF& full)
{
    TestMon* m = nullptr;
    for (TestMon& t : testMons)
        if (t.species == testFighting && t.form == testFightingForm) { m = &t; break; }
    if (!m) return;
    const int side = testFightingMine ? 1 : 0;
    const QColor cyan(64, 200, 255);
    const qreal W = full.width(), u = W / 100.0, Y0 = battleRegionTop;
    qreal t = std::clamp<qreal>(testDrawerClock.isValid() ? testDrawerClock.elapsed() / 220.0 : 1.0, 0, 1);
    qreal e = 1 - (1 - t) * (1 - t) * (1 - t);
    const qreal open = testDrawerOpen ? e : 1 - e;
    testDrawerMoving = t < 1;
    const qreal chipH = 8 * u, gap = 1.6 * u, notchW = 28 * u, notchH = 6.5 * u;
    const qreal panelH = 2 * u + 5 * u + 3 * (chipH + gap) + 2 * u;
    const QRectF panel(full.x() + 2 * u, Y0 - panelH * open, W - 4 * u, panelH + 4 * u);
    QFont font = p.font();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (open > 0.001)
    {
        p.save();
        p.setClipRect(QRectF(full.x(), full.y(), W, Y0 - full.y()));   // it comes out from behind the battle panel
        QPainterPath pp;
        pp.addRoundedRect(panel, 3 * u, 3 * u);
        QLinearGradient g(panel.topLeft(), panel.bottomLeft());
        g.setColorAt(0, QColor(40, 43, 50));
        g.setColorAt(0.15, QColor(20, 22, 27));
        g.setColorAt(1, QColor(10, 11, 14));
        p.fillPath(pp, g);
        p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.5, u * 0.4)));
        p.drawPath(pp);
        p.setPen(QPen(cyan, std::max<qreal>(1.2, u * 0.3), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(panel.left() + 4 * u, panel.top() + 1.2 * u), QPointF(panel.right() - notchW - 4 * u, panel.top() + 1.2 * u));
        auto it = speciesNames.find(m->species);
        QString name = !m->label.empty() ? QString::fromStdString(m->label)
                       : it != speciesNames.end() ? QString::fromStdString(it->second) : QString("#%1").arg(m->species);
        PanelStyle::SetGameFont(font, std::max(9, int(4 * u)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRectF(panel.left() + 3 * u, panel.top() + 2.2 * u, panel.width() - notchW - 6 * u, 5 * u).toRect(),
                                 Qt::AlignLeft | Qt::AlignVCenter, name + (side ? "  \u00B7 back" : "  \u00B7 front"), QColor(200, 236, 255));
        const int cols = 4;
        const qreal cw = (panel.width() - 6 * u - (cols - 1) * gap) / cols;
        const qreal y0 = panel.top() + 7.5 * u;
        PanelStyle::SetGameFont(font, std::max(8, int(3.4 * u)));
        p.setFont(font);
        const bool live = testDrawerOpen && open > 0.98;   // taps only once it's out
        for (int k = 0; k < TestProblems; k++)
        {
            QRectF r(panel.left() + 3 * u + (k % cols) * (cw + gap), y0 + (k / cols) * (chipH + gap), cw, chipH);
            if (live) testQuickChips[k] = r.toRect();
            bool on = m->problems & (1u << (side * TestProblems + k));
            PanelStyle::GameButton(p, r.toRect(), on ? QColor(176, 52, 52) : QColor(58, 62, 84), chipH * 0.3);
            PanelStyle::OutlinedText(p, r.toRect(), Qt::AlignCenter, QString(on ? "\u2717 " : "") + TestProblemNames[k],
                                     on ? Qt::white : QColor(190, 194, 210));
        }
        // End test at the bottom right: where the notch is when it's closed
        QRectF end(full.right() - 2 * u - notchW, y0 + 2 * (chipH + gap), notchW, chipH);
        if (live) testQuickEnd = end.toRect();
        PanelStyle::GameButton(p, end.toRect(), QColor(150, 110, 60), chipH * 0.3);
        PanelStyle::OutlinedText(p, end.toRect(), Qt::AlignCenter, "End test");
        p.restore();
    }
    // the notch: a tab on top of the battle panel's edge (closed) or of the problems panel's (open)
    const qreal notchY = (open > 0.001 ? panel.top() : Y0) - notchH + 0.5 * u;
    QRectF notch(full.right() - 2 * u - notchW, notchY, notchW, notchH);
    QPainterPath np;
    np.addRoundedRect(notch.adjusted(0, 0, 0, 2 * u), 2.4 * u, 2.4 * u);
    p.save();
    p.setClipRect(QRectF(notch.left() - 2, notch.top() - 2, notch.width() + 4, notch.height() + 2));   // (only the top corners rounded)
    QLinearGradient ng(notch.topLeft(), notch.bottomLeft());
    ng.setColorAt(0, QColor(52, 56, 64));
    ng.setColorAt(1, QColor(22, 24, 29));
    p.fillPath(np, ng);
    p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.5, u * 0.4)));
    p.drawPath(np);
    p.restore();
    // its chevron (up: opens, down: closes) and how many problems are ticked on this side
    QPainterPath chev;
    qreal cx = notch.center().x(), cy = notch.center().y() + 0.3 * u, aw = 2.2 * u, ah = 1.1 * u * (testDrawerOpen ? -1 : 1);
    chev.moveTo(cx - aw, cy + ah);
    chev.lineTo(cx, cy - ah);
    chev.lineTo(cx + aw, cy + ah);
    p.setPen(QPen(cyan, std::max<qreal>(2, u * 0.8), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(chev);
    int probs = __builtin_popcount(m->problems >> (side * TestProblems) & 0xFFu);
    if (probs)
    {
        QRectF badge(notch.right() - 6 * u, notch.top() + 1 * u, 4.4 * u, 4.4 * u);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(200, 52, 52));
        p.drawEllipse(badge);
        PanelStyle::SetGameFont(font, std::max(8, int(3 * u)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, badge.toRect(), Qt::AlignCenter, QString::number(probs));
    }
    testDrawerKnob = notch.toRect();
    p.restore();
}

// upright battles: the lower part of the screen as a C-Gear-style panel (black, a metal edge and
// a cyan light line along its top, a faint grid of lines)
void BattlePanel::paintBattleBackdrop(QPainter& p, const QRectF& r)
{
    const QColor cyan(64, 200, 255);
    const qreal u = r.width() / 100.0;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(r.adjusted(0, 0, 0, u * 6), u * 4, u * 4);   // (rounded only at the top)
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, QColor(40, 43, 50));          // opaque: nothing behind it shows through
    g.setColorAt(0.12, QColor(20, 22, 27));
    g.setColorAt(1, QColor(8, 9, 11));
    p.fillPath(shape, g);
    p.setClipPath(shape);
    p.setPen(QPen(QColor(64, 200, 255, 18), 1));
    for (qreal x = r.left() + u * 5; x < r.right(); x += u * 5) p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    for (qreal y = r.top() + u * 5; y < r.bottom(); y += u * 5) p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    p.setClipping(false);
    p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.5, u * 0.4)));
    p.setBrush(Qt::NoBrush);
    p.drawPath(shape);
    QPointF a(r.left() + u * 8, r.top() + u * 1.6), b(r.right() - u * 8, r.top() + u * 1.6);
    p.setPen(QPen(QColor(64, 200, 255, 70), std::max<qreal>(3, u * 1.2), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(a, b);
    p.setPen(QPen(cyan, std::max<qreal>(1.2, u * 0.35), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(a, b);
    p.restore();
}

BattlePanel::Dock BattlePanel::dock(int winW, int winH) const
{
    Dock d;
    const bool portrait = battleUpright;   // (an upright phone: paint() sets it from the window)
    // (upright: the battle's own area under the DS's view: big, filling it)
    d.s = std::max(1.0, portrait ? std::min(winW / 192.0 * 0.85, winH / 240.0) : winH / 192.0 * 0.5);
    d.unit = std::max(1, int(d.s + 0.5));
    const qreal s = d.s;
    d.gap = int(6 * s);
    // the right half of the screen's bottom, so the Pokemon on the left (yours) stay in view;
    // upright: the whole width, under the DS's view (the extra world below it)
    const int w = portrait ? int(winW - 16 * s) : int(std::min<qreal>(winW / 2.0 - 8 * s, 560 * s));
    const int x = winW - int(8 * s) - w;
    const int bottom = winH - int(8 * s);
    // HP boxes: a row per Pokemon on a side (2; a triple 3, each a little lower so it still fits
    // on a phone)
    const int rows = state.triple ? 3 : 2;
    const int gridH = int(2 * 30 * s) + d.gap, descH = int(42 * s), hpH = int(rows * (state.triple ? 38 : 44) * s) + (rows - 1) * d.gap / 2;
    d.grid = QRect(x, bottom - gridH, w, gridH);
    d.desc = QRect(x, d.grid.top() - d.gap - descH, w, descH);
    d.hp = QRect(x, d.desc.top() - d.gap - hpH, w, hpH);
    d.msg = QRect(x, d.desc.top(), w, bottom - d.desc.top());
    return d;
}

// The battle message (the game's text, names filled in), in the description + buttons' place.
void BattlePanel::paintMessage(QPainter& p, const QRect& r, const Dock& d)
{
    // Game text: 0xFFFE = new line, 0xFFFF = end, 0xF000 tag, count, params = control code
    // (names are already filled in by the game), 0x246D/0x246E = male/female signs.
    QString text;
    const int printedLen = state.messagePrinted >= 0 ? std::min(state.messageLen, state.messagePrinted) : state.messageLen;   // (the text speed)
    for (int i = 0; i < printedLen; i++)
    {
        u16 c = state.message[i];
        if (c == 0xFFFF) break;
        if (c == 0xFFFE) { text += ' '; continue; }
        // A control code is skipped by its count, whatever its tag; one cut off at the end of what
        // was read (the game still writing the string) is dropped whole, never drawn.
        if (c == 0xF000)
        {
            if (i + 2 >= state.messageLen) break;
            i += 2 + state.message[i + 2];
            continue;
        }
        // The same code with its 0xF000 lost (e.g. "But it failed!" = F000 BE09 0001 003C ...):
        // tags 0xBD00-0xBEFF / 0xFF00 followed by a small count are control codes too.
        if (((c >= 0xBD00 && c <= 0xBEFF) || c == 0xFF00) && i + 1 < state.messageLen && state.message[i + 1] <= 8)
        {
            i += 1 + state.message[i + 1];
            continue;
        }
        if (c < 0x20) continue;
        if (c == 0x2486 || c == 0x2487) { text += c == 0x2486 ? "PK" : "MN"; continue; }   // the game's PK / MN pictures: "PKMN Trainer"
        if (c == 0x246D) { text += QChar(0x2642); continue; }
        if (c == 0x246E) { text += QChar(0x2640); continue; }
        if (c >= 0xE000 && c < 0xF900) continue;   // other private-use codes
        text += QChar(c);
    }
    if (text.trimmed().isEmpty()) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    DockBox(p, r, QColor(200, 208, 224), d.s);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    p.setFont(font);
    ShadowText(p, QRectF(r).adjusted(14 * d.s, 8 * d.s, -14 * d.s, -8 * d.s), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, text);
    p.restore();
}

// HP boxes above the description in two columns: ours on the left, the foes on the right.
// Field order in state.targets: foe left, foe right, ally left, ally right.
// A status condition as a small round icon: paralysis a lightning bolt, burn a flame, freeze an
// ice cube, poison a bubble, sleep "z".
static void StatusIcon(QPainter& p, const QRectF& r, int status)
{
    static const QColor fill[6] = {QColor(), QColor(232, 192, 32), QColor(140, 140, 150), QColor(96, 196, 232), QColor(232, 104, 40), QColor(160, 80, 192)};
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = r.width(), x = r.x(), y = r.y();
    p.setPen(QPen(QColor(20, 20, 24, 200), std::max(1.0, w / 12)));
    p.setBrush(fill[status]);
    p.drawEllipse(r);
    p.setPen(Qt::NoPen);
    auto P = [&](qreal fx, qreal fy) { return QPointF(x + fx * w, y + fy * w); };
    QPainterPath g;
    switch (status)
    {
    case 1:   // paralysis: a lightning bolt
        g.moveTo(P(0.58, 0.14)); g.lineTo(P(0.30, 0.56)); g.lineTo(P(0.48, 0.56)); g.lineTo(P(0.40, 0.88));
        g.lineTo(P(0.72, 0.42)); g.lineTo(P(0.53, 0.42)); g.closeSubpath();
        p.fillPath(g, QColor(255, 255, 255));
        break;
    case 2:   // sleep: z
    {
        QPen zp(QColor(255, 255, 255), std::max(1.2, w / 9), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(zp);
        p.setBrush(Qt::NoBrush);
        QPolygonF z; z << P(0.30, 0.30) << P(0.70, 0.30) << P(0.30, 0.70) << P(0.70, 0.70);
        p.drawPolyline(z);
        break;
    }
    case 3:   // freeze: an ice cube (a square with a shine)
    {
        QRectF cube(P(0.27, 0.27), P(0.73, 0.73));
        QPainterPath cp; cp.addRoundedRect(cube, w * 0.07, w * 0.07);
        p.fillPath(cp, QColor(236, 250, 255));
        p.setPen(QPen(QColor(60, 140, 190), std::max(1.0, w / 14)));
        p.drawPath(cp);
        p.drawLine(P(0.36, 0.40), P(0.46, 0.34));
        break;
    }
    case 4:   // burn: a flame
        g.moveTo(P(0.50, 0.14));
        g.cubicTo(P(0.66, 0.36), P(0.80, 0.50), P(0.72, 0.68));
        g.cubicTo(P(0.66, 0.84), P(0.34, 0.86), P(0.28, 0.68));
        g.cubicTo(P(0.22, 0.50), P(0.40, 0.42), P(0.40, 0.30));
        g.cubicTo(P(0.46, 0.38), P(0.50, 0.30), P(0.50, 0.14));
        p.fillPath(g, QColor(255, 236, 120));
        break;
    case 5:   // poison: bubbles
        p.setBrush(QColor(236, 210, 255));
        p.drawEllipse(QRectF(P(0.24, 0.40), P(0.60, 0.76)));
        p.drawEllipse(QRectF(P(0.52, 0.24), P(0.76, 0.48)));
        p.setBrush(QColor(255, 255, 255, 220));
        p.drawEllipse(QRectF(P(0.32, 0.46), P(0.40, 0.54)));
        break;
    }
    p.restore();
}

// ---------------------------------------------------------------------------------------------
// Engine 7: the panel reads the engine (docs/BATTLE_ENGINE.md "Engine 7: the panel reads the
// engine"). In battles on the engine the host works out, when we're asked to choose, everything
// the panel shows about the matchups: duo_host_panel's JSON (IronEngine::PanelJson). Here it goes
// into the State (so a change redraws, like everything else the panel reads):
//  - each Pokemon on the field: its types now, status, stat stages (only while we choose: during
//    a turn the engine is already at the end of it while the game still plays it out);
//  - for each of our moves and each Pokemon on the field: whether the move reaches it, the
//    multiplier (abilities and type changes counted) and the damage range as % of its HP;
//  - the field strip's three lines.
// Nothing here reveals what the player can't see: the host's numbers come from what the player
// knows (a foe's hidden item / EVs / ability are a fair estimate, panel.rs). Battles on the game's
// own code (link battles, IRON_ENGINE_BATTLES=0) keep the RAM path: s.engine stays false.

// The game's battle position of each panel target slot (State::targets): a double / single (foe
// left = the foes' 2nd = 3, foe right = 1, ours 0 / 2) and a triple (foe left 5, foe right 1,
// ally left 0, ally right 4, foe centre 3, ally centre 2: readTargets' order).
static const int EnginePosDouble[6] = {3, 1, 0, 2, -1, -1};
static const int EnginePosTriple[6] = {5, 1, 0, 4, 3, 2};

// "Vise Grip" -> "visegrip" (battler's ids), to check the engine's move slot is the game's.
static QString EngineId(const std::string& name)
{
    QString out;
    for (QChar c : QString::fromStdString(name)) if (c.isLetterOrNumber() && c.unicode() < 128) out += c.toLower();
    return out;
}

// The field strip's words for an engine effect id ("rainweather" -> "Rain"), with its turns left
// or layers.
static QString EngineEffect(const QJsonObject& e)
{
    static const std::map<QString, const char*> names = {
        {"rainweather", "Rain"}, {"heavyrainweather", "Heavy rain"}, {"harshsunlight", "Sun"},
        {"extremelyharshsunlight", "Harsh sun"}, {"sandstormweather", "Sandstorm"}, {"hailweather", "Hail"},
        {"snowweather", "Snow"}, {"strongwinds", "Strong winds"}, {"electricterrain", "Electric Terrain"},
        {"grassyterrain", "Grassy Terrain"}, {"mistyterrain", "Misty Terrain"}, {"psychicterrain", "Psychic Terrain"},
        {"trickroom", "Trick Room"}, {"gravity", "Gravity"}, {"magicroom", "Magic Room"}, {"wonderroom", "Wonder Room"},
        {"mudsport", "Mud Sport"}, {"watersport", "Water Sport"}, {"fairylock", "Fairy Lock"}, {"iondeluge", "Ion Deluge"},
        {"tailwind", "Tailwind"}, {"reflect", "Reflect"}, {"lightscreen", "Light Screen"}, {"auroraveil", "Aurora Veil"},
        {"safeguard", "Safeguard"}, {"mist", "Mist"}, {"stealthrock", "Stealth Rock"}, {"spikes", "Spikes"},
        {"toxicspikes", "Toxic Spikes"}, {"stickyweb", "Sticky Web"}, {"quickguard", "Quick Guard"},
        {"wideguard", "Wide Guard"}, {"luckychant", "Lucky Chant"}, {"craftyshield", "Crafty Shield"},
        {"matblock", "Mat Block"}, {"gmaxsteelsurge", "Steelsurge"}};
    const QString id = e["id"].toString();
    auto it = names.find(id);
    QString t = it != names.end() ? QString::fromUtf8(it->second) : id;
    if (e.contains("layers") && e["layers"].toInt() > 1) t += QString::fromUtf8(" ×%1").arg(e["layers"].toInt());
    if (e.contains("turns") && e["turns"].toInt() > 0) t += QString(" %1").arg(e["turns"].toInt());
    return t;
}

QString BattlePanel::TierName(int rarity)
{
    static const char* names[5] = {"", "Trained", "Gifted", "Champion", "Legendary"};
    return rarity >= 1 && rarity <= 4 ? QString(names[rarity]) : QString();
}

QColor BattlePanel::TierColor(int rarity)
{
    switch (rarity)
    {
    case 1: return PanelStyle::Duo::Green;
    case 2: return PanelStyle::Duo::Blue;
    case 3: return PanelStyle::Duo::Pink;
    case 4: return PanelStyle::Duo::Amber;
    default: return QColor(248, 248, 248);
    }
}

// Engine 9 (docs/BATTLE_ENGINE.md "Engine 9: affixes"): the host's view of the battle's rarities
// (IronEngine::AffixJson: every Pokemon with a rarity, ours with all its affixes, a foe's once they
// showed themselves). Each Pokemon on the field gets its tier for the HP box, and a send-out message
// ("A wild Lillipup appeared!", "Cheren sent out Herdier!", "Go! Tepig!") gets the tier word before
// the name ("A wild Gifted Lillipup appeared!"). The message is the game's own text, read every frame,
// so the word is put in again each frame (never twice).
void BattlePanel::applyAffixes(NDS* nds, State& s)
{
    if (!(s.inBattle || s.battleLoaded))
    {
        if (!affixInfo.empty()) { affixInfo.clear(); affixJson.clear(); }
        affixPopup = -1;
        return;
    }
    if (--affixRefresh <= 0)
    {
        affixRefresh = 10;
        std::string j = IronEngine::AffixJson(nds);
        if (j != affixJson)
        {
            affixJson = j;
            affixInfo.clear();
            for (const QJsonValue& v : QJsonDocument::fromJson(QByteArray::fromStdString(j)).array())
            {
                QJsonObject o = v.toObject();
                AffixInfo a;
                a.rarity = o["rarity"].toInt();
                a.species = (u16)o["species"].toInt();
                a.nickname = o["nickname"].toString();
                for (const QJsonValue& n : o["affixes"].toArray()) a.affixes << n.toString();
                affixInfo[o["id"].toInt()] = a;
            }
        }
    }
    if (champDemo.champion())   // Bianca's demo: its Purrloin is a Champion (BiancaLesson.h; only the words, no affixes)
    {
        AffixInfo a;
        a.rarity = 3;
        a.species = (u16)champDemo.species();
        affixInfo.emplace(0xFE, a);
    }
    if (affixInfo.empty()) return;
    for (Mon& m : s.targets)
    {
        auto it = m.valid ? affixInfo.find(m.id) : affixInfo.end();
        m.rarity = it != affixInfo.end() ? (u8)it->second.rarity : 0;
    }
    if (!s.showMessage || s.messageLen <= 0) return;
    QString msg = QString::fromUtf16(reinterpret_cast<const char16_t*>(s.message), s.messageLen);
    // (the words are matched with the game's line breaks (0xFFFE) read as spaces: a single battle's
    // "Youngster Pedro sent\nout Herdier!" breaks inside "sent out"; same length, so places match)
    const QString flat = FlatText(msg);
    static const char* sendOut[] = {"appeared", "sent out", "Go! ", "Go for it", "You're in charge", "Get 'em",
                                    "Hang in there", "Do it", "withdrew"};
    bool isSendOut = false;
    for (const char* k : sendOut) isSendOut |= flat.contains(QString::fromUtf8(k));
    if (!isSendOut) return;
    // Whose Pokemon it names: the player's own words ("Go! X!", "Go for it, X!") only ours
    // (client 0: battle IDs 0-5), a trainer's "sent out" / "withdrew" and a wild "appeared" only
    // the others' (card azngzijr: a foe's Gifted Stoutland made our plain one "Go! Gifted Stoutland!")
    const bool playerWords = !flat.contains(QLatin1String("sent out")) && !flat.contains(QLatin1String("withdrew"))
                             && !flat.contains(QLatin1String("appeared"));
    bool changed = false;
    // (two of one name, "Patrat and Patrat": each takes its own place in turn, by battle ID; names
    // come after "sent out" / "Go!": the trainer's own name before them may hold one, "Old Statue Dialga")
    std::map<QString, int> from;
    const int namesFrom = SendOutNamesFrom(flat);
    for (const auto& [id, a] : affixInfo)
    {
        if ((id / 6 == 0) != playerWords) continue;
        QString name = a.nickname.isEmpty() ? displayName(a.species, nullptr) : a.nickname;
        QString tier = TierName(a.rarity);
        if (name.isEmpty() || tier.isEmpty()) continue;
        int at = FlatText(msg).indexOf(name, std::max(from[name], namesFrom));
        if (at < 0) continue;
        bool tagged = false;
        for (int r = 1; r <= 4; r++)
        {
            const QString t = TierName(r) + " ";
            if (at >= t.size() && FlatText(msg).mid(at - t.size(), t.size()) == t) tagged = true;
        }
        if (!tagged)
        {
            msg.insert(at, tier + " ");
            // (the game's printer counts the game's own text: a word put in where it has printed
            // to moves its count on with it, or the end of the message was never shown)
            if (s.messagePrinted >= at) s.messagePrinted += int(tier.size()) + 1;
            at += tier.size() + 1;
            changed = true;
        }
        from[name] = at + name.size();
    }
    if (!changed) return;
    s.messageLen = std::min<int>(msg.size(), 255);
    for (int i = 0; i < s.messageLen; i++) s.message[i] = msg[i].unicode();
}

void BattlePanel::applyEngine(NDS* nds, State& s)
{
    if (!engineMons || !s.inBattle || s.mode == Hidden || s.coopPick || s.subMenu) return;
    const std::string j = IronEngine::PanelJson(nds);
    if (j.empty()) return;   // (not hosted here, or still being worked out)
    if (j != engineJson)
    {
        engineJson = j;
        engineDoc = QJsonDocument::fromJson(QByteArray::fromStdString(j)).object();
    }
    if (engineDoc.isEmpty()) return;
    const int* pos = s.triple ? EnginePosTriple : EnginePosDouble;
    const int n = s.triple ? Targets6 : 4;
    const QJsonArray mons = engineDoc["mons"].toArray();
    auto monAt = [&](int p) {
        for (const QJsonValue& v : mons) if (v.toObject()["pos"].toInt() == p) return v.toObject();
        return QJsonObject();
    };
    // the Pokemon on the field as the engine has them now
    for (int i = 0; i < n; i++)
    {
        if (!s.targets[i].valid || pos[i] < 0) continue;
        const QJsonObject m = monAt(pos[i]);
        if (m.isEmpty()) continue;
        const QJsonArray types = m["types"].toArray();
        if (!types.isEmpty())
        {
            s.targets[i].types[0] = u8(types[0].toInt());
            s.targets[i].types[1] = u8(types.size() > 1 ? types[1].toInt() : types[0].toInt());
        }
        const QString st = m["status"].toString();
        s.targets[i].status = st == "par" ? 1 : st == "slp" ? 2 : st == "frz" ? 3 : st == "brn" ? 4 : (st == "psn" || st == "tox") ? 5 : 0;
        const QJsonArray b = m["boosts"].toArray();
        for (int k = 0; k < 7 && k < b.size(); k++) s.targets[i].stages[k] = u8(std::clamp(b[k].toInt() + 6, 0, 12));
    }
    s.engine = true;
    // The new-game settings may have turned the numbers off for this save (NewGameSetup: no field
    // strip, no effectiveness, no damage ranges, no substitute / Disguise tags); what the targets
    // reach still comes from the engine, so the target screen stays right.
    const bool numbers = !(gameSettings & NewGameSetup::NoNumbers);
    // the field strip: weather / terrain / field-wide, then each side's
    if (numbers)
    {
        const QJsonObject f = engineDoc["field"].toObject();
        QStringList all, sides[2];
        if (f.contains("weather")) all << EngineEffect(f["weather"].toObject());
        if (f.contains("terrain")) all << EngineEffect(f["terrain"].toObject());
        for (const QJsonValue& v : f["field"].toArray()) all << EngineEffect(v.toObject());
        const QJsonArray sa = f["sides"].toArray();
        for (int k = 0; k < 2 && k < sa.size(); k++)
            for (const QJsonValue& v : sa[k].toArray()) sides[k] << EngineEffect(v.toObject());
        auto put = [](char* out, const QStringList& l) {
            const QByteArray u = l.join(QString::fromUtf8(" · ")).toUtf8();
            std::snprintf(out, 96, "%s", u.constData());
        };
        put(s.fieldAll, all);
        put(s.fieldOurs, sides[0]);
        put(s.fieldTheirs, sides[1]);
    }
    // the chooser's moves against each Pokemon on the field
    const int place = s.triple ? (s.chooser == 0 ? 0 : s.chooser == 1 ? 2 : 1) : tagLayout ? 0 : (s.chooser & 1);
    QJsonObject ch;
    for (const QJsonValue& v : engineDoc["choosers"].toArray()) if (v.toObject()["place"].toInt() == place) ch = v.toObject();
    if (ch.isEmpty()) return;
    const QJsonArray moves = ch["moves"].toArray();
    for (int k = 0; k < 4; k++)
    {
        if (!s.moves[k].id) continue;
        QJsonObject em;
        for (const QJsonValue& v : moves) if (v.toObject()["slot"].toInt() == k) em = v.toObject();
        if (em.isEmpty()) continue;
        auto mi = moveInfo.find(s.moves[k].id);
        if (mi != moveInfo.end() && EngineId(mi->second.name) != em["id"].toString()) continue;   // (not the same move: trust nothing)
        const bool fixed = em["fixed"].toBool();
        for (const QJsonValue& tv : em["targets"].toArray())
        {
            const QJsonObject t = tv.toObject();
            for (int i = 0; i < n; i++)
            {
                if (pos[i] != t["pos"].toInt()) continue;
                EngineCell& c = s.cells[k][i];
                c.flags = 0;
                if (t["reach"].toBool()) c.flags |= 2;
                if (!numbers) continue;
                if (t["blocked"].toBool()) c.flags |= CellBlocked;
                if (t["disguise"].toBool()) c.flags |= CellDisguise;
                if (t["sub"].toBool()) c.flags |= CellSub;
                if (t["breaks"].toBool()) c.flags |= CellBreaks;
                if (t["can_break"].toBool()) c.flags |= CellCanBreak;
                if (t.contains("eff")) { c.flags |= 32; c.eff4 = s8(std::lround(t["eff"].toDouble() * 4)); }
                if (t.contains("min_pct"))
                {
                    c.flags |= 1;
                    c.minPct10 = u16(std::lround(t["min_pct"].toDouble() * 10));
                    c.maxPct10 = u16(std::lround(t["max_pct"].toDouble() * 10));
                    if (t["ko"].toBool()) c.flags |= 4;
                    if (t["can_ko"].toBool()) c.flags |= 8;
                    if (fixed) c.flags |= 16;
                }
            }
        }
    }
    // the target screen: the Pokemon the chosen move reaches, by the engine's own rule (a
    // damaging move; status moves keep allowTargets' kinds, the user's own slot isn't a target here)
    if (s.mode == Targets)
    {
        int slot = -1;
        for (int k = 0; k < 4; k++) if (chosenMove && s.moves[k].id == chosenMove) slot = k;
        auto mi = moveInfo.find(chosenMove);
        // (a random foe's move: the game's screen takes only the user's own button: allowTargets)
        if (slot >= 0 && mi != moveInfo.end() && mi->second.category != "status" && (s.triple || mi->second.target != "random_foe"))
        {
            bool any = false;
            for (int i = 0; i < n; i++) any |= (s.cells[slot][i].flags & 2) != 0;
            if (any) for (int i = 0; i < n; i++) s.allowed[i] = s.targets[i].valid && (s.cells[slot][i].flags & 2);
        }
    }
}

// The move list's line for move `slot`: what it does to each Pokemon it reaches (the foes first),
// e.g. "Bronzor x0 · Vaporeon 38-46% · Blastoise x4 74-90%". Empty = nothing to say.
QString BattlePanel::engineRanges(int slot) const
{
    if (slot < 0 || slot > 3) return QString();
    const std::vector<int> order = state.triple ? std::vector<int>{0, FoeCentre, 1, 2, AllyCentre, 3} : std::vector<int>{0, 1, 2, 3};
    QStringList parts;
    for (int i : order)
    {
        const EngineCell& c = state.cells[slot][i];
        if (!state.targets[i].valid || !(c.flags & 2) || !(c.flags & (1 | 32 | CellBlocked | CellDisguise))) continue;
        QString t = displayName(state.targets[i].species, state.targets[i].nick);
        if (c.flags & (CellBlocked | CellDisguise | CellSub)) { parts << t + " " + engineTag(c); continue; }
        const int e = (c.flags & 32) ? c.eff4 : 4;
        if (e == 0) { parts << t + QString::fromUtf8(" ×0"); continue; }
        if (e == 16) t += QString::fromUtf8(" ×4");
        else if (e == 8) t += QString::fromUtf8(" ×2");
        else if (e == 2) t += QString::fromUtf8(" ×½");
        else if (e == 1) t += QString::fromUtf8(" ×¼");
        if (c.flags & 1)
        {
            if (c.flags & 4) t += " KO";
            else if (c.flags & 16 || c.minPct10 == c.maxPct10) t += QString(" %1%").arg(int(c.maxPct10 / 10.0 + 0.5));
            else t += QString::fromUtf8(" %1–%2%").arg(int(c.minPct10 / 10.0 + 0.5)).arg(int(c.maxPct10 / 10.0 + 0.5));
        }
        parts << t;
    }
    return parts.join(QString::fromUtf8(" · "));
}

// A cell's words when a substitute or Disguise is in the way (Engine 7): "x2 breaks sub",
// "x½ 40–48% of sub", "blocked" (a status move the substitute stops), "Disguise" (the first hit
// does nothing); else the effectiveness and range as before.
QString BattlePanel::engineTag(const EngineCell& c)
{
    if (c.flags & CellDisguise) return "Disguise";
    if (c.flags & CellBlocked) return "blocked";
    QString eff;
    if (c.flags & 32)
        switch (c.eff4)
        {
        case 16: eff = QString::fromUtf8("\u00d74 "); break;
        case 8: eff = QString::fromUtf8("\u00d72 "); break;
        case 2: eff = QString::fromUtf8("\u00d7\u00bd "); break;
        case 1: eff = QString::fromUtf8("\u00d7\u00bc "); break;
        case 0: return QString::fromUtf8("\u00d70");
        default: break;
        }
    if (!(c.flags & CellSub) || !(c.flags & 1)) return eff.trimmed();
    if (c.flags & CellBreaks) return eff + "breaks sub";
    const int lo = int(c.minPct10 / 10.0 + 0.5), hi = int(c.maxPct10 / 10.0 + 0.5);
    return eff + (lo == hi ? QString("%1% of sub").arg(hi) : QString::fromUtf8("%1\u2013%2% of sub").arg(lo).arg(hi));
}

// The field strip: a thin box right above the HP boxes, our side's effects on the left (blue),
// the weather / field in the middle, the foes' side on the right (red). Only what is up.
void BattlePanel::paintFieldStrip(QPainter& p, const Dock& d)
{
    const QString all = QString::fromUtf8(state.fieldAll), ours = QString::fromUtf8(state.fieldOurs), theirs = QString::fromUtf8(state.fieldTheirs);
    if (all.isEmpty() && ours.isEmpty() && theirs.isEmpty()) return;
    const qreal s = d.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = p.font();
    PanelStyle::SetGameFont(f, std::max(8, 12 * d.unit));
    p.setFont(f);
    QFontMetricsF fm(f);
    const qreal h = 20 * s;
    QRectF strip(d.hp.x(), d.hp.top() - d.gap / 2.0 - h, d.hp.width(), h);
    // three chips, each only as wide as its text (the middle one centred)
    auto chip = [&](const QString& t, const QColor& col, int align) {
        if (t.isEmpty()) return;
        // (the sides share the width with the middle chip when there is one, else half each)
        const qreal cap = align == Qt::AlignHCenter ? strip.width() / 2.2 : all.isEmpty() ? strip.width() / 2 - 4 * s : strip.width() / 3.2;
        const qreal w = std::min(fm.horizontalAdvance(t) + 16 * s, cap);
        qreal x = align == Qt::AlignLeft ? strip.x() : align == Qt::AlignRight ? strip.right() - w : strip.center().x() - w / 2;
        QRectF r(x, strip.y(), w, h);
        DockBox(p, r, col, s);
        ShadowText(p, r.adjusted(8 * s, 0, -8 * s, 0), Qt::AlignCenter, fm.elidedText(t, Qt::ElideRight, w - 16 * s), QColor(240, 242, 248));
    };
    chip(ours, QColor(72, 136, 232), Qt::AlignLeft);
    chip(all, QColor(200, 208, 224), Qt::AlignHCenter);
    chip(theirs, QColor(224, 80, 64), Qt::AlignRight);
    p.restore();
}

void BattlePanel::paintHPBoxes(QPainter& p, const Dock& d)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = d.s;
    // two columns (ours left, foes right), one row per Pokemon on the field (3 in a triple)
    const int rows = state.triple ? 3 : 2;
    const int gap = d.gap, bw = (d.hp.width() - gap) / 2, vgap = gap / 2, bh = (d.hp.height() - (rows - 1) * vgap) / rows;
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    QFont small = font;
    PanelStyle::SetGameFont(small, std::max(8, 12 * d.unit));

    auto box = [&](const Mon& m, int x, int row, bool ours) {
        if (!m.valid) return;
        QRectF r(x, d.hp.y() + row * (bh + vgap), bw, bh);
        if (!paintingAs) hpBoxRects.push_back({r, m.id, ours});   // (moved into window pixels after paintBattle)
        const QColor side = ours ? QColor(72, 136, 232) : QColor(224, 80, 64);
        DockBox(p, r, side, s);
        QRectF in = r.adjusted(8 * s, 3 * s, -8 * s, -4 * s);
        bool fainted = m.hp == 0;
        QString name = displayName(m.species, m.nick);
        p.setFont(font);
        // rows: name / HP bar / stat stage chips
        const qreal lineH = in.height() * 0.40, barH = in.height() * 0.27;
        QRectF top(in.x(), in.y(), in.width(), lineH);
        QString lv = m.level ? QString("Lv%1").arg(m.level) : QString();
        qreal lvW = QFontMetricsF(small).horizontalAdvance(lv) + 4 * s;
        // status: an icon before the level (FNT in words)
        const bool statusIcon = !fainted && m.status >= 1 && m.status <= 5;
        const qreal iconD = std::min(lineH * 0.9, 15 * s);
        qreal tagW = fainted ? QFontMetricsF(small).horizontalAdvance("FNT") + 8 * s : statusIcon ? iconD + 4 * s : 0;
        // Engine 9: the rarity's tier word after the name, in the tier's colour
        const QString tier = TierName(m.rarity);
        qreal tierW = tier.isEmpty() ? 0 : QFontMetricsF(small).horizontalAdvance(tier) + 6 * s;
        QString shown = QFontMetricsF(font).elidedText(name, Qt::ElideRight, in.width() - lvW - tagW - tierW - 4 * s);
        ShadowText(p, top, Qt::AlignLeft | Qt::AlignVCenter, shown, fainted ? QColor(150, 150, 156) : QColor(248, 248, 248));
        if (!tier.isEmpty())
        {
            qreal nameW = QFontMetricsF(font).horizontalAdvance(shown);
            p.setFont(small);
            ShadowText(p, QRectF(top.x() + nameW + 5 * s, top.y(), tierW, top.height()), Qt::AlignLeft | Qt::AlignVCenter, tier,
                       fainted ? QColor(150, 150, 156) : TierColor(m.rarity));
            p.setFont(font);
        }
        p.setFont(small);
        ShadowText(p, top, Qt::AlignRight | Qt::AlignVCenter, lv, QColor(210, 214, 224));
        if (fainted)
        {
            QRectF tr(in.right() - lvW - tagW, top.center().y() - 6 * s, tagW - 3 * s, 12 * s);
            QPainterPath tp;
            tp.addRoundedRect(tr, 3 * s, 3 * s);
            p.fillPath(tp, QColor(110, 110, 110));
            p.setPen(Qt::white);
            p.drawText(tr, Qt::AlignCenter, "FNT");
        }
        else if (statusIcon)
            StatusIcon(p, QRectF(in.right() - lvW - iconD - 2 * s, top.center().y() - iconD / 2, iconD, iconD), m.status);
        // HP bar, and our HP in numbers
        float frac = m.maxHP ? float(m.hp) / m.maxHP : 0;
        QString hpText = ours ? QString("%1/%2").arg(m.hp).arg(m.maxHP) : QString();
        qreal hpW = ours ? QFontMetricsF(small).horizontalAdvance(hpText) + 6 * s : 0;
        QRectF barRow(in.x(), in.y() + lineH, in.width(), barH);
        QRect bar(int(barRow.x()), int(barRow.center().y() - 3 * s), int(barRow.width() - hpW), int(6 * s));
        HPBar(p, bar, frac);
        p.setFont(small);   // (HPBar draws its label in a tiny font)
        if (ours) ShadowText(p, barRow, Qt::AlignRight | Qt::AlignVCenter, hpText, QColor(230, 234, 242));
        // stat stages, as the games count them: +1 .. +6 green, -1 .. -6 red
        static const char* stageNames[7] = {"Atk", "Def", "SpA", "SpD", "Spe", "Acc", "Eva"};
        QFont chipF = small;
        PanelStyle::SetGameFont(chipF, std::max(8, 11 * d.unit));
        p.setFont(chipF);
        QFontMetricsF cfm(chipF);
        const qreal chipH = std::min(in.bottom() - barRow.bottom(), 13 * s);
        qreal cx = in.x();
        for (int k = 0; k < 7 && !fainted; k++)
        {
            int st = int(m.stages[k]) - 6;
            if (!st) continue;
            QString txt = QString("%1%2%3").arg(stageNames[k]).arg(st > 0 ? "+" : QString::fromUtf8("\u2212")).arg(std::abs(st));
            qreal cw = cfm.horizontalAdvance(txt) + 8 * s;
            if (cx + cw > in.right()) break;   // no room: the rest are left out
            QRectF chip(cx, barRow.bottom() + (in.bottom() - barRow.bottom() - chipH) / 2, cw, chipH);
            QPainterPath cp;
            cp.addRoundedRect(chip, chipH / 2, chipH / 2);
            p.fillPath(cp, st > 0 ? QColor(46, 150, 72) : QColor(196, 52, 52));
            ShadowText(p, chip, Qt::AlignCenter, txt, QColor(255, 255, 255));
            cx = chip.right() + 3 * s;
        }
    };
    // ours on the left, foes on the right (their 1st, on the right of the field, first like the
    // game's boxes); a triple in party order: ours left, centre, right, the foe's right, centre, left
    std::vector<const Mon*> foes, ours;
    const std::vector<int> foeOrder = state.triple ? std::vector<int>{1, FoeCentre, 0} : std::vector<int>{1, 0};
    const std::vector<int> ourOrder = state.triple ? std::vector<int>{2, AllyCentre, 3} : std::vector<int>{2, 3};
    for (int i : foeOrder) if (state.targets[i].valid) foes.push_back(&state.targets[i]);
    for (int i : ourOrder) if (state.targets[i].valid) ours.push_back(&state.targets[i]);
    // fewer than the rows: they sit in the lower rows, next to the buttons
    for (size_t i = 0; i < ours.size(); i++) box(*ours[i], d.hp.x(), int(i + rows - ours.size()), true);
    for (size_t i = 0; i < foes.size(); i++) box(*foes[i], d.hp.right() + 1 - bw, int(i + rows - foes.size()), false);
    p.restore();
    paintAffixPopup(p, d);
}

// Engine 9 (docs/BATTLE_ENGINE.md "Engine 9" -> "On the summary, party and battle screens"): the
// affix pop-up above the HP boxes: "Champion Lillipup", then each affix the player may see (ours
// all, a foe's once it showed itself: IronEngine::AffixJson) with what it does (src/affixes.json via
// battle_data.tsv A lines), prefixes blue, suffixes pink; for a foe how many of its tier's count
// have shown.
void BattlePanel::paintAffixPopup(QPainter& p, const Dock& d)
{
    if (affixPopup < 0) return;
    auto it = affixInfo.find(affixPopup);
    if (it == affixInfo.end() || it->second.rarity <= 0) return;
    const AffixInfo& a = it->second;
    const qreal s = d.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont head = p.font(), name = p.font(), text = p.font();
    PanelStyle::SetGameFont(head, 16 * d.unit);
    int nameSize = std::max(8, 13 * d.unit), textSize = std::max(8, 11 * d.unit);
    const qreal pad = 10 * s, colGap = 10 * s;
    static const int lo[5] = {0, 1, 2, 4, 6}, hi[5] = {0, 2, 4, 6, 8};
    const int rar = std::clamp(a.rarity, 1, 4);
    QString foot = affixPopupOurs ? QString() : a.affixes.isEmpty()
        ? QString("No affix shown yet (%1–%2 hidden)").arg(lo[rar]).arg(hi[rar])
        : QString("%1 shown of %2–%3").arg(a.affixes.size()).arg(lo[rar]).arg(hi[rar]);
    // The room above the HP boxes: all of it on a PC; on a phone it stops below R / fast forward
    // (the top ~27% of the window's right column). A list that doesn't fit goes into two columns:
    // on a PC the card widens to the left, over the battle; on a phone it becomes a card in the
    // middle of the window (2026-12-01: a Legendary's eight affixes ran off the top of the phone's
    // screen, over R and the menu button); then smaller text.
    const bool phone = PhoneLayout() && !paintingAs;
    // the sideways battle screen: a foe's pop-up under the foes' row (right-aligned, down to the
    // buttons), ours above our row (left-aligned, up to below the round button, top left there)
    const bool wide = d.wide, below = wide && !affixPopupOurs;
    const QRectF anchor = !wide ? QRectF(d.hp) : affixPopupOurs ? d.ourHp : d.foeHp;
    const qreal belowTop = d.foeHp.bottom() + 40 * d.k;
    qreal minTop = phone && !wide ? (d.grid.bottom() + 8 * s) * 0.27 : 0;
    if (wide && !paintWin.isEmpty())
    {
        const int H = paintWin.height(), btn = std::max(24, int(std::max(28, int(H * 0.085)) * 0.75)), m = int(H * 0.03);
        minTop = m + btn + 6 + TouchControls::CornerMargin() * 0.5 - battleOff.y();
    }
    // on a PC the round button sits at the window's top right in battle (paintMenu): a pop-up that
    // reaches above its bottom keeps left of it (2026-12-01: at a big window two columns reached the
    // top, under it). btnLeft / btnBottom in this painter's coordinates.
    qreal btnLeft = 1e9, btnBottom = -1e9;
    if (!phone && !wide && !paintWin.isEmpty())
    {
        const int H = paintWin.height(), W = paintWin.width();
        const int btn = std::max(24, int(std::max(28, int(H * 0.085)) * 0.75)), m = int(H * 0.03);
        btnLeft = W - btn - m - 6 - battleOff.x();
        btnBottom = m + btn + 6 - battleOff.y();
    }
    const qreal room = below ? d.H - (576 - 300) * d.k - belowTop : anchor.top() - d.gap - minTop;
    QRectF bigCard;   // (the phone's middle card, in this painter's coordinates)
    if (phone && !paintWin.isEmpty())
        bigCard = QRectF(PhoneCard(TouchControls::FullArea(paintWin.width(), paintWin.height()).toRect())).translated(-QPointF(battleOff));
    struct Row { QString name, text; QColor col; qreal h; };
    std::vector<Row> rows;
    int cols = 1;
    qreal w = wide ? std::max<qreal>(anchor.width(), 330 * d.k) : d.hp.width(), colW = w - 2 * pad, h = 0;
    auto layout = [&]() {
        PanelStyle::SetGameFont(name, nameSize);
        PanelStyle::SetGameFont(text, textSize);
        colW = (w - 2 * pad - (cols - 1) * colGap) / cols;
        rows.clear();
        for (const QString& n : a.affixes)
        {
            const AffixScreens::Affix* def = affixScreens.affixByName(n);
            Row r{n, def ? def->text : QString(), def && !def->prefix ? PanelStyle::Duo::Pink : PanelStyle::Duo::Blue, 0};
            r.h = QFontMetricsF(name).height() + (r.text.isEmpty() ? 0 : QFontMetricsF(text).boundingRect(QRectF(0, 0, colW, 10000), Qt::TextWordWrap, r.text).height()) + 6 * s;
            rows.push_back(r);
        }
        h = pad + QFontMetricsF(head).height() + 4 * s;
        for (size_t k = 0; k < rows.size(); k += cols)
        {
            qreal rh = 0;
            for (int c = 0; c < cols && k + c < rows.size(); c++) rh = std::max(rh, rows[k + c].h);
            h += rh;
        }
        if (!foot.isEmpty()) h += QFontMetricsF(text).height() + 2 * s;
        h += pad;
    };
    layout();
    bool big = false;
    qreal limit = room;
    if (h > room && rows.size() > 1)
    {
        cols = 2;
        if (!bigCard.isEmpty()) { w = bigCard.width(); limit = bigCard.height(); big = true; }
        else w = wide ? std::min<qreal>(2 * w, d.W - 2 * pad) : std::min<qreal>(2 * d.hp.width(), std::min<qreal>(d.hp.right(), btnLeft) - 8 * s);
        layout();
        while (h > limit && textSize > 8) { textSize--; nameSize = std::max(9, nameSize - 1); layout(); }
    }
    else if (h > room && !bigCard.isEmpty()) { w = bigCard.width(); limit = bigCard.height(); big = true; layout(); }
    QRectF card = big ? QRectF(bigCard.x(), bigCard.center().y() - std::min(h, limit) / 2, w, std::min(h, limit))
                : below ? QRectF(std::max<qreal>(pad, anchor.right() - w), belowTop, w, h)
                : wide ? QRectF(std::min(anchor.left(), d.W - pad - w), std::max<qreal>(minTop, anchor.top() - d.gap - h), w, h)
                       : QRectF(d.hp.right() - w, std::max<qreal>(minTop, d.hp.top() - d.gap - h), w, h);
    if (!big && card.top() < btnBottom && card.right() > btnLeft) card.moveRight(btnLeft);   // (clear of the round button)
    if (!paintingAs) { affixPopupBig = big; affixPopupRect = card.translated(QPointF(battleOff)); }
    if (big)   // (dim what's behind the middle card)
        p.fillRect(QRectF(-QPointF(battleOff), QSizeF(paintNow.isEmpty() ? paintWin : paintNow)), QColor(0, 0, 0, 120));
    const qreal tw = w - 2 * pad;
    PanelStyle::DuoCard(p, card, 10 * s, 240);
    QPainterPath edge;
    edge.addRoundedRect(card, 10 * s, 10 * s);
    p.setPen(QPen(TierColor(a.rarity), 2 * s));
    p.drawPath(edge);
    qreal y = card.y() + pad;
    const QString who = a.nickname.isEmpty() ? displayName(a.species, nullptr) : a.nickname;
    p.setFont(head);
    const qreal th = QFontMetricsF(head).height();
    ShadowText(p, QRectF(card.x() + pad, y, tw, th), Qt::AlignLeft | Qt::AlignVCenter, TierName(a.rarity), TierColor(a.rarity));
    const qreal tierW = QFontMetricsF(head).horizontalAdvance(TierName(a.rarity) + " ");
    ShadowText(p, QRectF(card.x() + pad + tierW, y, tw - tierW, th), Qt::AlignLeft | Qt::AlignVCenter, who, QColor(248, 248, 248));
    y += th + 4 * s;
    for (size_t k = 0; k < rows.size(); k += cols)
    {
        qreal rh = 0;
        for (int c = 0; c < cols && k + c < rows.size(); c++)
        {
            const Row& r = rows[k + c];
            const qreal x = card.x() + pad + c * (colW + colGap);
            p.setFont(name);
            const qreal nh = QFontMetricsF(name).height();
            ShadowText(p, QRectF(x, y, colW, nh), Qt::AlignLeft | Qt::AlignVCenter, r.name, r.col);
            if (!r.text.isEmpty())
            {
                p.setFont(text);
                p.setPen(PanelStyle::Duo::Dim);
                p.drawText(QRectF(x, y + nh, colW, r.h - nh), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, r.text);
            }
            rh = std::max(rh, r.h);
        }
        y += rh;
    }
    if (!foot.isEmpty())
    {
        p.setFont(text);
        p.setPen(PanelStyle::Duo::Dim);
        p.drawText(QRectF(card.x() + pad, y, tw, QFontMetricsF(text).height()), Qt::AlignLeft | Qt::AlignVCenter, foot);
    }
    p.restore();
}

void BattlePanel::paintMoveInfo(QPainter& p, const QRect& areaMax, int slot, int bh)
{
    const Move& m = state.moves[slot];
    auto it = moveInfo.find(m.id);
    if (it == moveInfo.end()) return;
    const MoveInfo& mi = it->second;
    // the card is as tall as its contents (header, stats, target line, description), bottom-aligned
    QRect area = areaMax;
    {
        QFont f = p.font();
        const int pad = bh * 0.28;
        int fixed = bh * 0.62 + pad * 0.8 + pad * 0.6 + bh * 0.62 + pad * 0.6 + bh * 0.36 + pad;
        int w = areaMax.width() - 2 * pad, size = std::max(10, int(bh * 0.4)), need = 0;
        for (; size > 7; size--)
        {
            PanelStyle::SetGameFont(f, size);
            need = QFontMetrics(f).boundingRect(QRect(0, 0, w, 10000), Qt::TextWordWrap, QString::fromStdString(mi.desc)).height();
            if (fixed + need <= areaMax.height()) break;
        }
        int h = std::min(areaMax.height(), fixed + need + pad / 2);
        area = QRect(areaMax.x(), areaMax.bottom() - h, areaMax.width(), h);
    }
    const QColor tc = TypeColors[mi.type % TypeCount];
    p.save();
    QPainterPath card;
    qreal rad = bh * 0.3;
    card.addRoundedRect(area, rad, rad);
    p.fillPath(card, QColor(250, 250, 252, 246));
    p.setPen(QPen(tc, std::max(2.0, bh * 0.06)));
    p.drawPath(card);

    QFont font = p.font();
    const int pad = bh * 0.28;
    QRect in = area.adjusted(pad, pad * 0.8, -pad, -pad);
    // header band in the type colour: name, type and category
    int headH = bh * 0.62;
    QRect head(area.x(), area.y(), area.width(), headH + pad * 0.8);
    QPainterPath hp;
    hp.addRoundedRect(head, rad, rad);
    QPainterPath clipBottom;
    clipBottom.addRect(QRectF(head.x(), head.y(), head.width(), head.height()));
    p.fillPath(hp.intersected(card), tc);
    PanelStyle::SetGameFont(font, std::max(10, int(bh * 0.38)));
    p.setFont(font);
    OutlinedText(p, QRect(in.x(), area.y(), in.width(), head.height()), Qt::AlignLeft | Qt::AlignVCenter,
                 QString::fromStdString(mi.name));
    QString cat = mi.category == "physical" ? "Physical" : mi.category == "special" ? "Special" : "Status";
    PanelStyle::SetGameFont(font, std::max(8, int(bh * 0.24)));
    p.setFont(font);
    OutlinedText(p, QRect(in.x(), area.y(), in.width(), head.height()), Qt::AlignRight | Qt::AlignVCenter,
                 QString("%1 · %2").arg(TypeNames[mi.type % TypeCount]).arg(cat));

    // stats: Power, Accuracy, PP (and priority when it isn't 0)
    struct Stat { QString label, value; };
    std::vector<Stat> stats = {
        {"Power", mi.power > 1 ? QString::number(mi.power) : QString::fromUtf8("—")},
        {"Accuracy", mi.accuracy > 100 || mi.accuracy == 0 ? QString::fromUtf8("—") : QString("%1%").arg(mi.accuracy)},
        {"PP", QString("%1/%2").arg(m.pp).arg(m.maxPP ? m.maxPP : mi.pp)},
    };
    if (mi.priority) stats.push_back({"Priority", QString("%1%2").arg(mi.priority > 0 ? "+" : "").arg(mi.priority)});
    int top = head.bottom() + pad * 0.6;
    int sw = in.width() / (int)stats.size(), sh = bh * 0.62;
    for (int i = 0; i < (int)stats.size(); i++)
    {
        QRect c(in.x() + i * sw, top, sw - pad * 0.4, sh);
        QPainterPath cp;
        cp.addRoundedRect(c, sh * 0.2, sh * 0.2);
        p.fillPath(cp, QColor(236, 240, 248));
        PanelStyle::SetGameFont(font, std::max(7, int(bh * 0.2)));
        p.setFont(font);
        p.setPen(QColor(110, 118, 136));
        p.drawText(c.adjusted(0, sh * 0.06, 0, -sh / 2), Qt::AlignCenter, stats[i].label);
        PanelStyle::SetGameFont(font, std::max(9, int(bh * 0.3)));
        p.setFont(font);
        p.setPen(QColor(40, 44, 56));
        p.drawText(c.adjusted(0, sh * 0.42, 0, -sh * 0.04), Qt::AlignCenter, stats[i].value);
    }
    top += sh + pad * 0.6;

    // target, then the description (what the move does)
    static const std::map<std::string, const char*> targets = {
        {"adjacent", "Targets one Pokémon"}, {"self_or_ally", "The user or an ally"}, {"ally", "Targets an ally"},
        {"adjacent_foe", "Targets one foe"}, {"all_adjacent", "Hits all others on the field"},
        {"all_adjacent_foes", "Hits both foes"}, {"user_party", "Affects your side"}, {"self", "Targets the user"},
        {"everyone", "Affects every Pokémon"}, {"random_foe", "Hits a random foe"}, {"field", "Affects the whole field"},
        {"foe_side", "Affects the foes' side"}, {"user_side", "Affects your side"}, {"counter", "Hits back the last attacker"}};
    auto tg = targets.find(mi.target);
    PanelStyle::SetGameFont(font, std::max(8, int(bh * 0.24)));
    p.setFont(font);
    p.setPen(tc.darker(150));
    p.drawText(QRect(in.x(), top, in.width(), bh * 0.32), Qt::AlignLeft | Qt::AlignVCenter,
               QString::fromUtf8(tg != targets.end() ? tg->second : mi.target.c_str()));
    top += bh * 0.36;
    // the description, as large as fits
    QRect desc(in.x(), top, in.width(), in.bottom() - top);
    QString d = QString::fromStdString(mi.desc);
    int size = std::max(10, int(bh * 0.4));
    for (; size > 7; size--)
    {
        PanelStyle::SetGameFont(font, size);
        QFontMetrics fm(font);
        if (fm.boundingRect(desc, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, d).height() <= desc.height()) break;
    }
    p.setFont(font);
    p.setPen(QColor(40, 44, 56));
    p.drawText(desc, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, d);
    p.restore();
}

// Co-op from the feature menu: join with the settings in <ROM dir>/coop.txt (written with
// defaults the first time: a relay on this machine), or leave. Emulator thread (mutex held).
void BattlePanel::coopToggle()
{
    if (coop.status().phase != CoopSession::Off) { coop.leave(); return; }
    std::string address, name;
    coopConfig(address, name);
    coop.join(address, name);
}

// The relay to use and our name, from <ROM dir>/coop.txt (coop.2.txt for the second window; made
// with defaults if missing)
void BattlePanel::coopConfig(std::string& address, std::string& name)
{
    address = "127.0.0.1:7777";
    name = coopFile.find("coop.txt") != std::string::npos ? "Player" : "Player 2";
    std::ifstream in(coopFile);
    if (!in)
    {
        std::ofstream out(coopFile);
        out << "# Duotone co-op (docs/COOP.md). The relay to join, and the name others see.\n"
               "address = 127.0.0.1:7777\n"
               "name = " << (coopFile.find("coop.txt") != std::string::npos ? "Player" : "Player 2") << "\n";
    }
    std::string line;
    while (std::getline(in, line))
    {
        auto eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        auto trim = [](std::string v) { v.erase(0, v.find_first_not_of(" \t\r")); v.erase(v.find_last_not_of(" \t\r") + 1); return v; };
        std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (key == "address" && !value.empty()) address = value;
        else if (key == "name" && !value.empty()) name = value;
    }
}

// The co-op status line, top left over the map, and the partner's name over their head.
//
// The field camera follows the player, so the partner's place on the top screen depends only on
// how far away they are (both characters' world positions, in tiles, read every frame so the tag
// moves with the sprite). Measured 2026-11-21 in Aspertia (the 16:9 field view, DS pixels):
// the player's head is at (127.5, 72.5); a tile is 13.5 pixels across on the player's row and
// the rows shrink going up the screen (the camera is tilted): partner heads at offsets (3, 0),
// (0, -3), (0, 3), (-4, -2), (5, 2) tiles were at (168, 72.5), (128, 37.5), (128, 120),
// (77.5, 49), (200, 102.5), which x = 13.5 dx (1 + 0.037 dz), y = 13.5 dz + 0.6 dz^2 fits within
// ~2 pixels. Maps with another camera (some interiors) put it a little off.
// Engine 5: the partner's VS challenge, a card at the top of the field: the question, Accept
// (green) and Decline (pink); the co-op page has the same two (the controller's way).
void BattlePanel::paintVsPrompt(QPainter& p, int winW, int winH)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal u = std::max<qreal>(1.0, std::min(winW / 640.0, winH / 360.0));
    const QRectF card(winW / 2.0 - 190 * u, 14 * u, 380 * u, 92 * u);
    PanelStyle::DuoCard(p, card, 10 * u);
    QFont f = p.font();
    PanelStyle::SetGameFont(f, int(16 * u));
    p.setFont(f);
    PanelStyle::OutlinedText(p, QRect(int(card.x()), int(card.y() + 10 * u), int(card.width()), int(26 * u)), Qt::AlignCenter,
                             vsPromptText, PanelStyle::Duo::Text);
    const QRect accept(int(card.x() + 30 * u), int(card.y() + 46 * u), int(150 * u), int(34 * u));
    const QRect decline(int(card.right() - 180 * u), int(card.y() + 46 * u), int(150 * u), int(34 * u));
    PanelStyle::GameButton(p, accept, PanelStyle::Duo::Green, 8 * u);
    PanelStyle::GameButton(p, decline, PanelStyle::Duo::Pink, 8 * u);
    PanelStyle::OutlinedText(p, accept, Qt::AlignCenter, "Accept", PanelStyle::Duo::Text);
    PanelStyle::OutlinedText(p, decline, Qt::AlignCenter, "Decline", PanelStyle::Duo::Text);
    if (!paintingAs) { vsAcceptRect = accept; vsDeclineRect = decline; }
    p.restore();
}

void BattlePanel::paintCoop(QPainter& p, int winW, int winH)
{
    if (coopTag && !coopTagName.isEmpty() && topScreenShown)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const qreal dx = coopTagDx, dz = coopTagDz;
        // (measured at 16:9; the cameras widen to the shape the top screen is shown at, so a
        // wider screen fits more tiles across: fewer DS pixels each; heights don't change)
        const qreal across = topAspectShown > 0 ? (16.0 / 9.0) / topAspectShown : 1.0;
        const qreal hx = 127.5 + 128.0 * viewPanNow + 13.5 * across * dx * (1 + 0.037 * dz), hy = 72.5 + 13.5 * dz + 0.6 * dz * dz;   // (+ the X menu's camera pan)
        // DS pixels -> window through the top screen's place in the window (whatever the layout:
        // top screen only, both screens, letterboxed...); the first version assumed the top
        // screen filled the window, and the tag flew off vertically when it didn't
        const QPointF head = topScreen.map(QPointF(hx, hy - 6));
        const qreal sy = topScreen.map(QLineF(0, 0, 0, 192)).length() / 192.0;   // window pixels per DS pixel
        QFont f = p.font();
        const int px = std::max(11, int(sy * 6));
        PanelStyle::SetGameFont(f, px);
        p.setFont(f);
        QFontMetricsF fm(f);
        const qreal tw = fm.horizontalAdvance(coopTagName) + px * 0.8, th = fm.height() + px * 0.2;
        QRectF tr(head.x() - tw / 2, head.y() - th, tw, th);   // just above the head
        QPainterPath tb;
        tb.addRoundedRect(tr, th / 2, th / 2);
        p.fillPath(tb, QColor(16, 40, 30, 190));
        p.setPen(QColor(236, 248, 240));
        p.drawText(tr, Qt::AlignCenter, coopTagName);
        p.restore();
    }
    if (coopLine.isEmpty()) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = p.font();
    const int px = std::max(12, int(winH / 192.0 * 7));
    PanelStyle::SetGameFont(f, px);
    p.setFont(f);
    QFontMetricsF fm(f);
    const qreal pad = px * 0.5, w = std::min<qreal>(fm.horizontalAdvance(coopLine) + 2 * pad, winW * 0.9);
    QRectF r(px * 0.6, px * 0.6, w, fm.height() + pad);
    QPainterPath bg;
    bg.addRoundedRect(r, r.height() / 2, r.height() / 2);
    p.fillPath(bg, QColor(16, 40, 30, 200));
    p.setPen(QPen(QColor(52, 168, 112), std::max(1.0, px / 10.0)));
    p.drawPath(bg);
    p.setPen(QColor(236, 248, 240));
    p.drawText(r.adjusted(pad, 0, -pad, 0), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(coopLine, Qt::ElideRight, r.width() - 2 * pad));
    // chats and waves, newest last, under it
    qreal y = r.bottom() + px * 0.4;
    for (const QString& t : coopToasts)
    {
        const qreal tw = std::min<qreal>(fm.horizontalAdvance(t) + 2 * pad, winW * 0.9);
        QRectF tr(r.left(), y, tw, fm.height() + pad);
        QPainterPath tb;
        tb.addRoundedRect(tr, tr.height() / 2, tr.height() / 2);
        p.fillPath(tb, QColor(250, 250, 252, 230));
        p.setPen(QPen(QColor(52, 168, 112), std::max(1.0, px / 10.0)));
        p.drawPath(tb);
        p.setPen(QColor(32, 40, 48));
        p.drawText(tr.adjusted(pad, 0, -pad, 0), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(t, Qt::ElideRight, tr.width() - 2 * pad));
        y = tr.bottom() + px * 0.3;
    }
    p.restore();
}

// --- the feature menu ---------------------------------------------------------------------

int BattlePanel::menuFirst() const
{
    // in battle only Debug report and Capture frames (the rest needs the map); in a test battle
    // also End test battle
    return state.inBattle && testFighting ? MenuTestBattles : state.inBattle ? MenuDebugReport : 0;
}

// The player build (IRON_RELEASE, docs/RELEASE.md) shows no developer items: the dev room, test
// battles, frame capture. menuItem(k) = the k-th item shown (-1 past the end), menuCount() = how many.
bool BattlePanel::menuDevItem(int i)
{
#ifdef IRON_RELEASE
    return i == MenuDevRoom || i == MenuTestBattles || i == MenuCapture;
#else
    (void)i;
    return false;
#endif
}

int BattlePanel::menuItem(int k) const
{
    for (int i = menuFirst(); i < MenuItems; i++)
        if (!menuDevItem(i) && k-- == 0) return i;
    return -1;
}

int BattlePanel::menuCount() const
{
    int n = 0;
    for (int i = menuFirst(); i < MenuItems; i++) n += menuDevItem(i) ? 0 : 1;
    return n;
}

void BattlePanel::setMenuOpen(bool open)
{
    if (open && !menuOpen)
    {
        menuCursor = 0;
        menuScroll = 0;
        menuFlingV = 0;
    }
    menuPress = TestPress();
    menuOpen = open;
}

// what a menu item does (a tap on the PC's rows or the phone's tiles, or A on a tile)
void BattlePanel::menuActivate(int i)
{
    if (i == 0) training.requestToggle();
    else if (i == 1) routeDex.requestToggle();
    else if (i == 2) touchToggleReq = true;
    else if (i == 3) { settingsOpen = true; settingsCursor = 0; }
    else if (i == 4) { coopOpen = true; coopView = 0; coopCursor = 0; }
    else if (i == MenuOptionsBridge::PageCredits)   // (Options -> More -> Credits: screen 51, MenuCredits.cpp; else the old page)
    {
        // (the game's menu is still closing when this comes: frame() opens the page once it has)
        if (menus.isEnabled()) creditsWant = 120;
        else { settingsOpen = true; settingsTab = 4; creditsOpen = true; creditsScroll = 0; }
    }
    else if (i == MenuDevRoom) devRoom(!isDevRoomZone(routeDex.zone()));
    else if (i == MenuTestBattles && state.inBattle) endTestBattle();   // in a test battle: End test battle
    else if (i == MenuTestBattles) { reopenTestList(); }
    else if (i == MenuDebugReport) saveReport("the player picked Debug report");
    else if (i == MenuBattleLog) saveBattleLog();
    else captureFrames();
    setMenuOpen(false);
    stateVersion++;
}

// a tap on the phone page (lifted without dragging): Close, a tile; outside the card closes it
void BattlePanel::menuTap(int x, int y)
{
    if (menuCloseRect.contains(x, y)) { setMenuOpen(false); return; }
    if (menuBody.contains(x, y))
        for (int k = 0, i; (i = menuItem(k)) >= 0; k++)
            if (menuItemRects[i].contains(x, y)) { menuCursor = k; menuActivate(i); return; }
    if (!menuCard.contains(x, y)) setMenuOpen(false);
}

void BattlePanel::stepMenuFling()
{
    if (menuFlingV == 0) return;
    auto now = std::chrono::steady_clock::now();
    qreal dt = std::min<qreal>(0.05, std::chrono::duration<qreal>(now - menuFlingAt).count());
    menuFlingAt = now;
    menuScroll += menuFlingV * dt;
    menuFlingV *= std::exp(-2.6 * dt);
    if (menuScroll <= 0 || menuScroll >= menuMaxScroll || std::abs(menuFlingV) < 30) menuFlingV = 0;
    menuScroll = std::clamp<qreal>(menuScroll, 0, menuMaxScroll);
}

// The menu on a phone: the window dimmed, a centred card (PhoneCard of the window less the
// cutout), MENU and a Close button along the top, the items as tiles in a grid (3 across held
// sideways, 2 upright), each at least 44 units tall; when they don't fit (a small window) the
// tiles scroll by dragging, with a thin bar at the right.
void BattlePanel::paintMenuPhone(QPainter& p, int winW, int winH)
{
    const bool inCoop = coop.status().phase != CoopSession::Off;
    const bool testBattle = state.inBattle && testFighting;
    const bool inDevRoom = isDevRoomZone(routeDex.zone());
    const char* items[MenuItems] = {"Stat training", "Route Pokédex", "Touch screen", "Settings", inCoop ? "Co-op room" : "Co-op",
                                    inDevRoom ? "Leave dev room" : "Dev room",
                                    testBattle ? "End test battle" : "Test battles", "Debug report", "Save battle log", "Capture frames"};
    // the PC menu's colours, item for item
    static const QColor colors[MenuItems] = {QColor(240, 150, 60), QColor(72, 136, 232), QColor(96, 104, 128),
                                             QColor(120, 96, 168), QColor(52, 168, 112), QColor(60, 150, 160), QColor(200, 120, 40),
                                             QColor(150, 110, 90), QColor(90, 130, 150), QColor(176, 84, 120)};
    stepMenuFling();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, winW, winH), QColor(12, 13, 19, 205));
    menuCard = PhoneCard(TouchControls::FullArea(winW, winH).toRect());
    const QRect& card = menuCard;
    PanelStyle::DuoCard(p, card, std::min(card.width(), card.height()) * 0.06);
    const int unit = std::max(12, std::min(card.width() / 16, winH / 22));
    QFont font = p.font();

    // header: MENU, Close
    const int hh = std::max(44, int(unit * 2.4));
    QRect head(card.x() + unit * 0.7, card.y() + unit * 0.6, card.width() - unit * 1.4, hh);
    menuCloseRect = QRect(head.right() - unit * 5.2, head.y(), unit * 5.2, hh);
    PanelStyle::GameButton(p, menuCloseRect, QColor(96, 104, 128), hh * 0.3);
    PanelStyle::SetGameFont(font, std::max(16, int(hh * 0.45)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, menuCloseRect, Qt::AlignCenter, "Close");
    PanelStyle::SetGameFont(font, std::max(16, int(unit * 1.2)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(head.x() + unit * 0.2, head.y(), menuCloseRect.x() - head.x(), hh), Qt::AlignLeft | Qt::AlignVCenter,
                             state.inBattle ? "BATTLE MENU" : "MENU");
    const int n = menuCount();
    if (menuCursor > n) menuCursor = n;
    if (menuCursor == n) PanelStyle::DuoHighlight(p, QRectF(menuCloseRect).adjusted(-4, -4, 4, 4), hh * 0.3 + 4, 4);

    // the tiles
    menuBody = QRect(head.x(), head.bottom() + 1 + unit * 0.7, head.width(), card.bottom() - head.bottom() - unit * 1.4);
    menuCols = winH > winW ? 2 : 3;
    const int cols = menuCols, rows = (n + cols - 1) / cols, gap = std::max(6, unit / 2);
    const int tw = (menuBody.width() - (cols - 1) * gap) / cols;
    const int th = std::clamp((menuBody.height() - (rows - 1) * gap) / std::max(1, rows), 44, int(unit * 5));
    menuPitch = th + gap;
    menuMaxScroll = std::max<qreal>(0, rows * menuPitch - gap - menuBody.height());
    menuScroll = std::clamp<qreal>(menuScroll, 0, menuMaxScroll);
    // (a single short row, in battle: in the middle of the body)
    const int used = rows * th + (rows - 1) * gap;
    const int y0 = menuBody.y() + (menuMaxScroll > 0 ? 0 : std::max(0, (menuBody.height() - used) / 2)) - int(menuScroll);
    for (QRect& r : menuItemRects) r = QRect();
    p.save();
    p.setClipRect(menuBody.adjusted(-6, -6, 6, 6));   // (room for the highlight)
    for (int k = 0; k < n; k++)
    {
        const int i = menuItem(k);
        QRect r(menuBody.x() + (k % cols) * (tw + gap), y0 + (k / cols) * (th + gap), tw, th);
        if (cols > 1 && rows == 1 && n < cols)   // fewer than a row: centred
            r.translate((cols - n) * (tw + gap) / 2, 0);
        menuItemRects[i] = r;
        if (!r.intersects(menuBody)) continue;
        PanelStyle::GameButton(p, r, colors[i], std::min(th, tw) * 0.22);
        PanelStyle::SetGameFont(font, std::clamp(int(th * 0.3), 12, int(unit * 1.15)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, r.adjusted(unit / 2, 0, -unit / 2, 0), Qt::AlignCenter | Qt::TextWordWrap, QString::fromUtf8(items[i]));
        if (k == menuCursor) PanelStyle::DuoHighlight(p, QRectF(r).adjusted(-4, -4, 4, 4), std::min(th, tw) * 0.22 + 4, 4);
    }
    p.restore();
    if (menuMaxScroll > 0)   // the scroll bar: where the tiles are
    {
        const qreal total = menuMaxScroll + menuBody.height();
        const qreal bh = std::max<qreal>(unit, menuBody.height() * menuBody.height() / total);
        const qreal by = menuBody.y() + (menuBody.height() - bh) * (menuScroll / menuMaxScroll);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(230, 234, 246, 170));
        p.drawRoundedRect(QRectF(card.right() - unit * 0.55, by, unit * 0.25, bh), unit * 0.12, unit * 0.12);
    }
    p.restore();
}

void BattlePanel::paintMenu(QPainter& p, int winW, int winH)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    int d = std::max(28, int(winH * 0.085)), m = int(winH * 0.03);
    // clear of a phone's rounded corner and cutout (TouchControls::Insets; nothing on a PC)
    const TouchControls::ScreenInsets ins = TouchControls::Insets();
    const int mx = m + int(std::max(TouchControls::CornerMargin() * 0.5, ins.right)), my = m + int(std::max(TouchControls::CornerMargin() * 0.5, ins.bottom));
    // in battle the battle UI sits at the bottom of the screen on PC (on a phone it's in the safe
    // area, clear of the controls column the button sits in): the button goes top-right there
#ifdef __ANDROID__
    const bool atTop = false;
#else
    const bool atTop = state.inBattle;
#endif
    if (state.inBattle) d = std::max(24, int(d * 0.75));   // smaller: only Debug report
    if (PhoneLayout() && winW > winH) d = std::max(d, 40);   // a phone: big enough for a finger (Start ends just left of it)
    menuButtonRect = QRect(winW - d - mx, atTop ? my : winH - d - my, d, d);
    if (state.inBattle && winW >= winH)
    {
        // the sideways battle screen (2026-12-01): the foes' HP boxes are top right and the
        // buttons bottom right, so the round button goes top left (clear of a phone's corner / cutout)
        const int lx = m + int(std::max(TouchControls::CornerMargin() * 0.5, ins.left));
        const int ty = m + int(std::max(TouchControls::CornerMargin() * 0.5, ins.top));
        menuButtonRect = QRect(lx, ty, d, d);
    }
    if (winH > winW)
    {
        // upright: on the map right of fast forward (on the Touch screen button's line); in battle
        // just above the battle panel's left end (its right end has the problems notch)
        if (state.inBattle && battleRegionTop > 0)
        {
            d = std::max(28, int(winW * 0.1));
            menuButtonRect = QRect(int(winW * 0.03), int(battleRegionTop) - d - int(winW * 0.02), d, d);
        }
        else
        {
            QRectF spot = TouchControls::PortraitMenuSpot(winW, winH);
            d = int(spot.width());
            menuButtonRect = spot.toRect();
        }
    }
    // The fold (2026-12-02, docs/MENUS.md): on the map the feature menu lives in the X menu's
    // Duotone row, so a PC (X key / button) has no round button there; a phone keeps it as a
    // shortcut that opens the X menu (no X button without a controller). In battle: as before.
    const bool button = state.inBattle || PhoneLayout();
    QPainterPath circle;
    if (button) circle.addEllipse(menuButtonRect);
    // the Duotone look: a dark disc, a blue-to-pink ring, soft white lines
    p.fillPath(circle, QColor(31, 36, 48, menuOpen ? 250 : 220));
    p.setPen(QPen(PanelStyle::Duo::Edge, std::max(2, d / 16) + 2));
    p.drawPath(circle);
    p.setPen(QPen(QBrush(PanelStyle::DuoGradient(menuButtonRect)), std::max(2, d / 16)));
    p.drawPath(circle);
    // three lines: "menu"
    p.setPen(QPen(PanelStyle::Duo::Pastel, std::max(2, d / 12), Qt::SolidLine, Qt::RoundCap));
    for (int k = -1; k <= 1 && button; k++)
    {
        int y = menuButtonRect.center().y() + k * d / 5;
        p.drawLine(menuButtonRect.x() + d * 0.3, y, menuButtonRect.right() - d * 0.3, y);
    }
    for (QRect& r : menuItemRects) r = QRect();
    if (reportNoteUntil)   // "Report saved" next to the button for a moment
    {
        QFont font = p.font();
        const int ph = std::max(12, int(d * 0.36));
        PanelStyle::SetGameFont(font, ph);
        p.setFont(font);
        const QString note = reportNoteText;
        const int nw = QFontMetrics(font).horizontalAdvance(note) + ph * 2, nh = ph * 2;
        QRect r(menuButtonRect.x() - nw - ph / 2, menuButtonRect.center().y() - nh / 2, nw, nh);
        PanelStyle::GameButton(p, r, reportNoteOk ? QColor(52, 168, 112) : QColor(200, 70, 60), nh * 0.3);
        PanelStyle::OutlinedText(p, r, Qt::AlignCenter, note);
    }
    if (!button) menuButtonRect = QRect();   // (the note above still sits where it would be)
    if (menuOpen && PhoneLayout()) paintMenuPhone(p, winW, winH);   // a phone: a card of big tiles
    else if (menuOpen)
    {
        const bool inCoop = coop.status().phase != CoopSession::Off;
        const bool testBattle = state.inBattle && testFighting;
        const bool inDevRoom = isDevRoomZone(routeDex.zone());
        const char* items[MenuItems] = {"Stat training", "Route Pok\u00e9dex", "Touch screen", "Settings", inCoop ? "Co-op room" : "Co-op",
                                        inDevRoom ? "Leave dev room" : "Dev room",
                                        testBattle ? "End test battle" : "Test battles", "Debug report", "Save battle log", "Capture frames"};
        const char* keys[MenuItems] = {"T", "P", "Shift", "", "", "", "B", "F11", "", "F10"};
        static const QColor colors[MenuItems] = {QColor(240, 150, 60), QColor(72, 136, 232), QColor(96, 104, 128),
                                                 QColor(120, 96, 168), QColor(52, 168, 112), QColor(60, 150, 160), QColor(200, 120, 40),
                                                 QColor(150, 110, 90), QColor(90, 130, 150), QColor(176, 84, 120)};
        int iw = std::max(160, int(winW * 0.24)), ih = std::max(30, int(winH * 0.085)), gap = ih / 5;
        // in battle only Debug report, Save battle log and Capture frames (the rest needs the map)
        // (in a test battle also End test battle)
        const int shown = menuCount();
        // (rows smaller when they wouldn't fit between the button and the window's edge)
        const int room = atTop ? winH - menuButtonRect.bottom() - 4 : menuButtonRect.y() - 4;
        if (shown * (ih + gap) > room)
        {
            ih = std::max(18, room * 5 / (shown * 6));
            gap = ih / 5;
        }
        int x = menuButtonRect.right() + 1 - iw;
        int y = atTop ? menuButtonRect.bottom() + 1 + gap : menuButtonRect.y() - gap - shown * ih - (shown - 1) * gap;
        QFont font = p.font();
        for (int k = 0, i; (i = menuItem(k)) >= 0; k++)
        {
            QRect r(x, y + k * (ih + gap), iw, ih);
            menuItemRects[i] = r;
            PanelStyle::GameButton(p, r, colors[i], ih * 0.3);
            PanelStyle::SetGameFont(font, std::max(10, int(ih * 0.42)));
            p.setFont(font);
            PanelStyle::OutlinedText(p, r.adjusted(ih * 0.35, 0, -ih * 0.3, 0), Qt::AlignLeft | Qt::AlignVCenter,
                                     QString::fromUtf8(items[i]));
            PanelStyle::SetGameFont(font, std::max(8, int(ih * 0.3)));
            p.setFont(font);
            PanelStyle::OutlinedText(p, r.adjusted(ih * 0.35, 0, -ih * 0.3, 0), Qt::AlignRight | Qt::AlignVCenter,
                                     keys[i], QColor(230, 230, 240));
        }
    }
    p.restore();
}

// Portrait: the touch screen's frame, a shell round the screen (a band above with an emblem and
// the close handle, a band below, thin sides), in the C-Gear's black style. Drawn under every
// other overlay.
QRectF BattlePanel::touchOverlayBand() const
{
    if (touchOverlay.isEmpty()) return QRectF();
    qreal band = touchOverlay.height() * 0.10, pad = touchOverlay.width() * 0.02;
    return QRectF(touchOverlay.left() - pad, touchOverlay.top() - band, touchOverlay.width() + 2 * pad, band);
}

void BattlePanel::paintTouchFrame(QPainter& p)
{
    if (touchOverlay.isEmpty()) return;
    // in the style of the C-Gear (the Unova device the game shows on its touch screen): a glossy
    // black shell with a dark metal edge, a thin cyan light line, a round emblem of segmented cyan
    // arcs on the top band and a cyan "slide down" chevron on a dark handle
    const QColor cyan(64, 200, 255);
    const QRectF r = touchOverlay;
    const qreal band = r.height() * 0.10, pad = r.width() * 0.02, rad = band * 0.55;
    QRectF shell(r.left() - pad, r.top() - band, r.width() + 2 * pad, r.height() + 2 * band);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath outer, hole;
    outer.addRoundedRect(shell, rad, rad);
    hole.addRect(r);
    QPainterPath body = outer.subtracted(hole);
    QLinearGradient g(shell.topLeft(), shell.bottomLeft());
    g.setColorAt(0, QColor(58, 62, 70));
    g.setColorAt(0.08, QColor(30, 32, 38));
    g.setColorAt(0.9, QColor(14, 15, 18));
    g.setColorAt(1, QColor(30, 32, 38));
    p.fillPath(body, g);
    p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.5, band * 0.05)));   // metal edge
    p.setBrush(Qt::NoBrush);
    p.drawPath(outer);
    p.setPen(QPen(QColor(0, 0, 0), std::max<qreal>(2, band * 0.06)));
    p.drawRect(r);                                         // the screen's black rim
    // the light line along the top band, glowing
    QPointF l0(shell.left() + rad * 1.6, r.top() - band * 0.2), l1(shell.right() - rad * 1.6, r.top() - band * 0.2);
    p.setPen(QPen(QColor(cyan.red(), cyan.green(), cyan.blue(), 70), std::max<qreal>(3, band * 0.14), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(l0, l1);
    p.setPen(QPen(cyan, std::max<qreal>(1.2, band * 0.04), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(l0, l1);
    // the emblem: a dark disc with four cyan arc segments round a cyan dot
    qreal br = band * 0.30;
    QPointF bc(shell.left() + rad + br * 1.3, r.top() - band * 0.58);
    p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.2, br * 0.1)));
    p.setBrush(QColor(20, 22, 26));
    p.drawEllipse(bc, br, br);
    p.setPen(QPen(cyan, std::max<qreal>(1.5, br * 0.2), Qt::SolidLine, Qt::FlatCap));
    p.setBrush(Qt::NoBrush);
    QRectF arcBox(bc.x() - br * 0.66, bc.y() - br * 0.66, br * 1.32, br * 1.32);
    for (int k = 0; k < 4; k++) p.drawArc(arcBox, (k * 90 + 15) * 16, 60 * 16);
    p.setPen(Qt::NoPen);
    p.setBrush(cyan);
    p.drawEllipse(bc, br * 0.18, br * 0.18);
    // the handle: tap to slide the touch screen down
    QRectF handle(r.center().x() - band * 1.4, r.top() - band * 0.86, band * 2.8, band * 0.56);
    p.setPen(QPen(QColor(90, 96, 108), std::max<qreal>(1.2, band * 0.04)));
    p.setBrush(QColor(8, 9, 11, 220));
    p.drawRoundedRect(handle, handle.height() / 2, handle.height() / 2);
    QPainterPath arrow;
    qreal aw = handle.height() * 0.36;
    arrow.moveTo(handle.center().x() - aw, handle.center().y() - aw * 0.45);
    arrow.lineTo(handle.center().x(), handle.center().y() + aw * 0.45);
    arrow.lineTo(handle.center().x() + aw, handle.center().y() - aw * 0.45);
    p.setPen(QPen(cyan, std::max<qreal>(2, aw * 0.35), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(arrow);
    // the band below: a short cyan light and metal grip lines
    p.setPen(QPen(QColor(90, 96, 108), std::max<qreal>(1.5, band * 0.05)));
    for (int k = -1; k <= 1; k++)
    {
        qreal x = r.center().x() + k * band * 0.35;
        p.drawLine(QPointF(x, r.bottom() + band * 0.35), QPointF(x, r.bottom() + band * 0.65));
    }
    p.setPen(QPen(cyan, std::max<qreal>(1.2, band * 0.04), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(shell.right() - rad * 1.6 - band * 1.2, r.bottom() + band * 0.5), QPointF(shell.right() - rad * 1.6, r.bottom() + band * 0.5));
    p.restore();
}

// The event editor's debug mode: "Reached step n · place · event · state saved" at the top of the
// game, in the Duotone style, ~6 s (slides in 0.25 s, out 0.3 s); clicking it opens the event in
// the editor (the editor watches banner_clicks).
void BattlePanel::paintEditorBanner(QPainter& p, int winW, int winH)
{
    if (!bannerClock.isValid()) return;
    const qreal t = bannerClock.elapsed() / 1000.0, life = 6.0;
    if (t >= life) return;
    const qreal in = std::min(1.0, t / 0.25), out = std::min(1.0, (life - t) / 0.3);
    const qreal ease = std::min(in * in * (3 - 2 * in), out * out * (3 - 2 * out));
    const qreal s = std::clamp(std::min(winW, winH) / 400.0, 1.0, 3.0);   // window pixels per unit
    const qreal w = std::min(winW - 24.0, 460 * s), h = 58 * s;
    QRectF r((winW - w) / 2, 10 * s - (1 - ease) * (h + 20 * s), w, h);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setOpacity(ease);
    PanelStyle::DuoCard(p, r, 10 * s, 240);
    p.setPen(PanelStyle::Duo::Text);
    QFont f = p.font();
    f.setPixelSize(int(17 * s)); f.setBold(true); p.setFont(f);
    p.drawText(r.adjusted(16 * s, 9 * s, -16 * s, -h / 2), Qt::AlignLeft | Qt::AlignVCenter, bannerTitle);
    f.setPixelSize(int(13 * s)); f.setBold(false); p.setFont(f);
    p.setPen(PanelStyle::Duo::Dim);
    p.drawText(r.adjusted(16 * s, h / 2, -16 * s, -8 * s), Qt::AlignLeft | Qt::AlignVCenter,
               p.fontMetrics().elidedText(bannerSub, Qt::ElideRight, int(w - 190 * s)));
    p.setPen(PanelStyle::Duo::Pink);
    p.drawText(r.adjusted(16 * s, h / 2, -16 * s, -8 * s), Qt::AlignRight | Qt::AlignVCenter, "Open in the editor ›");
    p.restore();
    bannerRect = r.toRect();
}

// A paint for something other than the window (a screenshot, the recorder, a test's panel_shot):
// everything the window's input reads from its last paint is put back afterwards (the tap areas,
// the window's size, the battle area's place, the fades). asWindow = laid out as a window of that
// size (panel_shot); else as a picture of the window (paintingAs: the top screen at `top`).
void BattlePanel::paintKeeping(QPainter& p, int w, int h, const QTransform* top, bool asWindow)
{
    struct Keep
    {
        QTransform topScreen; bool topShown = false;
        QRect buttons[6], back, shift, mega, menu, menuItems[MenuItems], vsA, vsD, chips[TestProblems], quickEnd, knob;
        QRect settingsRows[8], settingsClose, menuCard, menuBody, menuClose, banner;
        QPainterPath shapes[6], backS, shiftS, megaS;
        QPoint off, dexOff;
        QSize win;
        std::vector<std::tuple<QRectF, int, bool>> hp;
        bool popupBig = false, upright = false, sliding = false, fading = false;
        QRectF popup;
        qreal regionTop = -1, msgA = 0, btnA = 1;
        QElapsedTimer msgClk;
    } k;
    {
        std::lock_guard<std::mutex> lock(mutex);
        k.topScreen = topScreen; k.topShown = topScreenShown;
        for (int i = 0; i < 6; i++) { k.buttons[i] = buttonRects[i]; k.shapes[i] = buttonShapes[i]; }
        k.back = backRect; k.shift = shiftRect; k.mega = megaRect; k.menu = menuButtonRect;
        k.backS = backShape; k.shiftS = shiftShape; k.megaS = megaShape;
        for (int i = 0; i < MenuItems; i++) k.menuItems[i] = menuItemRects[i];
        for (int i = 0; i < TestProblems; i++) k.chips[i] = testQuickChips[i];
        for (int i = 0; i < 8; i++) k.settingsRows[i] = settingsRows[i];
        k.settingsClose = settingsClose; k.menuCard = menuCard; k.menuBody = menuBody; k.menuClose = menuCloseRect; k.banner = bannerRect;
        k.vsA = vsAcceptRect; k.vsD = vsDeclineRect; k.quickEnd = testQuickEnd; k.knob = testDrawerKnob;
        k.off = battleOff; k.dexOff = routeDexOff; k.win = paintWin; k.hp = hpBoxRects;
        k.popupBig = affixPopupBig; k.popup = affixPopupRect; k.upright = battleUpright; k.regionTop = battleRegionTop;
        k.sliding = sideSliding; k.fading = msgFading; k.msgA = msgAlpha; k.btnA = btnAlpha; k.msgClk = msgClock;
        if (top) { topScreen = *top; topScreenShown = true; }
        paintingAs = !asWindow;
        paintingShot = asWindow;
    }
    std::vector<std::pair<QString, QRectF>> keptParts;
    {
        std::lock_guard<std::mutex> lock(mutex);
        keptParts = drawnParts;
    }
    paint(p, w, h);
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (asWindow) shotPartsKept = drawnParts;
        drawnParts = keptParts;
        topScreen = k.topScreen; topScreenShown = k.topShown; paintingAs = false; paintingShot = false;
        for (int i = 0; i < 6; i++) { buttonRects[i] = k.buttons[i]; buttonShapes[i] = k.shapes[i]; }
        backRect = k.back; shiftRect = k.shift; megaRect = k.mega; menuButtonRect = k.menu;
        backShape = k.backS; shiftShape = k.shiftS; megaShape = k.megaS;
        for (int i = 0; i < MenuItems; i++) menuItemRects[i] = k.menuItems[i];
        for (int i = 0; i < TestProblems; i++) testQuickChips[i] = k.chips[i];
        for (int i = 0; i < 8; i++) settingsRows[i] = k.settingsRows[i];
        settingsClose = k.settingsClose; menuCard = k.menuCard; menuBody = k.menuBody; menuCloseRect = k.menuClose; bannerRect = k.banner;
        vsAcceptRect = k.vsA; vsDeclineRect = k.vsD; testQuickEnd = k.quickEnd; testDrawerKnob = k.knob;
        battleOff = k.off; routeDexOff = k.dexOff; paintWin = k.win; hpBoxRects = k.hp;
        affixPopupBig = k.popupBig; affixPopupRect = k.popup; battleUpright = k.upright; battleRegionTop = k.regionTop;
        sideSliding = k.sliding; msgFading = k.fading; msgAlpha = k.msgA; btnAlpha = k.btnA; msgClock = k.msgClk;
    }
}

void BattlePanel::paint(QPainter& p, int winW, int winH)
{
    std::lock_guard<std::mutex> lock(mutex);
    // every overlay's DuoHighlight = the shared selection in this player's colours (MenuStyle)
    {
        const MenuStyle::Theme* mt = &theme().menu;
        PanelStyle::SelectionHook() = [mt](QPainter& q, const QPainterPath& path, qreal w) { MenuStyle::DrawSelection(q, path, w, *mt, false); };
    }
    PanelStyle::LoadGameFont(QString::fromStdString(fontDir));   // every overlay's pixel font
    if (!paintingAs) paintWin = QSize(winW, winH);
    paintNow = QSize(winW, winH);   // (this paint's own size: a recording's may differ from the window's)
    if (!paintingAs && !paintingShot) holdTick();   // (a held move's details: the phone never calls version())
    if (quickStart) { paintQuickStart(p, winW, winH); return; }   // the game is being continued
    // the editor's banner goes over everything, whichever way paint() returns
    struct AtEnd { std::function<void()> f; ~AtEnd() { f(); } } bannerLast{[&] { paintEditorBanner(p, winW, winH); }};
    if (quickFadeClock.isValid())   // then the cover fades out over the game (0.7 s, eased)
    {
        qreal t = quickFadeClock.elapsed() / 700.0;
        if (t >= 1) quickFadeClock.invalidate();
        else
        {
            p.save();
            p.setOpacity(1 - t * t * (3 - 2 * t));
            paintQuickStart(p, winW, winH);
            p.restore();
        }
    }
    paintTouchFrame(p);   // portrait: the touch screen's frame (under the other overlays)
    battleUpright = winH > winW;   // (dock(): the battle UI across the lower part, big)
    battleRegionTop = -1;          // (set where the upright battle panel is painted)
    for (auto& r : buttonRects) r = QRect();
    if (!paintingAs) { drawnParts.clear(); if (!paintingShot) ffRect = QRectF(); }   // (set again as the battle screen paints)
    if (!paintingAs) hpBoxRects.clear();   // (Engine 9: the HP boxes' tap areas, set again as they're painted)
    if (!paintingAs && !paintingShot) sideDrawn.clear();   // (tests: the Bag / Pokemon panel as drawn, set again below)
    backRect = shiftRect = megaRect = QRect();
    if (!paintingAs && !paintingShot) wideTextRect = QRectF();   // (tests: the text box over our HP boxes, as painted)
    for (auto& sh : buttonShapes) sh = QPainterPath();
    backShape = shiftShape = megaShape = QPainterPath();
    menuButtonRect = QRect();   // (set again when the round button is painted)
    for (QRect& r : menuItemRects) r = QRect();
    for (QRect& r : testQuickChips) r = QRect();
    testQuickEnd = QRect();
    testDrawerKnob = QRect();
    if (menus.shown()) { menus.paint(p, winW, winH, !paintingAs); return; }       // our menu screens (MenuScreens.h)
    if (menus.ghostShown()) menus.paint(p, winW, winH, false);                   // (the X menu's list sliding out)
    if (newGame.shown()) { newGame.paint(p, winW, winH, !paintingAs); return; }   // the setup page: the whole window
    if (teamPreview.shown()) { teamPreview.paint(p, winW, winH, !paintingAs); return; }   // Pick four: the whole window
    if (caught.shown()) { caught.paint(p, winW, winH, PhoneLayout(), playerSex == 1, textUI, !paintingAs); return; }   // after a catch: the whole window
    if (!state.inBattle && !paintingAs) affixScreens.paintPlates(p);   // Engine 9: tier words on the party plates / the PC's box grid (touch screen)
    // (the plates first: with both screens shown the party card is on the top screen and the
    // plates beside it on the touch screen; the summary covers them)
    if (affixScreens.shown() && !state.inBattle) { affixScreens.paint(p, winW, winH, !paintingAs); return; }   // Engine 9: summary / party
    if (!state.inBattle) { if (paintingAs) affixScreens.paintBoxTop(p, QRectF(0, 0, winW, winH)); else affixScreens.paintBoxTop(p); }   // the PC: the shown one's tier
    if (training.active()) { training.paint(p, winW, winH, speciesNames); return; }
    // on a phone overlays stay clear of the on-screen controls
#ifdef __ANDROID__
    // (a choice screen and the route Pokedex hide the controls: they have the whole window)
    // (the new game's start: one area on every screen, controls or not: TouchControls::IntroArea)
    const QRectF safe = !state.inBattle && textUI.introStage() ? TouchControls::IntroArea(winW, winH)
                        : (!state.inBattle && textUI.selectionScreen()) || routeDex.active()
                        ? TouchControls::FullArea(winW, winH) : TouchControls::SafeArea(winW, winH);
#else
    // (a phone's layout on a PC, IRON_PHONE_LAYOUT: the start's area as on the phone, for tests)
    const QRectF safe = PhoneLayout() && !state.inBattle && textUI.introStage() ? TouchControls::IntroArea(winW, winH)
                                                                               : QRectF(0, 0, winW, winH);
#endif
    if (routeDex.active())
    {
        p.save();
        p.fillRect(QRectF(0, 0, winW, winH), QColor(12, 13, 19, 205));
        routeDexOff = safe.topLeft().toPoint();   // its touches are in the same coordinates
        p.translate(safe.topLeft());
        routeDex.paint(p, (int)safe.width(), (int)safe.height(), speciesNames);
        p.restore();
        return;
    }
    if (loadingShown) { paintLoading(p, safe); return; }
    // Bianca's demo: the Champion's spotlight under the battle's text, its ribbon and her card over it
    if (champDemo.showing()) champDemo.paintBack(p, topScreen, winW, winH);
    struct ChampFront { std::function<void()> f; ~ChampFront() { f(); } } champLast{[&] {
        if (champDemo.showing()) champDemo.paintFront(p, topScreen, winW, winH, PhoneLayout()); }};
    if (!state.inBattle)
    {
        if (titleBottom) { paintTitle(p, winW, winH); return; }
        if (pselBottom) return;   // the window shows Bianca's scene (bottom screen): nothing over it
        if (state.battleLoaded && (state.showMessage || !abilityTabs.empty()) && !battleUpright)   // battle intro (sideways): the battle screen's message box (and an ability tab, also between messages)
        {
            const qreal cm = TouchControls::CornerMargin() * 0.4;
            const QRectF area = TouchControls::FullArea(winW, winH).adjusted(cm, cm, -cm, -cm);
            battleOff = area.topLeft().toPoint();
            p.save();
            p.translate(battleOff);
            paintBattleWide(p, int(area.width()), int(area.height()));
            p.restore();
            if (!paintingAs) for (auto& pr : drawnParts) pr.second.translate(battleOff);   // (window pixels, as in battle)
            for (auto& r : buttonRects) r = QRect();   // (nothing to tap yet)
            for (auto& sh : buttonShapes) sh = QPainterPath();
        }
        else if (state.battleLoaded && state.showMessage)   // battle intro: the message where the battle shows it
        {
            QRectF area = safe;
            if (battleUpright)   // upright: in the battle's area under the DS's view, as in battle
            {
                const QRectF full = TouchControls::FullArea(winW, winH);
                const qreal top = std::max(full.y() + full.width() * 0.80, full.bottom() - full.width() / 192.0 * 0.85 * 215);
                area = QRectF(full.x(), top, full.width(), full.bottom() - top);
                battleRegionTop = top;
                paintBattleBackdrop(p, area);
            }
            p.save();
            p.translate(area.topLeft());
            Dock d = dock(int(area.width()), int(area.height()));
            paintMessage(p, d.msg, d);
            p.restore();
        }
        else
        {
            textUI.paint(p, winW, winH, safe);
            if (!placeBanner.enabled()) routeDex.paintToast(p, winW, winH);   // (place banners off: the game's band + the old NEW toast)
            paintCoop(p, winW, winH);
            if (placeBanner.enabled()) placeBanner.paint(p, winW, winH);   // the place banners (PlaceBanner.h), over the co-op line
            if (!paintingAs) vsAcceptRect = vsDeclineRect = QRect();   // (a recording's paint keeps the window's)
            if (vsPromptShown && !coopOpen) paintVsPrompt(p, winW, winH);
            if (state.field && !(placeBanner.enabled() && placeBanner.seasonCardUp())) paintMenu(p, winW, winH);   // (not over the season card)
            if (settingsOpen && inst) paintSettings(p, winW, winH);
            if (testOpen) paintTestBattles(p, winW, winH);
            if (coopOpen) paintCoopPage(p, winW, winH);
        }
        return;
    }
    if (overlayVisible || faintShown || (state.subMenu && !driveHidden)) return;   // the Bag / Pokemon screen is up
    if (winH > winW)
    {
        // upright (portrait): no on-screen controls in battle (hidesControls); the lower part of
        // the screen, under the DS's view, is the battle's: a C-Gear-style panel with big HP boxes,
        // the message and the buttons
        const QRectF full = TouchControls::FullArea(winW, winH);
        // as tall as the battle UI needs (dock(): s = width / 192 * 0.85), at the bottom, never
        // over the DS's view (the top 0.80 of the width); the rest shows the battle
        const qreal top = std::max(full.y() + full.width() * 0.80, full.bottom() - full.width() / 192.0 * 0.85 * 215);
        const QRectF region(full.x(), top, full.width(), full.bottom() - top);
        battleRegionTop = top;
        paintBattleBackdrop(p, region);
        battleOff = region.topLeft().toPoint();
        p.save();
        p.translate(battleOff);
        paintBattle(p, (int)region.width(), (int)region.height());
        {
            // upright: >> beside the round button (just above the battle panel's left end, the
            // same size), the level-up card above that row, over the bottom of the game's view
            const qreal bd = std::max(28.0, winW * 0.1), gapX = winW * 0.03;
            const qreal by = -bd - winW * 0.02;   // (the round button's row: paintMenu)
            const QPointF c(winW * 0.03 - region.x() + bd + gapX + bd / 2, by + bd / 2);
            const qreal ku = bd / 44.0;
            paintFF(p, c, bd / 2, ku, state.mode == Hidden ? 0.6 : 1.0);
            const QRectF fr(c.x() - bd / 2, c.y() - bd / 2, bd, bd);
            if (!paintingAs && !paintingShot) ffRect = fr;
            drawnPart("ff", fr);
            drawnPart("menu_row", QRectF(winW * 0.03 - region.x(), by, bd, bd));
            const Dock du = dock(int(region.width()), int(region.height()));   // (tests: the panel's own parts)
            drawnPart("hp_rows", du.hp);
            if (state.mode == Hidden) { if (state.showMessage || !coopWaiting.isEmpty()) drawnPart("text_box", du.msg); }
            else { drawnPart("desc", du.desc); drawnPart("grid", du.grid); }
            const qreal kc = std::min<qreal>(region.width() * 0.94 / 452, bd / 34.0);
            paintLevelUp(p, QRectF(region.width() * 0.03, 0, region.width() * 0.94, by - winW * 0.02), kc, true);
        }
        p.restore();
    }
    else
    {
        // sideways: the user's battle screen over the whole window less a phone's cutout (the
        // phone's on-screen controls are hidden in battle: hidesControls)
        // (and clear of a phone's rounded corners)
        const qreal cm = TouchControls::CornerMargin() * 0.4;
        const QRectF area = TouchControls::FullArea(winW, winH).adjusted(cm, cm, -cm, -cm);
        battleOff = area.topLeft().toPoint();
        p.save();
        p.translate(battleOff);
        paintBattleWide(p, (int)area.width(), (int)area.height());
        p.restore();
    }
    for (auto& r : buttonRects) if (!r.isNull()) r.translate(battleOff);
    if (!backRect.isNull()) backRect.translate(battleOff);
    if (!shiftRect.isNull()) shiftRect.translate(battleOff);
    if (!megaRect.isNull()) megaRect.translate(battleOff);
    for (auto& sh : buttonShapes) if (!sh.isEmpty()) sh.translate(battleOff);
    if (!paintingAs && !paintingShot && !wideTextRect.isEmpty()) wideTextRect.translate(battleOff);
    if (!paintingAs && !paintingShot && !ffRect.isEmpty()) ffRect.translate(battleOff);
    if (!paintingAs) for (auto& pr : drawnParts) pr.second.translate(battleOff);
    for (QPainterPath* sh : {&backShape, &shiftShape, &megaShape}) if (!sh->isEmpty()) sh->translate(battleOff);
    if (!paintingAs) for (auto& b : hpBoxRects) std::get<0>(b).translate(battleOff);
    if (!paintingAs && !paintingShot) for (auto& h : sideDrawn) h.first.translate(battleOff);
    if (spriteHold.shown && topScreenShown)   // a held battle sprite's credits (SpriteCredits.h): beside it
    {
        const CreditSprite& c = spriteHold.who;
        const qreal k = std::min(winW / 1024.0, winH / 576.0);
        SpriteCredits::PaintCard(p, topScreen.mapRect(c.ds), QRectF(16 * k, 16 * k, winW - 32 * k, winH - 32 * k),
                                 SpriteCredits::CardFor(c.species, c.form, c.ours, c.shiny, false), k, rosaSave);
    }
    paintTestQuick(p, TouchControls::FullArea(winW, winH));   // a test battle: its problem chips
    paintMenu(p, winW, winH);   // the round button, with only Debug report
}

// The quick start's cover (the user liked it, 2026-11-25): black, the logo (assets/logos) in the
// middle, a spinner and "Continuing..." under it; everything sized by the window's shorter side,
// so it looks the same on a PC window, a phone held sideways or upright
void BattlePanel::paintQuickStart(QPainter& p, int winW, int winH)
{
    p.fillRect(QRect(0, 0, winW, winH), PanelStyle::Duo::Bg);
    if (!titleLogoTried)
    {
        titleLogoTried = true;
        QDir dir(QString::fromStdString(fontDir + "/logos"));
        for (const QString& f : PanelStyle::LogoFiles(dir))
        {
            titleLogo = QImage(dir.filePath(f)).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            if (!titleLogo.isNull()) break;
        }
    }
    const int m = std::min(winW, winH);
    if (!titleLogo.isNull())
    {
        const int lw = int(std::min(winW * 0.6, m * 0.9));
        if (quickLogo.width() != lw) quickLogo = titleLogo.scaledToWidth(lw, Qt::SmoothTransformation);
        p.drawImage(QPoint((winW - quickLogo.width()) / 2, winH / 2 - quickLogo.height() / 2 - m / 12), quickLogo);
    }
    PanelStyle::Spinner(p, QPointF(winW / 2.0, winH / 2.0 + m * 0.2), m * 0.035);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, std::max(12, m / 22));
    p.setFont(font);
    int dots = int(QDateTime::currentMSecsSinceEpoch() / 350 % 4);
    PanelStyle::OutlinedText(p, QRect(0, winH / 2 + int(m * 0.26), winW, m / 10), Qt::AlignCenter,
                             QString("Continuing") + QString(".").repeated(dots), PanelStyle::Duo::Pastel, PanelStyle::Duo::Edge);
    stateVersion++;   // (keeps the spinner and the dots moving)
}

// The title screen's code (overlays 162, 264 and 331, at their load addresses; the field's
// overlay 36 loads over all three) with its 3D on the bottom screen (POWCNT1 bit 15 clear,
// engine A's DISPCNT BG0 = 3D on). Found from a title screen save state, 2026-11-21.
bool BattlePanel::titleScreen(NDS* nds) const
{
    return Rd32(nds, 0x0219CE80) == 0x2212B538 && Rd32(nds, 0x021998C0) == 0x1C15B5F8 && Rd32(nds, 0x021BEA20) == 0xB08DB5F0
        && !(nds->PowerControl9 & (1 << 15)) && (nds->GPU.GPU2D_A.DispCnt & 8);
}

void BattlePanel::paintTitle(QPainter& p, int winW, int winH)
{
    if (!titleLogoTried)
    {
        titleLogoTried = true;
        QDir dir(QString::fromStdString(fontDir + "/logos"));
        for (const QString& f : PanelStyle::LogoFiles(dir))
        {
            titleLogo = QImage(dir.filePath(f)).convertToFormat(QImage::Format_ARGB32_Premultiplied);
            if (!titleLogo.isNull()) break;
        }
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
#ifdef __ANDROID__
    const QRectF safe = TouchControls::SafeArea(winW, winH);
#else
    const QRectF safe(0, 0, winW, winH);
#endif
    // the logo, top left (scaled once per size, smoothly)
    if (!titleLogo.isNull())
    {
        // (left of Black Kyurem's raised claw)
        const int lw = int(std::min(safe.width() * 0.27, safe.height() * 0.30 * titleLogo.width() / titleLogo.height()));
        if (titleLogoScaled.width() != lw)
            titleLogoScaled = titleLogo.scaledToWidth(lw, Qt::SmoothTransformation);
        const qreal m = safe.height() * 0.04;
        p.drawImage(QPointF(safe.left() + m, safe.top() + m), titleLogoScaled);
    }
    // "PRESS START", bottom right (clear of the "Developed by GAME FREAK" line bottom left),
    // pulsing slowly like the game's
    const qreal unit = std::max(1.0, std::floor(winH / 192.0 * 0.8));
    QFont f = p.font();
    PanelStyle::SetGameFont(f, int(16 * unit));
    p.setFont(f);
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const int alpha = int(150 + 105 * (0.5 + 0.5 * std::sin(t * 3.2)));
    const QString txt = "PRESS START";
    QFontMetricsF fm(f);
    const qreal tw = fm.horizontalAdvance(txt), m = safe.height() * 0.05;
    QRectF tr(safe.right() - tw - m * 1.6, safe.bottom() - m - fm.height() * 1.6, tw, fm.height());
    const QPointF base(tr.left(), tr.top() + fm.ascent());
    // a dark outline (one font pixel all round) and a drop shadow, so it reads over the bright ice
    p.setPen(QColor(8, 16, 40, alpha));
    for (int dx = -1; dx <= 1; dx++)
        for (int dy = -1; dy <= 2; dy++)
            if (dx || dy) p.drawText(base + QPointF(dx * unit, dy * unit), txt);
    p.setPen(QColor(255, 255, 255, alpha));
    p.drawText(base, txt);
    p.restore();
}

// A battle together starting (see loadingShown): a card in the middle of the screen in the battle
// panel's style (dark see-through box, coloured outline, white pixel text with a shadow): who it's
// with, and a bar that fills as the intro usually goes, with a light sweeping along it.
void BattlePanel::paintLoading(QPainter& p, const QRectF& area)
{
    const Dock d = dock(int(area.width()), int(area.height()));
    const qreal s = d.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    QFont small = font;
    PanelStyle::SetGameFont(small, std::max(8, 12 * d.unit));
    const qreal w = std::min(area.width() * 0.8, 300 * s), h = 96 * s;
    const QRectF card(area.center().x() - w / 2, area.center().y() - h / 2, w, h);
    DockBox(p, card, QColor(120, 200, 160), s, 215);
    p.setFont(font);
    ShadowText(p, QRectF(card.left(), card.top() + 12 * s, card.width(), 24 * s), Qt::AlignCenter,
               QString("Battle with %1").arg(loadingPartner));
    p.setFont(small);
    const int dots = int(loadingStep / 12 % 4);
    ShadowText(p, QRectF(card.left(), card.top() + 38 * s, card.width(), 18 * s), Qt::AlignCenter,
               "Getting the battle ready" + QString(".").repeated(dots), QColor(200, 208, 224));
    // the bar: ~1300 frames for the intro (loadingStep counts every 2 frames)
    const double t = loadingStep * 2.0 / 1300.0;
    const double frac = std::min(0.95, 1.0 - std::exp(-2.2 * t));
    const QRectF track(card.left() + 20 * s, card.bottom() - 28 * s, card.width() - 40 * s, 10 * s);
    QPainterPath tp;
    tp.addRoundedRect(track, track.height() / 2, track.height() / 2);
    p.fillPath(tp, QColor(48, 48, 60));
    QRectF fill = track;
    fill.setWidth(std::max(track.height(), track.width() * frac));
    QPainterPath fp;
    fp.addRoundedRect(fill, track.height() / 2, track.height() / 2);
    p.fillPath(fp, QColor(120, 200, 160));
    // a light sweeping along the filled part
    const double sweep = std::fmod(loadingStep / 45.0, 1.0);
    QLinearGradient g(fill.left() + fill.width() * sweep - 30 * s, 0, fill.left() + fill.width() * sweep + 30 * s, 0);
    g.setColorAt(0, QColor(255, 255, 255, 0));
    g.setColorAt(0.5, QColor(255, 255, 255, 110));
    g.setColorAt(1, QColor(255, 255, 255, 0));
    p.save();
    p.setClipPath(fp);
    p.fillRect(fill, g);
    p.restore();
    p.restore();
}

void BattlePanel::paintBattle(QPainter& p, int winW, int winH)
{
    const Dock d = dock(winW, winH);
    const qreal s = d.s;
    paintHPBoxes(p, d);
    if (state.engine) paintFieldStrip(p, d);   // Engine 7: weather, Trick Room, each side's effects
    if (state.mode == Hidden)
    {
        // waiting for the other player in a battle together: in the message box, instead of the
        // game's last message (still "What will X do?" after we chose)
        if (state.showMessage && coopWaiting.isEmpty()) paintMessage(p, d.msg, d);
        if (!coopWaiting.isEmpty())
        {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QFont font = p.font();
            PanelStyle::SetGameFont(font, 16 * d.unit);
            p.setFont(font);
            const QString text = QString("Waiting for %1").arg(coopWaiting);
            const QString shown = text + QString(".").repeated(coopWaitDots);
            const QRect r = d.msg;
            DockBox(p, r, QColor(120, 200, 160), s);
            ShadowText(p, r.adjusted(int(20 * s), 0, -int(20 * s), 0), Qt::AlignLeft | Qt::AlignVCenter, shown);
            p.restore();
        }
        return;
    }

    p.save();   // caller sets the transform: window coordinates (scaled for HiDPI in the GL view)
    p.setRenderHint(QPainter::Antialiasing);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    QFont small = font;
    PanelStyle::SetGameFont(small, std::max(8, 12 * d.unit));
    const int gap = d.gap;
    const int cw = (d.grid.width() - gap) / 2, ch = (d.grid.height() - gap) / 2;
    auto cell = [&](int i) { return QRect(d.grid.x() + (i % 2) * (cw + gap), d.grid.y() + (i / 2) * (ch + gap), cw, ch); };

    // the description strip: what's being chosen, and the highlighted move's details
    QString who = state.species ? displayName(state.species, state.nick) : QString("Pokemon");
    int shown = -1;   // the move described: held, highlighted, else the last one used here, else the first
    if (state.mode == Moves)
    {
        if (movePress >= 0 && movePress < 4 && state.moves[movePress].id) shown = movePress;
        else if (state.cursor >= 0 && state.cursor < 4 && state.moves[state.cursor].id) shown = state.cursor;
        else
        {
            int lm = (state.chooser >= 0 && state.chooser < 4) ? lastMove[state.chooser] : -1;
            shown = lm >= 0 && lm < 4 && state.moves[lm].id ? lm : 0;
        }
    }
    const MoveInfo* mi = nullptr;
    if (shown >= 0) { auto it = moveInfo.find(state.moves[shown].id); if (it != moveInfo.end()) mi = &it->second; }
    const QColor accent = mi ? TypeColors[mi->type % TypeCount] : QColor(200, 208, 224);
    DockBox(p, d.desc, accent.lighter(115), s);
    const bool hasBack = state.mode == Moves || state.mode == Targets || (state.mode == Actions && state.canBack);
    QRect descIn = d.desc.adjusted(int(12 * s), int(5 * s), -int(12 * s), -int(5 * s));
    if (hasBack)
    {
        const int bw = state.canShift ? 60 : 72;   // (with Shift beside it: both a little narrower)
        backRect = QRect(d.desc.right() - int((bw + 8) * s), d.desc.y() + int(7 * s), int(bw * s), d.desc.height() - int(14 * s));
        DockCell(p, backRect, QColor(96, 104, 128), s);
        p.setFont(font);
        ShadowText(p, backRect, Qt::AlignCenter, "Back");
        descIn.setRight(backRect.left() - int(10 * s));
        if (state.canShift)   // a triple's side Pokemon: Shift (to the centre) before Back
        {
            shiftRect = backRect.translated(-backRect.width() - int(8 * s), 0);
            DockCell(p, shiftRect, QColor(200, 150, 40), s);
            ShadowText(p, shiftRect, Qt::AlignCenter, "Shift");
            descIn.setRight(shiftRect.left() - int(10 * s));
        }
        if (state.mode == Moves && state.canMega)   // Mega Evolution: on = bright, off = dim
        {
            QRect left = state.canShift ? shiftRect : backRect;
            megaRect = left.translated(-left.width() - int(8 * s), 0);
            DockCell(p, megaRect, state.megaOn ? QColor(230, 70, 200) : QColor(120, 60, 120), s);
            ShadowText(p, megaRect, Qt::AlignCenter, state.megaOn ? "Mega ✓" : "Mega");
            descIn.setRight(megaRect.left() - int(10 * s));
        }
    }
    const qreal lineH = descIn.height() / 2.0;
    QRectF l1(descIn.x(), descIn.y(), descIn.width(), lineH), l2(descIn.x(), descIn.y() + lineH, descIn.width(), lineH);
    if (state.mode == Moves && mi)
    {
        const Move& m = state.moves[shown];
        p.setFont(font);
        const QString name = QString::fromStdString(mi->name);
        ShadowText(p, l1, Qt::AlignLeft | Qt::AlignVCenter, name, accent.lighter(150));
        // the game's type and category icons (32 x 16 DS pixels) after the name, whole-pixel scale
        qreal x = l1.x() + QFontMetricsF(font).horizontalAdvance(name) + 8 * s;
        const int k = std::max(1, int(l1.height() / 16 + 0.35));
        const QImage* icons[2] = {&typeIcon("type_" + std::to_string(mi->type)), &typeIcon("category_" + mi->category)};
        if (TypeSymbols())   // the type: our symbol in its circle (PanelStyle::TypeBadge)
        {
            const qreal br = 8 * k;
            TypeBadge(p, QPointF(x + br, l1.center().y()), br, mi->type);
            x += 2 * br + 3 * s;
        }
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        const std::vector<const QImage*> iconList = TypeSymbols() ? std::vector<const QImage*>{icons[1]} : std::vector<const QImage*>{icons[0], icons[1]};
        for (const QImage* ic : iconList)
        {
            if (ic->isNull()) continue;
            QRectF r(x, l1.center().y() - 8 * k, 32 * k, 16 * k);
            p.drawImage(r, *ic);
            x = r.right() + 3 * s;
        }
        p.restore();
        QStringList bits;
        if (icons[0]->isNull())   // no icons exported: say it in words
            bits << QString(TypeNames[mi->type % TypeCount]) << (mi->category == "physical" ? "Physical" : mi->category == "special" ? "Special" : "Status");
        if (mi->power > 1) bits << QString("Pow %1").arg(mi->power);
        bits << (mi->accuracy > 100 || mi->accuracy == 0 ? QString::fromUtf8("Acc —") : QString("Acc %1%").arg(mi->accuracy));
        bits << QString("PP %1/%2").arg(m.pp).arg(m.maxPP ? m.maxPP : mi->pp);
        if (mi->priority) bits << QString("Priority %1%2").arg(mi->priority > 0 ? "+" : "").arg(mi->priority);
        p.setFont(small);
        QRectF stats = l1;
        stats.setLeft(x + 4 * s);
        QString statText = QFontMetricsF(small).elidedText(bits.join(QString::fromUtf8(" · ")), Qt::ElideRight, stats.width());
        ShadowText(p, stats, Qt::AlignRight | Qt::AlignVCenter, statText, QColor(214, 218, 228));
        // the description: a ticker when it doesn't fit (a pause, then it scrolls on in a loop)
        p.setFont(font);
        // Engine 7: what it does to each Pokemon it reaches ("Bronzor x0 · Vaporeon 38-46%"), then
        // what the move is
        const QString ranges = state.engine ? engineRanges(shown) : QString();
        const QString desc = ranges.isEmpty() ? QString::fromStdString(mi->desc)
                                              : ranges + QString::fromUtf8("  \u00b7  ") + QString::fromStdString(mi->desc);
        const qreal textW = QFontMetricsF(font).horizontalAdvance(desc);
        const auto now = std::chrono::steady_clock::now();
        if (tickerMove != m.id) { tickerMove = m.id; tickerStart = now; }
        if (textW <= l2.width())
        {
            tickerRunning = false;
            ShadowText(p, l2, Qt::AlignLeft | Qt::AlignVCenter, desc, QColor(236, 236, 240));
        }
        else
        {
            tickerRunning = true;
            const qreal gapW = 48 * s, loop = textW + gapW, speed = 34 * s;   // window pixels per second
            const qreal t = std::chrono::duration<double>(now - tickerStart).count() - 1.0;   // 1 s pause first
            const qreal off = t <= 0 ? 0 : std::fmod(t * speed, loop);
            p.save();
            p.setClipRect(l2.adjusted(0, -4 * s, 0, 4 * s));
            for (qreal start = l2.x() - off; start < l2.right(); start += loop)
                ShadowText(p, QRectF(start, l2.y(), textW + 4 * s, l2.height()), Qt::AlignLeft | Qt::AlignVCenter, desc, QColor(236, 236, 240));
            p.restore();
        }
    }
    else
    {
        p.setFont(font);
        QString title = state.mode == Targets ? QString("Choose a target.") : QString("What will %1 do?").arg(who);
        ShadowText(p, QRectF(descIn), Qt::AlignLeft | Qt::AlignVCenter, title);
    }

    if (state.mode == Actions)
    {
        // the game's colours: red Fight, yellow Bag, green Pokemon, blue Run
        static const QColor gameColors[4] = {QColor(214, 58, 52), QColor(214, 150, 28), QColor(58, 160, 66), QColor(52, 110, 210)};
        static const char* labels[4] = {"Fight", "Bag", "Pokémon", "Run"};
        for (int i = 0; i < 4; i++)
        {
            QRect r = cell(i);
            const bool off = actionOff(i);   // a VS battle: no Bag; direct controls: the game's verdict
            DockCell(p, r, off ? QColor(70, 70, 78) : gameColors[i], s, !off);
            if (!off) buttonRects[i] = r;
            p.setFont(font);
            ShadowText(p, r, Qt::AlignCenter, QString::fromUtf8(labels[i]), off ? QColor(150, 150, 156) : QColor(248, 248, 248));
        }
    }
    else if (state.mode == Moves)
    {
        for (int i = 0; i < 4; i++)
        {
            QRect r = cell(i);
            const Move& m = state.moves[i];
            auto info = moveInfo.find(m.id);
            int type = info != moveInfo.end() ? info->second.type : 0;
            bool usable = m.id && m.pp > 0 && !m.locked;
            DockCell(p, r, m.id ? TypeColors[type % TypeCount] : QColor(70, 70, 78), s, m.id && usable);
            if (!m.id)
            {
                p.setFont(font);
                ShadowText(p, r, Qt::AlignCenter, QString::fromUtf8("—"), QColor(170, 170, 176));
                continue;
            }
            buttonRects[i] = r;
            QRectF in = QRectF(r).adjusted(12 * s, 0, -10 * s, 0);
            QString pp = QString("%1/%2").arg(m.pp).arg(m.maxPP);
            p.setFont(small);
            qreal ppW = QFontMetricsF(small).horizontalAdvance(pp) + 8 * s;
            QColor ppColor = m.pp == 0 ? QColor(255, 120, 100) : (m.maxPP && m.pp * 4 <= m.maxPP ? QColor(255, 214, 80) : QColor(236, 236, 240));
            ShadowText(p, in, Qt::AlignRight | Qt::AlignVCenter, pp, ppColor);
            p.setFont(font);
            QString name = info != moveInfo.end() ? QString::fromStdString(info->second.name) : QString("Move %1").arg(m.id);
            name = QFontMetricsF(font).elidedText(name, Qt::ElideRight, in.width() - ppW);
            ShadowText(p, in, Qt::AlignLeft | Qt::AlignVCenter, name, usable ? QColor(248, 248, 248) : QColor(190, 190, 196));
        }
        if (shown >= 0 && buttonRects[shown].isValid() && state.cursor < 0)
        {
            // the move described above: a thin white outline
            QPainterPath path;
            path.addRoundedRect(QRectF(buttonRects[shown]).adjusted(-2 * s, -2 * s, 2 * s, 2 * s), 6 * s, 6 * s);
            p.setPen(QPen(QColor(255, 255, 255, 200), std::max(1.5, 1.5 * s)));
            p.drawPath(path);
        }
    }
    else   // Targets: like the field, foes on top, our side below (2x2; a triple 3x2)
    {
        const int n = state.triple ? Targets6 : 4;
        const int tw = (d.grid.width() - 2 * gap) / 3;
        auto tcell = [&](int i) {
            if (!state.triple) return cell(i);
            const int col = panelColumn(i), row = (i == 0 || i == 1 || i == FoeCentre) ? 0 : 1;
            return QRect(d.grid.x() + col * (tw + gap), d.grid.y() + row * (ch + gap), tw, ch);
        };
        for (int i = 0; i < n; i++)
        {
            const Mon& t = state.targets[i];
            QRect r = tcell(i);
            bool foe = i < 2 || i == FoeCentre;
            bool off = !state.allowed[i] || !t.valid;   // the chosen move can't go here
            QColor col = foe ? QColor(196, 70, 58) : QColor(60, 116, 210);
            DockCell(p, r, col, s, !off);
            if (!t.valid) continue;
            if (!off) buttonRects[i] = r;
            QRectF in = QRectF(r).adjusted(12 * s, 3 * s, -12 * s, -4 * s);
            p.setFont(font);
            // a triple's narrower cells: the name above its HP bar
            const QRectF nameR = state.triple ? QRectF(in.x(), in.y(), in.width(), in.height() * 0.62)
                                              : QRectF(in.x(), in.y(), in.width() * 0.62, in.height());
            ShadowText(p, nameR, Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetricsF(font).elidedText(displayName(t.species, t.nick), Qt::ElideRight, nameR.width()),
                       off ? QColor(160, 160, 166) : QColor(248, 248, 248));
            QRect bar = state.triple ? QRect(int(in.x()), int(in.y() + in.height() * 0.70), int(in.width()), int(5 * s))
                                     : QRect(int(in.x() + in.width() * 0.64), int(in.center().y() - 3 * s), int(in.width() * 0.36), int(6 * s));
            HPBar(p, bar, t.maxHP ? float(t.hp) / t.maxHP : 0);
            // how well the chosen move hits it (damaging moves picked through the panel; species
            // types, so abilities like Levitate and type changes aren't counted): a tag on the corner
            auto mi = moveInfo.find(chosenMove);
            // Engine 7: on the engine, the engine's own numbers (abilities, type changes, Scrappy
            // counted) and the damage range; else the species-type guess as before
            int chosenSlot = -1;
            for (int k = 0; k < 4; k++) if (chosenMove && state.moves[k].id == chosenMove) chosenSlot = k;
            const EngineCell* ec = state.engine && chosenSlot >= 0 ? &state.cells[chosenSlot][i] : nullptr;
            if (!off && ec && (ec->flags & (CellBlocked | CellDisguise | CellSub)))
            {
                // a substitute or Disguise in the way: "breaks sub" (red), "40–48% of sub",
                // "blocked", "Disguise" (grey); the pink rim = the highest roll breaks it
                const QString txt = engineTag(*ec);
                const QColor tagCol = (ec->flags & CellBreaks) ? QColor(200, 30, 72) : (ec->flags & CellSub) ? QColor(120, 92, 40) : QColor(64, 64, 70);
                p.setFont(small);
                const qreal tw = QFontMetricsF(small).horizontalAdvance(txt) + 12 * s, th = 16 * s;
                QRectF tag(r.right() - tw - 6 * s, r.top() - th * 0.55, tw, th);
                QPainterPath tp;
                tp.addRoundedRect(tag, th / 2, th / 2);
                p.fillPath(tp, tagCol);
                p.setPen(QPen((ec->flags & CellCanBreak) && !(ec->flags & CellBreaks) ? PanelStyle::Duo::Pink : QColor(255, 255, 255, 230), std::max(1.0, 1.2 * s)));
                p.drawPath(tp);
                ShadowText(p, tag, Qt::AlignCenter, txt, QColor(255, 255, 255));
            }
            else if (!off && ec && (ec->flags & (1 | 32)))
            {
                const int e = (ec->flags & 32) ? ec->eff4 : 4;
                QString txt;
                QColor tagCol(58, 66, 92);
                switch (e)
                {
                case 16: txt = QString::fromUtf8("\u00d74"); tagCol = QColor(214, 40, 48); break;
                case 8:  txt = QString::fromUtf8("\u00d72"); tagCol = QColor(236, 118, 32); break;
                case 2:  txt = QString::fromUtf8("\u00d7\u00bd"); tagCol = QColor(70, 112, 190); break;
                case 1:  txt = QString::fromUtf8("\u00d7\u00bc"); tagCol = QColor(48, 72, 140); break;
                case 0:  txt = QString::fromUtf8("\u00d70"); tagCol = QColor(64, 64, 70); break;
                default: break;   // x1: the range alone
                }
                if (e != 0 && (ec->flags & 1))
                {
                    const QString range = (ec->flags & 4) ? QString("KO")
                        : (ec->minPct10 == ec->maxPct10 || (ec->flags & 16)) ? QString("%1%").arg(ec->maxPct10 / 10.0, 0, 'f', ec->maxPct10 < 100 ? 1 : 0)
                        : QString::fromUtf8("%1\u2013%2%").arg(int(ec->minPct10 / 10.0 + 0.5)).arg(int(ec->maxPct10 / 10.0 + 0.5));
                    txt = txt.isEmpty() ? range : txt + " " + range;
                    if (ec->flags & 4) tagCol = QColor(200, 30, 72);
                }
                if (!txt.isEmpty())
                {
                    p.setFont(small);
                    const qreal tw = QFontMetricsF(small).horizontalAdvance(txt) + 12 * s, th = 16 * s;
                    QRectF tag(r.right() - tw - 6 * s, r.top() - th * 0.55, tw, th);
                    QPainterPath tp;
                    tp.addRoundedRect(tag, th / 2, th / 2);
                    p.fillPath(tp, tagCol);
                    p.setPen(QPen((ec->flags & 8) ? PanelStyle::Duo::Pink : QColor(255, 255, 255, 230), std::max(1.0, 1.2 * s)));
                    p.drawPath(tp);
                    ShadowText(p, tag, Qt::AlignCenter, txt, QColor(255, 255, 255));
                }
            }
            else if (!off && !ec && chosenMove && mi != moveInfo.end() && mi->second.category != "status" && mi->second.power != 0
                     && !(gameSettings & NewGameSetup::NoNumbers))   // (the new-game settings: no numbers)
            {
                int e = effectiveness(mi->second.type, t);
                const char* label = nullptr;
                QColor tagCol;
                switch (e)
                {
                case 16: label = "\u00d74"; tagCol = QColor(214, 40, 48); break;
                case 8:  label = "\u00d72"; tagCol = QColor(236, 118, 32); break;
                case 2:  label = "\u00d7\u00bd"; tagCol = QColor(70, 112, 190); break;
                case 1:  label = "\u00d7\u00bc"; tagCol = QColor(48, 72, 140); break;
                case 0:  label = "\u00d70"; tagCol = QColor(64, 64, 70); break;
                default: break;   // x1 or unknown: no tag
                }
                if (label)
                {
                    QFont tf = small;
                    p.setFont(tf);
                    const QString txt = QString::fromUtf8(label);
                    const qreal tw = QFontMetricsF(tf).horizontalAdvance(txt) + 12 * s, th = 16 * s;
                    QRectF tag(r.right() - tw - 6 * s, r.top() - th * 0.55, tw, th);
                    QPainterPath tp;
                    tp.addRoundedRect(tag, th / 2, th / 2);
                    p.fillPath(tp, tagCol);
                    p.setPen(QPen(QColor(255, 255, 255, 230), std::max(1.0, 1.2 * s)));
                    p.drawPath(tp);
                    ShadowText(p, tag, Qt::AlignCenter, txt, QColor(255, 255, 255));
                }
            }
        }
    }

    // controller highlight
    QRect hl = state.cursor == CursorBack ? backRect : state.cursor == CursorShift ? shiftRect
             : state.cursor == CursorMega ? megaRect
             : (state.cursor >= 0 && state.cursor < Targets6) ? buttonRects[state.cursor] : QRect();
    if (!hl.isNull())
    {
        QPainterPath path;
        path.addRoundedRect(QRectF(hl).adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 7 * s, 7 * s);
        p.setPen(QPen(PanelStyle::Duo::Pink, std::max(2.5, 2.2 * s)));
        p.drawPath(path);
    }
    p.restore();
}

// --- the battle screen held sideways (the user's design, 2026-12-01) ---------------------------
//
// Every PC window and a phone held sideways (the phone's on-screen controls are hidden in
// battle: hidesControls). Laid out as the user's mock-ups on a 1024 x 576 canvas (Dock::k):
//   choosing (V3Menu): the foes' HP boxes top right with their six party balls under them, ours
//     bottom left with ours; bottom right a big red Fight circle, the Pokemon (green) and Bag
//     (orange) bars tucked under it, a small blue Run circle above it on the same right edge; no
//     message box.
//   a message (V3Message): a big text box across the lower middle fades in, the buttons dim.
//   Fight (V3Moves): four rounded pills curving round the big circle (a round type badge with the
//     game's type icon, the name, PP); the big circle is Mega (a toggle; else it shows who is
//     choosing), the small one Back (a triple's side Pokemon: Shift beside it).
//   a move held (V3Held; or the controller's highlight once the D-pad moved it): its details in
//     the text box: type, category, power, accuracy, PP, what it does to each Pokemon it reaches,
//     the description.
//   targets (V3TargetsBoxes, the default): the HP boxes that can be picked glow and are tapped;
//     each shows the move's effectiveness and damage range, the range flashing red on its HP bar;
//     the user can't be picked. Settings, Game "Targets next to the circle" (V3TargetsArc): the
//     targets as pills in the moves' four rows instead (not in a triple: six don't fit four rows).
// Text is the pixel font placed in device pixels (PanelStyle::DeviceScale, as the summary).

namespace
{
using namespace PanelStyle;
constexpr double Pi = 3.14159265358979323846;
const QColor WRing(18, 20, 28);   // the dark ring round every button (the mock-ups' #12141c)
QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor(int(a.red() + (b.red() - a.red()) * t), int(a.green() + (b.green() - a.green()) * t),
                  int(a.blue() + (b.blue() - a.blue()) * t), int(a.alpha() + (b.alpha() - a.alpha()) * t));
}
// the pixel font at `px` window units, in device pixels, with a faint shadow (shadow = false: none)
void WText(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, const QColor& c, bool shadow = true)
{
    const qreal d = DeviceScale(p);
    const QFont f = DeviceGameFont(p, px, d);
    const QRectF rd(r.x() * d, r.y() * d, r.width() * d, r.height() * d);
    const QString t = (flags & Qt::TextWordWrap) ? s : QFontMetrics(f).elidedText(s, Qt::ElideRight, int(rd.width()) + 1);
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(f);
    if (shadow)
    {
        const qreal sh = std::max<qreal>(1, std::round(f.pixelSize() / 16.0));
        p.setPen(QColor(0, 0, 0, 150));
        p.drawText(rd.translated(sh, sh), flags, t);
    }
    p.setPen(c);
    p.drawText(rd, flags, t);
    p.restore();
}
qreal WTextWidth(const QPainter& p, const QString& s, qreal px)
{
    const qreal d = DeviceScale(p);
    return QFontMetricsF(DeviceGameFont(p, px, d)).horizontalAdvance(s) / d;
}
// a rounded shape with the mock-ups' look: a dark ring outside, a coloured border, the fill
void WShape(QPainter& p, const QPainterPath& path, const QBrush& fill, const QColor& border, qreal bw, qreal ring)
{
    p.save();
    p.setBrush(Qt::NoBrush);
    if (ring > 0) { p.setPen(QPen(WRing, bw + 2 * ring)); p.drawPath(path); }
    p.fillPath(path, fill);
    p.setPen(QPen(border, bw));
    p.drawPath(path);
    p.restore();
}
// a soft glow round a shape (layers of a wide faint stroke)
void WGlow(QPainter& p, const QPainterPath& path, const QColor& c, qreal size)
{
    p.save();
    p.setBrush(Qt::NoBrush);
    for (int i = 4; i >= 1; i--)
    {
        QColor g = c;
        g.setAlphaF(c.alphaF() * 0.22);
        p.setPen(QPen(g, size * i / 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
    }
    p.restore();
}
// the player's theme while the battle screen paints (paintBattleWide sets it: STYLE.md "Player
// theme": the accents and the highlight follow the player, the buttons' own colours don't)
const PlayerTheme* WTheme = nullptr;
// the controller's highlight: the shared selection (MenuStyle::DrawSelection: the player's colours
// running round the edge, or Classic steel blue; was the mock-ups' blue + pink pair)
void WSelected(QPainter& p, const QPainterPath& path, qreal k)
{
    const PlayerTheme& t = WTheme ? *WTheme : ThemeFor(0);
    MenuStyle::DrawSelection(p, path, 6 * k, t.menu, true);
}
QPainterPath Pill(const QRectF& r) { QPainterPath p; p.addRoundedRect(r, r.height() / 2, r.height() / 2); return p; }
QPainterPath RoundBox(const QRectF& r, qreal rad) { QPainterPath p; p.addRoundedRect(r, rad, rad); return p; }
QPainterPath Disc(QPointF c, qreal r) { QPainterPath p; p.addEllipse(c, r, r); return p; }
// a circle button's fill: lighter at 40% / 35% (the mock-ups' radial gradient)
QRadialGradient DiscFill(QPointF c, qreal r, const QColor& hi, const QColor& lo)
{
    QRadialGradient g(c, r, QPointF(c.x() - 0.2 * r, c.y() - 0.3 * r));
    g.setColorAt(0, hi);
    g.setColorAt(0.7, lo);
    g.setColorAt(1, lo.darker(110));
    return g;
}
// x4 units (16 = x4 .. 0 = immune) as the user wants them written (the pixel font draws ½ badly)
QString EffWord(int e)
{
    switch (e)
    {
    case 16: return QString::fromUtf8("×4");
    case 8:  return QString::fromUtf8("×2");
    case 4:  return QString::fromUtf8("×1");
    case 2:  return QString::fromUtf8("×0.5");
    case 1:  return QString::fromUtf8("×0.25");
    case 0:  return QString::fromUtf8("×0");
    default: return QString();
    }
}
QColor EffColour(int e)
{
    return e >= 16 ? QColor(255, 90, 106) : e >= 8 ? Duo::Amber : e == 4 ? Duo::Text : e == 2 ? Duo::Blue : e == 1 ? QColor(120, 140, 230) : Duo::Dim;
}
QColor HpColour(float f) { return f > 0.5f ? Duo::Green : f > 0.2f ? Duo::Amber : Duo::Pink; }
// a party ball (the mock-ups': red top, light bottom, dark ring); fainted = flat grey; no Pokemon
// there = a faint ring; a status condition = a small dot in its colour on the lower right
void WBall(QPainter& p, const QRectF& r, int st, qreal k)
{
    p.save();
    const qreal bw = std::max<qreal>(1, 2 * k);
    if (st == 0)
    {
        p.setPen(QPen(QColor(255, 255, 255, 70), bw * 0.75));
        p.setBrush(QColor(0, 0, 0, 40));
        p.drawEllipse(r.adjusted(bw, bw, -bw, -bw));
        p.restore();
        return;
    }
    QPainterPath c;
    c.addEllipse(r);
    if (st == 2) p.fillPath(c, Duo::Dim);
    else
    {
        p.save();
        p.setClipPath(c);
        p.fillRect(QRectF(r.x(), r.y(), r.width(), r.height() / 2), QColor(255, 107, 107));
        p.fillRect(QRectF(r.x(), r.center().y(), r.width(), r.height() / 2), QColor(244, 240, 248));
        p.restore();
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(WRing, bw));
    p.drawEllipse(r.adjusted(bw / 2, bw / 2, -bw / 2, -bw / 2));
    if (st >= 0x10)
    {
        static const QColor fill[6] = {QColor(), QColor(232, 192, 32), QColor(140, 140, 150), QColor(96, 196, 232), QColor(232, 104, 40), QColor(160, 80, 192)};
        const qreal pr = r.width() * 0.27;
        p.setPen(QPen(WRing, bw * 0.6));
        p.setBrush(fill[std::clamp(st & 0xF, 1, 5)]);
        p.drawEllipse(QPointF(r.right() - pr * 0.55, r.bottom() - pr * 0.55), pr, pr);
    }
    p.restore();
}
}

const PanelStyle::PlayerTheme& PanelStyle::ThemeFor(int sex)
{
    auto make = [](bool rosa) {
        const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
        return PlayerTheme{t.you, t.youLight, t.primary, t.youDark, t.onAccent, t.selection, t.selectionDeep, t.selectionRim, t.selectionPale, t};
    };
    static const PlayerTheme nate = make(false), rosa = make(true);
    return sex == 1 ? rosa : nate;
}

// --- the level-up card: reading (emulator thread, under the panel's lock) ------------------------
//
// The game's level-up is the client's work (command 45 -> BtlClient_LevelUp 0x21B7E18 ->
// MainModule_LevelUpParty 0x219CBB0, docs/BATTLE_ENGINE.md): the party record's level and stats
// change first, then "X grew to Lv. N!", then the stats box (a BG window at the top screen's top
// right: the gains, A, the new totals, A). Found 2026-12-02 in a test window (a double, two
// Pokemon one EXP point short): the stats part (record +0x88, 84 bytes, XORed with an LCG keyed by
// the PID) = u8 level +4, HP +6 / max +8, Atk +0xA, Def +0xC, Spe +0xE, SpA +0x10, SpD +0x12.
namespace
{
// the game's stats box in tiles (top screen, a BG window; columns 20-31, rows 4-17)
const int LvBoxX0 = 20, LvBoxX1 = 32, LvBoxY0 = 4, LvBoxY1 = 18;
bool PartyStats(NDS* nds, u32 pk, int& level, int st[6])
{
    if (pk < 0x02000000 || pk + 220 > 0x02400000) return false;
    u32 x = Rd32(nds, pk);
    u16 e[42];
    for (int i = 0; i < 42; i++) { x = x * 0x41C64E6D + 0x6073; e[i] = Rd16(nds, pk + 0x88 + 2 * i) ^ u16(x >> 16); }
    level = e[2] & 0xFF;
    // HP (max), Atk, Def, SpA, SpD, Spe (the card's order; the record's is Atk, Def, Spe, SpA, SpD)
    st[0] = e[4]; st[1] = e[5]; st[2] = e[6]; st[3] = e[8]; st[4] = e[9]; st[5] = e[7];
    return level >= 1 && level <= 100 && st[0] > 0 && st[0] < 1000;
}
}

void BattlePanel::readLevelUps(NDS* nds, const State& s)
{
    if (!s.inBattle && !s.battleLoaded)
    {
        if (!lvSeen.empty() || !lvQueue.empty() || lvPage) { lvSeen.clear(); lvRead.clear(); lvQueue.clear(); lvPage = 0; lvBoxOpen = false; stateVersion++; }
        return;
    }
    // our side's Pokemon (both trainers' parties when two share it: ours are the ones the game
    // levels up; a partner's never gain EXP here)
    if (mbPokeCon)
    {
        const u32 party = mbPokeCon + 4 + PartySize * mbMyClient;
        const u8 n = Rd8(nds, party + 24);
        for (int i = 0; i < n && n <= 6; i++)
        {
            const u32 bm = Rd32(nds, party + 4 * i);
            if (bm < 0x02000000 || bm >= 0x02400000) continue;
            const u32 pk = Rd32(nds, bm);   // BattleMon +0: its party record (+4 = Illusion's disguise)
            LvSeen now;
            if (!PartyStats(nds, pk, now.level, now.st)) continue;
            // the game re-encrypts the record as it levels it up: a read mid-way gives nonsense, so a
            // reading counts once two frames in a row agree (lvRead) and every stat is plausible
            bool sane = true;
            for (int k = 0; k < 6; k++) sane &= now.st[k] > 0 && now.st[k] < 1000;
            auto rd = lvRead.find(pk);
            const bool same = rd != lvRead.end() && rd->second.level == now.level && std::equal(now.st, now.st + 6, rd->second.st);
            lvRead[pk] = now;
            if (!sane || !same) continue;
            auto it = lvSeen.find(pk);
            if (it != lvSeen.end() && now.level > it->second.level && now.level <= it->second.level + 10)
            {
                LvUp u;
                u.species = Rd16(nds, bm + RecStartFromSpecies);
                readNickname(nds, bm, u.nick);
                u.from = it->second.level;
                u.to = now.level;
                for (int k = 0; k < 6; k++) { u.before[k] = it->second.st[k]; u.after[k] = now.st[k]; }
                lvQueue.push_back(u);
                IronDebug::Event(inst ? inst->getInstanceID() : 0, "battle", "level-up card queued: species %d Lv %d -> %d", u.species, u.from, u.to);
            }
            lvSeen[pk] = now;
        }
    }
    // the game's box: its tiles in a top-screen BG's map (the game's own DispCnt: our hiding isn't in it)
    const bool aOnTop = nds->PowerControl9 & (1 << 15);
    GPU2D::Unit& u = aOnTop ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
    const bool engA = &u == &nds->GPU.GPU2D_A;
    auto vram16 = [&](u32 a) { return engA ? nds->GPU.ReadVRAM_ABG<u16>(a) : nds->GPU.ReadVRAM_BBG<u16>(a); };
    int best = -1, bestN = 0;
    u32 hash = 2166136261u;
    lvDbg[0] = u.DispCnt;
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
        lvBgTiles[bg] = 0;
        if (!(u.DispCnt & (0x100 << bg)) || ((u.DispCnt & 7) > 0 && bg >= 2)) continue;   // (text BGs only: mode 0)
        lvDbg[bg] = u.BGCnt[bg] | u32(u.BGXPos[bg]) << 16;
        int nTiles = 0;
        for (int ty = LvBoxY0; ty < LvBoxY1; ty++)
            for (int tx = LvBoxX0; tx < LvBoxX1; tx++)
                if (entry(bg, tx, ty) & 0x3FF) nTiles++;
        lvBgTiles[bg] = nTiles;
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
    static int openFrames = 0;
    if (open && !lvBoxOpen)
    {
        openFrames = 0;
        if (!lvQueue.empty()) { lvCard = lvQueue.front(); lvQueue.pop_front(); lvPage = 1; lvBoxHash = 0; stateVersion++; }
    }
    if (open && lvPage)
    {
        // the first page's picture once it has settled (drawn over a few frames), then any change = the totals
        if (++openFrames == 8) lvBoxHash = hash;
        else if (openFrames > 8 && lvPage == 1 && hash != lvBoxHash) { lvPage = 2; stateVersion++; }
    }
    if (!open && lvBoxOpen && lvPage) { lvPage = 0; stateVersion++; }
    lvBoxOpen = open;
    lvBoxBg = open ? best : -1;
    if (open && lvPage && u.NumHideRects < GPU2D::Unit::MaxHideRects)   // the game's box goes (our card instead)
    {
        GPU2D::Unit::HideRect& r = u.HideRects[u.NumHideRects++];
        r.bg = u8(best);
        r.x0 = (LvBoxX0 - 1) * 8; r.y0 = (LvBoxY0 - 1) * 8; r.x1 = 256; r.y1 = std::min(192, (LvBoxY1 + 1) * 8);
    }
}

bool BattlePanel::hitFF(int x, int y) const
{
    if (ffRect.isEmpty()) return false;
    const QPointF c = ffRect.center();
    const qreal r = ffRect.width() / 2 + (battleUpright ? 4 : touchSlop());
    return std::hypot(x - c.x(), y - c.y()) <= r;
}

// The >> toggle: a small disc like Run's in the screen's neutral grey, lit in the player's colour
// (deep fill, light rim, a soft glow) when the game runs fast, with the speed under the arrows.
// Greyed with a dashed rim for a co-op guest (the room's host decides).
void BattlePanel::paintFF(QPainter& p, QPointF c, qreal r, qreal k, qreal alpha)
{
    const PanelStyle::PlayerTheme& t = theme();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(p.opacity() * alpha);
    QPainterPath disc;
    disc.addEllipse(c, r, r);
    const bool on = ffOn && !ffLocked;
    if (on)
    {
        QColor g = t.you;
        g.setAlpha(150);
        for (int i = 4; i >= 1; i--) { QColor h = g; h.setAlphaF(g.alphaF() * 0.22); p.setPen(QPen(h, 10 * k * i / 2.0)); p.drawPath(disc); }
    }
    // the dark ring, the fill, the rim (as the round buttons: WShape)
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(18, 20, 28), 3 * k + 6 * k));
    p.drawPath(disc);
    QRadialGradient fill(c, r, QPointF(c.x() - 0.2 * r, c.y() - 0.3 * r));
    fill.setColorAt(0, on ? t.you : PanelStyle::Duo::Card2);
    fill.setColorAt(0.7, on ? t.deep : PanelStyle::Duo::Panel);
    fill.setColorAt(1, on ? t.deep.darker(110) : PanelStyle::Duo::Panel.darker(110));
    p.fillPath(disc, fill);
    p.setPen(QPen(on ? t.light : PanelStyle::Duo::Line, 3 * k, ffLocked ? Qt::DashLine : Qt::SolidLine));
    p.drawPath(disc);
    // the two arrows (drawn: the pixel font has no good >>), the speed under them
    const QColor ink = on ? t.onYou : ffLocked ? PanelStyle::Duo::Line : PanelStyle::Duo::Dim;
    const qreal a = r * 0.36, cy = c.y() - r * (ffLocked ? 0 : 0.14);
    for (int i = 0; i < 2; i++)
    {
        const qreal x0 = c.x() - a + i * a * 0.95;
        QPainterPath tri;
        tri.moveTo(x0, cy - a * 0.62);
        tri.lineTo(x0 + a, cy);
        tri.lineTo(x0, cy + a * 0.62);
        tri.closeSubpath();
        p.fillPath(tri, ink);
    }
    if (!ffLocked)
    {
        const QString sp = ffSpeed > 0 ? QString::fromUtf8("×%1").arg(ffSpeed) : QString("Max");
        const qreal d = PanelStyle::DeviceScale(p);
        const QFont f = PanelStyle::DeviceGameFont(p, std::max<qreal>(9, r * 0.5), d);
        p.save();
        p.scale(1 / d, 1 / d);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF((c.x() - r) * d, (c.y() + r * 0.12) * d, 2 * r * d, r * 0.7 * d), Qt::AlignCenter, sp);
        p.restore();
    }
    p.restore();
    if (ffLocked && QDateTime::currentMSecsSinceEpoch() < ffHintUntil)   // a tap on it: why it doesn't
    {
        const QString hint = "The room's host decides";
        const qreal d = PanelStyle::DeviceScale(p);
        const QFont f = PanelStyle::DeviceGameFont(p, 12 * std::max<qreal>(k, 0.8), d);
        const qreal w = QFontMetricsF(f).horizontalAdvance(hint) / d + 16 * k, h = 22 * std::max<qreal>(k, 0.8);
        QRectF b(c.x() + r - w, c.y() - r - 8 * k - h, w, h);
        if (b.left() < 4) b.moveLeft(4);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath pp;
        pp.addRoundedRect(b, 8 * k, 8 * k);
        QColor bgc = PanelStyle::Duo::Card;
        bgc.setAlpha(245);
        p.fillPath(pp, bgc);
        p.setPen(QPen(PanelStyle::Duo::Line, 2 * k));
        p.drawPath(pp);
        p.scale(1 / d, 1 / d);
        p.setFont(f);
        p.setPen(PanelStyle::Duo::Text);
        p.drawText(QRectF(b.x() * d, b.y() * d, b.width() * d, b.height() * d), Qt::AlignCenter, hint);
        p.restore();
        drawnPart("ff_hint", b);
    }
}

// The level-up card (the lead's mock-up build/battle_ff/mock/levelup.png): a Panel card with the
// player's top line, the Pokemon's icon, name and "Lv. N -> N+1", a STAT GAINS / NEW STATS chip
// and the six stats in a 3 x 2 grid (gained ones with a player-colour rim and light number). It
// slides up from the text box's top edge (`above`: its bottom left and width; 150 ms) and away.
void BattlePanel::paintLevelUp(QPainter& p, const QRectF& above, qreal k, bool upright)
{
    if (!paintingAs && !paintingShot)
    {
        const qreal want = lvPage ? 1 : 0;
        const qreal dt = lvClock.isValid() ? std::min<qreal>(1 / 30.0, lvClock.restart() / 1000.0) : 0;
        if (!lvClock.isValid()) lvClock.start();
        lvShownT = want > lvShownT ? std::min(want, lvShownT + dt / 0.15) : std::max(want, lvShownT - dt / 0.12);
        if (lvShownT != want) msgFading = true;   // (keeps the window redrawing)
        else lvClock.invalidate();
    }
    const qreal t = paintingShot ? (lvPage ? 1 : 0) : lvShownT;
    if (t <= 0.001 || !lvCard.to) return;
    const PanelStyle::PlayerTheme& th = theme();
    const qreal e = 1 - (1 - t) * (1 - t) * (1 - t);   // ease out
    const qreal W = std::min<qreal>(452 * k, above.width()), H = 140 * k;
    const QRectF r(above.left(), above.bottom() - H + (1 - e) * 24 * k, W, H);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(p.opacity() * e);
    p.setClipRect(QRectF(r.left() - 8 * k, r.top() - 8 * k, W + 16 * k, above.bottom() - r.top() + 8 * k));   // (comes out of the box's edge)
    QPainterPath card;
    card.addRoundedRect(r, 16 * k, 16 * k);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(PanelStyle::Duo::Bg, 2 * k + 6 * k));
    p.drawPath(card);
    QColor fill = PanelStyle::Duo::Panel;
    fill.setAlpha(245);
    p.fillPath(card, fill);
    p.save();
    p.setClipPath(card, Qt::IntersectClip);
    QLinearGradient top(r.topLeft(), r.topRight());
    top.setColorAt(0, th.dark);
    top.setColorAt(0.45, th.you);
    top.setColorAt(1, th.light);
    p.fillRect(QRectF(r.x(), r.y(), r.width(), 4 * k), top);
    p.restore();
    p.setPen(QPen(PanelStyle::Duo::Line, 2 * k));
    p.drawPath(card);
    // header: icon, name, Lv. from -> to, the chip
    const QRectF in = r.adjusted(14 * k, 10 * k, -14 * k, -10 * k);
    const QPointF ic(in.x() + 16 * k, in.y() + 18 * k);
    p.setPen(Qt::NoPen);
    p.setBrush(PanelStyle::Duo::Card2);
    p.drawEllipse(ic, 16 * k, 16 * k);
    const QImage& icon = monIcon(lvCard.species);
    if (!icon.isNull())   // the PC icon's first frame (32 x 32 of 32 x 64), whole device pixels
    {
        // (its drawing centred in the disc: MenuIcons::DrawCentred)
        const int sc = std::max(1, int(32 * k * PanelStyle::DeviceScale(p) / 32));
        MenuIcons::DrawCentred(p, ic, sc, icon, QRect(0, 0, 32, 32));
    }
    qreal x = ic.x() + 26 * k;
    const QRectF row(x, in.y() + 4 * k, in.right() - x, 28 * k);
    const QString name = displayName(lvCard.species, lvCard.nick);
    const qreal nw = WTextWidth(p, name, 20 * k);
    WText(p, QRectF(x, row.y(), nw + 2, row.height()), Qt::AlignLeft | Qt::AlignVCenter, name, 20 * k, PanelStyle::Duo::Text);
    x += nw + 10 * k;
    const QString from = QString::fromUtf8("Lv. %1 → ").arg(lvCard.from);
    const qreal fw = WTextWidth(p, from, 16 * k);
    WText(p, QRectF(x, row.y(), fw + 2, row.height()), Qt::AlignLeft | Qt::AlignVCenter, from, 16 * k, PanelStyle::Duo::Dim);
    WText(p, QRectF(x + fw, row.y(), 40 * k, row.height()), Qt::AlignLeft | Qt::AlignVCenter, QString::number(lvCard.to), 20 * k, th.light);
    const QString chip = lvPage == 2 || (!lvPage && false) ? "NEW STATS" : "STAT GAINS";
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
        const int gain = lvCard.after[i] - lvCard.before[i];
        const QRectF c(in.x() + (i % 3) * (cellW + gx), top0 + (i / 3) * (cellH + gy), cellW, cellH);
        QPainterPath pp;
        pp.addRoundedRect(c, 10 * k, 10 * k);
        p.fillPath(pp, PanelStyle::Duo::Card);
        p.setPen(QPen(lvPage != 2 && gain > 0 ? th.you : PanelStyle::Duo::Line, 2 * k));
        p.setBrush(Qt::NoBrush);
        p.drawPath(pp);
        const QRectF ci = c.adjusted(10 * k, 0, -10 * k, 0);
        WText(p, ci, Qt::AlignLeft | Qt::AlignVCenter, labels[i], 12 * k, PanelStyle::Duo::Dim, false);
        const QString g = QString("+%1").arg(gain);
        if (lvPage != 2)
            WText(p, ci, Qt::AlignRight | Qt::AlignVCenter, g, 20 * k, gain > 0 ? th.light : PanelStyle::Duo::Dim);
        else
        {
            const qreal gw = 26 * k;
            WText(p, QRectF(ci.right() - gw, ci.y(), gw, ci.height()), Qt::AlignRight | Qt::AlignVCenter, g, 12 * k, gain > 0 ? th.light : PanelStyle::Duo::Dim, false);
            WText(p, QRectF(ci.x(), ci.y(), ci.width() - gw - 6 * k, ci.height()), Qt::AlignRight | Qt::AlignVCenter, QString::number(lvCard.after[i]), 20 * k, PanelStyle::Duo::Text);
        }
    }
    p.restore();
    drawnPart("levelup", r);
    (void)upright;
}

QJsonArray BattlePanel::shotParts()
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonArray a;
    for (const auto& [n, r] : shotPartsKept)
        a.append(QJsonArray{n, std::round(r.x() * 10) / 10, std::round(r.y() * 10) / 10, std::round(r.width() * 10) / 10, std::round(r.height() * 10) / 10});
    return a;
}

// The HP boxes' size from Settings, Game "HP box size" (Duotone.HpBoxSize): Small 0.85, Normal 1,
// Large 1.3, Extra large 1.6 x the mock-ups' 200 x 58; Auto (the default) = Large on a phone-sized
// screen (its shorter side under 9 cm: QScreen's physical size), Normal on a tablet or a PC.
// dockWide then shrinks it, moment by moment, to what fits.
qreal BattlePanel::hpScaleWanted() const
{
    static const qreal scales[5] = {1.0, 0.85, 1.0, 1.3, 1.6};
    if (hpBoxSize >= 1 && hpBoxSize <= 4) return scales[hpBoxSize];
    if (qEnvironmentVariable("IRON_PHONE_LAYOUT") == "1") return 1.3;   // (tests: a phone on a PC)
    // the screen's real size: a phone (shorter side under 9 cm) Large; a tablet or a PC Normal
    if (const QScreen* sc = QGuiApplication::primaryScreen())
    {
        const QSizeF mm = sc->physicalSize();
        if (mm.width() > 0 && mm.height() > 0) return std::min(mm.width(), mm.height()) < 90 ? 1.3 : 1.0;
    }
    return PhoneLayout() ? 1.3 : 1.0;
}

// How far off a battle button a tap may land and still count (window pixels): a fingertip is
// ~9 mm (~44 units on a phone), and the phone's buttons are drawn smaller than that (Run's disc
// 38 units, the Bag / Pokemon bars 36); a mouse gets a few pixels.
qreal BattlePanel::touchSlop() const
{
    return PhoneLayout() ? 22 : 6;
}

// The battle button a tap at (x, y) means (sideways screen): the one under it, else the nearest
// within touchSlop() (by its outline's bounding box; ties to the nearer centre). 0-5 = the grid /
// moves / targets, 10 Back, 11 Shift, 12 Mega; -1 none.
int BattlePanel::nearBattleButton(int x, int y) const
{
    const QPointF pt(x, y);
    int best = -1;
    qreal bestD = 1e9, bestC = 1e9;
    auto consider = [&](int id, const QPainterPath& sh, const QRect& r) {
        const bool in = sh.isEmpty() ? r.contains(x, y) : sh.contains(pt);
        const QRectF b = sh.isEmpty() ? QRectF(r) : sh.boundingRect();
        if (b.isEmpty()) return;
        qreal dist = 0;
        if (!in && sh.isEmpty())
            dist = std::hypot(std::max({b.left() - pt.x(), 0.0, pt.x() - b.right()}), std::max({b.top() - pt.y(), 0.0, pt.y() - b.bottom()}));
        else if (!in)   // the distance to the shape's outline (a disc, a pill, a bar with Fight's circle cut out)
        {
            dist = 1e9;
            for (const QPolygonF& poly : sh.toFillPolygons())
                for (int i = 0; i + 1 < poly.size(); i++)
                {
                    const QPointF a0 = poly[i], d0 = poly[i + 1] - poly[i];
                    const qreal len2 = d0.x() * d0.x() + d0.y() * d0.y();
                    const qreal t = len2 > 0 ? std::clamp(((pt.x() - a0.x()) * d0.x() + (pt.y() - a0.y()) * d0.y()) / len2, 0.0, 1.0) : 0;
                    dist = std::min(dist, std::hypot(a0.x() + t * d0.x() - pt.x(), a0.y() + t * d0.y() - pt.y()));
                }
        }
        const qreal c = std::hypot(b.center().x() - pt.x(), b.center().y() - pt.y());
        if (dist < bestD || (dist == bestD && c < bestC)) { best = id; bestD = dist; bestC = c; }
    };
    const Mode m = state.mode;
    if (m == Actions || m == Moves || m == Targets)
        for (int i = 0; i < (m == Targets ? Targets6 : 4); i++)
        {
            if (m == Moves && !state.moves[i].id) continue;
            if (m == Targets && !state.allowed[i]) continue;
            consider(i, buttonShapes[i], buttonRects[i]);
        }
    if (m == Moves || m == Targets || (m == Actions && state.canBack)) consider(10, backShape, backRect);
    if (m == Moves && state.canShift) consider(11, shiftShape, shiftRect);
    if (m == Moves && state.canMega) consider(12, megaShape, megaRect);
    return bestD <= (battleUpright ? 0 : touchSlop()) ? best : -1;
}

// an HP box's height (wide, the mock-ups' 58 + 2 for the thicker bar), and its row's: box, a gap
// of 10, the party balls (16) under it
const int HpBoxTall = 60, HpRowTall = HpBoxTall + 10 + 16;

BattlePanel::Dock BattlePanel::dockWide(int winW, int winH) const
{
    Dock d;
    d.wide = true;
    d.W = winW;
    d.H = winH;
    d.k = std::max<qreal>(0.3, std::min(winW / 1024.0, winH / 576.0));
    // the old units (the affix pop-up, the field strip): about the same sizes as before
    d.s = std::max<qreal>(1, 1.5 * d.k);
    d.unit = std::max(1, int(d.s + 0.5));
    d.gap = int(6 * d.s);
    const bool tri = state.triple;
    const qreal bw = tri ? 170 : 200, bg = tri ? 10 : 20;
    const int n = tri ? 3 : 2;
    // The HP boxes' size (the user, 2026-12-01: today's layout, only scaled): the setting's, then
    // shrunk just enough for this moment that nothing overlaps. Our row (bottom left, its bottom
    // with the balls at 552) ends 30 canvas pixels before the move pills, the Bag / Pokemon bars
    // and panels (440 from the right edge), and stays under the text box (bottom 454: a message,
    // the held move's details 456) and the target hint (446) by 6. Foes' row (top right) has room.
    const qreal rowW = n * bw + (n - 1) * bg, canvasW = winW / d.k;
    qreal hs = std::min(hpScaleWanted(), (canvasW - 440 - 30 - 20) / rowW);
    const bool held = state.mode == Moves && movePress >= 0 && moveInfoShown;
    if (state.mode == Hidden || msgAlpha > 0.01 || held) hs = std::min(hs, (552 - 456 - 6) / qreal(HpRowTall));
    if (state.mode == Targets && !(targetsByCircle && !tri)) hs = std::min(hs, (552 - 446 - 6) / qreal(HpRowTall));
    d.hs = std::clamp<qreal>(hs, 0.7, 1.6);
    d.foeHp = d.rt(1004 - rowW * d.hs, 20, rowW * d.hs, HpBoxTall * d.hs);
    d.ourHp = d.lb(20, 552 - HpRowTall * d.hs, rowW * d.hs, HpBoxTall * d.hs);
    d.hp = d.ourHp.toRect();
    d.msg = d.lb(20, 364, 800, 90).toRect();
    return d;
}

// The battle message as plain text (names filled in by the game): 0xFFFE = new line, 0xFFFF = end,
// 0xF000 tag, count, params = control code, 0x246D / 0x246E = the male / female signs.
// A message said while a thrown Poke Ball is on the field (msgTop): "Nate used the Poke Ball."
// (the throw: the ball flies, swallows the Pokemon, lands and shakes under it) and "Gotcha! X was
// caught!" (it lies there with its stars). The game's line breaks are spaces here.
bool BattlePanel::ballMessage(const QString& text) const
{
    const QString t = QString(text).replace('\n', ' ').simplified();
    if (t.startsWith("Gotcha!")) return true;
    if (!t.contains(" used ") || !t.endsWith('.')) return false;
    for (const QString& b : ballNames)
        if (t.endsWith(" " + b + ".")) return true;
    return false;
}

QString BattlePanel::MessageTextOf(const State& state, bool whole)
{
    QString text;
    const int printedLen = state.messagePrinted >= 0 && !whole ? std::min(state.messageLen, state.messagePrinted) : state.messageLen;   // (the text speed)
    for (int i = 0; i < printedLen; i++)
    {
        u16 c = state.message[i];
        if (c == 0xFFFF) break;
        if (c == 0xFFFE) { text += '\n'; continue; }
        // a control code is skipped by its count; one cut off at the end is dropped whole
        if (c == 0xF000)
        {
            if (i + 2 >= state.messageLen) break;
            i += 2 + state.message[i + 2];
            continue;
        }
        // the same code with its 0xF000 lost: tags 0xBD00-0xBEFF / 0xFF00 and a small count
        if (((c >= 0xBD00 && c <= 0xBEFF) || c == 0xFF00) && i + 1 < state.messageLen && state.message[i + 1] <= 8)
        {
            i += 1 + state.message[i + 1];
            continue;
        }
        if (c < 0x20) continue;
        if (c == 0x2486 || c == 0x2487) { text += c == 0x2486 ? "PK" : "MN"; continue; }   // the game's PK / MN pictures: "PKMN Trainer"
        if (c == 0x246D) { text += QChar(0x2642); continue; }
        if (c == 0x246E) { text += QChar(0x2640); continue; }
        if (c >= 0xE000 && c < 0xF900) continue;
        text += QChar(c);
    }
    return text;
}

// What the panel may show for move `slot` against panel target `t`: the effectiveness word, the
// damage range (fractions of the target's max HP, lo..hi) and its words. On the engine its own
// numbers (Engine 7: abilities, type changes counted); else the species-type guess for damaging
// moves (no range). Nothing with the new-game setting "no numbers".
BattlePanel::HitInfo BattlePanel::hitInfo(int slot, int t) const
{
    HitInfo h;
    if (slot < 0 || slot > 3 || t < 0 || t >= Targets6 || !state.targets[t].valid) return h;
    if (gameSettings & NewGameSetup::NoNumbers) return h;
    const Move& mv = state.moves[slot];
    auto mi = moveInfo.find(mv.id);
    if (state.engine)
    {
        const EngineCell& c = state.cells[slot][t];
        if (c.flags & (CellBlocked | CellDisguise | CellSub))
        {
            h.shown = true;
            h.pct = engineTag(c);
            h.effCol = Duo::Dim;
            return h;
        }
        if (c.flags & 32) { h.eff = EffWord(c.eff4); h.effCol = EffColour(c.eff4); h.shown = true; }
        if ((c.flags & 1) && !((c.flags & 32) && c.eff4 == 0))
        {
            h.shown = true;
            if (c.flags & 4) h.pct = "KO";
            else if (c.minPct10 == c.maxPct10 || (c.flags & 16)) h.pct = QString("%1%").arg(c.maxPct10 / 10.0, 0, 'f', c.maxPct10 < 100 ? 1 : 0);
            else h.pct = QString::fromUtf8("%1–%2%").arg(int(c.minPct10 / 10.0 + 0.5)).arg(int(c.maxPct10 / 10.0 + 0.5));
            h.lo = c.minPct10 / 1000.0;
            h.hi = c.maxPct10 / 1000.0;
            h.range = h.hi > 0;
        }
        return h;
    }
    if (mi == moveInfo.end() || mi->second.category == "status" || mi->second.power == 0) return h;
    const int e = effectiveness(mi->second.type, state.targets[t]);
    if (e < 0 || e > 16) return h;
    h.shown = true;
    h.eff = EffWord(e);
    h.effCol = EffColour(e);
    return h;
}

// One side's party balls (side 0 ours, 1 the foes'), in party order along `row`.
void BattlePanel::paintBalls(QPainter& p, const Dock& d, const QRectF& row, int side)
{
    bool any = false;
    for (int k = 0; k < 6; k++) any |= state.balls[side][k] != 0;
    if (!any) return;
    drawnPart(side ? "balls_foe" : "balls_ours", QRectF(row.x(), row.y(), 6 * 22 * d.k - 6 * d.k, 16 * d.k));
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (int k = 0; k < 6; k++)
        WBall(p, QRectF(row.x() + k * 22 * d.k, row.y(), 16 * d.k, 16 * d.k), state.balls[side][k], d.k);
    p.restore();
}

// One HP box (wide). mode: 0 plain, 1 a target screen's box that can be picked (glows, taller:
// effectiveness + range), 2 a target screen's box that can't ("out of reach", dimmed), 3 the
// Pokemon choosing now (a soft glow), 4 the user on a target screen ("the user", dimmed).
void BattlePanel::paintWideBox(QPainter& p, const Dock& d, const QRectF& r, int t, bool ours, int mode)
{
    const Mon& m = state.targets[t];
    if (!m.valid) return;
    const qreal k = d.k;
    if (!paintingAs) hpBoxRects.push_back({r, m.id, ours});   // (moved into window pixels after paint)
    drawnPart(ours ? "hp_ours" : "hp_foe", r);
    const QColor side = ours ? Duo::Green : Duo::Pink;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (mode == 2 || mode == 4) p.setOpacity(p.opacity() * 0.5);
    QPainterPath box = RoundBox(r, 12 * k);
    if (mode == 1) WGlow(p, box, QColor(side.red(), side.green(), side.blue(), 200), 9 * k);
    if (mode == 3) { QColor g = MenuStyle::Selection().classic ? theme().selRim : theme().you; g.setAlpha(170); WGlow(p, box, g, 6 * k); }   // (the one choosing: the selection's colour)
    QColor fill = Duo::Panel;
    fill.setAlpha(240);
    WShape(p, box, fill, mode == 2 || mode == 4 ? Duo::Line : side, (mode == 1 ? 3 : 2) * k, 0);
    const QRectF in = r.adjusted(12 * k, 7 * k, -12 * k, -6 * k);
    const bool fainted = m.hp == 0;
    // row 1: name (tier word after it), status icon, level
    const QRectF top(in.x(), in.y(), in.width(), 18 * k);
    const QString lv = m.level ? QString("Lv%1").arg(m.level) : QString();
    const qreal lvW = WTextWidth(p, lv, 16 * k);
    WText(p, top, Qt::AlignRight | Qt::AlignVCenter, lv, 16 * k, Duo::Dim);
    qreal right = top.right() - lvW - 6 * k;
    if (fainted)
    {
        const qreal w = WTextWidth(p, "FNT", 12 * k) + 8 * k;
        QRectF tr(right - w, top.center().y() - 7 * k, w, 14 * k);
        p.fillPath(RoundBox(tr, 3 * k), QColor(110, 110, 118));
        WText(p, tr, Qt::AlignCenter, "FNT", 12 * k, Qt::white, false);
        right = tr.left() - 4 * k;
    }
    else if (m.status >= 1 && m.status <= 5)
    {
        const qreal dd = 15 * k;
        StatusIcon(p, QRectF(right - dd, top.center().y() - dd / 2, dd, dd), m.status);
        right -= dd + 4 * k;
    }
    const QString tier = TierName(m.rarity);
    const qreal tierW = tier.isEmpty() ? 0 : WTextWidth(p, tier, 12 * k) + 5 * k;
    const QString name = displayName(m.species, m.nick);
    const qreal nameW = std::min(WTextWidth(p, name, 16 * k), right - top.x() - tierW);
    WText(p, QRectF(top.x(), top.y(), nameW + 1, top.height()), Qt::AlignLeft | Qt::AlignVCenter, name, 16 * k, fainted ? Duo::Dim : Duo::Text);
    if (!tier.isEmpty())
        WText(p, QRectF(top.x() + nameW + 5 * k, top.y(), tierW, top.height()), Qt::AlignLeft | Qt::AlignVCenter, tier, 12 * k,
              fainted ? Duo::Dim : TierColor(m.rarity));
    // the HP bar; on a target screen the chosen move's damage range flashes on it (red, from the
    // HP after the strongest roll to the HP now)
    const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 0.f;
    // (10 units thick: the user, 2026-12-01, was 7)
    const QRectF bar(in.x(), top.bottom() + 5 * k, in.width(), 10 * k);
    p.fillPath(RoundBox(bar, 5 * k), QColor(39, 45, 59));
    if (frac > 0) p.fillPath(RoundBox(QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 5 * k), HpColour(frac));
    int slot = -1;
    for (int s = 0; s < 4; s++) if (chosenMove && state.moves[s].id == chosenMove) slot = s;
    const bool targetBox = mode == 1 || mode == 2 || mode == 4;
    const HitInfo h = mode == 1 ? hitInfo(slot, t) : HitInfo();
    if (h.range && frac > 0)
    {
        const qreal a = 0.575 + 0.425 * std::cos(std::fmod(QDateTime::currentMSecsSinceEpoch() / 900.0, 1.0) * 2 * Pi);
        const qreal lo = std::max<qreal>(0, frac - h.hi);
        p.save();
        p.setClipPath(RoundBox(bar, 5 * k));
        p.setOpacity(p.opacity() * a);
        p.fillRect(QRectF(bar.x() + bar.width() * lo, bar.y(), bar.width() * (frac - lo), bar.height()), QColor(255, 79, 106));
        p.restore();
        flashOn = true;
    }
    // row 3: stat stage chips on the left; our HP in numbers on the right (a target box: the
    // effectiveness and range instead)
    const QRectF row3(in.x(), bar.bottom() + 2 * k, in.width(), 14 * k);
    if (targetBox)
    {
        const QRectF er(in.x(), bar.bottom() + 4 * k, in.width(), 16 * k);
        if (mode != 1) WText(p, er, Qt::AlignLeft | Qt::AlignVCenter, mode == 4 ? "the user" : "out of reach", 13 * k, Duo::Dim);
        else
        {
            QString left = h.eff;
            if (ours) left = left.isEmpty() ? QString("ally") : "ally " + left;
            WText(p, er, Qt::AlignLeft | Qt::AlignVCenter, left, 13 * k, h.eff.isEmpty() ? Duo::Dim : h.effCol);
            WText(p, er, Qt::AlignRight | Qt::AlignVCenter, h.pct, 13 * k, Duo::Text);
        }
    }
    else
    {
        qreal hpW = 0;
        if (ours)
        {
            const QString hp = QString("%1/%2").arg(m.hp).arg(m.maxHP);
            hpW = WTextWidth(p, hp, 12 * k) + 6 * k;
            WText(p, row3, Qt::AlignRight | Qt::AlignVCenter, hp, 12 * k, Duo::Dim);
        }
        static const char* stageNames[7] = {"Atk", "Def", "SpA", "SpD", "Spe", "Acc", "Eva"};
        qreal cx = row3.x();
        for (int s = 0; s < 7 && !fainted; s++)
        {
            const int st = int(m.stages[s]) - 6;
            if (!st) continue;
            const QString txt = QString("%1%2%3").arg(stageNames[s]).arg(st > 0 ? "+" : QString::fromUtf8("−")).arg(std::abs(st));
            const qreal cw = WTextWidth(p, txt, 11 * k) + 7 * k;
            if (cx + cw > row3.right() - hpW) break;   // no room: the rest are left out
            const QRectF chip(cx, row3.y(), cw, row3.height());
            p.fillPath(Pill(chip), st > 0 ? QColor(46, 150, 72) : QColor(196, 52, 52));
            WText(p, chip, Qt::AlignCenter, txt, 11 * k, Qt::white, false);
            cx = chip.right() + 3 * k;
        }
    }
    p.restore();
}

// --- the ability tabs ----------------------------------------------------------------------------

// Each frame (emulator thread): the game's ability pop-ups on screen (BattlePanel.h AbilityTab), a
// new one -> a tab of ours for the next queued 0x57 Pokemon of that side, one gone -> ours slides out.
void BattlePanel::watchAbilityTabs(NDS* nds, const State& s)
{
    const bool battle = s.inBattle || s.battleLoaded;
    std::vector<unsigned char> fresh = IronEngine::TakeAbilityPopups(nds);
    if (!battle) { popupQueue.clear(); gameTabUp[0] = gameTabUp[1] = false; abilityTabs.clear(); return; }
    popupQueue.insert(popupQueue.end(), fresh.begin(), fresh.end());
    while (popupQueue.size() > 16) popupQueue.pop_front();
    const bool aOnTop = nds->PowerControl9 & (1 << 15);
    const GPU2D::Unit& top = aOnTop ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
    u8* vram;
    u32 vmask;
    top.GetBGVRAM(vram, vmask);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int side = 0; side < 2; side++)
    {
        // the layer's tiles in use (columns) and whether the scroll puts >= 16 pixels of them on screen
        const int bg = side == 0 ? 2 : 3;
        bool up = false;
        if (top.DispCnt & (0x100u << bg))
        {
            const u32 cnt = top.BGCnt[bg];
            const u32 base = ((top.DispCnt >> 27) & 7) * 0x10000 + ((cnt >> 8) & 0x1F) * 0x800;
            const int wq = (cnt >> 14) & 1 ? 64 : 32, hq = (cnt >> 15) & 1 ? 64 : 32;
            const int wpx = wq * 8;
            int x0 = 1 << 20, x1 = -1;
            for (int ty = 0; ty < std::min(hq, 24); ty++)   // (the screen's 24 rows; VOFS is 0)
                for (int tx = 0; tx < wq; tx++)
                {
                    const u32 blk = (tx >= 32 ? 1 : 0) + (ty >= 32 ? (wq == 64 ? 2 : 1) : 0);
                    const u32 a = base + blk * 0x800 + ((ty & 31) * 32 + (tx & 31)) * 2;
                    if (!(*(const u16*)&vram[a & vmask] & 0x3FF)) continue;
                    x0 = std::min(x0, tx * 8);
                    x1 = std::max(x1, tx * 8 + 8);
                }
            if (x1 > x0)
            {
                const int h = top.BGXPos[bg] % wpx;
                int seen = 0;
                for (int x = x0; x < x1; x += 4)   // (on screen: (x - HOFS) mod width < 256)
                    if (((x - h) % wpx + wpx) % wpx < 256) seen += 4;
                up = seen >= 16;
            }
        }
        if (up && !gameTabUp[side])
        {
            // which Pokemon: the first queued pop-up of a Pokemon on this side. The BattleMon by its
            // ID (+0x19) in the clients' parties (the engine's PokeCon, +4: 4 x BattleParty of 6
            // pointers + count at +0x18): the panel's field list isn't read yet at the send-out
            u32 mon = 0;
            if (mbPokeCon)
                for (size_t q = 0; q < popupQueue.size() && !mon; q++)
                    for (int c = 0; c < 4 && !mon; c++)
                    {
                        if (((c & 1) == (mbMyClient & 1)) != (side == 0)) continue;   // (clients 0 / 2 one side, 1 / 3 the other)
                        const u32 party = mbPokeCon + 4 + PartySize * c;
                        const u8 count = Rd8(nds, party + 24);
                        for (int k = 0; k < count && k < 6; k++)
                        {
                            const u32 p = Rd32(nds, party + 4 * k);
                            if (p < 0x02000000 || p >= 0x02400000 || Rd8(nds, p + 0x19) != popupQueue[q]) continue;
                            mon = p;
                            popupQueue.erase(popupQueue.begin() + q);
                            break;
                        }
                    }
            if (!mon)   // (none queued: the side's first one on the field)
            {
                const int lo = side == 0 ? 2 : 0;
                for (int t : {lo, lo + 1, side == 0 ? int(AllyCentre) : int(FoeCentre)})
                    if (s.targets[t].valid && s.targets[t].ptr) { mon = s.targets[t].ptr; break; }
            }
            AbilityTab tab;
            tab.side = side;
            tab.inMs = now;
            if (mon)
            {
                u16 nick[11] = {};
                readNickname(nds, mon, nick);
                tab.who = displayName(Rd16(nds, mon + RecStartFromSpecies), nick);
                const u16 ab = Rd16(nds, mon + RecStartFromSpecies + 0x0A);   // (BattleMon +0x16: the ability)
                auto it = abilityNames.find(ab);
                tab.ability = it != abilityNames.end() ? it->second : QString();
            }
            // (one per side at a time, as the game's: a tab still up on this side slides out)
            for (AbilityTab& t : abilityTabs) if (t.side == side && !t.outMs) t.outMs = now;
            if (!tab.ability.isEmpty()) abilityTabs.push_back(tab);
            stateVersion++;
        }
        else if (!up && gameTabUp[side])
        {
            if (!abHold) for (AbilityTab& t : abilityTabs) if (t.side == side && !t.outMs) t.outMs = now;
            stateVersion++;
        }
        gameTabUp[side] = up;
    }
    // gone for good once slid out
    abilityTabs.erase(std::remove_if(abilityTabs.begin(), abilityTabs.end(), [&](const AbilityTab& t) { return t.outMs && now - t.outMs > 400; }),
                      abilityTabs.end());
}

// The tabs, placed where each side stands (2026-12-03, the lead): ours low, from the left edge,
// sitting just above the text box (its place when hidden: two lines), so clear of our HP boxes,
// balls and the buttons; the foe's high, from the right edge under their HP boxes, balls and field
// strip. A dark tab in the side's colour (ours green, theirs pink, as the HP boxes) with the
// Pokemon's name small and the ability big, an arrow end pointing in. Slides in 220 ms (ease-out,
// as the Bag / Pokemon panels), holds while the game's pop-up is up, out 200 ms; a second tab on a
// side while one slides out goes above ours / below theirs. `ourBottom`: the text box's top.
// Clipped to the battle area (a phone's cutout band and corners stay clear).
void BattlePanel::paintAbilityTabs(QPainter& p, const Dock& d, qreal hs, qreal ourBottom)
{
    if (abilityTabs.empty()) return;
    const qreal k = d.k;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qreal W = 312 * k, H = 64 * k, arrow = 20 * k, gap = 10 * k;
    // the foe's: under their boxes (20 + 60), balls (+8 + 16) and the field strip (+10 + 22)
    const bool strip = state.engine && (state.fieldAll[0] || state.fieldOurs[0] || state.fieldTheirs[0]);
    const qreal foeTop = 20 + (HpBoxTall + 24) * hs + (strip ? 36 : 4) + 12;
    int stacked[2] = {};
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipRect(QRectF(0, 0, d.W, d.H));   // (the battle area: never into a phone's cutout)
    for (AbilityTab& t : abilityTabs)
    {
        const bool ours = t.side == 0;
        qreal show;
        if (t.outMs) { const qreal u = std::clamp<qreal>((now - t.outMs) / 200.0, 0, 1); show = 1 - u * u * u; }
        else { const qreal u = std::clamp<qreal>((now - t.inMs) / 220.0, 0, 1); show = 1 - (1 - u) * (1 - u) * (1 - u); }
        if (!paintingAs && !paintingShot && (t.outMs ? now - t.outMs < 220 : now - t.inMs < 240)) wideAnim = true;
        if (abShow >= 0 && !t.outMs) show = std::clamp<qreal>(abShow, 0, 1);   // (tests: stills of a fixed point of the slide, control ability_tab)
        if (show <= 0.001) { stacked[t.side]++; continue; }
        // ours: its bottom 12 above the text box; kept where it came in unless a taller box needs it
        // higher (a three-line message), so it never jumps down while up
        const int row = stacked[t.side]++;
        qreal y;
        if (ours)
        {
            // (kept as canvas units above the bottom edge: a recording's paint has another scale)
            const qreal want = (d.H - (ourBottom - 12 * k - H - row * (H + gap))) / k;
            if (!paintingAs && !paintingShot) t.lift = std::max(t.lift, want);
            y = d.H - std::max(t.lift, want) * k;
        }
        else y = d.rt(0, foeTop, 0, 0).y() + row * (H + gap);
        const qreal edge = ours ? d.lt(0, 0, 0, 0).x() : d.rt(1024, 0, 0, 0).x();
        // (flush with the battle area's edge, plus a little past it: a tab pulled out of the side)
        const qreal over = 14 * k, off = (1 - show) * (W + over + 30 * k);
        const qreal x0 = ours ? edge - over - off : edge + over + off;   // the flat end
        const qreal x1 = ours ? x0 + W : x0 - W;                           // the arrow's tip
        const qreal xa = ours ? x1 - arrow : x1 + arrow;
        QPainterPath tab;
        tab.moveTo(x0, y);
        tab.lineTo(xa, y);
        tab.lineTo(x1, y + H / 2);
        tab.lineTo(xa, y + H);
        tab.lineTo(x0, y + H);
        tab.closeSubpath();
        const QColor col = ours ? Duo::Green : Duo::Pink;
        p.save();
        p.setOpacity(p.opacity() * std::min<qreal>(1, show * 1.4));
        p.fillPath(tab.translated(0, 5 * k), QColor(0, 0, 0, 80));   // (its shadow)
        WGlow(p, tab, QColor(col.red(), col.green(), col.blue(), 70), 10 * k);
        QLinearGradient g(QPointF(x0, y), QPointF(x1, y));
        g.setColorAt(0, QColor(18, 20, 28, 242));
        g.setColorAt(0.65, QColor(24, 27, 37, 242));
        g.setColorAt(1, Mix(QColor(24, 27, 37), col, 0.30));
        WShape(p, tab, g, col, 2 * k, 0);
        // the text, from the flat end in
        const qreal pad = over + 18 * k, tw = W - pad - arrow - 8 * k;
        const QRectF whoR(ours ? x0 + pad : x0 - pad - tw, y + 7 * k, tw, 18 * k);
        const QRectF abR(ours ? x0 + pad : x0 - pad - tw, y + 24 * k, tw, 30 * k);
        const int al = (ours ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter;
        WText(p, whoR, al, t.who + "'s", 14 * k, Duo::Dim);
        qreal fs = 24 * k;
        while (fs > 15 * k && WTextWidth(p, t.ability, fs) > tw) fs -= k;
        WText(p, abR, al, t.ability, fs, Duo::Pastel);
        // a thin underline in the side's colour under the ability, fading off toward the arrow
        const qreal aw = std::min(tw, WTextWidth(p, t.ability, fs));
        const QRectF ul(ours ? abR.left() : abR.right() - aw, abR.bottom() - 1 * k, aw, 2 * k);
        QLinearGradient ug(ul.topLeft(), ul.topRight());
        ug.setColorAt(ours ? 0 : 1, col);
        ug.setColorAt(ours ? 1 : 0, QColor(col.red(), col.green(), col.blue(), 0));
        p.fillRect(ul, ug);
        drawnPart(ours ? "ability_ours" : "ability_foe", tab.boundingRect() & QRectF(0, 0, d.W, d.H));   // (as seen: clipped)
        p.restore();
    }
    p.restore();
}

void BattlePanel::paintBattleWide(QPainter& p, int winW, int winH)
{
    const Dock d = dockWide(winW, winH);
    const qreal k = d.k;
    WTheme = &theme();
    flashOn = false;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const bool tri = state.triple;
    const Mode mode = state.mode;
    // targets: next to the circle (the setting; never a triple) or on the HP boxes
    const bool arcTargets = mode == Targets && targetsByCircle && !tri;
    const bool boxTargets = mode == Targets && !arcTargets;
    int chosenSlot = -1;
    for (int s = 0; s < 4; s++) if (chosenMove && state.moves[s].id == chosenMove) chosenSlot = s;
    // the Pokemon choosing now (its HP box glows a little)
    const int chooserSlot = tagLayout ? tagSelf : (tri && state.chooser == 2) ? AllyCentre : 2 + (state.chooser & 1);

    // --- the fades: the message box in while a message is up (or we wait for the other player),
    // out while choosing; the buttons dim to 0.25 meanwhile. In 120 ms, out 200 ms, a gap of up to
    // 150 ms between two messages keeps the box up (no blink); smoothstep.
    QString text;
    if (!coopWaiting.isEmpty()) text = QString("Waiting for %1").arg(coopWaiting) + QString(".").repeated(coopWaitDots);
    else if (mode == Hidden && state.showMessage) text = messageText();
    if (!paintingAs)   // (a recording's paint shows the window's fades, it doesn't move them)
    {
        const auto now = std::chrono::steady_clock::now();
        bool want = !text.trimmed().isEmpty();
        if (want) { msgText = text; msgSeen = now; }
        else if (msgAlpha > 0 && mode == Hidden && now - msgSeen < std::chrono::milliseconds(150)) want = true;
        // (a step of up to 0.1 s: a window that paints seldom (hidden, Windows' services session)
        // still finishes a fade in about its time; 1/30 s steps left the box up for seconds there)
        const qreal dt = msgClock.isValid() ? std::min<qreal>(0.1, msgClock.restart() / 1000.0) : 0;
        if (!msgClock.isValid()) msgClock.start();
        const bool boxWasDown = msgAlpha <= 0;
        msgAlpha = std::clamp<qreal>(msgAlpha + (want ? dt / 0.12 : -dt / 0.20), 0, 1);
        const qreal btnWant = mode == Hidden ? 0.25 : 1.0;
        btnAlpha = btnAlpha < btnWant ? std::min(btnWant, btnAlpha + dt / 0.2 * 0.75) : std::max(btnWant, btnAlpha - dt / 0.12 * 0.75);
        // (a Poke Ball out: the box slides to the top left in 0.15 s and back, msgTop)
        // (judged on the whole message (State::ballOut), so a box printing the throw's line goes up at once)
        const qreal topWant = msgAlpha > 0 && (!text.trimmed().isEmpty() && coopWaiting.isEmpty() ? state.ballOut : ballMessage(msgText)) ? 1 : 0;
        if (boxWasDown) msgTop = topWant;   // (a box coming up starts where it belongs)
        else msgTop = msgTop < topWant ? std::min(topWant, msgTop + dt / 0.15) : std::max(topWant, msgTop - dt / 0.15);
        msgFading = (want ? msgAlpha < 1 : msgAlpha > 0) || btnAlpha != btnWant || (want && text.trimmed().isEmpty()) || msgTop != topWant;
        if (!msgFading) msgClock.invalidate();   // (the next fade starts from its first frame)
    }
    auto ease = [](qreal t) { return t * t * (3 - 2 * t); };
    if (!paintingAs && !paintingShot) wideAnim = false;   // (an ability tab moving sets it again: paintAbilityTabs)
    // The move pills (and the targets by the circle) in their rows: 50 tall, 62 apart (12 clear
    // between two: they touched before, 2026-12-03, the lead), the middle two nearer the circle
    auto pillRow = [&](int i) {
        static const qreal rowX[4] = {580, 594, 594, 580};
        return d.rb(rowX[i & 3], 308 + 62 * (i & 3), 230, 50);
    };
    // The message box's place (2026-12-02, the lead: the text box never overlaps another part):
    // bottom left, its bottom where it always was (454: over our HP boxes, which shrink to stay
    // under it: dockWide), as wide as the room left of the move pills / the Pokemon and Bag bars
    // (14 canvas pixels clear of them; up to 800), two lines tall and growing upward for more.
    auto msgBoxRect = [&](const QString& t) {
        const qreal left = d.lb(20, 0, 0, 0).x(), right = std::min(d.rb(584, 0, 0, 0).x() - 14 * k, left + 800 * k);
        const qreal w = right - left;
        const QRectF in(0, 0, w - 68 * k, 1000 * k);
        const qreal dv = DeviceScale(p);
        const QFontMetricsF fm(DeviceGameFont(p, 23 * k, dv));
        const qreal textH = fm.boundingRect(QRectF(0, 0, in.width() * dv, in.height() * dv), Qt::TextWordWrap, t).height() / dv;
        const qreal h = std::clamp(textH + 22 * k, 90 * k, 160 * k);
        const qreal bottom = d.lb(0, 454, 0, 0).y();
        // a Poke Ball out (msgTop): at the top left instead, under the round menu button
        const qreal top = d.lt(0, 74, 0, 0).y(), y = (bottom - h) + (top - (bottom - h)) * ease(msgTop);
        return QRectF(left, y, w, h);
    };

    // --- HP boxes and party balls
    const int n = tri ? 3 : 2;
    // the HP boxes' size (Settings, Game "HP box size"; dockWide fits it to this moment): a message
    // or the held move's details coming up shrinks them at once, then they ease back (~0.15 s)
    if (!paintingAs && !paintingShot)
    {
        const qreal dt = hsClock.isValid() ? std::min<qreal>(1 / 30.0, hsClock.restart() / 1000.0) : 1;
        if (!hsClock.isValid()) hsClock.start();
        // (shrinking is at once, so a text box coming up never covers them; growing back eases)
        hsShown = hsShown <= 0 || d.hs < hsShown ? d.hs : hsShown + (d.hs - hsShown) * std::min<qreal>(1, dt / 0.08);
        if (std::abs(hsShown - d.hs) < 0.004) hsShown = d.hs; else msgFading = true;   // (keep redrawing)
    }
    const qreal hs = hsShown > 0 ? hsShown : d.hs;
    Dock dh = d;
    dh.hs = hs;
    dh = dh.scaled();
    const qreal bw = (tri ? 170 : 200) * hs, bg = (tri ? 10 : 20) * hs, bh = (boxTargets ? 74 : HpBoxTall) * hs;
    const std::vector<int> foeOrder = tri ? std::vector<int>{0, FoeCentre, 1} : std::vector<int>{0, 1};
    const std::vector<int> ourOrder = tri ? std::vector<int>{2, AllyCentre, 3} : std::vector<int>{2, 3};
    const qreal foeX = 1004 - n * bw - (n - 1) * bg, ourY = 552 - HpRowTall * hs;
    for (int i = 0; i < n; i++)
    {
        const QRectF fr = d.rt(foeX + i * (bw + bg), 20, bw, bh);
        const QRectF orr = d.lb(20 + i * (bw + bg), ourY, bw, bh);
        const int f = foeOrder[i], o = ourOrder[i];
        auto boxMode = [&](int t) {
            if (!boxTargets) return (mode == Actions || mode == Moves) && t == chooserSlot ? 3 : 0;
            return state.allowed[t] && state.targets[t].valid ? 1 : t == chooserSlot ? 4 : 2;
        };
        paintWideBox(p, dh, fr, f, false, boxMode(f));
        paintWideBox(p, dh, orr, o, true, boxMode(o));
        if (boxTargets)
        {
            for (int t : {f, o})
                if (state.allowed[t] && state.targets[t].valid)
                {
                    const QRectF r = t == f ? fr : orr;
                    buttonRects[t] = r.toRect();
                    buttonShapes[t] = RoundBox(r, 12 * dh.k);
                }
        }
    }
    if (!boxTargets)
    {
        paintBalls(p, dh, d.rt(1004 - 126 * hs, 20 + (HpBoxTall + 8) * hs, 6 * 22 * hs, 16 * hs), 1);
        paintBalls(p, dh, d.lb(20, 552 - 16 * hs, 6 * 22 * hs, 16 * hs), 0);
    }
    if (sidePanel || driveHidden)   // the Bag / Pokemon panel: the battle dims, our HP boxes stay on top
    {
        // (the whole window, a phone's cutout band and rounded corners included: the battle screen
        // is laid out in the window less those (battleOff), the dim isn't; 2026-12-03, the lead's
        // phone showed a bright strip left, top and bottom)
        p.fillRect(paintNow.isEmpty() ? QRectF(0, 0, d.W, d.H) : QRectF(-QPointF(battleOff), QSizeF(paintNow)), QColor(10, 12, 18, 115));
        for (int i = 0; i < n; i++) paintWideBox(p, dh, d.lb(20 + i * (bw + bg), ourY, bw, bh), ourOrder[i], true, 0);
        paintBalls(p, dh, d.lb(20, 552 - 16 * hs, 6 * 22 * hs, 16 * hs), 0);
        paintSidePanel(p, d);
        p.restore();
        return;
    }
    if (state.engine)   // Engine 7: weather, Trick Room, each side's effects: under the foes' balls
    {
        const QString all = QString::fromUtf8(state.fieldAll), ours = QString::fromUtf8(state.fieldOurs), theirs = QString::fromUtf8(state.fieldTheirs);
        qreal x = d.rt(1004, 0, 0, 0).x();
        const qreal y = d.rt(0, 20 + (boxTargets ? 84 : HpBoxTall + 34) * hs, 0, 0).y(), h = 22 * k;
        for (const auto& [t, col] : {std::pair<QString, QColor>{theirs, Duo::Pink}, {all, Duo::Text}, {ours, Duo::Green}})
        {
            if (t.isEmpty()) continue;
            const qreal w = std::min(WTextWidth(p, t, 13 * k) + 16 * k, 260 * k);
            const QRectF r(x - w, y, w, h);
            QColor f = Duo::Panel;
            f.setAlpha(225);
            WShape(p, Pill(r), f, col, 1.5 * k, 0);
            WText(p, r.adjusted(8 * k, 0, -8 * k, 0), Qt::AlignCenter, t, 13 * k, Duo::Text);
            drawnPart("field", r);
            x = r.left() - 6 * k;
        }
    }

    // --- the buttons
    const QPointF bigC = d.rb(922, 470, 0, 0).topLeft(), smallC = d.rb(976, 344, 0, 0).topLeft();
    const qreal bigR = 82 * k, smallR = 28 * k;
    // (q: the painter it draws with: the window's, or the dimmed buttons' layer below)
    auto smallDisc = [&](QPainter& q, QPointF c, const QString& label, const QColor& hi, const QColor& lo, const QColor& border, QPainterPath& shape, QRect& rect) {
        QPainterPath dp = Disc(c, smallR);
        WShape(q, dp, DiscFill(c, smallR, hi, lo), border, 3 * k, 3 * k);
        WText(q, QRectF(c.x() - smallR, c.y() - smallR, 2 * smallR, 2 * smallR), Qt::AlignCenter, label, 14 * k, Qt::white);
        drawnPart(label == "Shift" ? "shift" : "run_back", dp.boundingRect());
        shape = dp;
        rect = dp.boundingRect().toRect();
    };
    auto typeBadge = [&](QPointF c, qreal r, int type) {
        if (TypeSymbols())   // our own type symbol (PanelStyle::TypeBadge: a white symbol in a circle of the type's colour)
        {
            TypeBadge(p, c, r, type);
            return;
        }
        // the game's type icon (32 x 16) in a round badge of its own colours, at whole device pixels
        const QImage& ic = typeIcon("type_" + std::to_string(type));
        const QColor col = ic.isNull() ? TypeColors[type % TypeCount] : QColor::fromRgba(ic.pixel(3, 8));
        p.save();
        p.setPen(QPen(QColor(255, 255, 255, 180), 2 * k));
        p.setBrush(col);
        p.drawEllipse(c, r, r);
        if (!ic.isNull())
        {
            const qreal dv = DeviceScale(p);
            const int sc = std::max(1, int(2 * r * dv * 0.92 / 32));
            const QRectF dst(std::round(c.x() * dv - 16 * sc) / dv, std::round(c.y() * dv - 8 * sc) / dv, 32.0 * sc / dv, 16.0 * sc / dv);
            p.setClipPath(Disc(c, r - 1.5 * k));
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.drawImage(dst, ic);
        }
        p.restore();
    };
    // the move details / a hint in the text box's place
    auto textBox = [&](const QRectF& r, const QColor& border) {
        if (!paintingAs && !paintingShot) wideTextRect = r;
        QPainterPath tb = RoundBox(r, 16 * k);
        p.fillPath(tb.translated(0, 6 * k), QColor(0, 0, 0, 70));
        WShape(p, tb, QColor(18, 20, 28, 242), border, 2 * k, 0);
    };

    if (mode == Actions || mode == Hidden)
    {
        // The buttons overlap (the bars tuck under Fight, Run sits by it). Dimmed (a message is up),
        // each drawn at its own opacity would show through the others (the Pokemon bar's outline
        // through Fight, Bag inside it): so they're drawn at full strength into one layer of their
        // own (device pixels, only the buttons' corner of the window) and that layer is put on
        // at the dim opacity, with the message box's shape cut out (no buttons seen through it).
        const qreal e0 = ease(msgAlpha);
        const bool boxUp = e0 > 0.001 && !msgText.trimmed().isEmpty();
        const QRectF msgRect = msgBoxRect(msgText);
        auto paintButtons = [&](QPainter& q) {
            // Pokemon and Bag: rounded bars tucked under Fight; Run above it on the same right edge
            static const char* labels[4] = {"Fight", "Bag", "Pokémon", "Run"};
            const QRectF bars[2] = {d.rb(600, 484, 300, 54), d.rb(600, 418, 300, 54)};   // Bag, Pokemon
            const QColor barHi[2] = {QColor(74, 58, 24), QColor(38, 64, 47)}, barLo[2] = {QColor(110, 86, 38), QColor(53, 107, 70)};
            const QColor barLine[2] = {Duo::Amber, Duo::Green};
            for (int b = 0; b < 2; b++)
            {
                const int i = b == 0 ? 1 : 2;
                const bool off = actionOff(i);   // a VS battle: no Bag; direct controls: the game's verdict
                QLinearGradient g(bars[b].topLeft(), bars[b].topRight());
                g.setColorAt(0, off ? Duo::Card : barHi[b]);
                g.setColorAt(1, off ? Duo::Card2 : barLo[b]);
                QPainterPath bp = Pill(bars[b]);
                WShape(q, bp, g, off ? Duo::Line : barLine[b], 3 * k, 3 * k);
                drawnPart(b == 0 ? "bar_bag" : "bar_pokemon", bars[b]);
                WText(q, bars[b].adjusted(30 * k, 0, -bigR, 0), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(labels[i]), 21 * k, off ? Duo::Dim : Duo::Text);
                if (!off && mode == Actions)
                {
                    // (the part under Fight's circle is Fight's)
                    QPainterPath hit = bp.subtracted(Disc(bigC, bigR + 4 * k));
                    buttonShapes[i] = hit;
                    buttonRects[i] = hit.boundingRect().toRect();
                }
            }
            QPainterPath fight = Disc(bigC, bigR);
            drawnPart("circle", fight.boundingRect());
            WGlow(q, fight, QColor(255, 107, 107, 110), 14 * k);
            WShape(q, fight, DiscFill(bigC, bigR, QColor(255, 138, 154), QColor(224, 69, 92)), QColor(255, 179, 200), 4 * k, 4 * k);
            WText(q, QRectF(bigC.x() - bigR, bigC.y() - bigR, 2 * bigR, 2 * bigR), Qt::AlignCenter, "Fight", 30 * k, Qt::white);
            QPainterPath runShape;
            QRect runRect;
            if (state.canBack)   // a later Pokemon: Back in Run's place (as the game's own menu), like the move list's Back
            {
                QPainterPath bs;
                QRect br;
                smallDisc(q, smallC, "Back", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), bs, br);
                if (mode == Actions)
                {
                    backShape = bs; backRect = br;
                    if (state.cursor == CursorBack) WSelected(q, bs, k);
                }
            }
            else if (actionOff(3))   // (direct controls: no running here: greyed, not a button)
                smallDisc(q, smallC, "Run", QColor(96, 102, 118), QColor(60, 64, 76), QColor(110, 116, 130), runShape, runRect);
            else smallDisc(q, smallC, "Run", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), runShape, runRect);
            if (mode == Actions)
            {
                buttonShapes[0] = fight;
                buttonRects[0] = fight.boundingRect().toRect();
                if (!actionOff(3)) { buttonShapes[3] = runShape; buttonRects[3] = runRect; }
                const QPainterPath* sel = state.cursor >= 0 && state.cursor < 4 && !buttonShapes[state.cursor].isEmpty()
                                          ? (state.cursor == 1 || state.cursor == 2 ? nullptr : &buttonShapes[state.cursor]) : nullptr;
                if (state.cursor == 1 || state.cursor == 2) { QPainterPath bp = Pill(bars[state.cursor == 1 ? 0 : 1]); WSelected(q, bp, k); }
                else if (sel) WSelected(q, *sel, k);
            }
        };
        if (btnAlpha >= 0.999) paintButtons(p);
        else
        {
            // the buttons' corner (bars, Fight, Run) with room for glows and shadows
            const QRectF area = d.rb(560, 300, 464, 276).adjusted(-24 * k, -24 * k, 24 * k, 24 * k);
            const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
            const QRect dev = p.worldTransform().mapRect(area).toAlignedRect();   // (in the device's logical pixels)
            const QSize px(std::max(1, int(std::ceil(dev.width() * dpr))), std::max(1, int(std::ceil(dev.height() * dpr))));
            QImage layer(px, QImage::Format_ARGB32_Premultiplied);
            layer.setDevicePixelRatio(dpr);
            layer.fill(Qt::transparent);
            {
                QPainter q(&layer);
                q.setRenderHints(p.renderHints());
                q.setFont(p.font());
                q.setWorldTransform(p.worldTransform() * QTransform::fromTranslate(-dev.x(), -dev.y()));
                paintButtons(q);
                if (boxUp)   // the message box's place: nothing of the buttons under it
                {
                    q.setCompositionMode(QPainter::CompositionMode_Clear);
                    q.fillPath(RoundBox(msgRect, 16 * k), Qt::transparent);
                }
            }
            p.save();
            p.setWorldTransform(QTransform::fromTranslate(dev.x(), dev.y()));
            p.setOpacity(p.opacity() * btnAlpha);
            p.drawImage(QPointF(0, 0), layer);
            p.restore();
        }
        // the message box (V3Message), faded in and out
        const qreal e = ease(msgAlpha);
        if (e > 0.001 && !msgText.trimmed().isEmpty())
        {
            p.save();
            p.setOpacity(p.opacity() * e);
            const QRectF r = msgRect;
            textBox(r, Duo::Line);
            drawnPart("text_box", r);
            WText(p, r.adjusted(28 * k, 10 * k, -40 * k, -10 * k), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, msgText, 23 * k, Duo::Text);
            if (coopWaiting.isEmpty())
                WText(p, QRectF(r.right() - 34 * k, r.bottom() - 28 * k, 20 * k, 20 * k), Qt::AlignCenter, QString::fromUtf8("▼"), 16 * k, theme().you, false);
            p.restore();
        }
    }
    else if (mode == Moves)
    {
        // which move is described: held (touch), else the controller's once the D-pad moved it
        const int held = movePress >= 0 && movePress < 4 && moveInfoShown && state.moves[movePress].id ? movePress
                       : padUsed && state.cursor >= 0 && state.cursor < 4 && state.moves[state.cursor].id ? state.cursor : -1;
        for (int i = 0; i < 4; i++)
        {
            const QRectF r = pillRow(i);
            const Move& m = state.moves[i];
            QPainterPath pp = Pill(r);
            drawnPart("move", r);
            p.save();
            if (held >= 0 && held != i) p.setOpacity(p.opacity() * 0.45);
            if (!m.id)
            {
                QColor f = Duo::Panel;
                f.setAlpha(130);
                p.fillPath(pp, f);
                p.setPen(QPen(Duo::Line, 2 * k, Qt::DashLine));
                p.drawPath(pp);
                WText(p, r, Qt::AlignCenter, QString::fromUtf8("—"), 18 * k, Duo::Dim);
                p.restore();
                continue;
            }
            auto info = moveInfo.find(m.id);
            const int type = info != moveInfo.end() ? info->second.type : 0;
            const bool usable = m.pp > 0 && !m.locked;
            const QColor tc = usable ? TypeColors[type % TypeCount] : QColor(90, 90, 98);
            QLinearGradient g(r.topLeft(), r.topRight());
            g.setColorAt(0, Mix(Duo::Edge, tc, held == i ? 0.45 : 0.28));
            g.setColorAt(1, Mix(Duo::Edge, tc, held == i ? 0.85 : 0.6));
            if (held == i) WGlow(p, pp, QColor(tc.red(), tc.green(), tc.blue(), 180), 12 * k);
            WShape(p, pp, g, tc.lighter(140), 3 * k, 3 * k);
            typeBadge(QPointF(r.x() + 27 * k, r.center().y()), 14 * k, type);
            const QString pp2 = QString("%1/%2").arg(m.pp).arg(m.maxPP);
            const qreal ppW = WTextWidth(p, pp2, 14 * k);
            const QColor ppCol = m.pp == 0 ? QColor(255, 120, 100) : (m.maxPP && m.pp * 4 <= m.maxPP ? Duo::Amber : QColor(233, 236, 243, 205));
            WText(p, QRectF(r.right() - 14 * k - ppW, r.y(), ppW + 1, r.height()), Qt::AlignRight | Qt::AlignVCenter, pp2, 14 * k, ppCol);
            const QString name = info != moveInfo.end() ? QString::fromStdString(info->second.name) : QString("Move %1").arg(m.id);
            WText(p, QRectF(r.x() + 51 * k, r.y(), r.width() - 51 * k - 24 * k - ppW, r.height()), Qt::AlignLeft | Qt::AlignVCenter, name, 18 * k,
                  usable ? Duo::Text : Duo::Dim);
            buttonShapes[i] = pp;
            buttonRects[i] = r.toRect();
            if (state.cursor == i) WSelected(p, pp, k);
            p.restore();
        }
        // the big circle: Mega (a toggle) when this Pokemon can; else who is choosing
        p.save();
        if (held >= 0) p.setOpacity(p.opacity() * 0.45);
        QPainterPath big = Disc(bigC, bigR);
        drawnPart("circle", big.boundingRect());
        if (state.canMega)
        {
            if (state.megaOn) WGlow(p, big, QColor(255, 122, 220, 200), 16 * k);
            WShape(p, big, DiscFill(bigC, bigR, QColor(224, 112, 216), QColor(154, 58, 154)), QColor(255, 179, 230), 4 * k, 4 * k);
            WText(p, QRectF(bigC.x() - bigR, bigC.y() - bigR, 2 * bigR, state.megaOn ? 1.6 * bigR : 2 * bigR), Qt::AlignCenter, "Mega", 26 * k, Qt::white);
            if (state.megaOn) WText(p, QRectF(bigC.x() - bigR, bigC.y() + 0.15 * bigR, 2 * bigR, 0.6 * bigR), Qt::AlignCenter, QString::fromUtf8("ON ✓"), 14 * k, QColor(255, 214, 245));
            megaShape = big;
            megaRect = big.boundingRect().toRect();
            if (state.cursor == CursorMega) WSelected(p, big, k);
        }
        else
        {
            WShape(p, big, DiscFill(bigC, bigR, Duo::Card2, Duo::Panel), Duo::Line, 4 * k, 4 * k);
            const QString who = state.species ? displayName(state.species, state.nick) : QString();
            WText(p, QRectF(bigC.x() - bigR + 10 * k, bigC.y() - bigR, 2 * bigR - 20 * k, 2 * bigR), Qt::AlignCenter, who, 16 * k, Duo::Dim);
        }
        smallDisc(p, smallC, "Back", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), backShape, backRect);
        if (state.cursor == CursorBack) WSelected(p, backShape, k);
        if (state.canShift)   // a triple's side Pokemon: Shift (to the centre) beside Back
        {
            smallDisc(p, smallC - QPointF(66 * k, 0), "Shift", QColor(255, 214, 120), QColor(200, 140, 40), QColor(255, 226, 170), shiftShape, shiftRect);
            if (state.cursor == CursorShift) WSelected(p, shiftShape, k);
        }
        p.restore();
        // the held move's details (V3Held): in the text box's place
        if (held >= 0)
        {
            const Move& m = state.moves[held];
            auto info = moveInfo.find(m.id);
            const MoveInfo* mi = info != moveInfo.end() ? &info->second : nullptr;
            const int type = mi ? mi->type : 0;
            const QColor tc = TypeColors[type % TypeCount];
            const QRectF r = d.lb(20, 330, 556, 126);
            textBox(r, tc.lighter(140));
            drawnPart("held_box", r);
            const QRectF in = r.adjusted(20 * k, 12 * k, -20 * k, -10 * k);
            typeBadge(QPointF(in.x() + 14 * k, in.y() + 14 * k), 14 * k, type);
            const QString name = mi ? QString::fromStdString(mi->name) : QString();
            const qreal nameW = WTextWidth(p, name, 21 * k);
            WText(p, QRectF(in.x() + 38 * k, in.y(), nameW + 2, 28 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 21 * k, Duo::Text);
            qreal x = in.x() + 38 * k + nameW + 10 * k;
            const QImage& cat = typeIcon("category_" + (mi ? mi->category : std::string("status")));
            if (!cat.isNull())   // the game's category icon (32 x 16), whole device pixels
            {
                const qreal dv = DeviceScale(p);
                const int sc = std::max(1, int(16 * k * dv / 16));
                const QRectF dst(std::round(x * dv) / dv, std::round((in.y() + 14 * k) * dv - 8 * sc) / dv, 32.0 * sc / dv, 16.0 * sc / dv);
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform, false);
                p.drawImage(dst, cat);
                p.restore();
                x = dst.right() + 8 * k;
            }
            QStringList bits;
            if (mi && mi->power > 1) bits << QString("Pow %1").arg(mi->power);
            if (mi) bits << (mi->accuracy > 100 || mi->accuracy == 0 ? QString::fromUtf8("Acc —") : QString("Acc %1").arg(mi->accuracy));
            bits << QString("PP %1/%2").arg(m.pp).arg(m.maxPP ? m.maxPP : mi ? mi->pp : 0);
            if (mi && mi->priority) bits << QString("Priority %1%2").arg(mi->priority > 0 ? "+" : "").arg(mi->priority);
            WText(p, QRectF(x, in.y(), in.right() - x, 28 * k), Qt::AlignRight | Qt::AlignVCenter, bits.join(QString::fromUtf8(" · ")), 14 * k, Duo::Dim);
            // what it does to each Pokemon it reaches (the engine's numbers, else the type guess)
            State t = state;
            const u16 keep = chosenMove;
            chosenMove = m.id;
            allowTargets(t);
            chosenMove = keep;
            qreal lx = in.x();
            const qreal ly = in.y() + 34 * k, lh = 20 * k;
            bool first = true;
            for (int i : {0, FoeCentre, 1, 2, AllyCentre, 3})
            {
                if (!state.targets[i].valid || !t.allowed[i]) continue;
                const HitInfo h = hitInfo(held, i);
                if (!h.shown) continue;
                QString who = displayName(state.targets[i].species, state.targets[i].nick);
                auto piece = [&](const QString& s, const QColor& c) {
                    const qreal w = WTextWidth(p, s, 15 * k);
                    if (lx + w > in.right()) return false;
                    WText(p, QRectF(lx, ly, w + 1, lh), Qt::AlignLeft | Qt::AlignVCenter, s, 15 * k, c);
                    lx += w;
                    return true;
                };
                if (!first && !piece(QString::fromUtf8(" · "), Duo::Dim)) break;
                first = false;
                if (!piece(who + " ", Duo::Text)) break;
                if (!h.eff.isEmpty() && !piece(h.eff + (h.pct.isEmpty() ? "" : " "), h.effCol)) break;
                if (!h.pct.isEmpty() && !piece(h.pct, Duo::Text)) break;
            }
            const QString desc = mi ? QString::fromStdString(mi->desc) : QString();
            WText(p, QRectF(in.x(), ly + lh + 4 * k, in.width(), in.bottom() - ly - lh - 4 * k), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, desc, 14 * k, Duo::Dim);
        }
    }
    else   // Targets
    {
        auto info = moveInfo.find(chosenMove);
        const int type = info != moveInfo.end() ? info->second.type : 0;
        const QColor tc = TypeColors[type % TypeCount];
        const QString mname = info != moveInfo.end() ? QString::fromStdString(info->second.name) : QString();
        // the big circle shows the chosen move
        QPainterPath big = Disc(bigC, bigR);
        drawnPart("circle", big.boundingRect());
        WShape(p, big, DiscFill(bigC, bigR, tc, tc.darker(190)), tc.lighter(140), 4 * k, 4 * k);
        typeBadge(QPointF(bigC.x(), bigC.y() - 22 * k), 16 * k, type);
        WText(p, QRectF(bigC.x() - bigR + 8 * k, bigC.y() + 2 * k, 2 * bigR - 16 * k, 24 * k), Qt::AlignCenter, mname, 18 * k, Qt::white);
        if (arcTargets)
            WText(p, QRectF(bigC.x() - bigR, bigC.y() + 26 * k, 2 * bigR, 18 * k), Qt::AlignCenter, "choose a target", 12 * k, QColor(200, 192, 240));
        smallDisc(p, smallC, "Back", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), backShape, backRect);
        if (state.cursor == CursorBack) WSelected(p, backShape, k);
        if (boxTargets)
        {
            const QRectF r = d.lb(20, 386, 556, 60);
            textBox(r, Duo::Line);
            drawnPart("hint_box", r);
            WText(p, r.adjusted(22 * k, 0, -22 * k, 0), Qt::AlignLeft | Qt::AlignVCenter,
                  mname.isEmpty() ? QString("Tap a glowing Pokémon") : mname + QString(": tap a glowing Pokémon"), 20 * k, Duo::Text);
            const int c = state.cursor;
            if (c >= 0 && c < Targets6 && !buttonShapes[c].isEmpty()) WSelected(p, buttonShapes[c], k);
        }
        else
        {
            // the targets as pills in the moves' rows: the foes, the ally, then the user (not pickable)
            std::vector<int> rows;
            for (int i : {0, 1, 2, 3}) if (state.targets[i].valid && i != chooserSlot) rows.push_back(i);
            if (state.targets[chooserSlot].valid) rows.push_back(chooserSlot);
            static const char* where[4] = {"foe left", "foe right", "ally", "ally"};
            for (size_t row = 0; row < rows.size() && row < 4; row++)
            {
                const int t = rows[row];
                const Mon& m = state.targets[t];
                const QRectF r = pillRow(int(row));
                QPainterPath pp = Pill(r);
                drawnPart("target_pill", r);
                const QString name = displayName(m.species, m.nick);
                if (t == chooserSlot || !state.allowed[t])
                {
                    QColor f = Duo::Panel;
                    f.setAlpha(128);
                    p.fillPath(pp, f);
                    p.setPen(QPen(QColor(74, 82, 104), 2 * k, Qt::DashLine));
                    p.drawPath(pp);
                    WText(p, r.adjusted(18 * k, 0, -14 * k, 0), Qt::AlignLeft | Qt::AlignVCenter,
                          t == chooserSlot ? name + " (the user)" : name, 15 * k, Duo::Dim);
                    continue;
                }
                const bool foe = t < 2;
                QColor f = Duo::Panel;
                f.setAlpha(245);
                WShape(p, pp, f, foe ? Duo::Pink : Duo::Green, 3 * k, 3 * k);
                const QRectF in = r.adjusted(18 * k, 6 * k, -18 * k, -6 * k);
                const HitInfo h = hitInfo(chosenSlot, t);
                const QString pct = (h.eff.isEmpty() ? QString() : h.eff + " ") + h.pct;
                const qreal pw = WTextWidth(p, pct, 13 * k);
                const qreal nameW = std::min(WTextWidth(p, name, 15 * k), in.width() - pw - 8 * k);
                WText(p, QRectF(in.x(), in.y(), nameW + 1, 20 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 15 * k, Duo::Text);
                WText(p, QRectF(in.x() + nameW + 5 * k, in.y(), std::max<qreal>(0, in.width() - nameW - pw - 10 * k), 20 * k),
                      Qt::AlignLeft | Qt::AlignVCenter, where[t], 11 * k, Duo::Dim);
                if (!h.eff.isEmpty())
                {
                    const qreal ew = WTextWidth(p, h.eff, 13 * k);
                    WText(p, QRectF(in.right() - pw, in.y(), ew + 1, 20 * k), Qt::AlignLeft | Qt::AlignVCenter, h.eff, 13 * k, h.effCol);
                }
                WText(p, QRectF(in.right() - pw, in.y(), pw + 1, 20 * k), Qt::AlignRight | Qt::AlignVCenter, h.pct, 13 * k, Duo::Text);
                const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 0.f;
                const QRectF bar(in.x(), in.y() + 24 * k, in.width(), 7 * k);
                p.fillPath(RoundBox(bar, 3.5 * k), QColor(39, 45, 59));
                if (frac > 0) p.fillPath(RoundBox(QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 3.5 * k), HpColour(frac));
                if (h.range && frac > 0)
                {
                    const qreal a = 0.575 + 0.425 * std::cos(std::fmod(QDateTime::currentMSecsSinceEpoch() / 900.0, 1.0) * 2 * Pi);
                    const qreal lo = std::max<qreal>(0, frac - h.hi);
                    p.save();
                    p.setClipPath(RoundBox(bar, 3.5 * k));
                    p.setOpacity(p.opacity() * a);
                    p.fillRect(QRectF(bar.x() + bar.width() * lo, bar.y(), bar.width() * (frac - lo), bar.height()), QColor(255, 79, 106));
                    p.restore();
                    flashOn = true;
                }
                buttonShapes[t] = pp;
                buttonRects[t] = r.toRect();
                if (state.cursor == t) WSelected(p, pp, k);
            }
        }
    }
    // the level-up card: on the text box's top edge (left), out of the way of everything else
    {
        const QRectF tb = msgBoxRect(msgText);
        paintLevelUp(p, QRectF(tb.left(), 0, tb.width(), tb.top() - 10 * k), k, false);
    }
    // >> : above Run / Back on the right edge, clear of the foes' row (top) and Run (316); dimmed
    // with the buttons while a message is up, still tappable. Not on the battle's opening (no
    // buttons yet) or a test's picture of another window.
    if (state.inBattle)
    {
        const QPointF c = d.rb(976, 262, 0, 0).topLeft();
        const qreal r = 22 * k;
        paintFF(p, c, r, k, mode == Hidden ? std::max<qreal>(btnAlpha, 0.45) : 1.0);
        const QRectF fr(c.x() - r, c.y() - r, 2 * r, 2 * r);
        if (!paintingAs && !paintingShot) ffRect = fr;
        drawnPart("ff", fr);
    }
    // the ability pop-ups (over the buttons, under the affix pop-up): ours above the text box (as
    // it is now, else its two-line place)
    // (a Poke Ball's box at the top left doesn't count: its place at the bottom does)
    paintAbilityTabs(p, d, hs, d.lb(0, 454, 0, 0).y() - msgBoxRect(msgAlpha > 0 ? msgText : QString()).height());
    p.restore();
    WTheme = nullptr;
    // the affix pop-up last (over the boxes and the text box)
    paintAffixPopup(p, d);
}

// --- the Bag and Pokemon panels (the user's BagCats / BagItems / PartyPanel / PartyPicked) ------
//
// On the wide battle screen Bag and Pokemon open a dark panel that slides in from the right (220
// ms) over the battle; the battle dims behind it, our HP boxes stay on top. The player's colour
// (Nate Duo Blue, Rosa Duo Pink: the save's player block +0x21) is the outline, the title, the top
// line, the picked tile / item / Pokemon and the main button. The panels read our party (the game's
// party order) and the battle's bag (BtlSetup +0x78, on the engine) and then DRIVE THE GAME'S OWN
// SCREENS underneath with taps, never shown (`drive`, docs/BATTLE_ENGINE.md "Bag and Pokemon
// panels"): Bag -> the pocket, the page (6 items a page, the bag's order), the item, USE (110, 172),
// a party plate for an item that goes on a Pokemon; Pokemon -> the plate, SHIFT (128, 100). So the
// game's rules stay (an item it refuses, a Pokemon that can't come in) and the engine gets the
// choice the usual way. Summary and the PP items (Ether, Max Ether, Leppa Berry: a move to pick)
// hand over to the game's own screen (the window shows the touch screen, as before).
//
// Battle bag screen (found 2026-12-01 in a test window): pockets HP/PP (63, 41), Poke Balls
// (190, 41), Status (63, 112), Battle Items (190, 112); a pocket lists the bag's items with that
// pocket bit in the bag's order, 6 a page at (65 | 190, 35 | 85 | 135), next page (60, 172).
// Party screen: plates (66 + 126 (k % 2), 26 + 48 (k / 2)) in party order; a plate's detail page:
// SHIFT (128, 100), SUMMARY (51, 172), CHECK MOVES (154, 172).

namespace
{
const int SideBagPocket[4][2] = {{190, 41}, {63, 41}, {63, 112}, {190, 112}};   // Poke Balls, HP / PP, Status, Battle Items
const char* const SideCatNames[4] = {"Poké Balls", "HP / PP", "Status", "Battle Items"};
const int SideCatIcon[4] = {4, 17, 27, 57};   // Poke Ball, Potion, Full Heal, X Attack (their real icons)
const int SideBagCell[6][2] = {{65, 35}, {190, 35}, {65, 85}, {190, 85}, {65, 135}, {190, 135}};
// what the panels' taps do (sideHits ids)
enum { SideCat = 100, SideItem = 200, SideUse = 300, SideClose = 301, SidePrev = 302, SideNext = 303,
       SideMon = 400, SideSwitch = 500, SideSummary = 501, SideBack = 502, SideOutside = 900 };
bool PpItem(int item) { return item == 38 || item == 39 || item == 154; }   // Ether, Max Ether, Leppa Berry: a move to pick
}

const QImage& BattlePanel::itemIcon(int id)
{
    auto it = itemIconCache.find(id);
    if (it == itemIconCache.end())
        it = itemIconCache.emplace(id, QImage(QString::fromStdString(dataDir + "/item_icons/" + std::to_string(id) + ".png"))).first;
    return it->second;
}

const QImage& BattlePanel::monIcon(int species)
{
    auto it = monIconCache.find(species);
    if (it == monIconCache.end())
        it = monIconCache.emplace(species, QImage(QString::fromStdString(dataDir + "/icons/" + std::to_string(species) + ".png"))).first;
    return it->second;
}

void BattlePanel::sideOpen(int which)
{
    sidePanel = which;
    sideCat = -1;
    sidePage = 0;
    sideItem = -1;
    sideMon = -1;
    sideUseItem = 0;
    sideCursor = 0;
    sidePadUsed = lastInputPad;   // (opened with the controller: its highlight shows at once; a tap: not until a press)
    sideOpenMs = QDateTime::currentMSecsSinceEpoch();
    sideSliding = true;
    stateVersion++;
}

// A tap (or A on the controller's highlight) on a panel's part.
void BattlePanel::sideAction(int id)
{
    const int game = sidePanel;
    auto openGame = [&](int action) {   // the game's own Bag (1) / party screen (2), hidden
        queueWait(HandlerMain, SubMainReady);
        queueTap(TapAction[action]);
        drive.clear();
        drive.push_back({2, 0, 0, 240});
        driveHidden = true;
    };
    auto tap = [&](int x, int y, int after) { drive.push_back({0, x, y, after}); };
    if (state.direct && directSide(id)) { stateVersion++; return; }   // direct battle controls: the game's own setters
    if (id == SideOutside || id == SideClose) { sidePanel = 0; sideUseItem = 0; stateVersion++; return; }
    if (game == 1 && sideCat < 0 && id >= SideCat && id < SideCat + 4) { sideCat = id - SideCat; sidePage = 0; sideItem = -1; sideCursor = 0; }
    else if (game == 1 && (id == SidePrev || id == SideNext))
    {
        const int pages = std::max(1, (state.bagCount[std::max(0, sideCat)] + 11) / 12);
        const int dir = id == SideNext ? 1 : -1;
        if (sidePage + dir >= 0 && sidePage + dir < pages) sidePage += dir;   // a page of this category, then the next category
        else { sideCat = (sideCat + dir + 4) % 4; sidePage = dir > 0 ? 0 : std::max(0, (state.bagCount[sideCat] + 11) / 12 - 1); }
        sideItem = -1;
    }
    else if (game == 1 && id == SideBack) { sideCat = -1; sideItem = -1; sideCursor = 0; }
    else if (game == 1 && id >= SideItem && id < SideItem + 60) sideItem = id - SideItem;
    else if (game == 1 && id == SideUse && sideCat >= 0 && sideItem >= 0 && sideItem < state.bagCount[sideCat])
    {
        const int item = state.bag[sideCat][sideItem].item;
        const bool onMon = sideCat == 1 || sideCat == 2;   // HP / PP and Status items go on a Pokemon
        if (onMon && !sideUseItem) { sideUseItem = item; sidePanel = 2; sideMon = -1; sideCursor = 0; stateVersion++; return; }
        openGame(1);
        tap(SideBagPocket[sideCat][0], SideBagPocket[sideCat][1], 70);
        for (int pg = 0; pg < sideItem / 6; pg++) tap(60, 172, 40);
        tap(SideBagCell[sideItem % 6][0], SideBagCell[sideItem % 6][1], 70);
        tap(110, 172, 60);   // USE
        drive.push_back({4});
        sidePanel = 0;
    }
    else if (game == 2 && id >= SideMon && id < SideMon + 6)
    {
        const int k = id - SideMon;
        if (sideUseItem)   // an item from the Bag panel: on this Pokemon
        {
            const int item = sideUseItem;
            int cat = -1, idx = -1;
            for (int c = 1; c <= 2 && idx < 0; c++)
                for (int i = 0; i < state.bagCount[c]; i++) if (state.bag[c][i].item == item) { cat = c; idx = i; break; }
            if (idx < 0) { sidePanel = 0; sideUseItem = 0; stateVersion++; return; }
            openGame(1);
            tap(SideBagPocket[cat][0], SideBagPocket[cat][1], 70);
            for (int pg = 0; pg < idx / 6; pg++) tap(60, 172, 40);
            tap(SideBagCell[idx % 6][0], SideBagCell[idx % 6][1], 70);
            tap(110, 172, 100);   // USE: the game's party screen asks which Pokemon
            tap(66 + 126 * (k % 2), 26 + 48 * (k / 2), 60);
            drive.push_back({PpItem(item) ? 3 : 4});   // (an Ether: the game's move list, on the touch screen)
            sidePanel = 0;
            sideUseItem = 0;
        }
        else sideMon = sideMon == k ? -1 : k;
    }
    else if (game == 2 && id == SideBack)
    {
        if (sideUseItem) { sideUseItem = 0; sidePanel = 1; sideCursor = 0; }   // back to the Bag
        else if (sideMon >= 0) sideMon = -1;
        else sidePanel = 0;
    }
    else if (game == 2 && (id == SideSwitch || id == SideSummary) && sideMon >= 0)
    {
        const int k = sideMon;
        openGame(2);
        tap(66 + 126 * (k % 2), 26 + 48 * (k / 2), 70);
        if (id == SideSwitch) { tap(128, 100, 60); drive.push_back({4}); }
        else { tap(51, 172, 30); drive.push_back({3}); }   // Summary: the game's own screen
        sidePanel = 0;
    }
    stateVersion++;
}

// The drive (emulator thread): the taps on the game's hidden Bag / party screen, one at a time.
void BattlePanel::runDrive(EmuInstance* inst, NDS* nds, const State& s)
{
    if (drive.empty()) return;
    Drive& d = drive.front();
    switch (d.kind)
    {
    case 0:   // a tap: 6 frames down, 6 up; done once the touch screen has turned to another page
              // (>= 25 % of its pixels differ from before the tap: a pressed button's flash alone is
              // ~15 %) and then settled for 16 frames (< 8 % a frame: its page has come in; the
              // party screen's icons never stop moving; a tap while the game is still sliding a page
              // in is missed, 2026-12-01: the item right after the pocket)
              // and `n` frames passed; unchanged after 120 frames it's made again (3 tries).
              // Counted in pixels, not a hash: the bag's cursor frame pulses.
    {
        if (d.timer == 0) driveWatch.reset();
        driveWatch.sample(nds);
        if (d.timer == 0 && getenv("IRON_DRIVE_LOG")) fprintf(stderr, "drive tap %d,%d try %d\n", d.x, d.y, d.tries);
        if (d.timer < 6) inst->touchScreen(d.x, d.y);
        else inst->releaseScreen();
        ++d.timer;
        const bool changed = driveWatch.ok && driveWatch.changed >= 25;
        if (d.timer > 12 && changed && driveWatch.quietFrames >= 16 && d.timer >= 12 + d.n) { drive.pop_front(); return; }
        if (d.timer >= 132 && !changed) { if (++d.tries >= 3) drive.pop_front(); else d.timer = 0; }
        else if (d.timer >= 400) drive.pop_front();   // (a screen that never stands still)
        return;
    }
    case 1:
        if (++d.timer >= d.n) drive.pop_front();
        return;
    case 2:   // the game's Bag / party screen is up, and has come in: it takes no touch for a while
              // after its handler appears (a tap 40 frames on was lost, 2026-12-01), so 70 frames
              // and its picture settled for 20 (quietFrames: the party screen's icons keep moving)
        if (SubMenuHandler(s.screen))
        {
            if (d.timer == 0) driveWatch.reset();
            driveWatch.sample(nds);
            if (++d.timer >= 70 && driveWatch.quietFrames >= 20) drive.pop_front();
        }
        else if (--d.n <= 0) { drive.clear(); driveHidden = false; stateVersion++; }   // never came: give up
        return;
    case 3:   // hand over to the game's own screen (the window shows the touch screen)
        drive.pop_front();
        driveHidden = false;
        overlayShownByPanel = true;
        overlayVisible = false;
        overlayScreen = 0;
        overlayWait = 0;
        pressWatch.reset();
        stateVersion++;
        return;
    case 4:   // done: the game runs the turn; still on its Bag / party screen after 1.5 s (it
              // refused: "can't be used", a Pokemon that can't come in) = hand it to the player
        if (!SubMenuHandler(s.screen) || s.mode == Actions) { drive.clear(); driveHidden = false; stateVersion++; return; }
        if (++d.timer >= 90) { d.kind = 3; d.timer = 0; }
        return;
    default:
        drive.pop_front();
        return;
    }
}

// The controller on a panel: the D-pad walks its parts (the nearest one that way), A presses, B
// goes back / closes.
void BattlePanel::sidePad(u32 pressed)
{
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
    std::vector<std::pair<QRectF, int>> hits;
    for (const auto& h : sideHits()) if (h.second >= 0) hits.push_back(h);
    if (hits.empty()) return;
    int c = std::clamp(sideCursor, 0, int(hits.size()) - 1);
    const int dx = (pressed & Right) ? 1 : (pressed & Left) ? -1 : 0, dy = (pressed & Down) ? 1 : (pressed & Up) ? -1 : 0;
    if ((dx || dy || (pressed & BtnA)) && !sidePadUsed) { sidePadUsed = true; stateVersion++; return; }   // the first press shows where the highlight is
    if (dx || dy)
    {
        const QPointF from = hits[c].first.center();
        qreal best = 1e18;
        int pick = c;
        for (int i = 0; i < int(hits.size()); i++)
        {
            const QPointF v = hits[i].first.center() - from;
            const qreal along = dx ? v.x() * dx : v.y() * dy, across = dx ? std::abs(v.y()) : std::abs(v.x());
            if (along <= 1) continue;
            const qreal score = along + 2.5 * across;
            if (score < best) { best = score; pick = i; }
        }
        if (pick != c) { sideCursor = pick; stateVersion++; }
        return;
    }
    if (pressed & BtnA) { const int id = hits[c].second; sideCursor = 0; sideAction(id); return; }
    if (pressed & BtnB)
        sideAction(sidePanel == 1 ? (sideCat >= 0 ? SideBack : SideClose) : SideBack);
}

// The panels' layout (canvas units of the sideways battle screen, 1024 x 576): where every part
// is, for the paint and for taps alike.
BattlePanel::SideGeom BattlePanel::sideGeom(const Dock& d, qreal slide) const
{
    const qreal k = d.k;
    SideGeom g;
    g.panel = d.rt(584, 20, 420, 536).translated(slide, 0);
    auto P = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(g.panel.x() + x * k, g.panel.y() + y * k, w * k, h * k); };
    for (int c = 0; c < 4; c++) g.cats[c] = P(22 + (c % 2) * 195, 62 + (c / 2) * 164, 181, 150);
    g.catClose = P(22, 460, 376, 56);
    const qreal cw = (376 - 30) / 4.0;
    for (int i = 0; i < 12; i++) g.items[i] = P(22 + (i % 4) * (cw + 10), 54 + (i / 4) * 90, cw, 80);
    g.desc = P(22, 326, 262, 104);
    g.use = P(294, 326, 104, 104);
    g.prev = P(22, 442, 56, 44);
    g.close = P(88, 442, 244, 44);
    g.next = P(342, 442, 56, 44);
    const bool picked = sideMon >= 0 && !sideUseItem;
    const qreal mw = (380 - 10) / 2.0, mh = picked ? 86 : 118;
    for (int i = 0; i < 6; i++) g.mons[i] = P(20 + (i % 2) * (mw + 10), 56 + (i / 2) * (mh + 10), mw, mh);
    g.box = P(20, 344, 380, 62);
    g.switchIn = P(20, 452, 180, 50);
    g.summary = P(210, 452, 90, 50);
    g.back = P(310, 452, 90, 50);
    g.monClose = P(20, 452, 380, 50);
    return g;
}

// What can be tapped on the panel now (state: the view, the items, the party), in reading order
// (the controller walks it), then the panel itself (-1: a tap there does nothing).
std::vector<std::pair<QRectF, int>> BattlePanel::sideParts(const SideGeom& g) const
{
    std::vector<std::pair<QRectF, int>> hits;
    if (sidePanel == 1 && sideCat < 0)
    {
        for (int c = 0; c < 4; c++) hits.push_back({g.cats[c], SideCat + c});
        hits.push_back({g.catClose, SideClose});
    }
    else if (sidePanel == 1)
    {
        const int n = state.bagCount[sideCat];
        for (int i = 0; i < 12; i++)
            if (sidePage * 12 + i < n) hits.push_back({g.items[i], SideItem + sidePage * 12 + i});
        if (sideItem >= 0 && sideItem < n) hits.push_back({g.use, SideUse});
        hits.push_back({g.prev, SidePrev});
        hits.push_back({g.close, SideClose});
        hits.push_back({g.next, SideNext});
    }
    else if (sidePanel == 2)
    {
        for (int i = 0; i < 6; i++) if (state.party[i].valid) hits.push_back({g.mons[i], SideMon + i});
        if (sideMon >= 0 && !sideUseItem)
        {
            const State::Card& cd = state.party[sideMon];
            if (state.direct ? directMonOk(sideMon) : cd.valid && !cd.out && cd.m.hp > 0) hits.push_back({g.switchIn, SideSwitch});
            hits.push_back({g.summary, SideSummary});
            hits.push_back({g.back, SideBack});
        }
        else hits.push_back({g.monClose, SideBack});
    }
    if (sidePanel) hits.push_back({g.panel, -1});
    return hits;
}

// The tap areas in window pixels: the window's battle area as paint() lays it out sideways
// (FullArea less 0.4 of the corner margin, battleOff = its top left), at the panel's resting place.
std::vector<std::pair<QRectF, int>> BattlePanel::sideHits() const
{
    if (!sidePanel || paintWin.isEmpty() || paintWin.height() > paintWin.width()) return {};
    const qreal cm = TouchControls::CornerMargin() * 0.4;
    const QRectF area = TouchControls::FullArea(paintWin.width(), paintWin.height()).adjusted(cm, cm, -cm, -cm);
    const QPoint off = area.topLeft().toPoint();
    auto hits = sideParts(sideGeom(dockWide(int(area.width()), int(area.height())), 0));
    for (auto& h : hits) h.first.translate(off);
    // On a phone a part's tap area is at least a fingertip (44 units) tall: the panels' bottom rows
    // (Close, Back, Switch in) are drawn 33-37 tall at 869 x 400. The area grows into the free
    // space below it, then above it, never into another part nor past the panel; the drawing stays.
    if (PhoneLayout())
    {
        const qreal Finger = 44;
        QRectF panel;
        for (const auto& h : hits) if (h.second < 0) panel = h.first;
        for (size_t i = 0; i < hits.size(); i++)
        {
            QRectF& r = hits[i].first;
            if (hits[i].second < 0 || r.height() >= Finger) continue;
            // the nearest other part below / above that shares some of its width
            qreal floorY = panel.isEmpty() ? r.bottom() + Finger : panel.bottom(), ceilY = panel.isEmpty() ? r.top() - Finger : panel.top();
            for (size_t j = 0; j < hits.size(); j++)
            {
                const QRectF& o = hits[j].first;
                if (j == i || hits[j].second < 0 || o.right() <= r.left() || o.left() >= r.right()) continue;
                if (o.top() >= r.bottom()) floorY = std::min(floorY, o.top());
                if (o.bottom() <= r.top()) ceilY = std::max(ceilY, o.bottom());
            }
            const qreal need = Finger - r.height();
            const qreal down = std::clamp<qreal>(floorY - r.bottom(), 0, need);
            r.setBottom(r.bottom() + down);
            r.setTop(r.top() - std::clamp<qreal>(r.top() - ceilY, 0, need - down));
        }
    }
    return hits;
}

void BattlePanel::paintSidePanel(QPainter& p, const Dock& d)
{
    const qreal k = d.k;
    const QColor acc = theme().you;      // (the player theme: STYLE.md)
    const QColor accHi = theme().light;
    const QColor tileBg(31, 36, 48), line(53, 61, 80);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qreal t = std::clamp<qreal>((now - sideOpenMs) / 220.0, 0, 1), e = 1 - (1 - t) * (1 - t) * (1 - t);
    if (!paintingAs) sideSliding = t < 1;
    const SideGeom g = sideGeom(d, (1 - e) * (420 * k + 40 * k));
    const QRectF panel = g.panel;
    auto P = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(panel.x() + x * k, panel.y() + y * k, w * k, h * k); };
    // the tap areas, in reading order (the controller walks it); the highlight = the cursor's one
    const std::vector<std::pair<QRectF, int>> hits = [&] { auto h = sideParts(g); if (!h.empty()) h.pop_back(); return h; }();
    if (!paintingAs && !paintingShot && t >= 1) sideDrawn = sideParts(g);   // (at rest: what a tap should hit)
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath pp = RoundBox(panel, 20 * k);
    p.fillPath(pp.translated(-12 * k, 0), QColor(0, 0, 0, 90));
    WShape(p, pp, QColor(24, 27, 37), acc, 2 * k, 0);
    p.save();
    p.setClipPath(pp);
    QLinearGradient top(panel.topLeft(), panel.topRight());
    top.setColorAt(0, acc);
    top.setColorAt(1, accHi);
    p.fillRect(QRectF(panel.x(), panel.y(), panel.width(), 4 * k), top);
    p.restore();
    const QString who = playerSex == 1 ? QString("Rosa") : QString("Nate");
    // main = the gender-coloured gradient (Use, Switch in); else a dark button with a neutral
    // outline, `edge` = the accent outline (the mock's Close); `glyph` = the label in the accent (◀ ▶)
    auto button = [&](const QRectF& r, const QString& label, bool main, bool on, qreal px, bool edge = false, bool glyph = false) {
        QPainterPath b = RoundBox(r, 14 * k);
        if (main && on)
        {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0, acc.lighter(115));
            g.setColorAt(1, acc.darker(150));
            p.fillPath(b.translated(0, 3 * k), WRing);
            WShape(p, b, g, acc, 2 * k, 0);
        }
        else WShape(p, b, tileBg, on && (main || edge) ? acc : line, 2 * k, 0);
        WText(p, r, Qt::AlignCenter, label, px * k, on ? (main ? QColor(Qt::white) : glyph ? acc : Duo::Text) : Duo::Dim);
    };
    auto iconAt = [&](const QImage& img, QPointF c, qreal size, const QRect& src) {   // whole device pixels
        if (img.isNull()) return;
        // its drawing's centre on c (MenuIcons::DrawCentred: the frames aren't centred on it)
        const int sc = std::max(1, int(std::lround(size * DeviceScale(p) / src.width())));
        MenuIcons::DrawCentred(p, c, sc, img, src);
    };

    if (sidePanel == 1 && sideCat < 0)   // BagCats: the four categories
    {
        WText(p, P(22, 14, 200, 34), Qt::AlignLeft | Qt::AlignVCenter, "Bag", 28 * k, acc);
        WText(p, P(198, 14, 200, 34), Qt::AlignRight | Qt::AlignVCenter, who, 13 * k, Duo::Dim);
        for (int c = 0; c < 4; c++)
        {
            const QRectF r = g.cats[c];
            QPainterPath tp = RoundBox(r, 16 * k);
            WShape(p, tp, tileBg, line, 2 * k, 0);
            const QPointF ic(r.center().x(), r.y() + 52 * k);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 22));
            p.drawEllipse(ic, 26 * k, 26 * k);
            iconAt(itemIcon(SideCatIcon[c]), ic, 40 * k, QRect(0, 0, 32, 32));
            WText(p, QRectF(r.x(), r.y() + 86 * k, r.width(), 26 * k), Qt::AlignCenter, SideCatNames[c], 19 * k, Duo::Text);
            WText(p, QRectF(r.x(), r.y() + 112 * k, r.width(), 20 * k), Qt::AlignCenter,
                  state.bagCount[c] ? QString("%1 kind%2").arg(state.bagCount[c]).arg(state.bagCount[c] == 1 ? "" : "s") : QString("empty"), 12 * k, Duo::Dim);
        }
        button(g.catClose, "Close", false, true, 20, true);
    }
    else if (sidePanel == 1)   // BagItems: a category's items
    {
        const int c = sideCat, n = state.bagCount[c], pages = std::max(1, (n + 11) / 12);
        WText(p, P(22, 12, 80, 32), Qt::AlignLeft | Qt::AlignVCenter, "Bag", 24 * k, acc);
        WText(p, P(80, 12, 220, 32), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("· ") + SideCatNames[c], 18 * k, Duo::Text);
        WText(p, P(258, 12, 140, 32), Qt::AlignRight | Qt::AlignVCenter, pages > 1 ? QString("%1/%2  %3").arg(sidePage + 1).arg(pages).arg(who) : who, 13 * k, Duo::Dim);
        for (int i = 0; i < 12; i++)
        {
            const int idx = sidePage * 12 + i;
            const QRectF r = g.items[i];
            QPainterPath tp = RoundBox(r, 14 * k);
            if (idx >= n)
            {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(43, 49, 66), 2 * k, Qt::DashLine));
                p.drawPath(tp);
                continue;
            }
            const State::BagEntry& b = state.bag[c][idx];
            const bool sel = idx == sideItem;
            if (sel) WGlow(p, tp, QColor(acc.red(), acc.green(), acc.blue(), 160), 8 * k);
            WShape(p, tp, tileBg, sel ? acc : line, (sel ? 3 : 2) * k, 0);
            iconAt(itemIcon(b.item), QPointF(r.center().x(), r.center().y() - 4 * k), 40 * k, QRect(0, 0, 32, 32));
            WText(p, r.adjusted(0, 0, -7 * k, -4 * k), Qt::AlignRight | Qt::AlignBottom, QString::fromUtf8("×%1").arg(b.count), 12 * k, QColor(200, 207, 220));
        }
        // the description and Use
        const QRectF db = g.desc;
        WShape(p, RoundBox(db, 14 * k), tileBg, line, 2 * k, 0);
        const bool have = sideItem >= 0 && sideItem < n;
        if (have)
        {
            const State::BagEntry& b = state.bag[c][sideItem];
            auto it = itemB.find(b.item);
            const QString name = it != itemB.end() ? it->second.name : QString("Item %1").arg(b.item);
            const qreal nw = WTextWidth(p, name, 17 * k);
            WText(p, QRectF(db.x() + 13 * k, db.y() + 8 * k, nw + 2, 22 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 17 * k, Duo::Text);
            WText(p, QRectF(db.x() + 19 * k + nw, db.y() + 8 * k, 60 * k, 22 * k), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("×%1").arg(b.count), 12 * k, Duo::Dim);
            WText(p, db.adjusted(13 * k, 34 * k, -13 * k, -6 * k), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                  it != itemB.end() ? it->second.desc : QString(), 13 * k, Duo::Dim);
        }
        else WText(p, db.adjusted(13 * k, 0, -13 * k, 0), Qt::AlignLeft | Qt::AlignVCenter, n ? "Pick an item." : "Nothing here.", 15 * k, Duo::Dim);
        button(g.use, "Use", true, have && (!state.direct || directItemUsable(state.bag[c][sideItem].item)), 22);
        button(g.prev, QString::fromUtf8("◀"), false, true, 20, false, true);
        button(g.close, "Close", false, true, 19, true);
        button(g.next, QString::fromUtf8("▶"), false, true, 20, false, true);
    }
    else   // PartyPanel / PartyPicked (or "use <item> on which?")
    {
        const bool picked = sideMon >= 0 && !sideUseItem;
        WText(p, P(20, 12, 200, 34), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("Pokémon"), 26 * k, acc);
        QString sub = state.replace ? (state.replCount > 1 ? QString("Send in %1 of %2").arg(state.replPicked + 1).arg(state.replCount) : QString("Send in which?"))
                    : sideUseItem ? QString("Use %1 on which?").arg(itemB.count(sideUseItem) ? itemB[sideUseItem].name : QString("it"))
                    : picked ? who : QString("Choose one to send in");
        WText(p, P(180, 12, 220, 34), Qt::AlignRight | Qt::AlignVCenter, sub, 13 * k, Duo::Dim);
        for (int i = 0; i < 6; i++)
        {
            const State::Card& cd = state.party[i];
            const QRectF r = g.mons[i];
            QPainterPath tp = RoundBox(r, 16 * k);
            if (!cd.valid)
            {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(43, 49, 66), 2 * k, Qt::DashLine));
                p.drawPath(tp);
                continue;
            }
            const Mon& m = cd.m;
            const bool fainted = m.hp == 0, sel = i == sideMon;
            p.save();
            if (fainted && !sideUseItem) p.setOpacity(p.opacity() * 0.5);
            else if (picked && !sel) p.setOpacity(p.opacity() * 0.55);
            if (sel)
            {
                WGlow(p, tp, QColor(acc.red(), acc.green(), acc.blue(), 160), 10 * k);
                QLinearGradient g(r.topLeft(), r.bottomRight());
                g.setColorAt(0, Mix(tileBg, acc, 0.22));
                g.setColorAt(1, tileBg);
                WShape(p, tp, g, acc, 3 * k, 0);
            }
            else WShape(p, tp, tileBg, line, 2 * k, 0);
            // icon (the PC icon's first frame) in a round badge, name, level
            const QPointF ic(r.x() + 29 * k, r.y() + 27 * k);
            p.setPen(QPen(QColor(255, 255, 255, 64), 2 * k));
            p.setBrush(QColor(255, 255, 255, 16));
            p.drawEllipse(ic, 17 * k, 17 * k);
            iconAt(monIcon(m.species), ic, 34 * k, QRect(0, 0, 32, 32));
            const QString name = displayName(m.species, m.nick);
            WText(p, QRectF(r.x() + 54 * k, r.y() + 9 * k, r.width() - 64 * k, 18 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 16 * k, Duo::Text);
            WText(p, QRectF(r.x() + 54 * k, r.y() + 27 * k, 80 * k, 15 * k), Qt::AlignLeft | Qt::AlignVCenter, QString("Lv%1").arg(m.level), 12 * k, Duo::Dim);
            // a tag: in battle, else the tier
            const QString tier = affixInfo.count(m.id) ? TierName(affixInfo.at(m.id).rarity) : QString();
            const QString tag = cd.out ? QString("IN BATTLE") : tier.toUpper();
            if (!tag.isEmpty())
            {
                const qreal tw = WTextWidth(p, tag, 10 * k) + 12 * k;
                const QRectF tr(r.right() - 10 * k - tw, r.y() + 8 * k, tw, 15 * k);
                p.fillPath(Pill(tr), cd.out ? Mix(tileBg, acc, 0.35) : QColor(42, 58, 90));
                WText(p, tr, Qt::AlignCenter, tag, 10 * k, cd.out ? accHi : TierColor(affixInfo.count(m.id) ? affixInfo.at(m.id).rarity : 0), false);
            }
            const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 0.f;
            const QRectF bar(r.x() + 12 * k, r.y() + 50 * k, r.width() - 24 * k, 7 * k);
            p.fillPath(RoundBox(bar, 3.5 * k), QColor(39, 45, 59));
            if (frac > 0) p.fillPath(RoundBox(QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 3.5 * k), HpColour(frac));
            static const char* st[6] = {"", "PAR", "SLP", "FRZ", "BRN", "PSN"};
            static const QColor stc[6] = {QColor(), QColor(232, 192, 32), QColor(160, 160, 170), QColor(96, 196, 232), QColor(240, 120, 60), QColor(200, 140, 255)};
            const QRectF hr(r.x() + 12 * k, bar.bottom() + 4 * k, r.width() - 24 * k, 15 * k);
            if (fainted) WText(p, hr, Qt::AlignRight | Qt::AlignVCenter, "fainted", 12 * k, Duo::Dim);
            else
            {
                const QString hp = QString("%1/%2").arg(m.hp).arg(m.maxHP);
                const bool hasSt = m.status >= 1 && m.status <= 5;
                const qreal sw = hasSt ? WTextWidth(p, QString::fromUtf8(" · ") + st[m.status], 12 * k) : 0;
                WText(p, hr.adjusted(0, 0, -sw, 0), Qt::AlignRight | Qt::AlignVCenter, hp, 12 * k, Duo::Dim);
                if (hasSt) WText(p, hr, Qt::AlignRight | Qt::AlignVCenter, QString::fromUtf8(" · ") + st[m.status], 12 * k, stc[m.status]);
            }
            p.restore();
        }
        if (picked)
        {
            const State::Card& cd = state.party[sideMon];
            const bool can = state.direct ? directMonOk(sideMon) : cd.valid && !cd.out && cd.m.hp > 0;
            // who it replaces: the Pokemon choosing now (the game's party screen swaps that one)
            const QRectF box = g.box;
            WShape(p, RoundBox(box, 14 * k), tileBg, line, 2 * k, 0);
            const Mon& ch = state.targets[tagLayout ? tagSelf : (state.triple && state.chooser == 2) ? AllyCentre : 2 + (state.chooser & 1)];
            const QString line1 = !cd.valid ? QString() : cd.out ? QString("%1 is in battle already.").arg(displayName(cd.m.species, cd.m.nick))
                                : cd.m.hp == 0 ? QString("%1 can't battle.").arg(displayName(cd.m.species, cd.m.nick))
                                : QString("%1 replaces %2.").arg(displayName(cd.m.species, cd.m.nick)).arg(ch.valid ? displayName(ch.species, ch.nick) : QString("the one choosing"));
            WText(p, box.adjusted(14 * k, 0, -14 * k, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, line1, 15 * k, can ? Duo::Text : Duo::Dim);
            button(g.switchIn, "Switch in", true, can, 19);
            button(g.summary, "Summary", false, true, 15);
            button(g.back, "Back", false, true, 15);
        }
        else button(g.monClose, sideUseItem ? "Back" : "Close", false, true, 19, true);
    }
    // the controller's highlight
    if (!hits.empty() && sidePadUsed)
    {
        const int c = std::clamp(sideCursor, 0, int(hits.size()) - 1);
        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(accHi, 3 * k));
        p.drawPath(RoundBox(hits[c].first.adjusted(-4 * k, -4 * k, 4 * k, 4 * k), 16 * k));
        p.restore();
    }
    if (driveHidden)   // the game's screen is being driven: a moment
        Spinner(p, panel.center(), 18 * k, acc);
    p.restore();
}

// --- Direct battle controls (docs/BATTLE_PANEL_DIRECT.md) -----------------------------------
//
// src/code/ai/direct.cpp publishes the player's current choice in its IRONDIRC mailbox (which
// moves the game allows, whether it may switch / run / use the bag, the party, the field with
// battle positions, the battle bag with what each item would do) while the game's Fight / Bag /
// Pokemon / Run menu waits, and applies the answer we write with the game's own action setters,
// as its own screens would: the game's touch screen stays on that menu, untouched. Layout
// (offsets from the magic):
//   +0x08 version 2, +0x0C frames, +0x10 ask, +0x14 answer (ours), +0x18 done, +0x1C enabled (ours)
//   +0x20 waiting, +0x21 pokeIdx, +0x22 pos, +0x23 cover, +0x24 canSwitch, +0x25 canRun,
//   +0x26 escapeMode, +0x27 struggle, +0x28 u16 moveId[4], +0x30 movePP[4], +0x34 moveOk[4],
//   +0x38 partyCount, +0x39 member[6] (bit 0 alive, 1 on the field, 2 called in already),
//   +0x3F fieldCount, +0x40 field[6] (u32 BattleMon*, u8 pos, u8 side, 2 pad),
//   +0x70 kind (1 fight, 2 item, 3 switch, 4 run, 5 shift), +0x71 slot, +0x72 target (0xFF default)
//   +0x74 replAsk, +0x78 replAnswer (ours), +0x7C replWaiting, +0x7D replCount, +0x7E replPos[3],
//   +0x81 replIdx[3], +0x84 replOk[6], +0x8A replPick[3] (ours), +0x90.. (debugging)
//   +0x97 canBag, +0x98 bagWant (ours), +0x9C bagDone, +0xA0 bagCount, +0xA1 canBall,
//   +0xA2 an Ether's move slot (ours), +0xA4 bag[64] (u16 item, u16 count, u8 pocket, use, targets, pad)
static const u32 DirVersion = 2;
void BattlePanel::readDirectMailbox(NDS* nds)
{
    const u32 Magic0 = 0x4E4F5249, Magic1 = 0x43524944, Frames = 0x0C;   // "IRONDIRC"
    if (Rd32(nds, HandlerMain & ~1u) != HandlerMainCode)   // no battle
    {
        // the module (and its counters) is loaded afresh for every battle: its ask / replAsk start
        // at 1 again, so what we answered last battle must go. A replacement answered as ask 1 in
        // Hugh's battle left replSent = 1, and the next battle's first replacement (replAsk 1)
        // read as already answered: the panel never opened, the game waited on "Tepig fainted!"
        // for ever (2026-12-02, the story pass's ranch_wild_item)
        dirMb = 0; dirMbCands.clear();
        directAsk = directSent = 0;
        replAskSeen = replSent = 0;
        return;
    }
    if (dirMb && (Rd32(nds, dirMb) != Magic0 || Rd32(nds, dirMb + 4) != Magic1)) dirMb = 0;
    if (dirMb)
    {
        u32 f = Rd32(nds, dirMb + Frames);
        if (f != dirMbFrames) { dirMbFrames = f; dirMbStill = 0; }
        else if (++dirMbStill > 3600) dirMb = 0;   // (it only counts while we choose: a turn can take long)
    }
    if (!dirMb)
    {
        for (auto& c : dirMbCands)
            if (Rd32(nds, c.first) == Magic0 && Rd32(nds, c.first + Frames) != c.second) { dirMb = c.first; break; }
        if (dirMb) { dirMbCands.clear(); dirMbFrames = Rd32(nds, dirMb + Frames); dirMbStill = 0; }
        else
        {
            if (dirMbScan-- > 0) return;
            dirMbScan = 20;
            dirMbCands.clear();
            for (u32 a = 0x02000000; a < 0x02400000 - 0x80; a += 4)
                if (Rd32(nds, a) == Magic0 && Rd32(nds, a + 4) == Magic1 && Rd32(nds, a + 8) == DirVersion)
                    dirMbCands.push_back({a, Rd32(nds, a + Frames)});
            return;
        }
    }
    Wr32(nds, dirMb + 0x1C, directOn ? 1 : 0);
}

// The game's question as the panel's battle state: while it waits for us, the panel shows its
// own screens (directMode) whatever the game's touch screen shows (its root menu, untouched).
void BattlePanel::directState(NDS* nds, State& s)
{
    s.etherMember = -1;
    if (!dirMb || state.coopPick) return;
    // a replacement (direct.cpp's replacement step: the game's party screen isn't shown): the
    // Pokemon panel, one pick per position that needs someone
    if (Rd8(nds, dirMb + 0x7C))
    {
        const u32 ask = Rd32(nds, dirMb + 0x74);
        if (ask != replAskSeen) { replAskSeen = ask; replPicks.clear(); replOpened = false; }
        s.direct = true;
        s.mode = Hidden;
        if (replSent == ask) return;
        s.replace = true;
        s.replCount = std::clamp<int>(Rd8(nds, dirMb + 0x7D), 1, 3);
        s.replPicked = int(replPicks.size());
        for (int i = 0; i < 6; i++)
        {
            s.partyFlags[i] = Rd8(nds, dirMb + 0x84 + i) ? 1 : 0;
            if (std::find(replPicks.begin(), replPicks.end(), i) != replPicks.end()) s.partyFlags[i] = 4;
        }
        if (!replOpened && !battleUpright) { replOpened = true; sideOpen(2); }
        return;
    }
    if (s.screen != HandlerMain) return;
    const u32 ask = Rd32(nds, dirMb + 0x10);
    const bool waiting = Rd8(nds, dirMb + 0x20) != 0;
    if (ask != directAsk)
    {
        directAsk = ask; directMode = Actions; directSlot = -1; chosenMove = 0; directEtherItem = directEtherMember = -1; directMegaArmed = false;
        if (sidePanel && !driveHidden) { sidePanel = 0; sideUseItem = 0; }   // (last question's panel)
    }
    // refused (the game wouldn't take it): ask again
    if (directSent == ask && Rd32(nds, dirMb + 0x18) == ~ask) directSent = 0;
    s.direct = true;
    if (!waiting || directSent == ask || s.sub != SubMainReady) { s.mode = Hidden; return; }
    s.mode = directMode;
    // who's choosing: the field entry at the question's position, matched to our Pokemon
    const u8 pos = Rd8(nds, dirMb + 0x22);
    directFieldCount = std::min<int>(Rd8(nds, dirMb + 0x3F), 6);
    u32 meMon = 0;
    for (int i = 0; i < directFieldCount; i++)
    {
        directFieldMon[i] = Rd32(nds, dirMb + 0x40 + 8 * i);
        directFieldPos[i] = Rd8(nds, dirMb + 0x44 + 8 * i);
        directFieldId[i] = directFieldMon[i] >= 0x02000000 && directFieldMon[i] < 0x02400000 ? Rd8(nds, directFieldMon[i] + 0x19) : 0xFF;   // (BattleMon +0x19: its ID)
        if (directFieldPos[i] == pos && !Rd8(nds, dirMb + 0x45 + 8 * i)) meMon = directFieldMon[i];
    }
    for (int k = 0; k < 3; k++)
        if (meMon && ourActive[k] == meMon) { s.chooser = k; break; }
    if (meMon && ValidRecord(nds, meMon + RecStartFromSpecies, engineMons))
    {
        u32 rec = meMon + RecStartFromSpecies;
        s.species = Rd16(nds, rec); s.maxHP = Rd16(nds, rec + 2); s.hp = Rd16(nds, rec + 4);
        readNickname(nds, meMon, s.nick);
        for (int i = 0; i < 4; i++)
        {
            u32 m = rec + RecMoves + MoveSlotSize * i;
            s.moves[i] = {Rd16(nds, m), Rd8(nds, m + 2), Rd8(nds, m + 3)};
        }
    }
    // the game's own verdicts (direct.cpp: IsUnselectableMove, CanMonSwitch, IsForbidEscape)
    for (int i = 0; i < 4; i++) s.moves[i].locked = s.moves[i].id && !Rd8(nds, dirMb + 0x34 + i);
    s.canSwitch = Rd8(nds, dirMb + 0x24) != 0;
    s.canRun = Rd8(nds, dirMb + 0x25) != 0;
    s.struggle = Rd8(nds, dirMb + 0x27) != 0;
    s.canBag = s.vs ? 0 : Rd8(nds, dirMb + 0x97);
    for (int i = 0; i < 6; i++) s.partyFlags[i] = i < Rd8(nds, dirMb + 0x38) ? Rd8(nds, dirMb + 0x39 + i) : 0;
    // the bag with the game's verdicts: listed when the Bag panel opens (ItemGetParam reads each
    // item's data file, ~22 reads an item: once a question)
    if (sidePanel == 1 || sideUseItem || directEtherItem >= 0)
    {
        if (Rd32(nds, dirMb + 0x9C) != ask) Wr32(nds, dirMb + 0x98, ask);
        else
        {
            s.bagReady = true;
            s.canBall = Rd8(nds, dirMb + 0xA1) != 0;
            s.dbagCount = std::min<int>(Rd8(nds, dirMb + 0xA0), 64);
            for (int i = 0; i < s.dbagCount; i++)
            {
                const u32 e = dirMb + 0xA4 + 8 * i;
                s.dbag[i] = {Rd16(nds, e), Rd16(nds, e + 2), Rd8(nds, e + 4), Rd8(nds, e + 5), Rd8(nds, e + 6)};
            }
        }
    }
    // an Ether picked for a Pokemon: the move list shows that Pokemon's moves, the full ones greyed
    if (directMode == Moves && directEtherMember >= 0 && ourParty)
    {
        s.etherMember = directEtherMember;
        const u32 bm = Rd32(nds, ourParty + 4 * directEtherMember);
        if (bm >= 0x02000000 && bm < 0x02400000)
        {
            const u32 rec = bm + RecStartFromSpecies;
            s.species = Rd16(nds, rec); s.maxHP = Rd16(nds, rec + 2); s.hp = Rd16(nds, rec + 4);
            readNickname(nds, bm, s.nick);
            for (int i = 0; i < 4; i++)
            {
                u32 m = rec + RecMoves + MoveSlotSize * i;
                s.moves[i] = {Rd16(nds, m), Rd8(nds, m + 2), Rd8(nds, m + 3)};
                s.moves[i].locked = s.moves[i].id && s.moves[i].pp >= s.moves[i].maxPP;
            }
        }
    }
}

int BattlePanel::directBagIndex(int item) const
{
    for (int i = 0; i < state.dbagCount; i++) if (state.dbag[i].item == item) return i;
    return -1;
}

// A bag item the game would let us use now: a Poke Ball when one may be thrown (wild, one foe in
// sight), else an item that would help someone (the game listed whom)
bool BattlePanel::directItemUsable(int item) const
{
    if (!state.bagReady || state.canBag != 1) return false;
    const int i = directBagIndex(item);
    if (i < 0) return false;
    const auto& b = state.dbag[i];
    return (b.use & 64) ? state.canBall : b.targets != 0;
}

bool BattlePanel::directMonOk(int m) const
{
    if (m < 0 || m >= 6 || !state.party[m].valid) return false;
    if (state.replace) return state.partyFlags[m] == 1;
    if (sideUseItem)
    {
        const int i = directBagIndex(sideUseItem);
        return i >= 0 && (state.dbag[i].targets >> m & 1);
    }
    return state.canSwitch && (state.partyFlags[m] & 7) == 1;
}

int BattlePanel::directPos(int panelSlot) const
{
    if (panelSlot < 0 || panelSlot >= Targets6 || !state.targets[panelSlot].valid) return 0xFF;
    // (the panel's targets are read from the battle's records, which on the engine can be another
    // copy than the client's own: matched to the game's field list by the battle ID, else the pointer)
    const Mon& t = state.targets[panelSlot];
    for (int i = 0; i < directFieldCount; i++)
        if ((t.id != 0xFF && t.id == directFieldId[i]) || (directFieldMon[i] && t.ptr == directFieldMon[i])) return directFieldPos[i];
    return t.id < 24 ? 0x80 | t.id : 0xFF;   // (by its battle ID: direct.cpp turns it into the position)
}

void BattlePanel::directSend(int kind, int slot, int target, int move)
{
    // this Pokemon Mega Evolves before its move (the engine's host). The Mega button is on the move
    // list: a move sent from the target screen carries what it said when the move was picked
    // (canMega is only worked out on the move list; 2026-12-01: in a double every Mega was lost)
    const bool mega = kind == 1 && ((megaOn && state.canMega) || directMegaArmed);
    directMegaArmed = false;
    if (mega)
    {
        IronEngine::SetMega(inst ? inst->getNDS() : nullptr, unsigned(state.chooser & 1), true);
        megaUsed = true;
    }
    if (kind == 1) megaOn = false;
    if (kind != 6) noteSent(mega);   // (6: Back itself)
    directPending = {true, kind, slot, target, move};
    stateVersion++;
}

// A choice handed to the game this turn (Back takes the last one back: its Mega too)
void BattlePanel::noteSent(bool mega)
{
    if (state.pokeIdx >= 0) sentThisTurn.push_back({state.pokeIdx, state.chooser, mega});
}

// Back on a later Pokemon's Fight / Bag / Pokemon / Run: the previous Pokemon's choice is taken
// back and it chooses again (its last move / target highlighted: A, A repeats it). Direct
// controls: kind 6 (direct.cpp takeBack, as the game's own Back); off: a tap on the game's Run
// button, which is Back on every Pokemon but the turn's first. Its Mega goes back to off.
void BattlePanel::backAction()
{
    if (state.mode != Actions || !state.canBack) return;
    int last = -1;
    for (int i = 0; i < int(sentThisTurn.size()); i++)
        if (sentThisTurn[i].pokeIdx < state.pokeIdx && (last < 0 || sentThisTurn[i].pokeIdx > sentThisTurn[last].pokeIdx)) last = i;
    if (last >= 0)
    {
        if (sentThisTurn[last].mega)
        {
            IronEngine::SetMega(inst ? inst->getNDS() : nullptr, unsigned(sentThisTurn[last].chooser & 1), false);
            megaUsed = false;
        }
        sentThisTurn.erase(sentThisTurn.begin() + last);
    }
    IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "back: pokeIdx %d to an earlier one", state.pokeIdx);
    if (state.direct) directSend(6, 0, 0);
    else if (slot && script.empty()) { queueWait(HandlerMain, SubMainReady); queueTap(TapAction[3]); }
}

// The answers waiting (emulator thread, after the requests): a replacement's picks (+0x8A..,
// then replAnswer = replAsk), or a choice (kind / slot / target at +0x70, then answer = ask)
void BattlePanel::writeDirectAnswer(EmuInstance* inst, NDS* nds)
{
    const int id = inst ? inst->getInstanceID() : 0;
    if (replPending)
    {
        replPending = false;
        if (dirMb && Rd8(nds, dirMb + 0x7C) && Rd32(nds, dirMb + 0x74) == replAskSeen)
        {
            for (int i = 0; i < 3; i++) nds->MainRAM[(dirMb + 0x8A + i) & nds->MainRAMMask] = u8(i < int(replPicks.size()) ? replPicks[i] : 0xFF);
            Wr32(nds, dirMb + 0x78, replAskSeen);
            replSent = replAskSeen;
            IronDebug::Event(id, "panel", "direct: replacement %d picked (ask %u)", int(replPicks.size()), replAskSeen);
        }
    }
    if (directPending.on)
    {
        directPending.on = false;
        if (dirMb && Rd32(nds, dirMb + 0x10) == directAsk && Rd8(nds, dirMb + 0x20))
        {
            nds->MainRAM[(dirMb + 0x70) & nds->MainRAMMask] = u8(directPending.kind);
            nds->MainRAM[(dirMb + 0x71) & nds->MainRAMMask] = u8(directPending.slot);
            nds->MainRAM[(dirMb + 0x72) & nds->MainRAMMask] = u8(directPending.target);
            nds->MainRAM[(dirMb + 0xA2) & nds->MainRAMMask] = u8(directPending.move);   // an Ether's move (0xFF: the game picks)
            Wr32(nds, dirMb + 0x14, directAsk);
            directSent = directAsk;
            IronDebug::Event(id, "panel", "direct: kind %d slot %d target %d move %d (ask %u)",
                             directPending.kind, directPending.slot, directPending.target, directPending.move, directAsk);
        }
    }
}

// The battle screen's buttons in direct mode: its own screens (moves, targets) change here; a
// finished choice goes to the game (directSend); Bag / Pokemon open our panels (directSide).
void BattlePanel::directHandle(int r)
{
    const int who = state.chooser & 3;
    if (state.replace || state.mode == Hidden) return;
    if (r >= ReqMega)
    {
        if (state.mode == Moves && state.canMega && directEtherMember < 0) { megaOn = !megaOn; state.megaOn = megaOn; stateVersion++; }
        return;
    }
    if (r >= ReqShift)
    {
        if (state.mode == Moves && state.canShift && directEtherMember < 0) directSend(5, 0, 0);
        return;
    }
    if (r >= ReqBack)
    {
        if (state.mode == Actions) { backAction(); return; }   // the previous Pokemon chooses again
        if (directMode == Targets) { directMode = Moves; directMegaArmed = false; }
        else if (directMode == Moves && directEtherMember >= 0)   // an Ether's move list: back to the bag
        {
            directEtherItem = directEtherMember = -1;
            directMode = Actions;
            sideOpen(1);
        }
        else directMode = Actions;
        stateVersion++;
        return;
    }
    if (r >= ReqAction)
    {
        const int a = r - ReqAction;
        if (state.mode != Actions || actionOff(a)) return;
        if (a == 0) { if (state.struggle) directSend(1, 0xFF, 0xFF); else { directMode = Moves; stateVersion++; } }
        else if (a == 3) directSend(4, 0, 0);
        else if (!battleUpright && !gameScreensOnce.exchange(false) && state.canBag != 2 && (a == 1 ? state.bagKnown : state.partyKnown) && !driveHidden) sideOpen(a);
        else if (slot && script.empty())   // (upright / the setup's other bag screen: the game's own screen, by a tap)
        {
            queueWait(HandlerMain, SubMainReady); queueTap(TapAction[a]);
            overlayShownByPanel = true; overlayVisible = false; overlayScreen = 0; overlayWait = 0; pressWatch.reset();
        }
        return;
    }
    if (r >= ReqTarget)
    {
        const int t = r - ReqTarget;
        if (state.mode != Targets || t < 0 || t >= Targets6 || !state.allowed[t] || directSlot < 0) return;
        lastTarget[who] = t;
        directSend(1, directSlot, directPos(t));
        return;
    }
    if (state.mode != Moves || r < 0 || r > 3 || !state.moves[r].id || state.moves[r].locked) return;
    if (directEtherMember >= 0)   // the Ether's move
    {
        directSend(2, directEtherItem, directEtherMember, r);
        return;
    }
    lastMove[who] = r;
    chosenMove = state.moves[r].id;
    directMegaArmed = megaOn && state.canMega;   // (kept for the target screen: directSend)
    // the targets this move can go to; a choice only when there's a real one (as coopHandle)
    State t = state;
    t.mode = Targets;
    allowTargets(t);
    auto info = moveInfo.find(chosenMove);
    std::string kind = info != moveInfo.end() ? info->second.target : "adjacent";
    bool choose = !singleBattle && (kind == "adjacent" || kind == "adjacent_foe" || kind == "ally" || kind == "self_or_ally");
    int n = 0, only = -1;
    for (int k = 0; k < Targets6; k++) if (t.allowed[k]) { n++; only = k; }
    if (choose && n > 1) { directSlot = r; directMode = Targets; stateVersion++; return; }
    directSend(1, r, choose && only >= 0 ? directPos(only) : 0xFF);
}

// The Bag / Pokemon panels in direct mode: Use, the item's Pokemon, Switch in and a
// replacement's picks go to the game; the rest (moving round the panels, Summary) is theirs.
bool BattlePanel::directSide(int id)
{
    if (state.replace)   // a replacement can't be called off: Back takes the last pick back
    {
        if (id == SideOutside || id == SideClose || id == SideBack)
        {
            if (sideMon >= 0) sideMon = -1;
            else if (!replPicks.empty()) replPicks.pop_back();
            return true;
        }
        if (id == SideSummary) return true;
        if (id == SideSwitch && sideMon >= 0)
        {
            if (!directMonOk(sideMon)) return true;
            replPicks.push_back(sideMon);
            sideMon = -1;
            if (int(replPicks.size()) >= state.replCount) { replPending = true; sidePanel = 0; }
            return true;
        }
        return false;
    }
    if (sidePanel == 1 && id == SideUse && sideCat >= 0 && sideItem >= 0 && sideItem < state.bagCount[sideCat])
    {
        const int item = state.bag[sideCat][sideItem].item;
        const int i = directBagIndex(item);
        if (!directItemUsable(item)) return true;   // (greyed: it wouldn't do anything now)
        if (state.dbag[i].use & (64 | 32)) { directSend(2, i, 0); sidePanel = 0; return true; }   // a Poke Ball, a battle item (the user)
        sideUseItem = item; sidePanel = 2; sideMon = -1; sideCursor = 0;   // who gets it
        return true;
    }
    if (sidePanel == 2 && sideUseItem && id >= SideMon && id < SideMon + 6)
    {
        const int m = id - SideMon, i = directBagIndex(sideUseItem);
        if (i < 0 || !directMonOk(m)) return true;
        if (state.dbag[i].use & 8)   // an Ether: which move (our move list, that Pokemon's moves)
        {
            directEtherItem = i; directEtherMember = m; directMode = Moves;
            sidePanel = 0; sideUseItem = 0;
            return true;
        }
        directSend(2, i, m);
        sidePanel = 0; sideUseItem = 0;
        return true;
    }
    if (sidePanel == 2 && !sideUseItem && id == SideSwitch && sideMon >= 0)
    {
        if (directMonOk(sideMon)) { directSend(3, sideMon, 0); sidePanel = 0; }
        return true;
    }
    return false;
}

