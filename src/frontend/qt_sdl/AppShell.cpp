/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS).
    See AppShell.h.
*/

#include <QJsonArray>
#include <QJsonDocument>
#include "IronDebug.h"
#include "CrashGuard.h"
#include "DeadRuns.h"
#include "ReportFiles.h"
#include "ReportKind.h"
#include "ReportSender.h"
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
#include "UiLook.h"
#include "AppShell.h"
#include "WindowDevice.h"
#include "MenuOptions.h"
#include "MenuTownMap.h"

// our Pokedex screen (MenuPokedex.cpp): the cry it asks for, played here on the emulator thread
int MenuPokedexTakeCry();
void MenuPokedexCryResult(bool ok, std::vector<float> loudness);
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
#include "SummaryLook.h"
#include "GameData.h"
#include "MenuIcons.h"
#include "MenuGadgets.h"
#include "MenuPictures.h"
#include "MovingParts.h"
#include "EmuInstance.h"
#include "main.h"
#include "Window.h"
#include "NDS.h"
#include "IRONBATL_reader.h"
#include "IRONDIRC_reader.h"
#include "IRONVIEW_reader.h"
#include "BattlePanelParts.h"

void AppShell::forgetGame()
{
    std::lock_guard<ShellMutex> lock(mutex);
    forgetGameLocked();
}

void AppShell::cartGoes()
{
    std::lock_guard<ShellMutex> lock(mutex);
    menus.cartGoes();
    moves.cartGoes();
    evolvedOutfits = EvolvedOutfits();
#ifndef IRON_RELEASE
    testRoom.close();
#endif
}

void AppShell::forgetGameLocked()
{
    forgetPlayBits();
    coop.forgetGame();   // the last save's level cap (the screens' cap line)
    rift.forgetGame();   // the day's Rift: its asks (RiftLink.h)
    followerCoop.forgetGame();   // whether it has followers (FollowerCoop.h)
    outfitCoop.forgetGame();
    runs.forgetGame();   // the run loot's handshakes with the game before (RunLink.h)
    gifts.forgetGame();   // a gift under way: the save's own ledger knows how far it got (Gifts.h)
    giftMailbox.forget();
    xMenuCall = {};
    battle.forgetGame();   // where the battle was in memory: a state's screen may lie elsewhere
    megaCutIn.forgetGame();   // where its mailbox was, and so whose camera the scene's place moves (MegaWorld.h)
    world.forgetGame();   // where and when its battle is fought (BattlePlace.h)
    menus.forgetGame();   // the dressing room: its Undo is the game's before
#ifndef IRON_RELEASE
    testRoom.close();   // its Undo is the game's before
#endif
}

#ifndef IRON_RELEASE
QJsonObject AppShell::dressingTest(NDS* nds, const QJsonObject& command)
{
    std::lock_guard<ShellMutex> lock(mutex);
    DressingRoom::Whereabouts where;
    where.playerState = routeDex.playerState(nds);
    where.pocket = inst ? &inst->pocket : nullptr;
    where.settled = command["settled"].toBool(true);
    return testRoom.test(nds, command, where);
}
#endif

void AppShell::forgetPlayBits()
{
    // a play bit belongs to the save it was asked in: never written into another one
    playBits.clear();
    playBitsKeptLogged = false;
}

