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
#include "TouchFrame.h"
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

void BattlePanel::frame(EmuInstance* inst, NDS* nds, const std::string& romDir)
{
    this->inst = inst;
    IronFx::Tick();   // the screen effects' clock: one emulated frame
    // quick start (LoadingScreen.h): decided once, when the game has just been loaded, with the
    // settings read once here too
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
        loadingScreen.begin(inst->ironHasSave && skipTitle && !getenv("IRON_NO_QUICKSTART"));
        bannerQuickWas = loadingScreen.up();   // (its end: the season card, PlaceBanner.h)
        if (loadingScreen.up()) IronDebug::Event(inst->getInstanceID(), "panel", "quick start: continuing the save");
        printf("Duotone: quick start %s (save %s)\n", loadingScreen.up() ? "on" : "off", inst->ironHasSave ? "has a game" : "empty");
    }
    if (!loaded && !romDir.empty())
    {
        loaded = true;
        const char* hold = getenv("IRON_ABILITY_HOLD");
        abHold = hold && hold[0] == '1';
        GameData::Open(romDir);   // the game data reader's tables for every screen (GameData.h)
        std::lock_guard<std::mutex> lock(mutex);
        // the areas seen belong to the save: route_dex_seen.txt for the first window's slot 1, else
        // route_dex_seen.slot<n>.2.txt etc. (SaveSelect.h)
        routeDex.setSaveFile(romDir + "/route_dex_seen" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
        placeBanner.setSeasonFile(romDir + "/place_season" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
        textUI.setFontDir(romDir + "/../assets");   // Duotone assets/: the pixel font
        fontDir = romDir + "/../assets";
        tests.load(romDir);   // Test battles' list (TestBattles.h)
        dataDir = romDir;
        IronFx::SetShaderDir(romDir + "/../shaders");   // the shared shaders (shaders/README.md)
        // co-op settings: coop.txt, and coop.2.txt for a second player in this melonDS
        coopFile = romDir + (inst && inst->getInstanceID() > 0 ? "/coop." + std::to_string(inst->getInstanceID() + 1) + ".txt" : "/coop.txt");
        IronDebug::SetReportDir(romDir + "/debug");   // problem reports (IronDebug.h)
        coop.debugId = inst ? inst->getInstanceID() : 0;
    }
    if (const uint32_t gen = duo_data_generation(); gen != dataGeneration)
    {
        // the reader's tables were (re)loaded: the route Pokedex's areas and encounters come from them
        std::lock_guard<std::mutex> lock(mutex);
        dataGeneration = gen;
        routeDex.sync();
    }

    {
        // Pick four (Engine 14): the team preview screen while the engine's host waits for our four
        std::lock_guard<std::mutex> lock(mutex);
        teamPreview.load(romDir);
        if (teamPreview.update(nds)) stateVersion++;
        // the game waits at power-on (and after any reset) for the app to say it's here (src/code/save/app_check.cpp)
        appSignal.update(nds);
        // the new-game setup page: the game waits before the introduction (src/code/save/new_game.cpp)
        if (newGame.update(nds, routeDex.inField())) stateVersion++;
        // Duotone's menu screens (MenuScreens.h): the game's X menu asks, we attach and draw ours
        menus.load(romDir);
        // the Options screen (MenuOptions.cpp) changes Duotone's settings with this page's code
        if (!MenuOptionsBridge::change)
            MenuOptionsBridge::change = [this](int tab, int row, int dir) { applySetting(tab, row, dir); };
        if (!settingsPage.change) settingsPage.change = [this](int tab, int row, int dir) { applySetting(tab, row, dir); };
        if (!tests.wild)
        {
            tests.wild = [this](u16 packed, bool mine) { coop.requestTestWild(packed, 30, mine); };
            tests.started = [this]() { roundMenu.close(); };
        }
        if (!roundMenu.activate)
        {
            roundMenu.activate = [this](int item) { menuActivate(item); };
            roundMenu.situation = [this]() { return RoundMenu::Situation{state.inBattle, tests.fighting()}; };
        }
        if (!levelUp.name)
        {
            levelUp.name = [this](u16 species, const u16* nick) { return displayName(species, nick); };
            levelUp.nickname = [this](NDS* n, u32 bm, u16 out[11]) { readNickname(n, bm, out); };
        }
        if (!coopPage.config) coopPage.config = [this](std::string& address, std::string& name) { coopConfig(address, name); };
        if (!coopPage.pasteLater)   // (the clipboard is the GUI thread's: read there, never waited for: that could deadlock with a paint)
            coopPage.pasteLater = [this]() {
                QMetaObject::invokeMethod(qApp, [this]() {
                    const QString text = QGuiApplication::clipboard()->text();
                    std::lock_guard<std::mutex> lock(mutex);
                    coopPage.paste(text);
                    stateVersion++;
                }, Qt::QueuedConnection);
            };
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
    dirc.find(nds, Rd32(nds, HandlerMain & ~1u) == HandlerMainCode, directOn);   // the direct controls' mailbox (DirectMailbox.h)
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
                DuoItemFacts f;
                if (!duo_data_item(item, &f)) continue;
                for (int c = 0; c < 4; c++)
                    if ((f.pockets & bits[c]) && s.bagCount[c] < 60) s.bag[c][s.bagCount[c]++] = {item, count};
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
            if (s.mode == Actions && dirc.addr() && s.sub == SubMainReady && Rd8(nds, dirc.addr() + Dirc::OffWaiting))
            {
                s.canBack = Rd8(nds, dirc.addr() + Dirc::OffCanBack) != 0;
                s.pokeIdx = Rd8(nds, dirc.addr() + Dirc::OffPokeIdx);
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
                if (DuoMon pm; GameData::Record(nds, pk, pm)) item = pm.item;
                form = Rd8(nds, bm + 0x141);   // (BattleMon +0x141: the form; Mega = the stone's form)
            }
            u16 megaSpecies = 0;
            u8 megaForm = 0;
            const bool stone = item > 0 && item <= 0xFFFF && duo_data_mega(u16(item), &megaSpecies, &megaForm);
            s.canMega = s.mode == Moves && !s.triple && !megaUsed && engineMons && IronEngine::HasKeyStone(nds)
                        && stone && megaSpecies == int(fieldSpecies) && form != megaForm;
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
    if (s.inBattle != state.inBattle || (!s.field && !s.inBattle)) roundMenu.close();
    if (!s.field) { settingsPage.close(); coopPage.close(); tests.close(); }
    // quick start: the loading screen until we've been on the map a moment, or 90 s of game time
    if (loadingScreen.step(s.field && !s.inBattle && routeDex.inField(), s.inBattle))
    {
        // the cover fades out (its paint), the sound fades in from silence
        if (inst) inst->ironFadeInStart = QDateTime::currentMSecsSinceEpoch();
        stateVersion++;
        const char* why = loadingScreen.endedOnMap() ? "on the map" : "gave up";
        IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "quick start: %s after %d frames", why, loadingScreen.frames());
        printf("Duotone: quick start %s after %d frames\n", why, loadingScreen.frames());
    }
    // Test battles (TestBattles.h): their fast start, "End test battle", the list coming back,
    // "As mine"'s lead, the tick once a test battle is over
    {
        const u32 testVer = tests.version();
        TestBattles::Frame tf;
        tf.field = s.field;
        tf.inBattle = s.inBattle;
        tf.menuReady = s.mode == Actions && s.sub == 4;
        int slot = 0;
        for (int k : {0, 1, int(FoeCentre)})
            tf.foes[slot++] = {s.targets[k].valid, int(s.targets[k].species), int(s.targets[k].hp)};
        tf.mayReopen = !roundMenu.isOpen() && !training.active() && !routeDex.active();
        tf.instance = inst ? inst->getInstanceID() : 0;
        tests.frame(nds, tf);
        if (tests.version() != testVer) stateVersion++;
        // "End test battle": Run at every menu, A through every message, at full speed, until
        // we're back on the map (a failed escape just runs again next turn)
        if (tests.ending() && s.inBattle && requests.empty())
        {
            if (s.mode == Actions && s.sub == 4) requests.push_back(s.canBack ? ReqBack : ReqAction + 3);   // Run (from the first Pokemon)
            else if (s.mode == Moves || s.mode == Targets) requests.push_back(ReqBack);
            else if (s.mode == Hidden && s.showMessage && tapA == 0) { tapA = 4; tapAOnMessage = true; tapAMsg = MessageHash(s); }
        }
    }
    // timed notes: redrawn once when their time is up, to take them away (nothing else would:
    // the rule at pictureChanges)
    if (reportNote.expire()) stateVersion++;
    if (ffHintUntil && QDateTime::currentMSecsSinceEpoch() >= ffHintUntil) { ffHintUntil = 0; stateVersion++; }   // the >> hint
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
    // the level-up card (LevelUpCard.h): our party's levels, the game's box hidden (after the text overlay's rects)
    if (levelUp.frame(nds, s.inBattle || s.battleLoaded, mbPokeCon ? mbPokeCon + 4 + PartySize * mbMyClient : 0, inst ? inst->getInstanceID() : 0))
        stateVersion++;
    {
        // the place-name banners (PlaceBanner.h): follow the game's band, cut it out (after the
        // text overlay's and the level-up card's rects), the season card after a quick start
        PlaceBanner::Frame bf;
        bf.field = s.field && !s.inBattle;
        bf.playerState = bf.field ? routeDex.playerState(nds) : 0;
        bf.rosa = playerSex == 1;
        bf.phone = PhoneLayout();
        bf.quickStartDone = bannerQuickWas && !loadingScreen.up() && bf.field;
        if (!loadingScreen.up()) bannerQuickWas = false;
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
                   || settingsPage.isOpen() || roundMenu.isOpen() || tests.isOpen() || coopPage.isOpen() || vsPrompt.shown();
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
        // the animated selection (real time, ~30 fps redraws while one was drawn in the last 0.25 s):
        // its own tick, so the OpenGL view repaints only the rim's rect (PartSelection)
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (MenuStyle::Selection().animated && now - MenuStyle::Selection().drawnAt.load() < 250 && now - selBumpAt >= 33)
        { selBumpAt = now; selTick++; }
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
        const bool wantFind = coopPage.wantsFinder()
                              || MenuGadgets::WantsFinder();   // (the C-Gear's page counts the games nearby)
        if (wantFind != coop.finding()) { if (wantFind) coop.findStart(); else coop.findStop(); }
    }
    coop.frame(nds, s.field ? routeDex.playerState(nds) : 0);
    // the gadget screens' co-op facts (the C-Gear's status, the Pal Pad's partners: MenuGadgets.h)
    if (!dataDir.empty()) MenuGadgets::CoopFeed(coop, dataDir + "/coop_partners" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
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
            if (vsPrompt.set(show, text)) stateVersion++;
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
        // the title screen (TitleScreen.h): its bottom screen, in the window's shape like Bianca's scene
        bool title = !s.inBattle && !s.battleLoaded && !opening && titleScreen.read(AppReader(nds, nullptr));
        if (title && !titleScreen.up()) { overlayRequest = +2; titleScreen.setUp(true); stateVersion++; }
        else if (!title && titleScreen.up()) { overlayRequest = -1; titleScreen.setUp(false); stateVersion++; }
        if (titleScreen.animating()) stateVersion++;   // "PRESS START" pulses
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
    if (!script.empty()) { if (++requestHeld > 150) { requests.clear(); requestHeld = 0; } }
    else
    {
        requestHeld = 0;
        while (!requests.empty()) { int r = requests.front(); requests.pop_front(); handle(r); }
    }
    dirc.write(nds, inst ? inst->getInstanceID() : 0);   // the direct controls' answers waiting
    runScript(inst, nds);
    if (!s.inBattle) { sidePanel = 0; drive.clear(); driveHidden = false; sideUseItem = 0; playerSex = -1; }
    else if (script.empty()) runDrive(inst, nds, s);
}

void BattlePanel::toggleTraining()
{
    std::lock_guard<std::mutex> lock(mutex);
    roundMenu.close();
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
    roundMenu.close();
    if (menus.localShown()) { menus.closeLocal(); stateVersion++; return; }   // (P again closes our page)
    routeDex.requestToggle();
}

void BattlePanel::openTownMap(bool fly)
{
    std::lock_guard<std::mutex> lock(mutex);
    roundMenu.close();
    if (menus.localShown()) { menus.closeLocal(); stateVersion++; return; }
    townMapReq = fly ? 2 : 1;
}

void BattlePanel::toggleTestBattles()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (state.inBattle && tests.fighting()) { endTestBattle(); return; }   // in a test battle: end it
    if (tests.isOpen()) tests.close();
    else
    {
        if (!state.field || training.active() || routeDex.active()) return;   // on the map only
        roundMenu.close();
        tests.reopen();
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
    roundMenu.setOpen(!roundMenu.isOpen());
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
    roundMenu.close();
    xPressFrames = 4;
    stateVersion++;
}

// --- the settings' effects (the Settings page: SettingsPage.h; Options: MenuOptions.cpp) -------

// A Settings row changed (tab, row as the page shows them; dir -1 / +1, toggles flip either way):
// the global config written and saved, and the parts that read it told
void BattlePanel::applySetting(int tab, int row, int dir)
{
    if (!inst) return;
    auto& cfg = inst->getGlobalConfig();
    if (tab == 0)   // volumes
    {
        static const char* keys[3] = {"Duotone.MasterVolume", "Duotone.MusicVolume", "Duotone.EffectsVolume"};
        int v = std::clamp(cfg.GetInt(keys[row]) + dir * 10, 0, 100);
        cfg.SetInt(keys[row], v);
        inst->applyIronVolumes();
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 4)   // More: actions (the page closes for the ones that need the map / the screen)
    {
        switch (row)
        {
        case 0: saveReport("the player picked Debug report (Settings)"); break;
        case 1: saveBattleLog(); break;
        case 2:   // Credits & licences: our menu screen 51 (MenuCredits.cpp) on the map, else the old page (SpriteCredits.h)
            if (state.field && !state.inBattle && menus.isEnabled() && menus.openLocal(51)) settingsPage.close();
            else settingsPage.showCredits();
            break;
#ifndef IRON_RELEASE
        case 3: if (!state.field || state.inBattle) return; settingsPage.close(); tests.reopen(); break;
        case 4: if (!state.field || state.inBattle) return; settingsPage.close(); devRoom(!isDevRoomZone(routeDex.zone())); break;
        case 5: settingsPage.close(); captureFrames(); break;
#endif
        default: return;
        }
        stateVersion++;
        return;
    }
    if (tab == 3)   // Controls (IronStick.h, docs/CONTROLLER.md)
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
        case SettingsPage::ControlsTouchRow: st.touchStick = (st.touchStick + (dir < 0 ? 2 : 1)) % 3; break;   // D-pad / stick / stick that stays put
        case SettingsPage::ControlsTouchRow + 1: st.touchLook ^= 1; break;
        default: return;
        }
        IronStick::Save(cfg, st);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == 2)   // direct battle controls (docs/BATTLE_PANEL_DIRECT.md)
    {
        directOn = !cfg.GetBool("Duotone.DirectBattle");
        cfg.SetBool("Duotone.DirectBattle", directOn);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == 3)   // the HP boxes' size: Auto, Small, Normal, Large, Extra large
    {
        hpBoxSize = (std::clamp(cfg.GetInt("Duotone.HpBoxSize"), 0, 4) + (dir < 0 ? 4 : 1)) % 5;
        cfg.SetInt("Duotone.HpBoxSize", hpBoxSize);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == 4)   // hold a sprite to see its artists (SpriteCredits.h)
    {
        const bool on = !cfg.GetBool("Duotone.SpriteCredits");
        cfg.SetBool("Duotone.SpriteCredits", on);
        SpriteCredits::HoldEnabled() = on;
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == 5)   // the field popups: Yes / No, lists, the item card, the heal note (FieldPopups.h)
    {
        const bool on = !cfg.GetBool("Duotone.FieldPopups");
        cfg.SetBool("Duotone.FieldPopups", on);
        textUI.popups().setOn(on);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == 6)   // battles on the engine (developers only: IronEngine::DevSwitches)
    {
        const bool on = !cfg.GetBool("Duotone.EngineBattles");
        cfg.SetBool("Duotone.EngineBattles", on);
        IronEngine::UseSetting(on);   // from the next battle on
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == 1)   // battles: targets next to the circle (else on the HP boxes)
    {
        targetsByCircle = !cfg.GetBool("Duotone.TargetsByCircle");
        cfg.SetBool("Duotone.TargetsByCircle", targetsByCircle);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2)   // Skip the title
    {
        cfg.SetBool("Duotone.SkipTitle", !cfg.GetBool("Duotone.SkipTitle"));
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (row == SettingsPage::FxRow + 3)   // Duotone place banners (PlaceBanner.h); off = the game's own band
    {
        const bool on = !cfg.GetBool("Duotone.PlaceBanners");
        cfg.SetBool("Duotone.PlaceBanners", on);
        placeBanner.setEnabled(on);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (row == SettingsPage::FxRow + 1 || row == SettingsPage::FxRow + 2)   // the selection: animated / Classic colours (MenuStyle::Selection)
    {
        const char* key = row == SettingsPage::FxRow + 1 ? "Duotone.AnimatedSelection" : "Duotone.SelectionClassic";
        const bool on = !cfg.GetBool(key);
        cfg.SetBool(key, on);
        (row == SettingsPage::FxRow + 1 ? MenuStyle::Selection().animated : MenuStyle::Selection().classic) = on;
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (row == SettingsPage::FxRow)   // Battle effects (IronFx.h: the Mega Evolution burst)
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

// On a phone (or with IRON_PHONE_LAYOUT on a PC) the full-window panels (Test battles, Video
// settings, Co-op; the route Pokedex does the same) sit in the middle: 70% of the width, with a
// margin above and below (user, 2026-11-25: "centred, not stretched out")
// Our own type symbols in our battle UI (the move pills, the held move's details, the target
// circle, the upright move line): PanelStyle::TypeSymbols() (shared with the summary since
// 2026-12-03; IRON_TYPE_SYMBOLS=0 shows the game's icons)


using PanelStyle::PhoneCard;   // (the full-window panels on a phone: PanelStyle.h)

// --- the remote control for tests (IronControl.h) --------------------------------------------

// The analog stick / fast forward's movement (IronStick.h): on the map and free to walk (no field
// event: menus, talks, scripts; none of our panels or screens up), stat training's games (they
// want the D-pad as it is), or anything else (menus, battles: a held direction repeats in real time)
BattlePanel::MoveCtx BattlePanel::moveContext(NDS* nds)
{
    std::lock_guard<std::mutex> lock(mutex);
    MoveCtx m;
    if (loadingScreen.up() || training.active()) { m.context = 2; return m; }
    // (the PC's feature menu leaves the buttons to the game: walking stays walking under it)
    const bool ours = menus.shown() || (roundMenu.isOpen() && PhoneLayout()) || settingsPage.isOpen() || tests.isOpen() || coopPage.isOpen() || routeDex.active() || newGame.shown()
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

QString BattlePanel::biancaControl(const QJsonObject& c)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (c.contains("champion_any")) champDemo.setAnyBattle(c["champion_any"].toBool());
    return story.deckControl(c);
}

QString BattlePanel::beatenControl(const QJsonObject& c)
{
    std::lock_guard<std::mutex> lock(mutex);
    return story.beatenControl(c);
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
                                       {"ether_member", directEtherMember}, {"ask", int(dirc.ask)}, {"sent", int(dirc.sent)},
                                       {"field", dirc.fieldState()},
                                       {"target_ids", [&] { QJsonArray f; for (int i = 0; i < Targets6; i++)
                                           f.append(QJsonArray{state.targets[i].valid, QString::number(state.targets[i].ptr, 16), int(state.targets[i].id)}); return f; }()}};
    }
    if (const u32 mb = dirc.addr())   // what direct.cpp saw (debugging)
        o["direct_mb"] = QJsonObject{{"addr", QString::number(mb, 16)}, {"enabled", int(Rd32(nds, mb + Dirc::OffEnabled))},
                                     {"ask", int(Rd32(nds, mb + Dirc::OffAsk))}, {"done", int(Rd32(nds, mb + Dirc::OffDone))},
                                     {"waiting", int(Rd8(nds, mb + Dirc::OffWaiting))}, {"repl_ask", int(Rd32(nds, mb + Dirc::OffReplAsk))},
                                     {"repl_waiting", int(Rd8(nds, mb + Dirc::OffReplWaiting))}, {"repl_calls", int(Rd32(nds, mb + Dirc::OffReplCalls))},
                                     {"repl_cmd", int(Rd8(nds, mb + Dirc::OffReplCmd))}, {"ball_why", int(Rd8(nds, mb + Dirc::OffBallWhy))}};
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
        o["levelup"] = levelUp.state();   // (LevelUpCard.h)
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
            const std::optional<MoveInfo> it = moveOf(m.id);
            moves.append(m.id ? QString::fromStdString(it ? it->name : std::to_string(m.id)) : QString());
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
                   {"room", QString::fromStdString(cs.room)}, {"host", cs.host},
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
    // 3 refused (our game), 4 refused (theirs)) and the player's message
    co["together_route"] = coop.togetherRoute();
    co["together_message"] = QString::fromStdString(coop.togetherMessage());
    {
        CoopSession::VsAsk vs = coop.incomingVs();
        co["vs_incoming"] = vs.pending ? QString::fromStdString(vs.name) : QString();
        co["vs_asked"] = coop.vsAsked();
    }
    o["engine"] = IronEngine::SharedState(nds);
    o["vs_prompt"] = vsPrompt.state();   // (VsPrompt.h)
    o["report_note"] = reportNote.state();   // (ReportNote.h)
    o["tests"] = tests.state();   // Test battles (TestBattles.h)
    o["vs"] = state.vs;
    o["waiting_partner"] = state.waitingPartner;
    QJsonArray toasts;
    for (const CoopSession::Toast& t : cs.toasts) toasts.append(QString::fromStdString(t.text));
    co["toasts"] = toasts;
    o["coop"] = co;
    o["coop_page_open"] = coopPage.isOpen();
    o["place_banner"] = placeBanner.state();   // the place banners (PlaceBanner.h; tools/debug/banners.py)
    o["settings_page"] = settingsPage.state();   // where its rows and Close were painted (SettingsPage.h; tools/debug/app_shots.py)
    {
        // the feature menu: where its button, tiles / rows and Close were painted (window pixels:
        // a test taps them with panel_click + panel_release)
        // (RoundMenu::state: open, button, close, card, cursor, scroll, max_scroll, items)
        QJsonObject fm = roundMenu.state();
        const QJsonObject pages{{"phone", PhoneLayout()},
                       {"settings_open", settingsPage.isOpen()}, {"test_open", tests.isOpen()},
                       // Engine 12: the Settings page's tab and its row count (the Game tab has 3 rows
                       // only for a developer: "Battles on the engine")
                       {"settings_tab", settingsPage.tab()}, {"settings_rows", settingsPage.rowCount()}, {"settings_cursor", settingsPage.cursor()},
                       {"engine_setting_shown", IronEngine::DevSwitches()},
                       {"settings_more_rows", SettingsPage::MoreRows},
                       // the fold (docs/MENUS.md): the X menu's Duotone row opens these
                       {"training_open", training.active()}, {"route_dex_open", routeDex.active()}, {"coop_open", coopPage.isOpen()}};
        for (auto it = pages.begin(); it != pages.end(); ++it) fm[it.key()] = it.value();
        o["feature_menu"] = fm;
    }
    o["coop_view"] = coopPage.pageView();
    o["coop_addr"] = coopPage.typedAddress();   // (the address keypad: what's typed / pasted)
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
        o["coop_items"] = coopPage.itemsJson();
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
                                     {"line_w", lw}, {"style", m.style}, {"text", m.text}, {"more", m.more}});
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
        sc["page_open"] = settingsPage.creditsShown();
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
    o["title"] = titleScreen.state();       // the title screen (TitleScreen.h)
    o["loading"] = loadingScreen.state();   // the quick start's loading screen (LoadingScreen.h)
    QJsonObject bianca = story.deckState();   // Bianca's lesson (BiancaLesson.h, screen 96; StoryPages.h)
    bianca["champion"] = champDemo.state();
    bianca["ask"] = textUI.popups().state()["ask"];
    o["bianca"] = bianca;
    o["beaten"] = story.beatenState();   // "beaten for now" (screen 95; StoryPages.h)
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
        const QString err = coopPage.choose(c["label"].toString());
        stateVersion++;
        return err;
    }
    else if (action == "page")   // tests: the co-op page, at a view (0 main, 1 code, 2 games nearby, 3 address)
    {
        coopPage.setPage(!c.contains("open") || c["open"].toBool(), c["view"].toInt(0));
        stateVersion++;
    }
    else if (action == "join") coop.join(address, name, c["code"].toString().toUpper().toStdString());
    else if (action == "leave") coop.leave();
    else if (action == "paste_text") coopPage.paste(c["text"].toString());   // tests: Paste with this as the clipboard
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
    reportNote.show(dir.empty() ? "Couldn't save the report" : "Report saved", !dir.empty(), 2500);
    stateVersion++;
}

