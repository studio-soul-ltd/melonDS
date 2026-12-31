/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): the facts its files share.
    Included by AppShell.cpp (the App shell), BattleRead.cpp (reading the battle from RAM)
    and BattlePanel*.cpp (the Battle panel's screens, its side panel and direct controls) only (three
    classes' files: the shell, the panel and its reading):
    the game's battle handlers and record offsets, the touch-screen positions, the type colours,
    RAM reads. Refactor 6, branch 5b (docs/MENUS.md "App screens in the shell").
*/
#ifndef BATTLEPANELPARTS_H
#define BATTLEPANELPARTS_H

#include <algorithm>
#include <cstring>

#include <QColor>
#include <QString>

#include "DsRam.h"
#include "GameData.h"
#include "IRONBATL_reader.h"
#include "IRONDIRC_reader.h"
#include "IRONVIEW_reader.h"
#include "NDS.h"
#include "TouchControls.h"

// the mailboxes' layouts (made in the Duotone repo from src/mailboxes/<MAGIC>.json)
namespace Batl = IronMailbox::Batl;
namespace Dirc = IronMailbox::Dirc;
namespace View = IronMailbox::View;

// Private to its includers (AppShell.cpp, BattleRead.cpp, BattlePanel*.cpp: one class's
// files): never include it anywhere else. The `using namespace` and the anonymous namespace are
// on purpose, so they read as the one file they were: each gets its own copy of the facts
using namespace melonDS;

namespace
{
// Battle-UI screen handlers (code pointers stored in the battle client struct),
// followed by a u32 sub-state. The screen accepts touches only at the "ready" sub-state.
const u32 HandlerMain  = 0x021B3629;   // Fight / Bag / Pokemon / Run, ready at 4
const u32 HandlerMoves = 0x021B3C01;   // move list, ready at 3; 6 = choosing a target
const u32 HandlerBag   = 0x021B4025;
const u32 HandlerTurn  = 0x021B44F9;   // while a turn runs, and while the game asks for a replacement
// The game's Bag (two handlers) and Pokemon screens, and the handlers that run a turn or show
// the battle's own messages: from a Bag / Pokemon screen the panel stays hidden until one of the
// latter (or the menus) comes up
const u32 HandlerBag2 = 0x021B4169, HandlerPokemon = 0x021B3F2D;
inline bool SubMenuHandler(u32 h) { return h == HandlerBag || h == HandlerBag2 || h == HandlerPokemon; }
inline bool TurnHandler(u32 h) { return h == HandlerMain || h == HandlerMoves || h == 0x021B4429 || h == HandlerTurn || h == 0x021B3461 || h == 0x021B3941; }
const u32 SubMainReady = 4, SubMovesReady = 3, SubTarget = 6;
// First bytes of the main-menu handler: proves the battle code (overlay 167) is loaded,
// so stale battle data left in RAM after a battle isn't shown in the overworld.
const u32 HandlerMainCode = 0x1c0db5f8;

const u32 PokeConFromSlot = 0xD4;       // the client's PokeCon* at slot - 0xD4 (client +4; the slot is client +0xD8)
const u32 ChooserFromSlot = 0x7C;       // u8 at slot - 0x7C: 0 = left, 1 = right
// The battle Pokemon records (ours first, then the foe's, RecordStride apart) lie before the
// chooser byte, but not at a fixed distance: 0x4190 in a double battle, 0x3D00 in a wild
// single battle. They are found by searching this window for the start of the run.
const u32 RecordsSearchFrom = 0x6000, RecordsSearchTo = 0x1000;
const u32 RecordStride = 0x224;
const u32 RecMoves = 0xF8, MoveSlotSize = 14;
const u32 RecStartFromSpecies = 0xC;    // records begin 12 bytes before the species
const u32 RecId = 0x19;                 // from the record's start: its ID in this battle
const int SideIds = 12;                 // the IDs of one side: client 0's from 0, client 1's (the other side) from 12
// From the species field: +0x0A ability, +0x0C level, +0x14 status condition
// (0 none, 1 paralysis, 2 sleep, 3 freeze, 4 burn, 5 poison). Seen with a paralysed Litwick.
const u32 RecLevel = 0x0C, RecStatus = 0x14;
// from the species too (PW2Code's battle_mon.h BattleMon: type[2] at +0xF8, statStageParam at +0xFC
// from the record's start): the battle types (Soak, Forest's Curse... included) and the stat
// stages Atk, Def, SpA, SpD, Spe, Acc, Eva (0-12, 6 = unchanged)
const u32 RecTypes = 0xEC, RecStages = 0xF0;
const u32 FoeFrontOffset = 0x30;        // foe's active-Pokemon pointers after ours
const u32 PartyFromIdTable = 0x80, PartySize = 0x1C;
// The engine keeps no Pokemon of Bianca's demo catch: its Purrloin's ID here, and its place (BattleSprites)
const int DemoMon = 0xFE, WildPosition = 1;
const int SpritesShown = 3;             // this many more bottom-screen sprites = a touch screen is up   // PokeCon: BattleParty party[4] before it

// The Bag panel: its four categories (their names, the items whose icons they wear), the items on a page (4 x 3)
const char* const SideCatNames[4] = {"Poké Balls", "HP / PP", "Status", "Battle Items"};
const int SideCatIcon[4] = {4, 17, 27, 57};   // Poke Ball, Potion, Full Heal, X Attack
constexpr int SidePageItems = 12;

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


inline bool BattleCode(u32 a) { return a >= 0x021998C0 && a < 0x021DB000; }   // an address in overlay 167
inline bool KnownHandler(u32 h) { return h == HandlerMain || h == HandlerMoves || h == HandlerBag; }

// `rec` = the species field. `loose` (battles on the engine, for pointers PokeCon itself gives):
// the first move's PP may be above its maximum (up to 64, PP Max's most). The engine writes the
// PP it keeps, which can differ from the game's maximum (a move learned in battle keeps the old
// move's PP; a test party written with too many PP: 2026-11-29, PP 20 on Dragon Claw, 15 max),
// and the strict check then dropped the Pokemon on the field: no HP box, no message, and the
// chooser's record fell back to the run of records (the Pokemon on the bench's moves)
inline bool ValidRecord(NDS* nds, u32 rec, bool loose = false)
{
    u16 species = Rd16(nds, rec), maxHP = Rd16(nds, rec + 2), hp = Rd16(nds, rec + 4);
    // the game's limits (GameData: battle_data.tsv's H line): a record past them is something else
    if (species < 1 || species > GameData::SpeciesCount() || maxHP < 1 || maxHP > 999 || hp > maxHP) return false;
    u16 move = Rd16(nds, rec + RecMoves);
    u8 pp = Rd8(nds, rec + RecMoves + 2), maxPP = Rd8(nds, rec + RecMoves + 3);
    const bool moveOk = move > 0 && move <= GameData::LastMove() && maxPP > 0;
    return moveOk && pp <= (loose ? 64 : maxPP);
}
}

// a battle message with its line breaks as spaces
inline QString FlatText(QString t)
{
    for (QChar& c : t) if (c.unicode() == 0xFFFE || c == QChar('\n')) c = QChar(' ');
    return t;
}

// Where a send-out message's Pokemon names start (a flat message): after "sent out" / "Go! " /
// "withdrew" (the trainer's name before them may hold a species' name: "Old Statue Dialga sent
// out ... Dialga"); 0 for "A wild X appeared!" and the rest.
inline int SendOutNamesFrom(const QString& flat)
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

// a phone's layout: Android, or IRON_PHONE_LAYOUT on a PC (TouchControls.h)
inline bool PhoneLayout() { return TouchControls::PhoneLayout(); }

#endif
