/*
    Duotone battle engine host (engine/ in the Duotone repository: the Rust battle engine,
    linked as libduo_engine_c.a). GPL-3.0, like melonDS.

    The engine decides every battle (docs/BATTLE_ENGINE.md, docs/adr/0001). This file owns the
    one engine of the program: loaded once on a background thread (the data takes ~2.5 s), then
    shared by every battle. The app always links the
    library (CMake refuses to build without it).

    The Battle link's rules (who plays a battle, what is written to the game and when, what a
    give-up becomes, the late Guest) are the engine's since Refactor 5 (duo_link_*, one DuoLink
    per game; docs/BATTLE_ENGINE.md "The Battle link"). The functions below hand the link Game
    memory, the time and the co-op messages, and pass its answers on to the screens.
*/
#pragma once

#include <QJsonObject>
#include <QString>
#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace melonDS { class NDS; }
struct DuoEngine;
struct DuoGameMemory;

namespace IronEngine
{
// true when the engine library is linked into this build

// Starts loading the engine's data on a background thread (once; later calls do nothing).
// dataDir empty = IRON_ENGINE_DATA from the environment, else the build's default folder.
void StartLoading(const QString& dataDir = QString());

// Waits for the load (up to timeoutMs) and says whether the engine is ready.
bool WaitReady(int timeoutMs);

// The game's battle relay (src/code/engine/relay.cpp, mailbox IRONENGN; docs/BATTLE_ENGINE.md
// "Engine 2: the game's relay module"): at every battle's start the game asks whether an engine
// is attached and waits up to 16 frames. Called once per emulated frame: finds the live mailbox
// while the battle code is loaded and answers the question at once.
//   mode 0           = answer "no": the game's own battle code runs, without the 16-frame wait
//   mode 1           = don't answer: a test script on the control port drives the relay itself
//                      (control command engine_relay)
//   mode 2 (default) = battles on the engine (the default since 2026-11-30, the user; the Settings
//                      page / IRON_ENGINE_BATTLES=1 / engine_relay mode 2): answers "yes" when the
//                      engine is loaded and the
//                      battle is one the host can play, then drives the relay every frame; any
//                      other battle (or the engine giving up) goes to the game's own rules
// Battles the host can't play yet (link / co-op battles, triples) and the moments before the
// engine has loaded go to the game's own rules, so nothing is left without a battle.
void Frame(melonDS::NDS* nds);
// The engine once it has loaded, else null (still loading, or it failed): for the other links
// that need its data (the Pocket link's Dex: PocketKeeper::frame).
const DuoEngine* LoadedEngine();
// Game memory as the engine's links use it: read anything, write main RAM only.
DuoGameMemory LinkMemory(melonDS::NDS* nds);
// The NDS is being deleted (EmuInstance, before each `delete nds`): its game's link goes (freed
// once no other thread still holds it). The next Frame with a new NDS starts a new one.
void Forget(melonDS::NDS* nds);
void SetRelayMode(int mode);
// The Settings page's "Battles on the engine" (global config Duotone.EngineBattles, default on
// since 2026-11-30; main.cpp turns an older config's saved "off" on once): on = mode 2 (and the
// engine starts loading), off = mode 0. Applied at start (main.cpp,
// after the config; on Android after the engine's data is copied) and when it's changed;
// IRON_ENGINE_BATTLES in the environment wins (then this does nothing): 1 = the engine, 0 = the
// game's own code.
void UseSetting(bool on);
int RelayMode();
// Engine 12 (the user's decision, 2026-12-01): every player battle runs on the engine. The
// "Game rules" (the game's own battle code) are a developer switch only:
// DevSwitches(): a developer's emulator (IRON_DEV=1 in the environment, or built with
// IRON_DEV_BUILD): the Settings page shows "Battles on the engine" and its saved choice counts;
// otherwise battles are always on the engine (the setting is hidden and ignored).
// Fallback(): IRON_ENGINE_FALLBACK=1: a battle the engine can't take (a layout it doesn't host,
// the engine not loaded, a give-up before command 1) goes to the game's own code as before;
// otherwise it ends as "ran away" at once.
bool DevSwitches();
bool Fallback();
// The battle panel's Mega button: our place 0 / 1 Mega Evolves with its next move (mode 2).
void SetMega(melonDS::NDS* nds, unsigned place, bool on);
// true while the engine is playing a battle (a host is attached), in any game
bool Hosting();
// the held item of our Pokémon of this species in the battle the engine plays in this game (-1 =
// none / not hosting): read live (relay mailbox -> main module -> PokeCon party[0] -> BattleMon
// +0 -> the party Pokémon, block A +2), for the panel's Mega button
int OurHeldItem(melonDS::NDS* nds, unsigned species);
// our Pokémon on the field at place 0 / 1 (the first members of the battle's party list):
// its species and held item, read live through the relay; false when the engine isn't playing
bool OurOnField(melonDS::NDS* nds, unsigned place, unsigned& species, int& item);
// The battle the engine plays in this game: the clients' PokeCon (relay mailbox -> main module
// +0xC8, what the game's screens show; party[c] at +4 + 0x1C c), the player's client (main +0x46C)
// and the battle style (setup +4: 0 single, 1 double, 2 triple, 3 rotation), for the battle panel;
// false when the engine isn't playing a battle in this game
bool ClientPokeCon(melonDS::NDS* nds, unsigned& pokeCon, unsigned& myClient, unsigned& style);
// Engine 7 (docs/BATTLE_ENGINE.md "Engine 7: the panel reads the engine"): the battle panel's
// numbers from this game's battle (duo_link_panel's JSON: the Pokemon on the field as the player
// sees them, each of our moves against each target, the field). Empty = none (not hosted here, a
// guest's game, or still being worked out: a few frames after the choice starts).
std::string PanelJson(melonDS::NDS* nds);
// The Pokemon IDs of the ability pop-ups (server command 0x57) in the queues handed to the game
// since the last call, in order (BattlePanel's ability tabs: which Pokemon a pop-up is for).
std::vector<unsigned char> TakeAbilityPopups(melonDS::NDS* nds);
// The legendaries' affixes that acted on the screen since the last call, in order (duo_link_take_affix_acts):
// a Pokemon's ID in the battle, the affix's id
struct AffixAct { int pokemon = 0, affix = 0; uint32_t changed = 0; bool spent = false; };   // (DuoAffixAct)
std::vector<AffixAct> TakeAffixActs(melonDS::NDS* nds);
// Engine 11 (docs/BATTLE_ENGINE.md): every engine battle's record (setup + seed, every choice, the
// engine's log, the host's notes, the game's view each turn); the last 3 finished and the running
// ones are kept. SaveBattleLogs writes battle-1.json … into a folder (debug reports do; returns the
// count, -1 = error); BattleLogsJson = them all as a JSON array (the control port).
int SaveBattleLogs(const std::string& dir);
std::string BattleLogsJson();
// Engine 9: the battle's Pokemon rarity and affixes as the player may see them (a guest's game: the
// host's view from its side, coop protocol 17) (JSON array of
// {id, rarity 0-4, affixes: [names]}; plain ones left out; a foe's affixes once shown). Empty
// when there's no battle on the engine (or a guest's game: follow-up). Cheap enough each frame.
std::string AffixJson(melonDS::NDS* nds);
// Level sync (Duotone docs/PARTY_TIER.md "Built: branch 4"): the battle's Pokemon IDs whose HP box
// shows the "Synced" mark (above their player's level cap, battling at the cap; never in VS), as a
// JSON array ("[0,6]"); a guest's game: the host's marks from its side. Empty when there's no
// battle on the engine. Cheap enough each frame.
std::string SyncedJson(melonDS::NDS* nds);
// The move a wild Pokemon (by its PID) gave up for the one "Taught by Mew" gave it, in this battle or the
// last one (0: a free slot took that one, or it was taught none).
int MadeRoom(melonDS::NDS* nds, unsigned pid);
// The panel's Mega button for our place as it is now (while the player picks; every frame is
// fine): the numbers are worked out again for the Mega form (Engine 7). The choice itself still
// goes with SetMega.
void SetPanelMega(melonDS::NDS* nds, unsigned place, bool on);
// The engine's mailbox says the game is in its closing (relay state 3 = Ending: the last message
// waits for A / a touch), for the battle panel's tap anywhere
bool Ending(melonDS::NDS* nds);
// The player's bag holds a Key Stone (relay v5 reports none; older relays: true), read at this
// battle's Ask, for the battle panel's Mega button (the host refuses Mega without one too)
bool HasKeyStone(melonDS::NDS* nds);
// The battle's bag (BtlSetup +0x78: 614 x (u16 item, u16 count), the save's), on the engine; else 0.
unsigned BattleBag(melonDS::NDS* nds);
// The battle on the engine is against wild Pokemon (WildSetup), alone or beside the partner. nullopt: not known (yet), and without an engine
std::optional<bool> WildBattle(melonDS::NDS* nds);
// The battle pictures (a/0/7/1) of the trainers in the battle on the engine beside the player: the foe, the
// partner, the second foe; -1 nobody. nullopt: as WildBattle.
std::optional<std::array<int, 3>> BattleTrainers(melonDS::NDS* nds);
// ---- Engine 14: Pick four's team preview screen (docs/BATTLE_ENGINE.md "Engine 14") ----
// A Leader battle on the engine waits at its first wait, before command 1, for the player's four
// (IRON_NO_TEAM_PREVIEW=1 = off: the first four, no screen).
struct PreviewMon
{
    unsigned species = 0, form = 0, level = 0;
    unsigned gender = 2;               // 0 male, 1 female, 2 none
    unsigned item = 0, hp = 0, maxHP = 0;   // ours only (0 for the foe's: a preview doesn't show them)
    unsigned short nick[11] = {};      // ours: the nickname (0 = none), from the party Pokemon
    bool egg = false;                  // an Egg: all the rest is 0 (its species is a secret), it can't be picked
};
struct Preview
{
    int status = 0;                    // 1 = show the screen (the host waits), 2 = the picks are in, 0 = none
    unsigned trainer = 0xFFFFFFFFu;    // the foe (trainer id: battle_data.tsv N lines give "Leader Cheren")
    unsigned style = 1;                // setup +4: 0 single (one lead), 1 double (two)
    unsigned pick = 0, ourCount = 0, theirCount = 0;
    PreviewMon ours[6], theirs[6];     // party order
    int lastSend = -1;                 // the last picks' answer: 1 taken, 0 refused, -1 none yet
    QString error;                     // why the picks were refused
    QString title;                     // a VS battle (Engine 5): the other player's name, in place of the trainer's
};
// The team preview of the battle the engine plays in this game (any thread): true while the
// screen should show (status 1)
// --- Engine 5: battles together and VS battles on the Host's engine (docs/BATTLE_ENGINE.md
// "Engine 5"). The co-op session (IronCoop.cpp CoopSession) decides; this file runs the battle:
// the game that started it hosts (its own relay driven as in Engine 2, the guest's requests sent
// as pieces), the other is the guest (its relay driven by the host's requests, no engine of its
// own); the link runs either. A VS battle is always hosted by the room's host.
// SetShared: the next battle this game asks about is that shared battle (`host`: we run the
// engine; kind 0 together, 1 VS). Forgotten after ~30 s without a battle (it never came).
// `partner`: the other player as their game said it over co-op (CoopSession::partnerInfo).
struct SharedPartner
{
    QString name;              // their name (the VS team preview's title)
    bool panel = false;        // their game takes / sends battle panel numbers (coop protocol 16's
                               // `engine` `panel`, Engine 7): the host works the guest's numbers out
    bool affixes = false;      // ... the host's affix view and wild rolls (protocol 17, Engine 9)
    int levelCap = 0;          // their level cap (protocol 22's `engine` `level_cap`: 1-100, 0 = not
    bool levelCapOff = false;  // said) and "level cap off": a battle together we host syncs their
                               // Pokemon above it (level sync, docs/COOP.md "The partner's level cap")
};
void SetShared(melonDS::NDS* nds, unsigned battle, bool host, int kind, bool level50, const SharedPartner& partner);
bool Receive(melonDS::NDS* nds, unsigned battle, const char* body);   // one piece from the other game; false = not a battle known here (yet)
void RefuseShared(melonDS::NDS* nds, unsigned battle);   // a shared battle our game was to host won't start: the other game's ends too
// the pieces for the other game since the last call, in order
std::vector<std::pair<unsigned, std::string>> TakeOutgoing(melonDS::NDS* nds);   // (battle number, piece)
void GuestAway(melonDS::NDS* nds, bool away);        // host: the guest's connection dropped / a connection is new (gone unless it resumes in 10 s)
void GuestGone(melonDS::NDS* nds);                   // host: the guest left for good (its Pokemon idle)
void Abandon(melonDS::NDS* nds);                     // host: our game left the room: ran away on both
void Resume(melonDS::NDS* nds);                      // guest: our connection is back
void HostGone(melonDS::NDS* nds);                    // guest: the host left: ran away here
// the shared battle running (or pending) on this game: 0 none, else its number; role 1 host, 2 guest
unsigned SharedBattle(melonDS::NDS* nds, int* role = nullptr, int* kind = nullptr);
// our relay waits for the other game (we answered, nothing came for a while): the panel says so
bool WaitingForPartner(melonDS::NDS* nds);
// a VS battle's winner from our side: 1 we won, 0 we lost, -1 a draw, -2 not known
int SharedWinner(melonDS::NDS* nds);
// for the control port: the engine side of a shared battle (role, battle, inbox, outbox, winner)
QJsonObject SharedState(melonDS::NDS* nds);
bool TeamPreview(melonDS::NDS* nds, Preview& out);
// The player's picks: party places 0-5 in pick order, leads first (any thread; handed to the
// host on the next emulated frame, before it steps)
void SendTeamPreview(melonDS::NDS* nds, const std::vector<unsigned char>& picks);

// ---- Dungeon runs (Duotone docs/DUNGEON_REVAMP.md "Built: run-roll"; RunLink.h carries them) ----
// The run that is on in this game (record 4: its dungeon id, 0 = none, and its Rolls' `count` codes,
// four a Roll, list << 12 | id), for every battle from the next one on: a battle in the dungeon's rooms plays
// with them all (the engine's host decides: never a VS battle). `own` false: the co-op partner's run, which
// the player is beside without one of their own; its battles hold no loot. Hand it in whenever it changes.
// (returns the link it went to: LinkGeneration's number)
unsigned SetRun(melonDS::NDS* nds, unsigned dungeon, const unsigned short* codes, int count, bool own);
// Which engine link this game has: a number new for each link made (one is made again after
// Forget, e.g. on a console-type change), 0 = none yet. RunLink hands the run to a new one.
unsigned LinkGeneration(melonDS::NDS* nds);
// Whether the battle hosted here is a run's whose roll refuses every Bag item but a Poke Ball (No
// Medicine, Q8; the engine's host decides). Whether a ball can be thrown now is the game's own
// answer (the direct controls' canBall): the battle panel puts the two together.
bool RunRefusesItems(melonDS::NDS* nds);
// Whether a battle together's one Mega Evolution is the partner's (picked first this turn, or
// used): our Mega button is off. Never in any other battle.
bool MegaTaken(melonDS::NDS* nds);
// Whether the battle whose code is loaded was a shared one that ended before its first turn was played here
// (the partner declined it or left): it ends as ran away, and the message box says why.
bool CalledOff(melonDS::NDS* nds);
// A run battle's drops the engine's host left to the run instead of putting them in the Bag
// (Duotone's docs/DUNGEON_REVAMP.md "Built: run-loot", "Built: run-share"), oldest first, each taken
// once. RunLink hands them to the game.
struct RunFind
{
    unsigned short item = 0, count = 0;
    bool kept = false;   // the player's at once; else held until the boss is beaten
};
std::vector<RunFind> TakeRunFinds(melonDS::NDS* nds);
// The engine's draw for Roll `index` of a run in a dungeon (duo_run_draw: from the run's seed, the
// same seed and index the same Roll) into out[4]: how many effects, -1 = the dungeon has no run effects (out zeroed). Any thread: the
// lists are the engine's data, no battle or loaded engine needed.
int RunDraw(unsigned dungeon, unsigned long long seed, unsigned index, unsigned short out[4]);
// What the run card and badge show for a run's Rolls (`count` codes, four a Roll; duo_run_view):
// {"dungeon", "fixed", "effects", "words"}.
QJsonObject RunView(unsigned dungeon, const unsigned short* codes, int count);
// The notice for the dungeons a new badge opened again (IRONRUNS `reopened`; duo_run_open_again): "" = none.
std::string RunOpenAgain(unsigned reopened);

// The live mailbox's address in the first game (0 = none found in this battle).
unsigned RelayMailbox();

// Runs a short Mega Evolution battle on the engine and reports what happened (for the control
// port's `engine_selftest`): ok, load_ms, battle_ms, turns, mega, log_lines, error.
// Blocks: call it off the emulator thread.
QJsonObject SelfTest();
}