void AppShell::frame(EmuInstance* inst, NDS* nds, const std::string& romDir)
{
    this->inst = inst;
    battle.attach(inst);
    IronFx::Tick();   // the screen effects' clock: one emulated frame
    MenuPictures::Expire();   // (this thread's kept menu pictures not drawn lately: a closed menu's)
    objects.frame(nds, IronFx::ShaderDir());   // the shaders on the game's own effects (IronObjects.h)
    const bool freeLastFrame = std::exchange(playerFree, false);
    if (inst)
    {
        std::lock_guard<ShellMutex> lock(mutex);    // (a click writes the config and stateVersion under it)
        if (effectsStepDown.act(inst->getGlobalConfig()))
        {
            // the world effects are too much for this computer: off, and said once (EffectsStepDown.h)
            textUI.popups().appNote(EffectsStepDown::NoteTitle(), EffectsStepDown::NoteLine());
            QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
            stateVersion++;
        }
        if (inst->ndsSave)
        {
            const double now = animClock.nowMs() / 1000.0;
            saveNews.aside(SaveFile::TakeAside());
            auto note = saveNews.frame(inst->ndsSave->Id, inst->ndsSave->trouble(), now);
            if (!note) note = saveNews.asideNote(freeLastFrame, now);
            if (note)
            {
                textUI.popups().appNote(note->title, note->line);
                stateVersion++;
            }
        }
    }
    world.setTimed(effectsStepDown.watching());
    world.setHeld(effectsStepDown.held());
    world.setCart(inst ? &inst->cartLease : nullptr);   // (what lies behind a gate's ways out is read from it)
    world.mega.tell(megaCutIn.moment());
    world.battlePlace.tell(facts.battleLoaded, inst ? inst->glFunctions() : GlFunctions());
    world.frame(nds, IronFx::ShaderDir(), objects.mailboxAt(), routeDex.playerState(nds));   // the light on the game's map (IronWorld.h)
    // quick start (LoadingScreen.h): decided once, when the game has just been loaded, with the
    // settings read once here too
    if (!quickChecked && inst)
    {
        quickChecked = true;
        skipTitle = inst->getGlobalConfig().GetBool("Duotone.SkipTitle");   // (Settings page, Game)
        battle.setDirect(inst->getGlobalConfig().GetBool("Duotone.DirectBattle") && !getenv("IRON_NO_DIRECT"));   // (Settings page, Game)
        battle.setHpBoxSize(inst->getGlobalConfig().GetInt("Duotone.HpBoxSize"));   // (Settings page, Game)
        battleBug.setWords(inst->getGlobalConfig().GetBool("Duotone.BattleReportWords"));   // (the checkbox in its own menu)
        outfitsShown = BattleOutfits::Choice(std::clamp(inst->getGlobalConfig().GetInt("Duotone.Outfits"), 0, int(BattleOutfits::Choice::Count) - 1));   // (Options, Game)
        world.battlePlace.switchOn(inst->getGlobalConfig().GetBool("Duotone.BattlePlaces"));   // (Options, Battle)
        SpriteCredits::HoldEnabled() = inst->getGlobalConfig().GetBool("Duotone.SpriteCredits");   // (Settings page, Game)
        SpriteCredits::Load(romDir);
        creditsRomDir = romDir;
        if (getenv("IRON_HP_BOX_SIZE")) battle.setHpBoxSize(atoi(getenv("IRON_HP_BOX_SIZE")));   // (tests)
        battle.setTargetsByCircle(inst->getGlobalConfig().GetBool("Duotone.TargetsByCircle")   // (Settings page, Game)
                                  || qEnvironmentVariable("IRON_TARGETS_BY_CIRCLE") == "1");     // (tests)
        IronFx::SetBattleEffects(inst->getGlobalConfig().GetBool("Duotone.BattleEffects"));   // (Settings page, Video)
        effectsStepDown.begin(inst->getGlobalConfig());
        world.setStrengths(EffectsStepDown::AllNow(inst->getGlobalConfig()));   // (Settings page, Video)
        MenuStyle::Selection().animated = inst->getGlobalConfig().GetBool("Duotone.AnimatedSelection");   // (Settings page, Video)
        MenuStyle::Selection().classic = inst->getGlobalConfig().GetBool("Duotone.SelectionClassic");
        fpsCounter.show(inst->getGlobalConfig().GetBool("Duotone.FpsCounter"));   // (Options, Video)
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
        battle.holdAbilityTabs(hold && hold[0] == '1');
        GameData::Open(romDir);   // the game data reader's tables for every screen (GameData.h)
        std::lock_guard<ShellMutex> lock(mutex);
        // the areas seen belong to the save: route_dex_seen.txt for the first window's slot 1, else
        // route_dex_seen.slot<n>.2.txt etc. (SaveSelect.h)
        routeDex.setSaveFile(romDir + "/route_dex_seen" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
        placeBanner.setSeasonFile(romDir + "/place_season" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
        textUI.setFontDir(romDir + "/../assets");   // Duotone assets/: the pixel font
        fontDir = romDir + "/../assets";
        tests.load(romDir);   // Test battles' list (TestBattles.h)
        romDataDir = romDir;
        IronFx::SetShaderDir(romDir + "/../shaders");   // the shared shaders (shaders/README.md)
        // co-op settings: coop.txt, and coop.2.txt for a second player in this melonDS
        coopFile = romDir + (inst && inst->getInstanceID() > 0 ? "/coop." + std::to_string(inst->getInstanceID() + 1) + ".txt" : "/coop.txt");
        IronDebug::SetReportDir(ReportFiles::ReportsDir(romDir));   // problem reports (IronDebug.h; the one reports folder)
        coop.debugId = inst ? inst->getInstanceID() : 0;
    }
    if (const uint32_t gen = duo_data_generation(); gen != dataGeneration)
    {
        // the reader's tables were (re)loaded: the route Pokedex's areas and encounters come from them
        std::lock_guard<ShellMutex> lock(mutex);
        dataGeneration = gen;
        routeDex.sync();
    }

    {
        // the game waits at power-on (and after any reset) for the app to say it's here
        // (src/code/save/app_check.cpp); answered = a new boot: the game before it is gone
        const bool booted = appSignal.update(nds);
        std::lock_guard<ShellMutex> lock(mutex);
        if (booted) forgetGameLocked();
        // Pick four (Engine 14): the team preview screen while the engine's host waits for our four;
        // its question (PickLesson.h) unless this save has answered it (or the answer waits to be
        // written): the answer is the save's play bit
        teamPreview.load(romDir);
        teamPreview.setStage(inst ? &inst->cartLease : nullptr, QString::fromStdString(IronFx::ShaderDir()), routeDex.playerState(nds), &world);
        if (teamPreview.update(nds, playBits.over(facts.gameSettings) & NewGameSetup::PickFourTaught)) stateVersion++;
        if (teamPreview.takeLessonAnswered()) playBits.ask(NewGameSetup::PickFourTaught, true);
        // the play bits asked for, into the settings' story variable (the save keeps them at its next
        // save); kept until there is a game's variable to write, and the flight recorder told once
        if (playBits.pending())
        {
            const bool written = playBits.write(nds, routeDex.playerState(nds));
            if (!written && !playBitsKeptLogged)
                IronDebug::Event(inst ? inst->getInstanceID() : 0, "settings",
                                 "play bits not written yet (no game's story variable 0x4066): kept for a later frame");
            playBitsKeptLogged = !written;
        }
        // the new-game setup page: the game waits before the introduction (src/code/save/new_game.cpp)
        if (newGame.update(nds, routeDex.inField())) stateVersion++;
        readAffixKey();
        // Duotone's menu screens (MenuScreens.h): the game's X menu asks, we attach and draw ours
        menus.load(romDir);
        // the Options screen (MenuOptions.cpp) changes Duotone's settings with this page's code
        if (!MenuOptionsBridge::change)
        {
            MenuOptionsBridge::change = [this](int tab, int row, int dir) { applySetting(tab, row, dir); };
            MenuOptionsBridge::fastForward = [this] { return &this->inst->fastForward; };
            MenuOptionsBridge::fullScreen = [this] { return fullScreen; };
            MenuOptionsBridge::fullScreenKey = [this] { return controlHint(KeyBindings::Buttons + HK_FullscreenToggle).name; };
        }
        if (!settingsPage.change) settingsPage.change = [this](int tab, int row, int dir) { applySetting(tab, row, dir); };
        if (inst && !keyBindingsLinked)
        {
            keyBindingsLinked = true;
            keyBindings.connect({[inst] { return inst->inputBindings(); },
                                 [inst](const KeyBindings::Bindings& from, const KeyBindings::Bindings& to) { inst->inputChangeBindings(from, to); },
                                 [inst] { return inst->padFacts(); }, [inst](bool on) { inst->padCapture(on); }, [inst] { return inst->takePadCapture(); }});
        }
        if (!settingsPage.factsNow)
            settingsPage.factsNow = [this]() {
                return SettingsPage::Facts{this->inst ? &this->inst->getGlobalConfig() : nullptr,
                                           this->inst ? &this->inst->fastForward : nullptr, isDevRoomZone(routeDex.zone()),
                                           battle.hpScaleWanted(), UiLook::For(UiLook::Screen::Battle, TouchControls::PhoneLayout()) != nullptr,
                                           rosaSave, creditsRomDir,
                                           bool(playBits.over(facts.gameSettings) & NewGameSetup::PickFourTaught)};
            };
        if (!tests.wild)
        {
            tests.wild = [this](u16 packed, bool mine) { coop.requestTestWild(packed, 30, mine); };
            tests.started = [this]() { roundMenu.close(); battleBug.close(); };
        }
        if (!roundMenu.activate)
        {
            roundMenu.activate = [this](int item) { menuActivate(item); };
            roundMenu.openX = [this]() { openXMenu(); };
            battleBug.keepWords = [this](bool on)
            {
                this->inst->getGlobalConfig().SetBool("Duotone.BattleReportWords", on);
                QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
            };
        }
        if (!coopPage.config) coopPage.config = [this](std::string& address, std::string& name) { coopConfig(address, name); };
        if (!battle.caughtInDex) battle.caughtInDex = [this](NDS* game, int species) { return routeDex.hasCaught(game, species); };
        if (!coopPage.placeName) coopPage.placeName = [this](int zone) { return QString::fromStdString(routeDex.placeName(zone)); };
        if (!coopPage.fastForward) coopPage.fastForward = [this] { return &this->inst->fastForward; };
        if (!coopPage.pickSpeed) coopPage.pickSpeed = [this](int step) { pickFastForward(step); };
        if (!coopPage.pasteLater)   // (the clipboard is the GUI thread's: read there, never waited for: that could deadlock with a paint)
            coopPage.pasteLater = [this]() {
                QMetaObject::invokeMethod(this->inst->getEmuThread(), [this]() {   // (its GUI-thread object: gone with the game, and the call too)
                    const QString text = QGuiApplication::clipboard()->text();
                    std::lock_guard<ShellMutex> lock(mutex);
                    coopPage.paste(text);
                    stateVersion++;
                }, Qt::QueuedConnection);
            };
        menus.setRouteDex(&routeDex);
        menus.setPocket(inst ? &inst->pocket : nullptr);   // (the PC page's Store mode)
        menus.setCart(inst ? &inst->cartLease : nullptr);   // (the PC's island reads the cart through it)
        menus.setSave(inst && inst->ndsSave ? inst->ndsSave->GetPath() : std::string(), inst ? inst->ironSaveSlot : 1);   // (Save: when it was last saved)
        {   // (Save: what the Pocket Dimension or the file waits for)
            const PocketWarnings::SaveNote n = inst ? inst->pocket.warnings().saveNote() : PocketWarnings::SaveNote();
            const SaveManager::Trouble t = inst && inst->ndsSave ? inst->ndsSave->trouble() : SaveManager::Trouble::Fine;
            const SaveNews::Words w = SaveNews::OnSaveScreen({PocketWarnings::SaveLine(n), PocketWarnings::SaveDetail(n)}, t);
            menus.setSaveNote({w.line, w.detail, n.wait == PocketWarnings::SaveWait::Retrying, w.file});
        }
        {   // (Save: the game's progress, as its ring of lights shows it: the bubble's bar)
            const IronObjects::Save s = objects.save();
            menus.setSaveLights({s.known, s.progress});
        }
        menus.setLevelCap(coop.gameLevelCap());   // (an EXP candy: ExpPick.h)
        menus.setTopAspect(topAspectShown);
        const bool knowsGifts = giftMailbox.step(nds);
        if (menus.update(nds, routeDex.inField() && !facts.inBattle && !facts.battleLoaded, routeDex.playerState(nds))) stateVersion++;
        if (const int w = menus.takeTouchWant(); w > 0 && !dsShown.overlaySet) touchToggleReq = true;   // the game's own screen for an entry
        else if (w < 0 && dsShown.overlaySet) touchCloseReq = true;
        if (const int page = menus.takeDuotonePage(); page >= 0) menuActivate(page);   // a Duotone row, after the menu closed
        // this save's settings (the battle numbers are the panel's to leave out)
        const u16 gs = NewGameSetup::CurrentSettings(nds, routeDex.playerState(nds));
        if (gs != facts.gameSettings) { facts.gameSettings = gs; stateVersion++; }
        // Engine 9: a Pokemon's affixes on the summary and party screens (AffixScreens.h)
        affixScreens.load(romDir);
        facts.levelCap = coop.gameLevelCap();
        if (affixScreens.update(nds, facts.inBattle || facts.battleLoaded, routeDex.playerState(nds),
                                !(facts.gameSettings & NewGameSetup::NoLevelCap), facts.levelCap,
                                !(facts.gameSettings & NewGameSetup::NoAffixes)))
            stateVersion++;
        statsTrip.saw(menus.shown() || affixScreens.shown());
        if (const int cry = affixScreens.takeCry(); cry > 0 && inst) inst->ironMusic.playCry(nds, cry);   // (the card's flip)
        // the Moves screen (Moves.h): the IRONMOVE mailbox's offers, the page's swaps, the skip hint
        moves.page.setPocket(inst ? &inst->pocket : nullptr);   // (a stored Pokemon's record: the island's "!")
        moves.step(nds, {routeDex.playerState(nds), coop.partyStamp(nds)});
        teamWatch.step(nds, {routeDex.playerState(nds), coop.partyStamp(nds)}, facts, inst ? QString::fromStdString(inst->romFile()) : QString(), accountPage);   // (a connected player's team: AccountTeamWatch.h)
        // a dungeon run (RunLink.h): the roll's ask answered, the run handed to the engine, the run
        // loot carried (finds in, the store's part out through the Pocket's store), and what a run
        // shared with the co-op partner means for ours
        runs.step(nds, inst ? &inst->pocket : nullptr, coop, followerFinds.record());
        for (const melonDS::u16 item : runs.takeBagged()) textUI.popups().toldElsewhere(item);   // (the run's toast says it: no item card)
        rift.step(nds, textUI.popups(), routeDex);   // the day's Rift: the date in, the draw answered (RiftLink.h)
        if (inst) liveBoards.step(nds, QString::fromStdString(inst->romFile()));   // the gates' live lines (LiveBoards.h)
        // (after menus.update, which heard what became of the last command)
        GiftMailbox::Now giftGame(giftMailbox, nds, menus, inst ? inst->ndsSave.get() : nullptr, facts);
        gifts.step(knowsGifts ? &giftGame : nullptr);
        const bool mayOpen = facts.field && !facts.inBattle && !facts.fieldEvent && menus.isEnabled() && !menus.busy();
        if (xMenuCall.step({gifts.wantsMenu(), menus.xmenuAsks(), mayOpen})) menus.close();
        if (menus.saveNeedsPlayer()) accountPage.close();   // (the game's own words about its save, behind the page)
        if (const auto find = followerFinds.step(nds, rift.day(), runs))
        {
            if (find->outcome == IronMailbox::Find::OutcomeHeld) runs.heldByTheGame(find->item, find->count);   // (run loot: the card's note)
            else if (const u32 ps = routeDex.playerState(nds))
                textUI.popups().boxNote(find->named() ? follower.called(nds, Rd32(nds, GameRam::GameDataOf(ps) + GameRam::PartyAt)) : QString(), find->note(nds));
        }
        if (const int cry = MenuPokedexTakeCry(); cry > 0 && inst)   // (our Pokedex: MenuPokedex.cpp)
        {
            std::vector<float> loudness;
            const bool played = inst->ironMusic.playCry(nds, cry, false, &loudness);
            MenuPokedexCryResult(played, std::move(loudness));
        }
        if (const int cry = caught.takeCry(); cry > 0 && inst) inst->ironMusic.playCry(nds, cry);   // (the caught screen: CaughtScreen.h)
        // the summary opened with the touch screen overlay up: it slides away so the card shows
        // (the summary is played with buttons: Up / Down, L / R, B), and comes back afterwards
        const bool sum = affixScreens.summaryFound();
        if (sum && !affixSummaryWas && dsShown.overlaySet) { touchCloseReq = true; affixReopenTouch = true; }
        if (!sum && affixSummaryWas && affixReopenTouch) { if (!dsShown.overlaySet) touchToggleReq = true; affixReopenTouch = false; }
        affixSummaryWas = sum;
    }
    // the battle (BattlePanel.h): its mailboxes, then the game's view mailbox (the shell's), then
    // the battle itself, all read WITHOUT the lock (BattlePanel::read)
    battle.readMailboxes(nds);
    writeViewMailbox(nds);
    battlePicture->frame(nds, facts.battleLoaded, routeDex.playerState(nds), BattleOutfits::Chosen(outfitsShown, outfitCoop.friends()));
    evolvedOutfits.frame(nds, facts.battleLoaded, routeDex.playerState(nds));
    BattlePanel::State s = battle.read(nds);
    // on a map outside battle (GameFacts::field, stored with the battle's snapshot below)
    const bool onMap = !s.inBattle && !s.battleLoaded && routeDex.inField() && !caught.shown();   // (the caught screen: still the battle's proc, CaughtScreen.h)
    // a beaten trainer leaving (Floccesy Woods / the Rift Grotto: IronLeave.h): the game's script
    // asks through story variables; the effect goes on the trainer's sprite
    FieldPlace::View given;
    {
        std::lock_guard<ShellMutex> lock(mutex);
        given = viewGiven;
    }
    IronLeave::Frame(nds, onMap ? routeDex.playerState(nds) : 0, onMap, given);

    // Field events (saving, menus, conversations, item use...): the game system's current event
    // (+0x18) or its event flag (+0x35, GSYS_GetEventRunningFlag). The game system sits 0xB0
    // before the game data (= player state - 0x114) and points back to it at +0x1C. When an event
    // ends and stays ended for 10 frames, the touch screen closes by itself.
    if (onMap)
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
        facts.fieldEvent = running;
    }
    else { eventSeen = false; eventIdleFrames = 0; facts.fieldEvent = true; }

    // a shared battle's white opening (CoopWait.h): its phase first, so the battle's read knows
    // whether the wait card or the message box says the wait
    const IronFx::Fade topFade = IronFx::TopFade(nds);
    const bool opening = coopWait.step(s.battleLoaded, s.inBattle, topFade.white >= 16);
    // a battle shared with the partner, the engine's numbers, effects, Bianca's demo, the sprites
    const QString waitLine = battle.readShared(nds, s, opening);
    if (nds->GetNDSSaveLength() > 0x19421) rosaSave = nds->GetNDSSave()[0x19421] == 1;   // (the save's player block +0x21: the cards' colours)
    std::lock_guard<ShellMutex> lock(mutex);
    facts.rosa = rosaSave;
    coopWait.update(waitLine);   // (its card: shown, line, timers, under the lock)
    battle.storeSprites(s);   // (the sprites a hold can credit; the hold's card)
    if (battle.differs(s) || onMap != facts.field) stateVersion++;
    // the flight recorder (IronDebug.h): battles, the panel's screens
    {
        const int id = inst ? inst->getInstanceID() : 0;
        battle.recordEvents(s, id);
        if (onMap != facts.field) IronDebug::Event(id, "field", "%s", onMap ? "on the map" : "left the map");
    }
    // battle started / left the map: close the menus (the round button stays in battle, with
    // only Debug report: closed as the battle starts or ends)
    if (s.inBattle != facts.inBattle || (!onMap && !s.inBattle)) roundMenu.close();
    if (s.inBattle && !facts.inBattle) battleBug.close();   // (as it ends it closes by itself, with its guard)
    if (!onMap) { settingsPage.close(); keyBindings.close(); coopPage.close(); accountPage.close(); tests.close(); }
    if (battle.hintExpired()) stateVersion++;   // the >> hint
    battle.store(s);
    msgTaps.frame();
    // the facts every screen reads (GameFacts), from the same read and at the same moment as the
    // battle's snapshot, so the two always agree
    facts.inBattle = s.inBattle;
    facts.battleLoaded = s.battleLoaded;
    facts.field = onMap;
    // the screens that read the game just after the battle's read (frameAfterRead): the loading
    // screen's end, Test battles (whose "End test battle" is driven next), the report note's time
    {
        const AppFrame f = frameFacts(nds);
        for (AppScreen* screen : frameAfterRead) screen->frame(f);
    }
    // "End test battle": Run at every menu, A through every message, at full speed, until we're
    // back on the map (a failed escape just runs again next turn)
    if (tests.ending()) battle.runToEnd(s);
    // outside battle, the game's text windows go to the text overlay
    // (the field popups: the bag, the party, the player; none while one of our menu screens runs:
    // our shop buys into the bag, which isn't an item found)
    textUI.setPlayerState(onMap && !menus.busy() ? routeDex.playerState(nds) : 0);
    // after a catch the game's Pokedex page and name screen run inside the battle's proc: the caught
    // screen covers them, and the text overlay reads the name screen meanwhile (CaughtScreen.h)
    caught.load(romDataDir);
    // a shop's talk (TextUI::setShopTalk): from the clerk's opening line / our shop page until the
    // clerk's script ends ("Please come again!" included), the game's text layers are hidden whole
    if (onMap && (menus.shopUp() || textUI.shopOpener())) shopTalk = true;
    else if (shopTalk && (!onMap || !facts.fieldEvent)) shopTalk = false;
    textUI.setShopTalk(shopTalk);
    textUI.setDreamTown(this->opening.townPicture());   // the town behind Juniper's dream (IntroDream.h)
    textUI.frame(nds, ((!s.inBattle && !s.battleLoaded) || caught.frameEnabled()) && !training.active());
    {
        const u32 cv = caught.version();
        caught.frame(nds, s.inBattle, s.battleLoaded, onMap, routeDex.playerState(nds), textUI,
                     inst ? inst->pocket.whereNow(nds) : PocketWarnings::Goes::NoStore,
                     !(facts.gameSettings & NewGameSetup::NoAffixes));
        // a Pokemon sent to the game's box instead of the Pocket Dimension: PocketWarnings decides
        // who tells it (the caught screen, or the map's note)
        if (inst)
            inst->pocket.warnings().tellToBox([this](PocketWarnings::Goes why) { return caught.wentToBox(why); },
                                              [this](const QString& title, const QString& line) { textUI.popups().boxNote(title, line); });
        if (cv != caught.version() || caught.animating()) stateVersion++;
    }
    // the level-up card (LevelUpCard.h): our party's levels, the game's box hidden (after the text overlay's rects)
    if (battle.levelUpFrame(nds, s)) stateVersion++;
    {
        // the place-name banners (PlaceBanner.h): follow the game's band, cut it out (after the
        // text overlay's and the level-up card's rects), the season card after a quick start
        PlaceBanner::Frame bf;
        bf.field = onMap && !s.inBattle;
        bf.playerState = bf.field ? routeDex.playerState(nds) : 0;
        {
            // (from the save's event work whenever there is a player state: in a battle too)
            constexpr u32 HidePlaceNamesVar = 0x407F;   // (Duotone's src/events_vars.json)
            const u32 ew = EventWork(nds, routeDex.playerState(nds));
            facts.placeNamesHidden = ew && StoryVar(nds, ew, HidePlaceNamesVar) != 0;
        }
        bf.namesHidden = facts.placeNamesHidden;
        bf.rosa = battle.rosa();
        bf.phone = PhoneLayout();
        bf.quickStartDone = bannerQuickWas && !loadingScreen.up() && bf.field;
        if (!loadingScreen.up()) bannerQuickWas = false;
        routeDex.takeFresh(bf.freshCount, bf.freshPlace);
        {
            CoopSession::Status cs = coop.status();
            if (cs.phase == CoopSession::Connected)
                for (const CoopSession::Peer& pr : cs.peers) bf.partners.push_back({pr.name, pr.zone, pr.hasState});
        }
        bf.dex = &routeDex;
        bf.levelCap = facts.levelCap;
        // a choice that takes input is up: the banner never covers it (PlaceBanner::Frame::choiceUp)
        bf.choiceUp = textUI.choiceUp() || menus.busy() || training.active() || roundMenu.isOpen() || vsPrompt.shown() || pageOpen();
        bf.talkUp = textUI.talkUp();
        if (placeBanner.update(nds, bf)) stateVersion++;
        placeBanner.hide(nds);
        playerFree = bf.field && !facts.fieldEvent && !bf.choiceUp && !placeBanner.animating();
        textUI.popups().hideAppNote(!bf.field || bf.choiceUp);
        // a new badge opened dungeons again: said once, when no other note is up
        if (const u32 again = runs.takeReopened(nds, playerFree && !textUI.popups().showsCards()))
            textUI.popups().appNote(QString(), QString::fromStdString(IronEngine::RunOpenAgain(again)));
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
        if (menuUp || pageUp || !onMap) menuPreHide = 0;
        else if (menuPreHide > 0) menuPreHide--;
        const bool field = onMap && !s.inBattle && !s.battleLoaded;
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
        // the animated selection and a scrolling page's arrow (real time, a redraw per display refresh while one
        // was drawn in the last 0.25 s; 30 a second until card fnv34toe): their own tick, so the OpenGL view
        // repaints only where they are (PartMoving). After 3/4 of a refresh, as the game's
        // frames come 15-18 ms apart (in fast forward PresentPacer.h still draws 60 a second)
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (MovingParts::Any() && now - movingBumpAt >= qint64(PresentPacer::Period * 1000 * 3 / 4))
        { movingBumpAt = now; movingTick++; }
    }
    if (inst)   // the battle screen's >> : lit while the emulator runs fast (ours, the room's, a test's turbo)
    {
        const bool on = inst->ironFastForward.load();
        if (battle.setFastForward(on, inst->fastForward.times())) stateVersion++;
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
    {
        // our Pokemon's move offer in a battle: the partner's battle says who is choosing (MoveOfferScreen::coopOffer)
        int species = 0;
        QString name;
        moves.offer.coopOffer(species, name);
        coop.setLearning(species, name.toStdString());
        // the pick-four question / tutorial up here: the partner waiting for our picks says so (coop protocol 21)
        coop.setLesson(teamPreview.lessonUp() ? CoopSession::Lesson::PickFour : CoopSession::Lesson::None);
    }
    coop.frame(nds, onMap ? routeDex.playerState(nds) : 0);
    // the gadget screens' co-op facts (the C-Gear's status, the Pal Pad's partners: MenuGadgets.h)
    if (!romDataDir.empty()) MenuGadgets::CoopFeed(coop, romDataDir + "/coop_partners" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
    {
        CoopSession::Status cs = coop.status();
        if (!cs.peers.empty())
        {
            battle.setPartnerName(QString::fromStdString(cs.peers[0].name));
            coopWait.setPartner(QString::fromStdString(cs.peers[0].name), cs.peers[0].model);
            teamPreview.setPartnerModel(cs.peers[0].model);
        }
        // the partner choosing a move (coop protocol 20); nobody listed (left, away, our link down) = none
        battle.setPartnerLearning(cs.peers.empty() ? QString() : QString::fromStdString(cs.peers[0].learning));
        // the partner in a tutorial (coop protocol 21): their picks wait for it
        battle.setPartnerLesson(cs.peers.empty() ? QString() : QString(CoopSession::LessonTopic(cs.peers[0].lesson)));
        // a room's fast forward is its host's (CoopSession::fastForward): a guest's >> is greyed
        const bool lockFF = cs.phase == CoopSession::Connected && !cs.host && !cs.room.empty();
        if (battle.setFastForwardLocked(lockFF)) stateVersion++;
        // the partner's VS challenge: a card on the field until it's answered (or a minute passes)
        {
            CoopSession::VsAsk vs = coop.incomingVs();
            const bool free = walksFree() && !menus.busy() && !training.active() && !roundMenu.isOpen() && !coverUp();
            if (vsPrompt.set(vs.pending && onMap, {QString::fromStdString(vs.name), vs.level50, vs.number}, free && !vs.quiet)) stateVersion++;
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
        // moves with the sprite
        CoopTag::Frame tag;
        tag.onMap = cs.tagValid && onMap && !textUI.isVisible();
        tag.fieldEvent = facts.fieldEvent;
        tag.faded = topFade.white > 0 || topFade.black > 0;
        tag.dx = cs.tagDx;
        tag.dz = cs.tagDz;
        tag.name = cs.tagName;
        if (coopTag.step(std::move(tag))) stateVersion++;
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
        // (the title screen reads the game at the frame's end: frameAtEnd, TitleScreen::frame)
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
    battle.runGame(inst, nds, s);   // the game's own screens, requests, the taps on the game, the Bag / Pokemon panels' drive
    // the scene (GameFacts::scene): the branch of paint() the screens are in, in its order
    if (facts.inBattle)
        facts.scene = battle.gameScreenUp() ? GameScene::BattleGameScreen : GameScene::Battle;
    else if (pselBottom) facts.scene = GameScene::StarterScene;
    else if (facts.battleLoaded) facts.scene = GameScene::BattleIntro;
    else facts.scene = facts.field ? GameScene::Field : GameScene::Other;
    CrashGuard::SetScene(SceneWord(facts.scene));   // (what a crash report says the game was doing)
    fieldSteps(nds);
    noteScreenFacts();
    // open implies shown: a round menu hidden while open (a faint's game screen in battle, the
    // season card on the map) would still take every DS button (RoundMenu::buttons on a phone)
    if (roundMenu.isOpen() && !roundMenu.visible()) { roundMenu.close(); stateVersion++; }
    // the round button and the on-screen X swap (a controller used or gone): the window is drawn again
    if (const bool now = roundMenu.xInstead(); now != menuKeyXWas) { menuKeyXWas = now; stateVersion++; }
    // the screens that read the game at the frame's end (frameAtEnd), with this frame's facts
    const AppFrame f = frameFacts(nds);
    for (AppScreen* screen : frameAtEnd) screen->frame(f);
    followerCoop.step(nds, follower.gameSide(), coop);
    MenuOptionsBridge::followers = follower.known();
    outfitCoop.step(nds, battlePicture->hasOutfits(), routeDex.playerState(nds), coop);
    MenuOptionsBridge::outfits = battlePicture->hasOutfits();
    MenuOptionsBridge::megaScene = megaCutIn.inGame();
    noteAfterMessages();   // (what this frame brought up)
}

void AppShell::noteScreenFacts()
{
    facts.seasonCard = placeBanner.enabled() && placeBanner.seasonCardUp();
    facts.dungeonTitle = placeBanner.dungeonTitleUp();
    facts.training = training.active();
    facts.naming = textUI.namingUp();
    // (the round menu button stands elsewhere meanwhile: the window is drawn again. Between two pages of a talk no box
    // is up: it stays where it was until the event is over)
    if (const bool now = textUI.boxAtFoot().value_or(facts.boxAtFoot && facts.fieldEvent); now != facts.boxAtFoot)
    {
        facts.boxAtFoot = now;
        stateVersion++;
    }
    facts.coop = coop.status().phase != CoopSession::Off;
    facts.devRoom = isDevRoomZone(routeDex.zone());
}

const char* AppShell::SceneName(GameScene s)
{
    static const char* names[] = {"other", "field", "starter_scene", "battle_intro", "battle", "battle_game_screen"};
    const int i = int(s);
    return i >= 0 && i < 6 ? names[i] : "?";
}

// the game's IRONVIEW mailbox (src/code/field/widescreen.cpp): the shape each DS screen is shown at,
// the portrait focus and the X menu's camera pan (moved from BattleRead.cpp: the shell's, not the battle's)
void AppShell::writeViewMailbox(NDS* nds)
{
    auto valid = [&](u32 a) { return Rd32(nds, a) == View::MagicA && Rd32(nds, a + 4) == View::MagicB; };
    if (viewMailbox && !valid(viewMailbox))
    {
        viewMailbox = 0;
        std::lock_guard<ShellMutex> lock(mutex);
        viewGiven = {};   // (lost: a reset or another ROM; the game widens to 16:9 until it's found again)
    }
    if (!viewMailbox)
    {
        if (viewScan > 0) { viewScan--; return; }
        viewScan = 120;
        u32 size = nds->MainRAMMask + 1;
        for (u32 o = 0; o + View::Size <= size; o += 4)
            if (valid(0x02000000 + o)) { viewMailbox = 0x02000000 + o; break; }
        if (!viewMailbox) { std::lock_guard<ShellMutex> lock(mutex); viewGiven = {}; return; }   // (none: the game widens to 16:9)
    }
    float top, bottom;
    {
        std::lock_guard<ShellMutex> lock(mutex);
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
        std::lock_guard<ShellMutex> lock(mutex);
        inBattle = facts.inBattle || facts.battleLoaded;
    }
    u32 focus = (top > 0 && top < 4.f / 3.f && !inBattle) ? fixed(0.40f) : 0u;
    memcpy(&nds->MainRAM[(viewMailbox + View::OffPortraitFocus) & nds->MainRAMMask], &focus, sizeof focus);
    // panX, panY: a menu moves the picture (16.16 signed): the X menu sideways (screen half-widths, - =
    // left), so the player stands in the middle of the space left of our list; Save in the new look down
    // (half-heights). Each written only when the mailbox says it has the field: an older ROM's ends at
    // panX (before 2026-12-03) or at panY, and the word there isn't ours
    constexpr u32 SizeBeforePanY = View::OffPanY;
    const u32 size = Rd32(nds, viewMailbox + View::OffSize);
    const bool slides = size == View::Size || size == SizeBeforePanY, drops = size == View::Size;
    QPointF pan;
    {
        std::lock_guard<ShellMutex> lock(mutex);
        if (slides && !inBattle && top >= 4.f / 3.f) pan = menus.fieldPan();
        if (!drops) pan.setY(0);
        viewGiven = {top, float(pan.x()), float(pan.y())};
        menus.setAppliedPan(pan);
    }
    const auto give = [&](u32 field, qreal v) {
        const s32 fixedPoint = s32(std::lround(v * 65536));
        memcpy(&nds->MainRAM[(viewMailbox + field) & nds->MainRAMMask], &fixedPoint, sizeof fixedPoint);
    };
    if (slides) give(View::OffPanX, pan.x());
    if (drops) give(View::OffPanY, pan.y());
}

void AppShell::toggleTraining()
{
    std::lock_guard<ShellMutex> lock(mutex);
    roundMenu.close();
    training.requestToggle();
}

void AppShell::forgetPlace(const std::string& name)
{
    std::lock_guard<ShellMutex> lock(mutex);
    routeDex.forget(name);
}

void AppShell::toggleRouteDex()
{
    std::lock_guard<ShellMutex> lock(mutex);
    roundMenu.close();
    if (menus.localShown()) { menus.closeLocal(); stateVersion++; return; }   // (P again closes our page)
    routeDex.requestToggle();
}

void AppShell::openTownMap(bool fly)
{
    std::lock_guard<ShellMutex> lock(mutex);
    roundMenu.close();
    if (menus.localShown()) { menus.closeLocal(); stateVersion++; return; }
    townMapReq = fly ? 2 : 1;
}

void AppShell::toggleTestBattles()
{
    std::lock_guard<ShellMutex> lock(mutex);
    if (facts.inBattle && tests.fighting()) { endTestBattle(); return; }   // in a test battle: end it
    if (tests.isOpen()) tests.close();
    else
    {
        if (!facts.field || training.active()) return;   // on the map only
        roundMenu.close();
        tests.reopen();
    }
    stateVersion++;
}

void AppShell::toggleMenu()
{
    std::lock_guard<ShellMutex> lock(mutex);
    if (training.active()) return;
    // on the map the feature menu is folded into the X menu (2026-12-02, docs/MENUS.md "The
    // fold"): M opens it (closes it when it's up); in battle the round button's menu, whenever its button is there
    if (!facts.inBattle) { if (facts.field) openXMenu(); return; }
    if (!roundMenu.isOpen() && !roundMenu.buttonShown()) return;
    roundMenu.setOpen(!roundMenu.isOpen());
    stateVersion++;
}

// The X menu from outside the game's buttons (the phone's round button, M, control "menu"): the
// DS X button held a few frames by gamepad(), as if the player pressed it, so the game's own
// field menu opens and our screen attaches to it (MenuScreens). Up already: closed. Only on the
// map with nothing running (the game ignores X then anyway). Mutex held.
void AppShell::openXMenu()
{
    if (menus.shown()) { menus.act(QJsonObject{{"act", "close"}}); stateVersion++; return; }
    if (facts.inBattle || !facts.field || facts.fieldEvent) return;
    roundMenu.close();
    xPressFrames = 4;
    stateVersion++;
}

// --- the settings' effects (the Settings page: SettingsPage.h; Options: MenuOptions.cpp) -------

void AppShell::pickFastForward(int step)
{
    const double fps = FastForward::Steps[step];
    inst->getGlobalConfig().SetDouble("FastForwardFPS", fps);
    inst->fastForward.pick(fps);
    QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
    stateVersion++;
}

// A Settings row changed (tab, row as the page shows them; dir -1 / +1, toggles flip either way):
// the global config written and saved, and the parts that read it told
void AppShell::applySetting(int tab, int row, int dir)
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
            if (facts.field && !facts.inBattle && menus.isEnabled() && menus.openLocal(51)) settingsPage.close();
            else settingsPage.showCredits();
            break;
#ifndef IRON_RELEASE
        case 3: if (!facts.field || facts.inBattle) return; settingsPage.close(); tests.reopen(); break;
        case 4: if (!facts.field || facts.inBattle) return; settingsPage.close(); devRoom(!isDevRoomZone(routeDex.zone())); break;
        case 5: settingsPage.close(); captureFrames(); break;
        case 6: settingsPage.close(); opening.play("prologue"); break;   // (OpeningScreen.h)
#endif
        default: return;
        }
        stateVersion++;
        return;
    }
    if (tab == 3)   // Controls (IronStick.h, docs/CONTROLLER.md)
    {
        if (row == SettingsPage::ControlsKeysRow && KeyBindingsPage::Offered()) { keyBindings.open(); return; }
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
        case SettingsPage::ControlsTouchRow + 1:   // Button look (see-through / solid), or in today's look the stick's
            if (TouchControls::NewLook()) st.touchSolid = !st.touchSolid;
            else st.touchLook ^= 1;
            break;
        default: return;
        }
        IronStick::Save(cfg, st);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == 2)   // direct battle controls (docs/BATTLE_PANEL_DIRECT.md)
    {
        battle.setDirect(!cfg.GetBool("Duotone.DirectBattle"));
        cfg.SetBool("Duotone.DirectBattle", battle.direct());
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == SettingsPage::GameHpBoxRow)   // the HP boxes' size (today's battle look): Auto, Small, Normal, Large, Extra large
    {
        battle.setHpBoxSize((std::clamp(cfg.GetInt("Duotone.HpBoxSize"), 0, 4) + (dir < 0 ? 4 : 1)) % 5);
        cfg.SetInt("Duotone.HpBoxSize", battle.hpBoxSizeSetting());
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
    if (tab == 2 && row == SettingsPage::GamePickLessonRow)   // Pick four's question again (PickLesson.h): the save's play bit cleared
    {
        // (only once answered: a save is known then; the old page calls for its greyed rows too)
        if (!(playBits.over(facts.gameSettings) & NewGameSetup::PickFourTaught)) return;
        playBits.ask(NewGameSetup::PickFourTaught, false);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == SettingsPage::GameFollowerRow)   // the follower Pokemon on or off: the save's play bit
    {
        playBits.ask(NewGameSetup::FollowerOff, !(playBits.over(facts.gameSettings) & NewGameSetup::FollowerOff));
        stateVersion++;
        return;
    }
    if (tab == 2 && row == SettingsPage::GameOutfitsRow)   // whose Pokemon are dressed in battle (BattleOutfits.h)
    {
        const int choices = int(BattleOutfits::Choice::Count);
        outfitsShown = BattleOutfits::Choice((int(outfitsShown) + (dir < 0 ? choices - 1 : 1)) % choices);
        cfg.SetInt("Duotone.Outfits", int(outfitsShown));
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == SettingsPage::GameLiveBoardsRow)   // new lines on the gates' boards (BoardsFeed.h, LiveBoards.h read it)
    {
        cfg.SetBool("Duotone.LiveBoards", !cfg.GetBool("Duotone.LiveBoards"));
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == SettingsPage::GameBattlePlacesRow)   // a battle in the place it is fought on (BattlePlace.h)
    {
        const bool on = !cfg.GetBool("Duotone.BattlePlaces");
        cfg.SetBool("Duotone.BattlePlaces", on);
        world.battlePlace.switchOn(on);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == SettingsPage::GameMegaSceneRow)   // Mega Evolution's scene (MegaCutIn.h tells the game each frame of a battle)
    {
        // (the row reads Full, Lighter, Off: on is a step down)
        const int choices = MegaSceneLevel::Levels, level = MegaSceneLevel::OfSetting(cfg.GetInt("Duotone.MegaSceneLevel"));
        cfg.SetInt("Duotone.MegaSceneLevel", (level + (dir < 0 ? 1 : choices - 1)) % choices);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == SettingsPage::GameEngineRow)   // battles on the engine (developers only: IronEngine::DevSwitches)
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
        battle.setTargetsByCircle(!cfg.GetBool("Duotone.TargetsByCircle"));
        cfg.SetBool("Duotone.TargetsByCircle", battle.targetsNextToCircle());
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
    if (row == SettingsPage::FullScreenRow)   // the window's to do, and to say when it has (setFullScreen; MainWindow::changeEvent keeps it)
    {
        MainWindow* win = inst->getMainWindow();
        QMetaObject::invokeMethod(win, [win, on = !fullScreen] { win->setFullScreen(on); }, Qt::QueuedConnection);
        return;
    }
    if (row == SettingsPage::FpsCounterRow)   // the frames a second at the top edge (FpsCounter.h)
    {
        const bool on = !cfg.GetBool("Duotone.FpsCounter");
        cfg.SetBool("Duotone.FpsCounter", on);
        fpsCounter.show(on);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (row == SettingsPage::WorldRow)   // World effects (IronWorld.h): off, subtle, strong
    {
        if (cfg.GetInt("3D.Renderer") == 0) return;      // (OpenGL only; the old page calls for its greyed rows too)
        const int s = (EffectsStepDown::Now(cfg) + dir + SettingsPage::WorldChoices) % SettingsPage::WorldChoices;
        effectsStepDown.choose(cfg, WorldLooks::Strength(s));
        world.setStrengths(EffectsStepDown::AllNow(cfg));
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (row > SettingsPage::WorldRow && row <= SettingsPage::WorldLastRow)   // ... and its pieces': the same as it, off, subtle, strong
    {
        const WorldLooks::Piece piece = SettingsPage::PieceOfRow(row);
        if (!EffectsStepDown::Matters(cfg)) return;      // (the old page calls for its greyed rows too)
        const int at = EffectsStepDown::Choice(cfg, piece) - WorldLooks::Same;
        EffectsStepDown::ChoosePiece(cfg, piece, (at + dir + SettingsPage::PieceChoices) % SettingsPage::PieceChoices + WorldLooks::Same);
        world.setStrengths(EffectsStepDown::AllNow(cfg));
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
        if (inst->fastForward.hostPicks()) return;   // (a co-op guest: the config keeps their own)
        pickFastForward(std::clamp(FastForward::StepOf(inst->fastForward.fps()) + dir, 0, FastForward::StepCount - 1));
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
AppShell::MoveCtx AppShell::moveContext(NDS* nds)
{
    std::lock_guard<ShellMutex> lock(mutex);
    MoveCtx m;
    if (loadingScreen.up() || training.active()) { m.context = 2; return m; }
    if (walksFree() && !vsPrompt.takesButtons())
        if (u32 ps = routeDex.playerState(nds))
        {
            m.context = 0;
            m.playerState = ps;
        }
    return m;
}

// The player is on the map, and a direction makes them walk
bool AppShell::walksFree()
{
    // (the PC's feature menu leaves the buttons to the game: walking stays walking under it)
    // (a screen of ours that takes every tap: the Menus, our pages, Pick four, the new-game page)
    const bool ours = everyTapUp() || (roundMenu.isOpen() && PhoneLayout())
        || textUI.selectionScreen() || !textUI.dialogue().isEmpty() || !textUI.menuRows().isEmpty();
    return facts.field && !facts.fieldEvent && !ours;
}

bool AppShell::takeStick(float x, float y)
{
    std::lock_guard<ShellMutex> lock(mutex);
    return walk([&](AppScreen& s) { return s.stick(x, y); }).end == WalkEnd::Taken;
}

bool AppShell::takeScrollStick(float y)
{
    std::lock_guard<ShellMutex> lock(mutex);
    return walk([&](AppScreen& s) { return s.scrollStick(y); }).end == WalkEnd::Taken;
}

AppShell::FieldInfo AppShell::fieldInfo(NDS* nds)
{
    std::lock_guard<ShellMutex> lock(mutex);
    FieldInfo f;
    f.field = facts.field;
    f.battle = facts.inBattle;
    f.loaded = facts.battleLoaded;
    if (u32 ps = facts.field ? routeDex.playerState(nds) : 0)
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

QString AppShell::biancaControl(const QJsonObject& c)
{
    std::lock_guard<ShellMutex> lock(mutex);
    if (c.contains("champion_any")) battle.championDemo().setAnyBattle(c["champion_any"].toBool());
    return story.deckControl(c);
}

QString AppShell::beatenControl(const QJsonObject& c)
{
    std::lock_guard<ShellMutex> lock(mutex);
    return story.beatenControl(c);
}

AppShell::AppShell()
{
    // the Moves page for our party screen's "Moves" and the summary card's "Change moves" (Moves.h)
    menus.movesPage = [this](melonDS::u32 record, int slot) { moves.page.ask(record, slot); };
    // the island card's new moves from work (the Pocket Dimension's "!": Moves.h, MenuPCIslandMember.h)
    menus.storedMovesPage = [this](melonDS::u32 member, int pick) { moves.page.askStored(member, pick); };
    menus.setShell(this);
    menus.movesLearned = [this](const melonDS::u8* record, size_t len, int fromLevel) {
        MovesMon m;
        return moves.rom.readBytes(record, len, m) ? moves.rom.newMoves(m, fromLevel) : std::vector<int>{};
    };
    affixScreens.movesPage = [this](melonDS::u32 record, int slot) { moves.page.ask(record, slot); };
    affixScreens.controlHint = [this](int action) { return controlHint(action); };
    placeBanner.controlHint = [this](int action) { return controlHint(action); };
    textUI.controlHint = [this](int action) { return controlHint(action); };
    caught.summaryOf = [this](const DuoMon& record, int moveFocus) { return affixScreens.viewOf(record, moveFocus); };
    moves.page.summaryOf = [this](const DuoMon& record, int moveFocus) { return affixScreens.viewOf(record, moveFocus); };
    affixScreens.learnable = [this](int species, int form, int level) {
        MovesMon m;
        m.species = species;
        m.form = form;
        m.level = level;
        return moves.rom.learnable(m, 0, MovesPage::HitRows);
    };
}

QJsonObject AppShell::controlState(NDS* nds)
{
    std::lock_guard<ShellMutex> lock(mutex);
    QJsonObject o;
    o["battle"] = facts.inBattle;
    o["field"] = facts.field;
    o["scene"] = SceneName(facts.scene);   // (GameFacts::scene)
    o["round_button"] = roundMenu.buttonShown();   // (tests: the round menu button shows, unless a cover is over it)
    o["menu_key_x"] = roundMenu.xInstead();        // (... or the on-screen X in its place, drawn like it)
    o["paint_win"] = QJsonArray{paintWin.width(), paintWin.height()};   // (the window's size as paint() last laid it out)
    o["battle_loaded"] = facts.battleLoaded;
    // (tests, tools/debug/overlay_clock.py: which clock the overlays follow, and its time)
    o["overlay_clock"] = animClock.followsFrames() ? "frames" : "real";
    o["overlay_clock_ms"] = double(animClock.nowMs());
    battle.controlState(o, nds);   // the battle's keys: its panel, the direct controls, the message, the engine's numbers (BattlePanel.cpp)
    if (u32 ps = facts.field ? routeDex.playerState(nds) : 0)
    {
        o["zone"] = int(Rd16(nds, ps));
        o["x"] = int(s32(Rd32(nds, ps + 4)) >> 16);
        o["z"] = int(s32(Rd32(nds, ps + 0xC)) >> 16);
        // tests: the player's party (GameData +0x194; GameData = player state - 0x114), for byte checks
        o["party_addr"] = int(Rd32(nds, ps - 0x114 + 0x194));
        o["party_stamp"] = double(coop.partyStamp(nds));   // (what a whole reading of it has; 0 = not known now)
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
        co["able"] = coop.ableToFight();
    }
    o["engine"] = IronEngine::SharedState(nds);
    o["vs_prompt"] = vsPrompt.state();   // (VsPrompt.h)
    o["pocket_card"] = pocketCard.state();   // (PocketCard.h)
    o["run"] = runs.state();               // a dungeon run (RunLink.h)
    o["rift"] = rift.state();              // the day's Rift (RiftLink.h)
    o["boards"] = liveBoards.state();      // the gates' live lines (LiveBoards.h)
    o["gifts"] = gifts.state();            // the account's gifts (Gifts.h)
    o["follower_finds"] = followerFinds.state();   // what the follower Pokemon finds (FollowerLink.h)
    o["report_cover"] = reportCover.state();   // the report page over a battle that runs on (ReportCover.h)
    o["battle_bug"] = battleBug.state();   // the red "!" in battles (BattleBugButton.h)
    o["fps_counter"] = fpsCounter.state();   // the frames a second (FpsCounter.h)
    o["camera_bar"] = cameraBar.state();   // the bar where a phone's camera is (CameraBar.h)
    o["run_card"] = runCard.state();       // its card and badge (RunCard.h)
    o["follower"] = follower.state();      // the follower Pokemon (FollowerCard.h)
    o["coop_wait"] = coopWait.state();   // (CoopWait.h)
    o["mega_cut_in"] = megaCutIn.state();   // (MegaCutIn.h)
    o["report_note"] = reportNote.state();   // (ReportNote.h)
    // which App screen took the last tap / wheel step / typed key / held DS buttons ("" = none:
    // no App screen took it); the tap tests of the list's order (tools/debug/app_order.py)
    o["input_took"] = QJsonObject{{"press", QString::fromStdString(took.press)}, {"wheel", QString::fromStdString(took.wheel)}, {"key", QString::fromStdString(took.key)},
                                  {"buttons", QString::fromStdString(took.buttons)}};
    o["battle_outfits"] = outfitsState();
    o["outfits_shown"] = int(outfitsShown);                // (BattleOutfits::Choice)
    o["outfits_friend"] = bool(outfitCoop.friends());      // something the co-op friend's party wears is here (OutfitCoop.h)
    {
        QJsonObject effects = affixBanner.state();         // a legendary's affix acts, entrances (AffixBanner.h) ...
        effects["sprites"] = battlePicture->affixesState();   // ... and what the last picture has of them (BattleAffixes.h)
        o["affix_fx"] = effects;
    }
    o["tests"] = tests.state();   // Test battles (TestBattles.h)
    QJsonArray toasts;
    for (const CoopSession::Toast& t : cs.toasts) toasts.append(QString::fromStdString(t.text));
    co["toasts"] = toasts;
    const IronFx::Fade fade = IronFx::TopFade(nds);
    co["tag"] = QJsonObject{{"shown", coopTag.shown()}, {"fade", std::max(fade.white, fade.black)}};
    o["coop"] = co;
    o["coop_page_open"] = coopPage.isOpen();
    o["coop_page"] = coopPage.state();   // (CoopPage.h; tools/debug/coop_gear_look.py)
    o["account"] = accountPage.state();   // (AccountPage.h: never what is typed on its age page)
    o["place_banner"] = placeBanner.state();   // the place banners (PlaceBanner.h; tools/debug/banners.py)
    o["key_sheet"] = keys.state();   // (UiKeySheet.h)
    o["name_page"] = textBox.namingState();   // (NamingScreen.h)
    o["key_bindings"] = keyBindings.state();   // (KeyBindingsPage.h; tools/debug/key_bindings.py)
    QJsonObject hints;   // (what a screen would say to press now)
    for (int hotkey : {HK_SwapScreens, HK_AffixNumbers})
    {
        const KeyBindings::Hint h = controlHint(KeyBindings::Buttons + hotkey);
        QJsonArray pictures;
        for (const char* name : h.pictures) pictures.append(name);
        hints[KeyBindings::Info(KeyBindings::Buttons + hotkey).config] = QJsonObject{
            {"device", h.device == KeyBindings::Keyboard ? "keyboard" : "controller"}, {"name", h.name}, {"pictures", pictures}};
    }
    o["control_hints"] = hints;
    o["control_hint_ticks"] = inst ? qint64(inst->controlHintTicks()) : 0;   // (moves: every screen is painted again)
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
                       {"training_open", training.active()}, {"route_dex_open", false}, {"coop_open", coopPage.isOpen()}};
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
                                     {"line_w", lw}, {"style", m.style}, {"text", m.text}, {"more", m.more}, {"look", m.look}});
        }
        o["text_boxes"] = boxes;
    }
    o["game_menu"] = textUI.gameMenuState();   // the game's menu window (tests: bianca_scene.py, first frame hidden)
    o["picture_slide"] = pictureSlide;   // the X menu's list in the window's picture (state.menus.slide: by the clock)
    o["overlay_ms"] = overlayTiming();   // the OpenGL view's panel rebuilds (sums, n; noteOverlay)
    o["shell_lock"] = lockTiming();   // the emulator's waits for the lock, the window's recorded paints (sums; ShellLock.h)
    o["popups"] = textUI.popupsState();   // the field popups (FieldPopups.h; tools/debug/field_popups.py)
    o["affix_screen"] = affixScreens.state();   // Engine 9: the summary / party affix screens
    {
        // sprite credits (SpriteCredits.h; tools/debug/sprite_credits_test.py): the battle sprites a
        // hold can credit (window rects through the top screen), the card shown, the setting
        QJsonObject sc;
        sc["enabled"] = SpriteCredits::HoldEnabled();
        battle.creditsState(sc);   // the battle sprites, the hold, its card
        sc["page_open"] = settingsPage.creditsShown();
        o["sprite_credits"] = sc;
    }
    o["message_tap_guard"] = messageTapNow();
    o["team_preview"] = teamPreview.state();   // Pick four's screen (shown, picks, rects in window pixels)
    o["menus"] = menus.state();
    {
        // the places drawn under a cover in front now (AppScreen::showsUnderCovers: the island
        // under the Moves page)
        QJsonArray under;
        for (const Painted& d : paintList()) if (d.under) under.append(d.screen->name());
        o["under_covers"] = under;
    }
    o["title"] = titleScreen.state();       // the title screen (TitleScreen.h)
    o["moves_screen"] = moves.state();   // the Moves screen (Moves.h; "moves" is the battle panel's four moves)
    o["loading"] = loadingScreen.state();   // the quick start's loading screen (LoadingScreen.h)
    o["opening"] = opening.state();         // the opening (OpeningScreen.h)
    QJsonObject bianca = story.deckState();   // Bianca's lesson (BiancaLesson.h, screen 96; StoryPages.h)
    bianca["champion"] = battle.championDemo().state();
    bianca["ask"] = textUI.popups().state()["ask"];
    o["bianca"] = bianca;
    o["beaten"] = story.beatenState();   // "beaten for now" (screen 95; StoryPages.h)
    o["new_game"] = newGame.state();           // the new-game setup page (shown, off, rows / start in window pixels)
    {
        // this save's (record 2 via the IRONSAVE mailbox, else variable 0x4066); addr = where the
        // panel reads them, var_addr = the variable (the game's modules read that): tests write both
        const u32 ps = routeDex.playerState(nds);
        const u32 ew = ps ? Rd32(nds, ps - 0x114 + 0x1AC) : 0;
        o["game_settings"] = QJsonObject{{"bits", int(facts.gameSettings)}, {"chosen", (facts.gameSettings & NewGameSetup::Chosen) != 0},
                                         {"text", NewGameSetup::Describe(facts.gameSettings)},
                                         {"addr", int(NewGameSetup::SettingsAddress(nds, ps))},
                                         {"var_addr", int(ew >= 0x02000000 && ew < 0x02400000 ? ew + NewGameSetup::VarOffset : 0)}};
    }
    {
        const QRect band = TouchFrame::Band(touchOverlay).toRect();   // portrait: the touch screen's top band (a tap closes it; tests)
        o["touch_band"] = QJsonArray{band.x(), band.y(), band.width(), band.height()};
    }
    o["banner_clicks"] = bannerClicks;          // the editor's banner (debug mode): clicks so far
    o["banner_rect"] = QJsonArray{bannerRect.x(), bannerRect.y(), bannerRect.width(), bannerRect.height()};   // where it was painted (tap tests)
    o["banner_event"] = bannerClickedEvent;     // and the event the last click was for
    o["dialogue"] = textUI.dialogue();   // field messages on the screen (the event editor's debug mode)
    o["menu_rows"] = QJsonArray::fromStringList(textUI.menuRows());
    return o;
}

QString AppShell::controlCoop(const QJsonObject& c)
{
    std::lock_guard<ShellMutex> lock(mutex);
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
    else if (action == "vs_quiet_over") coop.endVsQuiet();   // tests: the minute after a DECLINE is over (CoopVs)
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
void AppShell::saveBattleLog()
{
    const int id = inst ? inst->getInstanceID() : 0;
    std::string dir = IronDebug::NewFolder("battle");
    int n = dir.empty() ? -1 : IronEngine::SaveBattleLogs(dir);
    IronDebug::Event(id, "engine", "battle log: %d battle(s) saved to %s", n, dir.c_str());
    coop.notice(n > 0 ? "Battle log saved" : n == 0 ? "No engine battles to save yet" : "Couldn't save the battle log");
}

// The Debug corner's Send a bug report: today's debug report, then the report page asking what went
// wrong (CrashGuard::Show: queued to the GUI; the page pauses the game, unless the battle is
// shared with another player; nothing is left pending, as the player asked for it). A device sends at most ReportSender::PerHour an hour: past it the note
// says so and no report is made. The newest DeadRuns::KeptBugReports bug reports stay on the
// device. Mutex held.

void AppShell::sendBugReport()
{
    if (!ReportSender::MaySend(emuDirectory))
    {
        reportNote.show(QString("%1 reports sent this hour: try later").arg(ReportSender::PerHour), false, 3500);
        stateVersion++;
        return;
    }
    const int id = inst ? inst->getInstanceID() : 0;
    if (facts.inBattle) battle.reportLine(id);
    const std::string dir = IronDebug::Report(id, ReportKind::Bug, "the player chose Send a bug report");
    if (dir.empty())
    {
        reportNote.show("Couldn't make the report", false, 2500);
        stateVersion++;
        return;
    }
    DeadRuns::Prune(std::filesystem::path(dir).parent_path(), DeadRuns::KeptBugReports, ReportKind::Folders::Bug);
    CrashGuard::Show(dir, ReportKind::Bug);
}

bool AppShell::runsBehindReportPage()
{
    std::lock_guard<ShellMutex> lock(mutex);
    const bool shared = facts.inBattle && (facts.coop || battle.versus());
    reportCover.show(shared);
    return shared;
}

void AppShell::reportPageGone()
{
    std::lock_guard<ShellMutex> lock(mutex);
    reportCover.show(false);
}

void AppShell::saveReport(const char* why)
{
    const int id = inst ? inst->getInstanceID() : 0;
    // what the panel reads (the flight recorder's last lines): in battle, which Pokemon it thinks
    // is choosing and where it found that, for reports like "the moves were another Pokemon's"
    if (facts.inBattle) battle.reportLine(id);
    std::string dir = IronDebug::Report(id, "manual", why);
    coop.notice(dir.empty() ? "Couldn't save a debug report" : "Debug report saved");
    reportNote.show(dir.empty() ? "Couldn't save the report" : "Report saved", !dir.empty(), 2500);
    stateVersion++;
}

void AppShell::captureFrames()
{
    IronControl::Capture(120);   // 2 s
    reportNote.show("Capturing 2 s of frames...", true, 2500);
    stateVersion++;
}

void AppShell::noteFrames(bool ok, int frames, const std::string& dir)
{
    std::lock_guard<ShellMutex> lock(mutex);
    const bool video = dir.size() > 4 && dir.compare(dir.size() - 4, 4, ".mp4") == 0;   // a recording (F9)
    reportNote.show(video ? QString("Video saved (%1 s)").arg(frames / 30.0, 0, 'f', 1)
                          : ok ? QString("Saved %1 frames").arg(frames) : QString("Couldn't save the frames"), ok, 4000);
    stateVersion++;
}

bool AppShell::typing()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return walk([](AppScreen& s) { return s.typing(); }).end == WalkEnd::Taken;
}

bool AppShell::rawKey(int code, bool repeated)
{
    std::lock_guard<ShellMutex> lock(mutex);
    // (every press comes here first. Shift, tapped while Backspace is held, doesn't end its repeats)
    if (!repeated && !KeyBindings::IsModifier(code)) keyOwner = {};
    return walk([&](AppScreen& s) { return s.rawKey(code, repeated); }).end == WalkEnd::Taken;
}

void AppShell::openPage(int hotkey)
{
    {   // (a page only stands there until the next one comes: nothing opens over it)
        std::lock_guard<ShellMutex> lock(mutex);
        if (statsTrip.moves() && hotkey != HK_DebugReport) return;
    }
    if (hotkey == HK_StatTraining) toggleTraining();        // the stat training mini-games (outside battle)
    else if (hotkey == HK_RouteDex) toggleRouteDex();       // the route Pokedex (outside battle)
    else if (hotkey == HK_DuotoneMenu) toggleMenu();        // the X menu; in battle the round button's menu
    else if (hotkey == HK_DebugReport)                      // (IronDebug.h)
    {
        std::lock_guard<ShellMutex> lock(mutex);
        saveReport("the player pressed the debug report key");
    }
}

// A key held on does no more than its press did: the keys that close, choose and record. Not the arrows, nor
// what writes into a text
static bool OneStepAPress(int qtKey, bool typing)
{
    switch (qtKey)
    {
    case Qt::Key_Escape: case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_F9: case Qt::Key_F10: return true;
    case Qt::Key_Space: return !typing;
    default: return false;
    }
}

bool AppShell::typeKey(const QString& text, int qtKey, bool repeated)
{
    if (repeated && OneStepAPress(qtKey, typing())) return false;
#ifndef IRON_RELEASE   // (the player build: no recording or frame capture)
    if (qtKey == Qt::Key_F9)   // start / stop a video recording (IronControl::ToggleRecording)
    {
        std::lock_guard<ShellMutex> lock(mutex);
        IronControl::ToggleRecording();
        reportNote.show("Recording video: F9 again to stop", true, 2500);
        stateVersion++;
        return true;
    }
    if (qtKey == Qt::Key_F10)   // capture the next 2 s of frames (IronControl::Capture)
    {
        std::lock_guard<ShellMutex> lock(mutex);
        captureFrames();
        return true;
    }
#endif
    std::lock_guard<ShellMutex> lock(mutex);
    took.key.clear();
    // An every-tap screen or a cover ends the walk for every key (D1, D12) but doesn't take it: a
    // key no screen uses must still reach the emulator, where the keyboard plays the DS buttons
    // (MainWindow::keyPressEvent stops at a true: Start on the title screen is a key), and
    // nothing behind it gets it.
    const Walked w = walk([&](AppScreen& sc) {
        const KeyOwner now = keyOwnerOf(sc);   // (before the key: it may close the page, or begin a text)
        if (repeated && now != keyOwner) return false;
        if (!sc.key(qtKey, text)) return false;
        keyOwner = now;
        return true;
    });
    if (w.end != WalkEnd::Passed) took.key = w.by->name();
    return w.end == WalkEnd::Taken;
}

bool AppShell::takeTouchScreenClose()
{
    std::lock_guard<ShellMutex> lock(mutex);
    bool r = touchCloseReq;
    touchCloseReq = false;
    return r;
}

bool AppShell::takeTouchScreenToggle()
{
    std::lock_guard<ShellMutex> lock(mutex);
    bool r = touchToggleReq;
    touchToggleReq = false;
    return r;
}

void AppShell::keepFromGame(u32& mask, bool& touching)
{
    std::lock_guard<ShellMutex> lock(mutex);
    battle.keepFromGame(mask, touching);
}

void AppShell::watchMenuKey(u32 mask)
{
    // EmuThread, the buttons as they go to the game (after the panel and the control port): X on
    // the map with no event running opens the game's field menu, which ours takes over a frame or
    // more later (the IRONMENU ask comes after the game has set up its menu's white band and dim):
    // hide them from the next frame on so the band never shows (frame() keeps them hidden until
    // fieldMenuUp(), or 30 frames if no menu of ours comes)
    std::lock_guard<ShellMutex> lock(mutex);
    const bool xDown = !(mask & (1u << 10));
    static const bool off = qEnvironmentVariableIsSet("IRON_NO_MENU_PREHIDE");   // (tests: the flash back)
    if (!off && xDown && !xWasDown && facts.field && !facts.fieldEvent && menus.wantsX() && !menus.shown())
        menuPreHide = 30;
    xWasDown = xDown;
}

void AppShell::gamepad(NDS* nds, u32& mask)
{
    std::lock_guard<ShellMutex> lock(mutex);
    if ((mask & 0xFFF) != 0xFFF) took.buttons.clear();   // (a button held: who takes it, if a screen does)
    // Skip the title off (Settings page): L + R held while the game starts, which the game's own
    // check (src/code/save/quick_continue.cpp) reads as "show the title" (it checks at ~4 s)
    if (!skipTitle && nds->NumFrames < 600) mask &= ~((1u << 8) | (1u << 9));
    // the event editor's new debug game without Professor Juniper's introduction
    // (IRON_SKIP_INTRO=1, tools/events/debug.py): Select held while the game starts, which
    // quick_continue.cpp reads as "skip the introduction" (a new game only: Nate, a boy, and Hugh)
    if (skipIntro && nds->NumFrames < 600) mask &= ~(1u << 2);
    if (xPressFrames > 0)   // openXMenu(): the game's X, held 4 frames
    {
        xPressFrames--;
        mask &= ~(1u << 10);
    }
    buttonsScreens(nds, mask);   // the list, front to back (quick start's cover, the front, takes them all)
    if (xMenuCall.pressing()) mask &= ~(1u << 10);   // (after them: the page it is for has every button of the player's)
    noteScreenFacts();           // (the season card, training: either may have changed)
}

// The shell's field steps, at every frame's end (the next frame's start reads the zone). The route
// Pokedex tracks the zone and its toast every frame (frame() needs the zone: on the map or not);
// the requests (its page, our Town Map, the story's pages, the Credits page) wait while a cover is
// up: the title, the loading screen, a Menu, the catch card, Pick four, the new-game page, stat
// training and the affix summary (none of them opens over those).
void AppShell::fieldSteps(NDS* nds)
{
    const bool hadToast = routeDex.toastVisible();
    routeDex.track(nds, facts.inBattle, facts.placeNamesHidden);
    // the toast slides in or out, appears or goes: redraw (only then: while it stood still it redrew
    // the whole window every frame for 5.5 s, also under a menu or the place banner; card fnv34toe)
    if (routeDex.toastMoving() || routeDex.toastVisible() != hadToast) stateVersion++;
    // (kept for the next battle: a Gym's badge comes after its battle, on the map)
    if (facts.field && !facts.inBattle && ++badgeFrames >= 60)
        if (const std::optional<int> n = GameData::Badges(nds, routeDex.playerState(nds)))
        {
            badgeFrames = 0;
            battleBug.setBadges(n);
        }
    if (coverUp()) return;
    // the route Pokedex's page is one of our menu screens (MenuRouteDex.cpp, screen 40)
    if (routeDex.takeOpenRequest() && menus.openLocal(40)) stateVersion++;
    if (townMapReq)   // our Town Map by itself (MenuTownMap.cpp, screen 41)
    {
        TownMap::SetMode(townMapReq == 2 ? TownMap::Fly : TownMap::Browse);
        if (!facts.inBattle && routeDex.inField() && menus.openLocal(TownMap::ScreenId)) stateVersion++;
        else TownMap::SetMode(TownMap::Browse);
        townMapReq = 0;
    }
    {
        // the story's once-per-save pages (StoryPages.h): "You've beaten Duotone - for now!" after
        // Cheren (screen 95), Bianca's tier deck after her lesson (screen 96)
        StoryPages::Field f;
        f.playerState = (facts.field && !facts.inBattle) ? routeDex.playerState(nds) : 0;
        f.free = !facts.fieldEvent && !menus.busy() && !training.active() && !roundMenu.isOpen() && !everyTapUp();
        f.zone = routeDex.zone();
        f.devRoom = isDevRoomZone(f.zone);
        f.affixes = !(facts.gameSettings & NewGameSetup::NoAffixes);
        if (story.frame(nds, f, menus)) stateVersion++;
    }
    if (creditsWant > 0)   // Options -> More -> Credits: our page (screen 51) once the game's menu has closed; else the old page
    {
        if (menus.openLocal(51)) { creditsWant = 0; stateVersion++; }
        else if (--creditsWant == 0) { settingsPage.openCredits(); stateVersion++; }
    }
}

bool AppShell::coverUp() const
{
    return std::any_of(screens.begin(), screens.end(), [](const AppScreen* s) { return s->visible() && s->covers(); });
}

bool AppShell::wantsPoint(int x, int y)
{
    std::lock_guard<ShellMutex> lock(mutex);
    return walk([&](AppScreen& s) { return s.wantsPoint(QPoint(x, y)); }).end == WalkEnd::Taken;
}

// A tap nothing took (not a screen, a control or the DS touch screen): front to back, hidden
// screens too (the battle's opening messages come before it is shown), a visible every-tap screen
// or cover ends it: A through the battle's closing or a message, else the text box's message
bool AppShell::tapAnywhere()
{
    std::lock_guard<ShellMutex> lock(mutex);
    const bool taken = walk([](AppScreen& s) { return s.tapAnywhere(); }, true).end == WalkEnd::Taken;
    if (taken) msgTaps.tapped();
    else msgTaps.tappedOn();
    return taken;
}

bool AppShell::turbo()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return std::any_of(screens.begin(), screens.end(), [](const AppScreen* s) { return s->wantsTurbo(); })   // (the list's, hidden or not)
        || controlTurbo;
}

// the round button's "End test battle" (or the B key in a test battle): Run, as fast as possible
void AppShell::endTestBattle()
{
    if (!facts.inBattle || !tests.fighting()) return;
    tests.end();
    roundMenu.close();
    stateVersion++;
}

bool AppShell::hidesControls()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return controlsHidden();
}

