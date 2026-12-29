/*
    Duotone: GameFacts, what the game is doing, as every App screen sees it (GPL-3.0, same as
    melonDS). Refactor 6b (card bw2l5rzc; design docs/handover/2026-12-08-refactor-6b-design.md
    section 2): filled by the App shell (AppShell, AppShell.h) once a frame, read under its lock.
*/
#ifndef GAMEFACTS_H
#define GAMEFACTS_H

#include "types.h"

// What the game is doing, as every App screen sees it (Refactor 6b, card bw2l5rzc; design
// docs/handover/2026-12-08-refactor-6b-design.md section 2). The shell fills it once a frame on the
// emulator thread from the battle's read and its own (the field event, the new-game settings), and
// every reader holds the shell's lock. inBattle / battleLoaded are copies of the battle's snapshot
// (BattlePanel::State), stored with it, so the two never disagree.
enum class GameScene
{
    Other,              // none of the below (the title, a menu screen's game, the intro ...)
    Field,              // on a map outside battle
    StarterScene,       // Bianca's starter scene: the window shows the bottom screen, nothing over it
    BattleIntro,        // the battle's code runs but its menu doesn't exist yet: Pokemon sent out
    Battle,             // a battle with its menu
    BattleGameScreen    // the game's own Bag / Pokemon screen in battle: nothing of ours over it
};
// The scene as one word (crash reports: CrashGuard::SetScene, Duotone docs/CRASH_REPORTS.md).
inline const char* SceneWord(GameScene s)
{
    switch (s)
    {
    case GameScene::Field: return "field";
    case GameScene::StarterScene: return "starter-scene";
    case GameScene::BattleIntro: return "battle-intro";
    case GameScene::Battle: return "battle";
    case GameScene::BattleGameScreen: return "battle-game-screen";
    default: return "other";
    }
}
struct GameFacts
{
    GameScene scene = GameScene::Other;
    bool inBattle = false;              // the battle's menu exists (State::inBattle)
    bool battleLoaded = false;          // the battle's code is loaded, also before its menu (State::battleLoaded)
    bool field = false;                 // on a map outside battle (not in a battle, not the catch card)
    bool fieldEvent = true;             // a field event runs now (or not on the map): IronStick's context
    melonDS::u16 gameSettings = 0;      // this save's new-game settings (story variable 0x4066; 0 = all on)
    int levelCap = 0;                   // the game's level cap now (IronLevelCap() through IRONCOOP v12: 100 = none, 0 = not known)
    // a scene of ours that goes on in other maps hides place names while it runs (story variable
    // 0x407F, set and cleared by Duotone's zz_npcs.add_scene; the game's band hides itself): our
    // banners, the partner toast and the route Pokedex wait (Duotone card rt3xt7az). Read whenever
    // there is a player state (a battle too), false without one
    bool placeNamesHidden = false;
    // Two of the app's own moments every screen may need (the shell keeps them current where they
    // change: AppShell::noteScreenFacts)
    bool seasonCard = false;            // the place banner's season card is up (PlaceBanner.h)
    bool dungeonTitle = false;          // the new look: a dungeon's title is up or about to be; the effects card waits (PlaceBanner.h)
    bool training = false;              // stat training is open (StatTraining.h)
    bool naming = false;                // a name screen is up (TextUI::namingUp: the player's, Hugh's, a nickname)
    bool boxAtFoot = false;             // the new look has a box along the foot (TextUI::boxAtFoot), or had and its event still runs
    bool rosa = false;                  // the save's player is Rosa (the save's player block +0x21: cards' colours)
    bool coop = false;                  // a co-op session is on (CoopSession: not Off)
    bool devRoom = false;               // in one of the dev rooms (isDevRoomZone)
};

#endif