void BattlePanel::captureFrames()
{
    IronControl::Capture(120);   // 2 s
    reportNote.show("Capturing 2 s of frames...", true, 2500);
    stateVersion++;
}

void BattlePanel::noteFrames(bool ok, int frames, const std::string& dir)
{
    std::lock_guard<std::mutex> lock(mutex);
    const bool video = dir.size() > 4 && dir.compare(dir.size() - 4, 4, ".mp4") == 0;   // a recording (F9)
    reportNote.show(video ? QString("Video saved (%1 s)").arg(frames / 30.0, 0, 'f', 1)
                          : ok ? QString("Saved %1 frames").arg(frames) : QString("Couldn't save the frames"), ok, 4000);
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
        reportNote.show("Recording video: F9 again to stop", true, 2500);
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
        if (coopPage.typeKey(text, qtKey)) { stateVersion++; return true; }   // the co-op page: the room code, the address
    }
    return textUI.typeKey(text, qtKey);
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
    if (loadingScreen.up())   // quick start: the loading screen presses A (LoadingScreen::drive)
    {
        routeDex.update(nds, 0xFFF, state.inBattle);   // (tracks the zone: how it knows we're on the map)
        loadingScreen.drive(mask, routeDex.inField());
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
    {
        // the story's once-per-save pages (StoryPages.h): "You've beaten Duotone - for now!" after
        // Cheren (screen 95), Bianca's tier deck after her lesson (screen 96)
        StoryPages::Field f;
        f.playerState = (state.field && !state.inBattle) ? routeDex.playerState(nds) : 0;
        f.free = !fieldEventNow && !menus.busy() && !training.active() && !settingsPage.isOpen() && !roundMenu.isOpen() && !tests.isOpen() && !loadingScreen.up();
        f.zone = routeDex.zone();
        f.devRoom = isDevRoomZone(f.zone);
        f.affixes = !(gameSettings & NewGameSetup::NoAffixes);
        if (story.frame(nds, f, menus)) stateVersion++;
    }
    if (creditsWant > 0)   // Options -> More -> Credits: our page (screen 51) once the game's menu has closed; else the old page
    {
        if (menus.openLocal(51)) { creditsWant = 0; stateVersion++; }
        else if (--creditsWant == 0) { settingsPage.openCredits(); stateVersion++; }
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
    if (coopPage.isOpen())   // the co-op page (CoopPage.h): every button is its own
    {
        u32 pressedNow = lastPad & ~mask;
        lastPad = mask;
        coopPage.buttons(pressedNow);
        stateVersion++;   // (also redraws while a room is being created / joined)
        mask = 0xFFF;   // the game gets no buttons meanwhile
        return;
    }
    if (tests.isOpen())   // Test battles' list (TestBattles.h): every button is its own
    {
        u32 pressedNow = lastPad & ~mask;
        lastPad = mask;
        const u32 testVer = tests.version();
        tests.buttons(pressedNow);
        if (tests.version() != testVer) stateVersion++;
        mask = 0xFFF;   // the game gets no buttons meanwhile
        return;
    }
    if (settingsPage.isOpen())   // the Settings page (and its Credits page): every button is its own
    {
        u32 pressedNow = lastPad & ~mask;
        lastPad = mask;
        if (settingsPage.buttons(pressedNow, ~mask & 0xFFF)) stateVersion++;
        mask = 0xFFF;   // the game gets no buttons meanwhile
        return;
    }
    if (roundMenu.buttons(lastPad & ~mask))   // the phone menu: every button is its own meanwhile
    {
        lastPad = mask;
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
    return champDemo.showing() || menus.shown() || newGame.shown() || teamPreview.shown() || caught.shown() || affixScreens.shown() || state.inBattle || (state.battleLoaded && (state.showMessage || !abilityTabs.empty())) || training.active() || routeDex.active() || routeDex.toastVisible()
        || textUI.isVisible() || state.field || settingsPage.isOpen() || tests.isOpen() || coopPage.isOpen() || titleScreen.up() || !coopLine.isEmpty() || loadingScreen.animating() || bannerClock.isValid();   // (the title screen's logo and PRESS START; the quick start's cover)
}

bool BattlePanel::wantsPoint(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (teamPreview.shown() || newGame.shown() || menus.shown() || caught.shown()) return true;   // Pick four / the setup page / our menus / the caught screen: every touch is the screen's
    if (affixScreens.shown() && affixScreens.covers(x, y)) return true;   // the summary / party affix screens (tabs; the rest does nothing)
    if (TouchFrame::Band(touchOverlay).contains(x, y)) return true;   // portrait: the touch screen's top band (close)
    if (bannerClock.isValid() && bannerRect.contains(x, y)) return true;   // the editor's banner
    if (state.field && placeBanner.hitTier(x, y)) return true;   // the place banner's NEW tier (opens the route Pokedex)
    if (state.field && placeBanner.hitCard(x, y)) return true;   // the arrival card (a tap dismisses it)
    if (placeBanner.enabled() && placeBanner.seasonCardUp()) return true;   // the season card: a tap anywhere moves on
    if (vsPrompt.hit(x, y)) return true;   // Engine 5: a VS challenge
    if (coopPage.isOpen() || tests.isOpen() || routeDex.active()) return true;   // the co-op page and the lists take every tap
    if (settingsPage.isOpen()) return settingsPage.wants(x, y);
    if (state.inBattle && (sidePanel || driveHidden)) return true;   // the Bag / Pokemon panel takes every touch
    if (state.inBattle)
    {
        if (roundMenu.button().contains(x, y) || roundMenu.isOpen()) return true;   // the round button (Debug report)
        if (hitFF(x, y)) return true;   // >> (also while a message is up)
        if (tests.quickHit(x, y)) return true;   // a test battle's panel
        for (const auto& [r, id, ours] : hpBoxRects)   // Engine 9: an HP box with a rarity (its affix pop-up)
            if (r.contains(x, y) && affixInfo.count(id) && affixInfo.at(id).rarity > 0) return true;
        if (state.mode == Hidden || overlayVisible || faintShown || state.subMenu) return false;
        for (int i = 0; i < 6; i++) if (hitButton(i, x, y)) return true;
        return hitBack(x, y) || hitShift(x, y) || hitMega(x, y) || nearBattleButton(x, y) >= 0;
    }
    if (state.field && !training.active() && !routeDex.active())
    {
        if (roundMenu.button().contains(x, y)) return true;
        if (roundMenu.isOpen()) return true;   // open menu: a tap anywhere picks or closes it
    }
    return textUI.wantsPoint(x, y);
}

bool BattlePanel::tapAnywhere()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (teamPreview.shown() || newGame.shown() || menus.shown()) return false;   // (never Confirm, never A)
    if (settingsPage.isOpen() || tests.isOpen() || coopPage.isOpen() || roundMenu.isOpen() || training.active() || routeDex.active()) return false;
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
    return tests.turbo() || loadingScreen.up() || controlTurbo || caught.turbo();
}

// the round button's "End test battle" (or the B key in a test battle): Run, as fast as possible
void BattlePanel::endTestBattle()
{
    if (!state.inBattle || !tests.fighting()) return;
    tests.end();
    roundMenu.close();
    stateVersion++;
}

bool BattlePanel::hidesControls()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (teamPreview.shown() || newGame.shown() || caught.shown()) return true;   // Pick four's screen / the setup page / the caught screen: touch / the controller
    if (menus.shown() && PhoneLayout()) return true;            // our menu screens on a phone: touch-sized, no DS buttons
    if (tests.isOpen() || routeDex.active() || settingsPage.isOpen() || coopPage.isOpen()) return true;   // panels played by touch: drag, tap, Close
    if (roundMenu.isOpen() && PhoneLayout()) return true;   // the phone menu's card (its tiles reach over the controls)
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
    return training.active() || routeDex.active() || settingsPage.isOpen() || tests.isOpen() || coopPage.isOpen();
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
// pictureChanges() (the OpenGL view), paint(), drag() and release(): a phone's native view never
// calls pictureChanges(), so on Android a held move never showed its details and lifting picked it (2026-12-03).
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

QRect BattlePanel::pictureChanges(int w, int h)
{
    std::lock_guard<std::mutex> lock(mutex);
    holdTick();
    if (tickerRunning && state.inBattle && state.mode == Moves) stateVersion++;   // the description scrolls
    if (bannerClock.isValid())   // the editor's banner slides in / out
    {
        if (bannerClock.elapsed() > 6500) { bannerClock.invalidate(); bannerRect = QRect(); }
        stateVersion++;
    }
    if (tests.animating()) stateVersion++;                                        // the test list rolls, its drawer slides
    if (roundMenu.animating()) stateVersion++;                                    // so does the phone menu
    if (loadingScreen.animating()) stateVersion++;                                // the quick start's cover: its spinner, its fade
    if (routeDex.rolling() || menus.animating()) stateVersion++;                  // so does the route Pokedex
    if (msgFading || (flashOn && state.inBattle && state.mode == Targets) || sideSliding || wideAnim) stateVersion++;   // the battle's message box fades, a damage range flashes
    melonDS::u32 popups = 0;
    const melonDS::u32 rest = stateVersion + textUI.version(popups) + teamPreview.version() + newGame.version() + affixScreens.version() + menus.version() + tests.version() + roundMenu.version();   // any one changing redraws
    pictureSeen = {rest, popups, selTick};
    const QRect whole(0, 0, w, h);
    static const bool noParts = getenv("IRON_NO_PANEL_PARTS") != nullptr;   // (the whole picture on every change)
    QRect area;
    auto changed = [&](PicturePart part, const QRect& r) { if (pictureSeen[part] != picturePainted[part]) area |= r.isEmpty() || noParts ? whole : r; };
    changed(PartRest, whole);
    if (area == whole) return area;
    changed(PartPopups, textUI.popupRect(w, h));
    changed(PartSelection, selRect);
    return area & whole;
}

void BattlePanel::paintPicture(QPainter& p, int winW, int winH, bool part)
{
    // (the parts record where they're drawn only in a whole paint: FieldPopups' own rect, the rim's here)
    FieldPopups::SetPartialPaint(part);
    if (!part) MenuStyle::SelectionRecordBegin(p.device());
    paint(p, winW, winH);
    const QRect rim = part ? QRect() : MenuStyle::SelectionRecordEnd();
    FieldPopups::SetPartialPaint(false);
    std::lock_guard<std::mutex> lock(mutex);
    if (!part) selRect = rim;
    picturePainted = pictureSeen;
}

void BattlePanel::drag(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (menus.shown()) { menus.drag(x, y); return; }   // (a list of ours dragged along)
    if (teamPreview.shown() || newGame.shown()) return;
    if (caught.shown()) { textUI.drag(x, y); return; }
    if (roundMenu.isOpen() && roundMenu.pressed()) { roundMenu.dragTo(y); return; }   // the phone menu: a drag scrolls its tiles
    if (routeDex.active()) { routeDex.touchMove(x - routeDexOff.x(), y - routeDexOff.y()); stateVersion++; return; }
    if (affixScreens.drag(x, y)) { stateVersion++; return; }   // the summary: a move held and dragged onto another (SummaryExtras.inl)
    if (settingsPage.dragTo(y)) { stateVersion++; return; }   // the Credits page scrolled
    if (tests.isOpen() && tests.pressed())   // Test battles' list: a drag scrolls it
    {
        const u32 testVer = tests.version();
        tests.dragTo(y);
        if (tests.version() != testVer) stateVersion++;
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
    if (settingsPage.lift()) return;
    if (roundMenu.pressed()) { roundMenu.release(x, y); return; }   // the phone menu: a tap acts, a flick rolls
    if (routeDex.active())
    {
        routeDex.touchUp(x < 0 ? -1 : x - routeDexOff.x(), y < 0 ? -1 : y - routeDexOff.y());
        stateVersion++;
        return;
    }
    if (tests.pressed()) { tests.release(x, y); stateVersion++; return; }   // Test battles' list: a tap acts, a flick rolls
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
    if (settingsPage.wheelBy(steps)) { stateVersion++; return; }   // the Credits page
    if (roundMenu.isOpen() && PhoneLayout()) { roundMenu.wheelBy(steps); return; }
    if (tests.isOpen()) { tests.wheelBy(steps); stateVersion++; return; }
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
    if (TouchFrame::Band(touchOverlay).contains(x, y)) { touchToggleReq = true; return true; }   // portrait: slide the touch screen down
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
    if (state.inBattle && state.mode != Hidden && SpriteCredits::HoldEnabled() && !roundMenu.isOpen() && !settingsPage.isOpen() && !tests.isOpen()
        && !coopPage.isOpen() && topScreenShown && !battleUpright)
    {
        // (>> and the round button sit over the foes' corner: a tap there is theirs, 2026-12-03: the
        // first >> tap of a battle started a hold on a foe's sprite instead; an HP box only counts
        // while targets are picked on it: else a tap on it does nothing and our own back sprite,
        // under our HP boxes, could never be held)
        // (the message box only once it's half faded in: a box still fading out over our sprite took
        // the hold on Windows, where a hidden window paints, and so fades, slowly)
        const bool textBoxUp = wideTextRect.contains(x, y) && (state.mode != Actions || msgAlpha >= 0.5);
        bool onPart = nearBattleButton(x, y) >= 0 || textBoxUp || hitFF(x, y) || roundMenu.button().contains(x, y);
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
    if (!coopPage.isOpen() && vsPrompt.hit(x, y))
    {
        coop.answerVs(vsPrompt.accepts(x, y));
        vsPrompt.hide();
        stateVersion++;
        return true;
    }
    if (coopPage.isOpen())
    {
        coopPage.touch(x, y);
        stateVersion++;
        return true;   // taps elsewhere do nothing while it's open
    }
    if (routeDex.active())
    {
        routeDex.touchDown(x - routeDexOff.x(), y - routeDexOff.y());
        stateVersion++;
        return true;
    }
    if (tests.isOpen()) { tests.press(x, y); return true; }   // Test battles' list: decided when lifted; it takes every touch
    if (settingsPage.isOpen()) { settingsPage.touch(x, y); stateVersion++; return true; }   // every touch is the page's
    // a test battle's panel (top left): tick a problem of the tested Pokemon, or end the battle
    if (state.inBattle && tests.fighting() && !(roundMenu.isOpen() && PhoneLayout()))   // (not under the phone menu's card)
    {
        bool endNow = false;
        const u32 testVer = tests.version();
        if (tests.quickTouch(x, y, endNow))
        {
            if (endNow) endTestBattle();
            if (tests.version() != testVer) stateVersion++;
            return true;
        }
    }
    // the round button: on the map, and in battle (only Debug report there)
    if ((state.inBattle || state.field) && !training.active() && !routeDex.active())
    {
        if (roundMenu.button().contains(x, y))
        {
            // on the map (a phone: the PC has no round button there) it's a shortcut to the X
            // menu, which holds what it used to open; in battle its own small menu
            if (!state.inBattle) openXMenu();
            else roundMenu.setOpen(!roundMenu.isOpen());
            stateVersion++;
            return true;
        }
        if (roundMenu.press(x, y)) return true;   // the open menu: a phone's decided when lifted, a PC row now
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

using namespace PanelStyle;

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

// --- the round button's menu (RoundMenu.h) ---------------------------------------------------

// what a menu item does (a tap on the PC's rows or the phone's tiles, or A on a tile)
void BattlePanel::menuActivate(int i)
{
    if (i == 0) training.requestToggle();
    else if (i == 1) routeDex.requestToggle();
    else if (i == 2) touchToggleReq = true;
    else if (i == 3) settingsPage.open();
    else if (i == 4) coopPage.open(0);
    else if (i == MenuOptionsBridge::PageCredits)   // (Options -> More -> Credits: screen 51, MenuCredits.cpp; else the old page)
    {
        // (the game's menu is still closing when this comes: frame() opens the page once it has)
        if (menus.isEnabled()) creditsWant = 120;
        else settingsPage.openCredits();
    }
    else if (i == RoundMenu::DevRoomItem) devRoom(!isDevRoomZone(routeDex.zone()));
    else if (i == RoundMenu::TestItem && state.inBattle) endTestBattle();   // in a test battle: End test battle
    else if (i == RoundMenu::TestItem) { tests.reopen(); }
    else if (i == RoundMenu::ReportItem) saveReport("the player picked Debug report");
    else if (i == RoundMenu::LogItem) saveBattleLog();
    else captureFrames();
    roundMenu.setOpen(false);
    stateVersion++;
}

// The round button, "Report saved" by it (ReportNote.h), then the open menu (RoundMenu.h)
void BattlePanel::paintMenu(QPainter& p, int winW, int winH)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const RoundMenu::Place at{coop.status().phase != CoopSession::Off, isDevRoomZone(routeDex.zone()), battleRegionTop};
    const int d = roundMenu.paintButton(p, winW, winH, at);
    reportNote.setButton(roundMenu.button(), d);
    reportNote.paint(p, MenuStyle::MakeCanvas(winW, winH, PhoneLayout()), menus, !paintingAs);
    roundMenu.paintOpen(p, winW, winH, state.inBattle || PhoneLayout());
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
        QRect buttons[6], back, shift, mega;
        RoundMenu::Hits menu;
        TestBattles::Hits tests;
        VsPrompt::Hits vs;
        QRect banner;
        SettingsPage::Hits settings;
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
        k.back = backRect; k.shift = shiftRect; k.mega = megaRect; k.menu = roundMenu.hits();
        k.backS = backShape; k.shiftS = shiftShape; k.megaS = megaShape;
        k.tests = tests.hits();
        k.settings = settingsPage.hits; k.banner = bannerRect;
        k.vs = vsPrompt.hits;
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
        backRect = k.back; shiftRect = k.shift; megaRect = k.mega; roundMenu.setHits(k.menu);
        backShape = k.backS; shiftShape = k.shiftS; megaShape = k.megaS;
        tests.setHits(k.tests);
        settingsPage.hits = k.settings; bannerRect = k.banner;
        vsPrompt.hits = k.vs;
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
    if (!paintingAs && !paintingShot) holdTick();   // (a held move's details: the phone never calls pictureChanges())
    // the quick start's loading screen (LoadingScreen.h): the whole window while the game is
    // being continued, then fading out over the game
    if (loadingScreen.up()) { loadingScreen.paint(p, MenuStyle::MakeCanvas(winW, winH, PhoneLayout()), menus, !paintingAs); return; }
    // the editor's banner goes over everything, whichever way paint() returns
    struct AtEnd { std::function<void()> f; ~AtEnd() { f(); } } bannerLast{[&] { paintEditorBanner(p, winW, winH); }};
    if (loadingScreen.fading()) loadingScreen.paint(p, MenuStyle::MakeCanvas(winW, winH, PhoneLayout()), menus, !paintingAs);
    TouchFrame::Paint(p, touchOverlay);   // portrait: the touch screen's frame (under the other overlays)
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
    roundMenu.clearButton();   // (set again when the round button is painted)
    tests.clearHits();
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
    if (training.active()) { training.paint(p, winW, winH); return; }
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
        routeDex.paint(p, (int)safe.width(), (int)safe.height());
        p.restore();
        return;
    }
    // Bianca's demo: the Champion's spotlight under the battle's text, its ribbon and her card over it
    if (champDemo.showing()) champDemo.paintBack(p, topScreen, winW, winH);
    struct ChampFront { std::function<void()> f; ~ChampFront() { f(); } } champLast{[&] {
        if (champDemo.showing()) champDemo.paintFront(p, topScreen, winW, winH, PhoneLayout()); }};
    if (!state.inBattle)
    {
        if (titleScreen.up()) { titleScreen.paint(p, MenuStyle::MakeCanvas(winW, winH, PhoneLayout()), menus, !paintingAs); return; }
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
            if (!paintingAs) vsPrompt.hits = {};   // (a recording's paint keeps the window's)
            if (vsPrompt.shown() && !coopPage.isOpen()) vsPrompt.paint(p, MenuStyle::MakeCanvas(winW, winH, PhoneLayout()), menus, !paintingAs);
            if (state.field && !(placeBanner.enabled() && placeBanner.seasonCardUp())) paintMenu(p, winW, winH);   // (not over the season card)
            if (settingsPage.isOpen() && inst)
            {
                settingsPage.setFacts({&inst->getGlobalConfig(), state.field && !state.inBattle, isDevRoomZone(routeDex.zone()), hpScaleWanted(), rosaSave, creditsRomDir});
                settingsPage.paint(p, MenuStyle::MakeCanvas(winW, winH, PhoneLayout()), menus, !paintingAs);
            }
            if (tests.isOpen()) tests.paint(p, MenuStyle::MakeCanvas(winW, winH, PhoneLayout()), menus, !paintingAs);
            if (coopPage.isOpen()) coopPage.paint(p, MenuStyle::MakeCanvas(winW, winH, PhoneLayout()), menus, !paintingAs);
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
            if (state.mode == Hidden) { if (state.showMessage) drawnPart("text_box", du.msg); }
            else { drawnPart("desc", du.desc); drawnPart("grid", du.grid); }
            const qreal kc = std::min<qreal>(region.width() * 0.94 / 452, bd / 34.0);
            paintLevelUp(p, QRectF(region.width() * 0.03, 0, region.width() * 0.94, by - winW * 0.02), kc);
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
    tests.paintQuick(p, TouchControls::FullArea(winW, winH), state.inBattle, state.subMenu, battleRegionTop);   // a test battle: its problem chips
    paintMenu(p, winW, winH);   // the round button, with only Debug report
}