bool AppShell::controlsHidden() const
{
    // the list's: the covers played by touch, a phone's Menus and summary, the pages, the phone
    // menu's card, a choice screen, the battle (its affix card, sideways on a phone)
    for (const AppScreen* s : screens)
        if (s->visible() && s->hidesControls(viewFor(*s, paintWin.width(), paintWin.height()))) return true;
    return facts.inBattle && topAspectShown > 0 && topAspectShown < 1.3f;   // upright battles: the battle area replaces them
}

// The on-screen controls show: they are there (controlsThere) and no controller hides them. A controller hides them
// once it is used (IronStick::PadHidesTouch), not by being connected; a touch where one would be,
// or the last controller going away, brings them back.
bool AppShell::buttonsOnScreen() const
{
    return controlsThere() && !IronStick::PadHidesTouch();
}

bool AppShell::controlsUp()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return controlsThere();
}

bool AppShell::controlsShown()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return buttonsOnScreen();
}

bool AppShell::playerIsRosa()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return placeBanner.playerIsRosa();
}

bool AppShell::menuKeyX()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return roundMenu.xInstead();
}

bool AppShell::starterOpening()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return textUI.starterOpening();
}

bool AppShell::selectionScreen()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return !facts.inBattle && !training.active() && textUI.selectionScreen();
}

bool AppShell::trainingOpen()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return fingersTaken();
}

bool AppShell::fingersTaken() const
{
    return std::any_of(screens.begin(), screens.end(), [](const AppScreen* s) { return s->visible() && s->takesEveryFinger(); });
}

void AppShell::trainingTouch(const std::vector<std::pair<int, QPointF>>& points)
{
    std::lock_guard<ShellMutex> lock(mutex);
    for (auto it = screens.rbegin(); it != screens.rend(); ++it)   // (front to back: the front-most takes them)
        if ((*it)->visible() && (*it)->takesEveryFinger()) { (*it)->fingers(points); return; }
}

bool AppShell::menuShown()
{
    std::lock_guard<ShellMutex> lock(mutex);
    return battle.menuUp();
}

// A move pill held HoldMs shows its details (and lifting then doesn't pick it). Checked from
// pictureChanges() (the OpenGL view), paint(), drag() and release(): a phone's native view never
// calls pictureChanges(), so on Android a held move never showed its details and lifting picked it (2026-12-03).

namespace
{
// the OpenGL view's panel rebuilds (noteOverlay; card fqe2x193)
struct OverlayTimes { std::mutex m; double sum[3] = {}, max = 0, partSum = 0, partMax = 0; int n = 0, w = 0, h = 0, partN = 0, partW = 0, partH = 0; };
OverlayTimes& Overlay() { static OverlayTimes o; return o; }
}

void AppShell::noteOverlay(double clearMs, double paintMs, double uploadMs, int w, int h)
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

void AppShell::noteOverlayPart(double ms, int w, int h)
{
    OverlayTimes& o = Overlay();
    std::lock_guard<std::mutex> g(o.m);
    o.partSum += ms; o.partN++; o.partMax = std::max(o.partMax, ms); o.partW = w; o.partH = h;
    static const bool timing = getenv("IRON_PANEL_TIMING") != nullptr;
    if (timing && o.partN % 60 == 0)
        fprintf(stderr, "panel partial %dx%d: %.2f ms (avg of %d, max %.2f)\n", w, h, o.partSum / o.partN, o.partN, o.partMax);
}

QJsonObject AppShell::overlayTiming()
{
    OverlayTimes& o = Overlay();
    std::lock_guard<std::mutex> g(o.m);
    // sums + count: a test takes two readings and divides the differences
    return QJsonObject{{"clear", o.sum[0]}, {"paint", o.sum[1]}, {"upload", o.sum[2]}, {"n", o.n}, {"max", o.max}, {"w", o.w}, {"h", o.h},
                       {"part", o.partSum}, {"part_n", o.partN}, {"part_max", o.partMax}, {"part_w", o.partW}, {"part_h", o.partH}};
}

QRect AppShell::pictureChanges(int w, int h)
{
    std::lock_guard<ShellMutex> lock(mutex);
    battle.holdTick();
    battle.hoverTick();
    if (bannerClock.isValid())   // the editor's banner slides in / out
    {
        if (bannerClock.elapsed() > 6500) { bannerClock.invalidate(); bannerRect = QRect(); }
        stateVersion++;
    }
    // the list's (hidden or not): the test list rolls, its drawer slides, the phone menu rolls, the
    // quick start's cover (its spinner, its fade), the title's PRESS START, the battle's fades, ticker
    // and sliding panel, the Menus, the catch card
    if (std::any_of(screens.begin(), screens.end(), [](AppScreen* s) { return s->animating(); })) stateVersion++;
    // (the text box's version is the shell's to ask: its field popups are a part of their own)
    melonDS::u32 popups = 0;
    melonDS::u32 rest = stateVersion + textUI.version(popups);   // any one changing redraws
    for (const AppScreen* s : screens) rest += s->version();
    if (inst) rest += inst->controlHintTicks();   // (any screen may name a key or a button: controlHint)
    pictureSeen = {rest, popups, movingTick};
    const QRect whole(0, 0, w, h);
    static const bool noParts = getenv("IRON_NO_PANEL_PARTS") != nullptr;   // (the whole picture on every change)
    QRect area;
    auto changed = [&](PicturePart part, const QRect& r) { if (pictureSeen[part] != picturePainted[part]) area |= r.isEmpty() || noParts ? whole : r; };
    changed(PartRest, whole);
    if (area == whole) return area;
    changed(PartPopups, textUI.popupRect(w, h));
    changed(PartMoving, movingRect);
    return area & whole;
}

void AppShell::paintPicture(QPainter& p, int winW, int winH, bool part)
{
    // (the parts record where they're drawn only in a whole paint: FieldPopups' own rect, the moving parts' here)
    FieldPopups::SetPartialPaint(part);
    if (!part)
    {
        MovingParts::RecordBegin(p.device());
        std::lock_guard<ShellMutex> lock(mutex);
        pictureSlide = menus.listSlide();
    }
    paintWindow(p, winW, winH);   // (the emulator thread's own paint: directly, PaintRecord.h isn't needed)
    const QRect moving = part ? QRect() : MovingParts::RecordEnd();
    FieldPopups::SetPartialPaint(false);
    std::lock_guard<ShellMutex> lock(mutex);
    if (!part) movingRect = moving;
    picturePainted = pictureSeen;
}

void AppShell::drag(int x, int y)
{
    std::lock_guard<ShellMutex> lock(mutex);
    if (pressOwner) pressOwner->drag(QPoint(x, y));   // the screen that took the press gets the drag
}

void AppShell::release(int x, int y)
{
    std::lock_guard<ShellMutex> lock(mutex);
    if (AppScreen* o = pressOwner)   // the screen that took the press gets the release (-1, -1 = the finger vanished)
    {
        pressOwner = nullptr;
        o->release(QPoint(x, y), x == -1 && y == -1);
    }
}

void AppShell::wheel(int steps)
{
    std::lock_guard<ShellMutex> lock(mutex);
    took.wheel.clear();
    // an every-tap screen takes every wheel step (D1, D12): stopped counts as taken here
    const Walked w = walk([&](AppScreen& s) { return s.wheel(steps); });
    if (w.end != WalkEnd::Passed) took.wheel = w.by->name();
}

void AppShell::hover(int x, int y)
{
    std::lock_guard<ShellMutex> lock(mutex);
    const Walked w = walk([&](AppScreen& s) { return s.hover(QPoint(x, y)); });
    if (w.end == WalkEnd::Passed) return;
    for (AppScreen* s : screens)   // (back to front: those behind it weren't asked)
    {
        if (s == w.by) break;
        s->hoverEnds();
    }
}

void AppShell::hoverEnds()
{
    std::lock_guard<ShellMutex> lock(mutex);
    for (AppScreen* s : screens) s->hoverEnds();
}

int AppShell::takeOverlayRequest()
{
    std::lock_guard<ShellMutex> lock(mutex);
    int r = overlayRequest;
    overlayRequest = 0;
    return r;
}

void AppShell::readAffixKey()
{
    const AffixLines::Key now{inst && inst->inputHotkeyDown(HK_AffixNumbers), menus.phone(), controlHint(KeyBindings::Buttons + HK_AffixNumbers), &padPictures()};
    if (now == affixKeyNow) return;
    affixKeyNow = now;
    menus.setAffixKey(now);
    affixScreens.setAffixKey(now);
    caught.setAffixKey(now);
    stateVersion++;
}

void AppShell::pausedFrame()
{
    std::lock_guard<ShellMutex> lock(mutex);
    if (inst) hold.paused(~inst->ironInputMask() & DsButton::All);
    readAffixKey();
}

KeyBindings::Hint AppShell::controlHint(int action) const { return inst ? inst->controlHint(action) : KeyBindings::Hint(); }
bool AppShell::padInUse() const { return inst && inst->playsWithPad(); }

bool AppShell::key(int digit)
{
    std::lock_guard<ShellMutex> lock(mutex);
    return keyScreens(digit);
}

// Mutex held.
bool AppShell::keyScreens(int digit)
{
    // 1-9: a row of the game's menu (the text box), a button in battle; an every-tap screen or a
    // cover in front: the digit is nobody's (D1, D12)
    return walk([&](AppScreen& s) { return s.numberKey(digit); }).end == WalkEnd::Taken;
}

bool AppShell::testKey(int digit)
{
    std::lock_guard<ShellMutex> lock(mutex);
    battle.setMovesAtOnce(true);
    const bool taken = keyScreens(digit);
    battle.setMovesAtOnce(false);
    return taken;
}

bool AppShell::click(int x, int y)
{
    std::lock_guard<ShellMutex> lock(mutex);
    battle.noteTap();   // (a Bag / Pokemon panel it opens shows no highlight until a press)
    pressOwner = nullptr;          // (a new press: whoever had the last one lets go)
    took.press.clear();
    return pressScreens(QPoint(x, y)) == WalkEnd::Taken;
}

using namespace PanelStyle;

// Co-op from the feature menu: join with the settings in <ROM dir>/coop.txt (written with
// defaults the first time: a relay on this machine), or leave. Emulator thread (mutex held).
void AppShell::coopToggle()
{
    if (coop.status().phase != CoopSession::Off) { coop.leave(); return; }
    std::string address, name;
    coopConfig(address, name);
    coop.join(address, name);
}

// The relay to use and our name, from <ROM dir>/coop.txt (coop.2.txt for the second window; made
// with defaults if missing)
void AppShell::coopConfig(std::string& address, std::string& name)
{
    address = CoopPage::UnsetRelay;
    name = coopFile.find("coop.txt") != std::string::npos ? "Player" : "Player 2";
    std::ifstream in(coopFile);
    if (!in)
    {
        std::ofstream out(coopFile);
        out << "# Duotone co-op (docs/COOP.md). The relay to join, and the name others see. The Co-op page\n"
               "# shows its relay buttons once the address is another one than this.\n"
               "address = " << CoopPage::UnsetRelay << "\n"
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
// ~2 pixels. Maps with another camera (some interiors) put it a little off. The fit lives in
// FieldPlace.h (with the X menu's pan).
void AppShell::paintCoop(QPainter& p, const AppView& v)
{
    const int winW = v.winW, winH = v.winH;
    if (coopTag.shown() && topScreenShown)
    {
        const QString name = QString::fromStdString(coopTag.name());
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        float hx = 0, hy = 0, persp = 1;
        FieldPlace::Head(float(coopTag.dx()), float(coopTag.dz()), 0, topViewGiven(), hx, hy, persp);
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
        const qreal tw = fm.horizontalAdvance(name) + px * 0.8, th = fm.height() + px * 0.2;
        QRectF tr(head.x() - tw / 2, head.y() - th, tw, th);   // just above the head
        QPainterPath tb;
        tb.addRoundedRect(tr, th / 2, th / 2);
        p.fillPath(tb, QColor(16, 40, 30, 190));
        p.setPen(QColor(236, 248, 240));
        p.drawText(tr, Qt::AlignCenter, name);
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
    QRectF r(px * 0.6, fpsCounter.foot(v, PanelStyle::DeviceScale(p)) + px * 0.6, w, fm.height() + pad);   // (under the FPS counter)
    // chats and waves, newest last, under the status line
    qreal y = r.bottom() + px * 0.4;
    // the line (room, host, ping, each partner's place) is the player's alone (AppAudience, card
    // a172xi85): a video leaves it out and its toasts move up into its place
    // (the partner's VS question in the new look is see-through and stands there: the line waits, the toasts go under it)
    if (const qreal foot = vsPrompt.foot() * winH; foot > 0) y = foot + px * 0.4;
    else if (v.forViewers()) y = r.top();
    else
    {
        QPainterPath bg;
        bg.addRoundedRect(r, r.height() / 2, r.height() / 2);
        p.fillPath(bg, QColor(16, 40, 30, 200));
        p.setPen(QPen(QColor(52, 168, 112), std::max(1.0, px / 10.0)));
        p.drawPath(bg);
        p.setPen(QColor(236, 248, 240));
        p.drawText(r.adjusted(pad, 0, -pad, 0), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(coopLine, Qt::ElideRight, r.width() - 2 * pad));
    }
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
// (the menus open these pages by ShellPage's numbers, the round menu by its items: the same)
static_assert(ShellPage::DevRoom == RoundMenu::DevRoomItem && ShellPage::TestBattles == RoundMenu::TestItem
              && ShellPage::DebugReport == RoundMenu::ReportItem && ShellPage::BattleLog == RoundMenu::LogItem
              && ShellPage::CaptureFrames == RoundMenu::CaptureItem);

void AppShell::menuActivate(int i)
{
    if (i == 0) training.requestToggle();
    else if (i == 1) routeDex.requestToggle();
    else if (i == 2) touchToggleReq = true;
    else if (i == 3) settingsPage.open();
    else if (i == 4) coopPage.open(0);
    else if (i == ShellPage::Credits)   // (Options -> More -> Credits: screen 51, MenuCredits.cpp; else the old page)
    {
        // (the game's menu is still closing when this comes: frame() opens the page once it has)
        if (menus.isEnabled()) creditsWant = 120;
        else settingsPage.openCredits();
    }
    else if (i == RoundMenu::DevRoomItem) devRoom(!isDevRoomZone(routeDex.zone()));
    else if (i == RoundMenu::TestItem && facts.inBattle) endTestBattle();   // in a test battle: End test battle
    else if (i == RoundMenu::TestItem) { tests.reopen(); }
    else if (i == RoundMenu::ReportItem) saveReport("the player picked Debug report");
    else if (i == RoundMenu::LogItem) saveBattleLog();
    else if (i == ShellPage::SendBug) sendBugReport();   // (the X menu's Debug corner)
    else if (i == ShellPage::Account) accountPage.open(accountWanted.trainer, accountWanted.saves);
    else captureFrames();
    roundMenu.setOpen(false);
    stateVersion++;
}

// The event editor's debug mode: "Reached step n · place · event · state saved" at the top of the
// game, in the Duotone style, ~6 s (slides in 0.25 s, out 0.3 s); clicking it opens the event in
// the editor (the editor watches banner_clicks).
void AppShell::paintEditorBanner(QPainter& p, int winW, int winH)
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
// the window's size, the battle area's place, the fades). paintShot = laid out as a window of that
// size (panel_shot); paintAs = a picture of the window (a Recording: the top screen at `top`, or
// not in it).
// who = who it is for: the recorder's Viewers get no private screen or part (AppAudience).
// The lock is held for the whole picture (review M1, 2026-12-11): before, it was let go between
// setting the picture up, the paint and the putting back, and a window paint waiting on it could
// run in a gap with the recorder's audience (the private overlays gone from the window for a frame)
// or its top screen (a misplaced name tag).
void AppShell::paintAs(QPainter& p, int w, int h, const std::optional<QTransform>& top, AppAudience who)
{
    std::lock_guard<ShellMutex> lock(mutex);
    PictureScope scope(*this, AppPicture::Recording, who, true);
    // (the scope puts the window's back; none = no window transform left for a screen that reads it
    // without asking topScreenShown)
    topScreenShown = top.has_value();
    topScreen = top.value_or(QTransform());
    paintLocked(p, w, h);
}

void AppShell::paintShot(QPainter& p, int w, int h, AppAudience who)
{
    std::lock_guard<ShellMutex> lock(mutex);
    PictureScope scope(*this, AppPicture::Shot, who, true);
    paintLocked(p, w, h);
}

AppShell::PaintCheck AppShell::paintCheck(int w, int h, qreal dpr)
{
    const auto picture = [&] {
        QImage i(int(std::ceil(w * dpr)), int(std::ceil(h * dpr)), QImage::Format_ARGB32_Premultiplied);
        i.setDevicePixelRatio(dpr);
        i.fill(QColor(0, 0, 0));
        return i;
    };
    // (the rim stands still while the pictures are made, whatever way this returns)
    struct StillRim
    {
        MenuStyle::SelectionLook& look = MenuStyle::Selection();
        const bool was = look.animated;
        StillRim() { look.animated = false; }
        ~StillRim() { look.animated = was; }
    };
    PaintCheck out{picture(), picture(), picture()};
    std::lock_guard<ShellMutex> lock(mutex);
    PictureScope scope(*this, AppPicture::Shot, AppAudience::Player, true);
    const StillRim still;
    const auto paintInto = [&](QImage& img, const auto& paint) {
        WindowDevice window(img, w, h);
        QPainter p(&window);
        paint(p);
    };
    const auto direct = [&](QPainter& p) { paintLocked(p, w, h); };
    for (int i = 0; i < 2; i++)
    {
        QImage warm = picture();
        paintInto(warm, direct);
    }
    paintInto(out.direct, direct);
    PaintRecord rec;
    paintInto(out.recorded, [&](QPainter& p) {
        paintLocked(rec.begin(p), w, h);
        rec.end();
        rec.replay(p);
    });
    paintInto(out.again, direct);
    out.steps = rec.steps();
    return out;
}

AppShell::PictureScope::PictureScope(AppShell& shell, AppPicture picture, AppAudience audience, bool hits)
    : shell(shell), topScreen(shell.topScreen), topShown(shell.topScreenShown), picture(shell.picture),
      audience(shell.audience), banner(shell.bannerRect), win(shell.paintWin), hits(hits)
{
    // the App screens' tap areas (AppScreen::saveHits; the battle panel's buttons, where it was
    // painted, its fades), round the whole picture: a screen's layout() and the shell's clears
    // in paint() change them before any screen paints
    if (hits) for (AppScreen* sc : shell.screens) sc->saveHits();
    shell.picture = picture;
    shell.audience = audience;
}

AppShell::PictureScope::~PictureScope()
{
    if (hits) for (AppScreen* sc : shell.screens) sc->restoreHits();   // (before `picture` goes back: a Shot's parts are kept for the tests)
    shell.topScreen = topScreen; shell.topScreenShown = topShown;
    shell.picture = picture; shell.audience = audience;
    shell.bannerRect = banner;
    shell.paintWin = win;
}

void AppShell::paintTouchPicture(QPainter& p, const QRectF& r, AppAudience who)
{
    std::lock_guard<ShellMutex> lock(mutex);
    PictureScope scope(*this, picture, who, false);   // (paintsNow: a private screen's backdrop stays out of a video too)
    for (AppScreen* s : screens)
        if (paintsNow(*s)) s->paintTouchPicture(p, r);
}

void AppShell::setDsLayout(const AppDsLayout& l)
{
    std::lock_guard<ShellMutex> lock(mutex);
    std::vector<bool> was;
    was.reserve(screens.size());
    for (const AppScreen* s : screens) was.push_back(s->visible());
    for (AppScreen* s : screens) s->dsLayout(l);
    dsShown = l;
    for (size_t i = 0; i < screens.size(); i++)
        if (screens[i]->visible() != was[i]) { stateVersion++; break; }
}

// The window from the GUI thread: recorded under the lock, drawn without it. The record holds
// copies of what the screens draw (Qt's shared values: shapes, pens, pictures, words), so the
// drawing reads nothing of the shell's; everything the paint writes (the tap areas, where the
// panels were painted, paintWin) is written while recording, under the lock, as before.
void AppShell::paint(QPainter& p, int winW, int winH)
{
    QElapsedTimer t;
    t.start();
    // IRON_PAINT_LOCKED=1: the whole paint under the lock, as before 2026-12-21 (the A/B check:
    // tools/debug/paint_lock.py --measure)
    static const bool locked = getenv("IRON_PAINT_LOCKED") != nullptr;
    if (locked)
    {
        paintWindow(p, winW, winH);
        paintMeter.holdNs.fetch_add(t.nsecsElapsed(), std::memory_order_relaxed);
        paintMeter.paints.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    {
        std::lock_guard<ShellMutex> lock(mutex);
        paintLocked(windowRecord.begin(p), winW, winH);
        windowRecord.end();
    }
    const qint64 held = t.nsecsElapsed();
    windowRecord.replay(p);
    paintMeter.steps.fetch_add(windowRecord.steps(), std::memory_order_relaxed);
    windowRecord.clear();   // (the values go now, not at the next paint: an image the emulator changes meanwhile needn't be copied)
    paintMeter.holdNs.fetch_add(held, std::memory_order_relaxed);
    paintMeter.drawNs.fetch_add(t.nsecsElapsed() - held, std::memory_order_relaxed);
    paintMeter.paints.fetch_add(1, std::memory_order_relaxed);
}

void AppShell::paintWindow(QPainter& p, int winW, int winH)
{
    std::lock_guard<ShellMutex> lock(mutex);
    paintLocked(p, winW, winH);
}

QJsonObject AppShell::lockTiming() const
{
    const ShellMutex::Waits w = mutex.meteredWaits();
    return QJsonObject{{"emu_waits", double(w.count)}, {"emu_wait_ms", w.ms},
                       {"paints", double(paintMeter.paints.load(std::memory_order_relaxed))},
                       {"hold_ms", paintMeter.holdNs.load(std::memory_order_relaxed) / 1e6},
                       {"draw_ms", paintMeter.drawNs.load(std::memory_order_relaxed) / 1e6},
                       {"steps", double(paintMeter.steps.load(std::memory_order_relaxed))}};
}

void AppShell::paintLocked(QPainter& p, int winW, int winH)
{
    MenuPictures::Expire();   // (the painting thread's: Android's GUI thread never runs frame())
    // every overlay's DuoHighlight = the shared selection in this player's colours (MenuStyle)
    {
        const MenuStyle::Theme* mt = &battle.theme().menu;
        PanelStyle::SelectionHook() = [mt](QPainter& q, const QPainterPath& path, qreal w) { MenuStyle::DrawSelection(q, path, w, *mt, false); };
    }
    PanelStyle::LoadGameFont(QString::fromStdString(fontDir));   // every overlay's pixel font
    if (picture != AppPicture::Recording) paintWin = QSize(winW, winH);
    paintNow = QSize(winW, winH);   // (this paint's own size: a recording's may differ from the window's)
    if (picture == AppPicture::Window) battle.holdTick();   // (a held move's details: the phone never calls pictureChanges())
    // last paint's tap areas and parts: set again as each screen paints (a Recording / Shot:
    // paintAs / paintShot keep the window's)
    for (AppScreen* s : screens) s->beginPaint(viewFor(*s, winW, winH));
    paintScreens(p, winW, winH);
}

// --- The list of App screens (AppScreen.h; Refactor 6b) ---

bool AppShell::openMenu(u16 id)
{
    return menus.openLocal(id);
}

bool AppShell::overField() const
{
    return !facts.inBattle && facts.scene != GameScene::StarterScene && !battle.visible();
}

bool AppShell::everyTapUp() const
{
    return std::any_of(screens.begin(), screens.end(), [](const AppScreen* s) { return s->visible() && s->takesEveryTap(); });
}

bool AppShell::pageOpen() const
{
    return std::any_of(screens.begin(), screens.end(), [](const AppScreen* s) { return s->visible() && s->takesEveryTap() && !s->covers(); });
}

// The shell's own places (AppShell.h)
void AppShell::TouchFrameScreen::paint(QPainter& p, const AppView&) { TouchFrame::Paint(p, shell.touchOverlay); }

bool AppShell::RouteDexScreen::visible() const
{
    return shell.overField() && !shell.placeBanner.enabled() && shell.routeDex.toastVisible();
}

void AppShell::RouteDexScreen::paint(QPainter& p, const AppView& v) { shell.routeDex.paintToast(p, v.winW, v.winH); }

bool AppShell::RouteDexScreen::buttons(const AppFrame& f, u32&, const AppButtons& b)
{
    if (!shell.routeDex.takeButtons(b.held, b.pressed, f.game.inBattle)) return false;
    shell.stateVersion++;
    return true;
}

bool AppShell::CoopLineScreen::visible() const
{
    return shell.overField() && (!shell.coopLine.isEmpty() || (shell.coopTag.shown() && shell.topScreenShown));
}

bool AppShell::TouchBandScreen::visible() const { return !TouchFrame::Band(shell.touchOverlay).isEmpty(); }
bool AppShell::TouchBandScreen::wantsPoint(QPoint at) const { return TouchFrame::Band(shell.touchOverlay).contains(at); }

bool AppShell::TouchBandScreen::press(QPoint at)
{
    if (!wantsPoint(at)) return false;
    shell.touchToggleReq = true;
    return true;
}

bool AppShell::EditorBannerScreen::press(QPoint at)
{
    if (!shell.bannerRect.contains(at)) return false;
    shell.bannerClicks++;
    shell.bannerClickedEvent = shell.bannerEvent;
    shell.bannerClock.invalidate();
    shell.bannerRect = QRect();
    shell.stateVersion++;
    return true;
}

AppView AppShell::viewFor(const AppScreen& s, int winW, int winH) const
{
    AppView v;
    v.winW = winW;
    v.winH = winH;
    v.phone = PhoneLayout();
    v.upright = winH > winW;
    v.picture = picture;
    v.audience = audience;
    v.topScreen = topScreen;
    v.topScreenShown = topScreenShown;
    v.game = facts;
    switch (s.area())
    {
    case AppArea::Safe:  v.area = TouchControls::SafeArea(winW, winH); break;
    case AppArea::Intro: v.area = TouchControls::IntroArea(winW, winH); break;
    case AppArea::Full:  v.area = TouchControls::FullArea(winW, winH); break;
    default:             v.area = QRectF(0, 0, winW, winH); break;
    }
    return v;
}

AppFrame AppShell::frameFacts(NDS* nds) const
{
    AppFrame f;
    f.nds = nds;
    f.inst = inst;
    f.instance = inst ? inst->getInstanceID() : 0;
    f.game = facts;
    return f;
}

std::vector<AppShell::Painted> AppShell::paintList() const
{
    size_t from = 0;
    for (size_t i = screens.size(); i-- > 0;)
        if (paintsNow(*screens[i]) && screens[i]->covers()) { from = i; break; }
    std::vector<Painted> drawn;
    for (size_t i = 0; i < screens.size(); i++)
    {
        AppScreen* s = screens[i];
        if (!paintsNow(*s)) continue;
        if (i >= from || std::find(floor.begin(), floor.end(), s) != floor.end()) drawn.push_back({s, false});
        else if (s->showsUnderCovers()) drawn.push_back({s, true});   // (a place behind the cover)
    }
    return drawn;
}

void AppShell::paintScreens(QPainter& p, int winW, int winH)
{
    // from the front-most visible screen that covers the rest (or the back), back to front, with
    // the floor's and the places' (showsUnderCovers) visible screens under a cover: paintList.
    // First every one lays itself out (a screen may place
    // itself by another's rect), then paints
    // (a paint for Viewers leaves the player's private screens out: paintsNow, AppAudience)
    const std::vector<Painted> drawn = paintList();
    auto view = [&](const Painted& d) {
        AppView v = viewFor(*d.screen, winW, winH);
        v.underCover = d.under;
        return v;
    };
    for (const Painted& d : drawn) d.screen->layout(view(d));
    for (const Painted& d : drawn)
    {
        p.save();
        d.screen->paint(p, view(d));   // (a Recording / Shot: paintAs / paintShot keep the tap areas)
        p.restore();
    }
}

template <class Ask>
AppShell::Walked AppShell::walk(Ask ask, bool askHidden) const
{
    for (size_t i = screens.size(); i-- > 0;)
    {
        AppScreen* s = screens[i];
        const bool shown = s->visible();
        if (!shown && !askHidden) continue;
        if (ask(*s)) return {WalkEnd::Taken, s};
        if (!shown) continue;
        // nothing behind it is asked (D9: what a cover doesn't take goes to the game, never to a
        // screen it hides; the title covers and takes nothing)
        if (s->takesEveryTap() || s->covers()) return {WalkEnd::Stopped, s};
    }
    return {};
}

// The screens that come up by themselves after a message (AppScreen::comesAfterMessages): one that
// wasn't up the last time has just come up
void AppShell::noteAfterMessages()
{
    std::vector<AppScreen*> up;
    for (AppScreen* s : screens)
        if (s->comesAfterMessages() && s->visible()) up.push_back(s);
    for (AppScreen* s : up)
        if (std::find(afterMessages.begin(), afterMessages.end(), s) == afterMessages.end()) msgTaps.cameUp();
    afterMessages = std::move(up);
}

AppShell::WalkEnd AppShell::pressScreens(QPoint at)
{
    noteAfterMessages();   // (one may have come up since the last frame's end)
    const Walked w = walk([&](AppScreen& s) { return (s.comesAfterMessages() && msgTaps.meantForMessage()) || s.press(at); });
    if (w.end == WalkEnd::Taken)
    {
        pressOwner = w.by;
        took.press = w.by->name();
    }
    return w.end;
}

void AppShell::buttonsScreens(NDS* nds, u32& mask)
{
    const AppFrame f = frameFacts(nds);
    hold.begin(~mask & DsButton::All, IronStick::HeldDirection(inst ? inst->getInstanceID() : 0));
    if (statsTrip.moves()) hold.nobodys();   // (a page only stands there until the next one comes)
    u32 kept = 0;
    // (asked also while hidden: a screen may note what's held; the battle forgets its last choices)
    const Walked w = walk([&](AppScreen& s)
    {
        hold.reach(&s);
        kept |= s.keepsButtons();   // (before it acts on them)
        mask |= hold.leftOver();
        return s.buttons(f, mask, {hold.pressed(), hold.held()});
    }, true);
    hold.end(w.by, w.end == WalkEnd::Taken ? w.by->eatsButtons() : 0);
    if (w.end == WalkEnd::Taken)
    {
        if (hold.held()) took.buttons = w.by->name();
        mask = DsButton::All;
        if (statsTrip.closing()) mask = affixScreens.leavingKey(mask);   // (the summary under the Stats page)
    }
    // (no screen ended the walk: the game gets what is held as it is, but for what one on the way keeps)
    else if (w.end == WalkEnd::Passed) mask &= ~(hold.leftOver() & ~kept & ~hold.eaten());
}
