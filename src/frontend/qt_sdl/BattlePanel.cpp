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

void AppShell::frame(EmuInstance* inst, NDS* nds, const std::string& romDir)
{
    this->inst = inst;
    IronFx::Tick();   // the screen effects' clock: one emulated frame
    // quick start (LoadingScreen.h): decided once, when the game has just been loaded, with the
    // settings read once here too
    if (!quickChecked && inst)
    {
        quickChecked = true;
        skipTitle = inst->getGlobalConfig().GetBool("Duotone.SkipTitle");   // (Settings page, Game)
        battle.directOn = inst->getGlobalConfig().GetBool("Duotone.DirectBattle") && !getenv("IRON_NO_DIRECT");   // (Settings page, Game)
        battle.hpBoxSize = std::clamp(inst->getGlobalConfig().GetInt("Duotone.HpBoxSize"), 0, 4);   // (Settings page, Game)
        SpriteCredits::HoldEnabled() = inst->getGlobalConfig().GetBool("Duotone.SpriteCredits");   // (Settings page, Game)
        SpriteCredits::Load(romDir);
        creditsRomDir = romDir;
        if (getenv("IRON_HP_BOX_SIZE")) battle.hpBoxSize = std::clamp(atoi(getenv("IRON_HP_BOX_SIZE")), 0, 4);   // (tests)
        battle.targetsByCircle = inst->getGlobalConfig().GetBool("Duotone.TargetsByCircle")   // (Settings page, Game)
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
        battle.abHold = hold && hold[0] == '1';
        GameData::Open(romDir);   // the game data reader's tables for every screen (GameData.h)
        std::lock_guard<std::mutex> lock(mutex);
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
        // the new-game setup page: the game waits before the introduction (src/code/save/new_game.cpp)
        if (newGame.update(nds, routeDex.inField())) stateVersion++;
        // Duotone's menu screens (MenuScreens.h): the game's X menu asks, we attach and draw ours
        menus.load(romDir);
        // the Options screen (MenuOptions.cpp) changes Duotone's settings with this page's code
        if (!MenuOptionsBridge::change)
            MenuOptionsBridge::change = [this](int tab, int row, int dir) { applySetting(tab, row, dir); };
        if (!settingsPage.change) settingsPage.change = [this](int tab, int row, int dir) { applySetting(tab, row, dir); };
        if (!settingsPage.factsNow)
            settingsPage.factsNow = [this]() {
                return SettingsPage::Facts{this->inst ? &this->inst->getGlobalConfig() : nullptr, facts.field && !facts.inBattle, isDevRoomZone(routeDex.zone()),
                                           battle.hpScaleWanted(), rosaSave, creditsRomDir};
            };
        if (!tests.wild)
        {
            tests.wild = [this](u16 packed, bool mine) { coop.requestTestWild(packed, 30, mine); };
            tests.started = [this]() { roundMenu.close(); };
        }
        if (!roundMenu.activate)
        {
            roundMenu.activate = [this](int item) { menuActivate(item); };
            roundMenu.situation = [this]() {
                return RoundMenu::Situation{facts.inBattle, tests.fighting(), facts.scene,
                                            placeBanner.enabled() && placeBanner.seasonCardUp(), training.active()};
            };
            roundMenu.openX = [this]() { openXMenu(); };
        }
        if (!battle.levelUp.name)
        {
            battle.levelUp.name = [this](u16 species, const u16* nick) { return battle.displayName(species, nick); };
            battle.levelUp.nickname = [this](NDS* n, u32 bm, u16 out[11]) { battle.readNickname(n, bm, out); };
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
        if (menus.update(nds, routeDex.inField() && !facts.inBattle && !facts.battleLoaded, routeDex.playerState(nds))) stateVersion++;
        if (const int w = menus.takeTouchWant(); w > 0 && !touchOverlayUp) touchToggleReq = true;   // the game's own screen for an entry
        else if (w < 0 && touchOverlayUp) touchCloseReq = true;
        if (const int page = menus.takeDuotonePage(); page >= 0) menuActivate(page);   // a Duotone row, after the menu closed
        // this save's settings (the battle numbers are the panel's to leave out)
        const u16 gs = NewGameSetup::CurrentSettings(nds, routeDex.playerState(nds));
        if (gs != facts.gameSettings) { facts.gameSettings = gs; stateVersion++; }
        // Engine 9: a Pokemon's affixes on the summary and party screens (AffixScreens.h)
        affixScreens.load(romDir);
        if (affixScreens.update(nds, facts.inBattle || facts.battleLoaded, routeDex.playerState(nds),
                                !(facts.gameSettings & NewGameSetup::NoLevelCap), !(facts.gameSettings & NewGameSetup::NoAffixes)))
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
    // the battle (BattleScreen.h): its mailboxes, then the game's view mailbox (the shell's), then
    // the battle itself, all read WITHOUT the lock (BattlePanel::read)
    battle.readMailboxes(nds);
    writeViewMailbox(nds);
    BattlePanel::State s = battle.read(nds);
    // on a map outside battle (GameFacts::field, stored with the battle's snapshot below)
    const bool onMap = !s.inBattle && !s.battleLoaded && routeDex.inField() && !caught.shown();   // (the caught screen: still the battle's proc, CaughtScreen.h)
    // a beaten trainer leaving (Floccesy Woods / the Rift Grotto: IronLeave.h): the game's script
    // asks through story variables; the effect goes on the trainer's sprite
    IronLeave::Frame(nds, onMap ? routeDex.playerState(nds) : 0, onMap, topAspectShown);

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

    battle.readShared(nds, s);   // a battle shared with the partner, the engine's numbers, effects, Bianca's demo, the sprites
    if (nds->GetNDSSaveLength() > 0x19421) rosaSave = nds->GetNDSSave()[0x19421] == 1;   // (the save's player block +0x21: the cards' colours)
    std::lock_guard<std::mutex> lock(mutex);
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
    if (!onMap) { settingsPage.close(); coopPage.close(); tests.close(); }
    // quick start: the loading screen until we've been on the map a moment, or 90 s of game time
    if (loadingScreen.step(onMap && !s.inBattle && routeDex.inField(), s.inBattle))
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
        tf.field = onMap;
        tf.inBattle = s.inBattle;
        tf.menuReady = s.mode == BattlePanel::Actions && s.sub == 4;
        int slot = 0;
        for (int k : {0, 1, int(BattlePanel::FoeCentre)})
            tf.foes[slot++] = {s.targets[k].valid, int(s.targets[k].species), int(s.targets[k].hp)};
        tf.mayReopen = !roundMenu.isOpen() && !training.active();
        tf.instance = inst ? inst->getInstanceID() : 0;
        tests.update(nds, tf);
        if (tests.version() != testVer) stateVersion++;
        // "End test battle": Run at every menu, A through every message, at full speed, until
        // we're back on the map (a failed escape just runs again next turn)
        if (tests.ending()) battle.runToEnd(s);
    }
    // timed notes: redrawn once when their time is up, to take them away (nothing else would:
    // the rule at pictureChanges)
    if (reportNote.expire()) stateVersion++;
    if (battle.hintExpired()) stateVersion++;   // the >> hint
    battle.store(s);
    // the facts every screen reads (GameFacts), from the same read and at the same moment as the
    // battle's snapshot, so the two always agree
    facts.inBattle = s.inBattle;
    facts.battleLoaded = s.battleLoaded;
    facts.field = onMap;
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
    textUI.frame(nds, ((!s.inBattle && !s.battleLoaded) || caught.frameEnabled()) && !training.active());
    {
        const u32 cv = caught.version();
        caught.frame(nds, s.inBattle, s.battleLoaded, onMap, routeDex.playerState(nds), textUI);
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
        bf.rosa = battle.playerSex == 1;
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
        bf.choiceUp = textUI.choiceUp() || menus.busy() || training.active()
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
        if (on != battle.ffOn || sp != battle.ffSpeed) { battle.ffOn = on; battle.ffSpeed = sp; stateVersion++; }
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
    coop.frame(nds, onMap ? routeDex.playerState(nds) : 0);
    // the gadget screens' co-op facts (the C-Gear's status, the Pal Pad's partners: MenuGadgets.h)
    if (!romDataDir.empty()) MenuGadgets::CoopFeed(coop, romDataDir + "/coop_partners" + (inst ? inst->ironSlotTag() + inst->instanceFileSuffix() : std::string()) + ".txt");
    {
        CoopSession::Status cs = coop.status();
        if (!cs.peers.empty()) battle.sharedPartner = QString::fromStdString(cs.peers[0].name);
        // a room's fast forward is its host's (CoopSession::fastForward): a guest's >> is greyed
        const bool lockFF = cs.phase == CoopSession::Connected && !cs.host && !cs.room.empty();
        if (lockFF != battle.ffLocked) { battle.ffLocked = lockFF; stateVersion++; }
        // the partner's VS challenge: a card on the field until it's answered (or a minute passes)
        {
            CoopSession::VsAsk vs = coop.incomingVs();
            bool show = vs.pending && onMap;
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
        bool tag = cs.tagValid && onMap && !textUI.isVisible() && std::fabs(cs.tagDx) <= 9 && cs.tagDz >= -6 && cs.tagDz <= 6;
        QString tname = QString::fromStdString(cs.tagName);
        auto q = [](double v) { return std::lround(v * 32); };
        if (tag != coopTag || tname != coopTagName || (tag && (q(cs.tagDx) != q(coopTagDx) || q(cs.tagDz) != q(coopTagDz))))
        { coopTag = tag; coopTagDx = cs.tagDx; coopTagDz = cs.tagDz; coopTagName = std::move(tname); stateVersion++; }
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
        // (the title screen reads the game in frameScreens, at the end: TitleScreen::frame)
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
        facts.scene = battle.overlayVisible || battle.faintShown || (battle.state.subMenu && !battle.driveHidden) ? GameScene::BattleGameScreen : GameScene::Battle;
    else if (pselBottom) facts.scene = GameScene::StarterScene;
    else if (facts.battleLoaded) facts.scene = GameScene::BattleIntro;
    else facts.scene = facts.field ? GameScene::Field : GameScene::Other;
    frameScreens(nds);   // the App screens' own reads (AppShell::frameOrder), with this frame's facts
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
        inBattle = facts.inBattle || facts.battleLoaded;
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

void AppShell::toggleTraining()
{
    std::lock_guard<std::mutex> lock(mutex);
    roundMenu.close();
    training.requestToggle();
}

void AppShell::forgetPlace(const std::string& name)
{
    std::lock_guard<std::mutex> lock(mutex);
    routeDex.forget(name);
}

void AppShell::toggleRouteDex()
{
    std::lock_guard<std::mutex> lock(mutex);
    roundMenu.close();
    if (menus.localShown()) { menus.closeLocal(); stateVersion++; return; }   // (P again closes our page)
    routeDex.requestToggle();
}

void AppShell::openTownMap(bool fly)
{
    std::lock_guard<std::mutex> lock(mutex);
    roundMenu.close();
    if (menus.localShown()) { menus.closeLocal(); stateVersion++; return; }
    townMapReq = fly ? 2 : 1;
}

void AppShell::toggleTestBattles()
{
    std::lock_guard<std::mutex> lock(mutex);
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
    std::lock_guard<std::mutex> lock(mutex);
    if (!facts.field || training.active()) return;
    // on the map the feature menu is folded into the X menu (2026-12-02, docs/MENUS.md "The
    // fold"): M opens it (closes it when it's up); in battle the round button's menu as before
    if (!facts.inBattle) { openXMenu(); return; }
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
        battle.directOn = !cfg.GetBool("Duotone.DirectBattle");
        cfg.SetBool("Duotone.DirectBattle", battle.directOn);
        QMetaObject::invokeMethod(qApp, []() { Config::Save(); }, Qt::QueuedConnection);
        stateVersion++;
        return;
    }
    if (tab == 2 && row == 3)   // the HP boxes' size: Auto, Small, Normal, Large, Extra large
    {
        battle.hpBoxSize = (std::clamp(cfg.GetInt("Duotone.HpBoxSize"), 0, 4) + (dir < 0 ? 4 : 1)) % 5;
        cfg.SetInt("Duotone.HpBoxSize", battle.hpBoxSize);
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
        battle.targetsByCircle = !cfg.GetBool("Duotone.TargetsByCircle");
        cfg.SetBool("Duotone.TargetsByCircle", battle.targetsByCircle);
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
AppShell::MoveCtx AppShell::moveContext(NDS* nds)
{
    std::lock_guard<std::mutex> lock(mutex);
    MoveCtx m;
    if (loadingScreen.up() || training.active()) { m.context = 2; return m; }
    // (the PC's feature menu leaves the buttons to the game: walking stays walking under it)
    const bool ours = menus.shown() || (roundMenu.isOpen() && PhoneLayout()) || settingsPage.isOpen() || tests.isOpen() || coopPage.isOpen() || newGame.shown()
        || teamPreview.shown() || textUI.selectionScreen() || !textUI.dialogue().isEmpty() || !textUI.menuRows().isEmpty();
    if (facts.field && !facts.fieldEvent && !ours)
        if (u32 ps = routeDex.playerState(nds))
        {
            m.context = 0;
            m.playerState = ps;
        }
    return m;
}

AppShell::FieldInfo AppShell::fieldInfo(NDS* nds)
{
    std::lock_guard<std::mutex> lock(mutex);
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
    std::lock_guard<std::mutex> lock(mutex);
    if (c.contains("champion_any")) battle.champDemo.setAnyBattle(c["champion_any"].toBool());
    return story.deckControl(c);
}

QString AppShell::beatenControl(const QJsonObject& c)
{
    std::lock_guard<std::mutex> lock(mutex);
    return story.beatenControl(c);
}

QJsonObject AppShell::controlState(NDS* nds)
{
    std::lock_guard<std::mutex> lock(mutex);
    QJsonObject o;
    o["battle"] = facts.inBattle;
    o["field"] = facts.field;
    o["scene"] = SceneName(facts.scene);   // (GameFacts::scene)
    o["paint_win"] = QJsonArray{paintWin.width(), paintWin.height()};   // (the window's size as paint() last laid it out)
    o["battle_loaded"] = facts.battleLoaded;
    battle.controlState(o, nds);   // the battle's keys: its panel, the direct controls, the message, the engine's numbers (BattleScreen.cpp)
    if (u32 ps = facts.field ? routeDex.playerState(nds) : 0)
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
    // which App screen took the last tap / wheel step / typed key ("" = none: the shell's old
    // chains); the tap tests of the list's order (tools/debug/app_order.py)
    o["input_took"] = QJsonObject{{"press", QString::fromStdString(took.press)}, {"wheel", QString::fromStdString(took.wheel)}, {"key", QString::fromStdString(took.key)}};
    o["tests"] = tests.state();   // Test battles (TestBattles.h)
    o["vs"] = battle.state.vs;
    o["waiting_partner"] = battle.state.waitingPartner;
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
        for (const BattlePanel::CreditSprite& c : battle.creditSprites)
        {
            const QRectF w = topScreen.mapRect(c.ds);
            spr.append(QJsonObject{{"species", c.species}, {"form", c.form}, {"shiny", c.shiny}, {"ours", c.ours},
                                   {"rect", QJsonArray{w.x(), w.y(), w.width(), w.height()}}});
        }
        sc["battle_sprites"] = spr;
        sc["holding"] = battle.spriteHold.on;
        if (battle.spriteHold.shown)
        {
            const SpriteCredits::Card card = SpriteCredits::CardFor(battle.spriteHold.who.species, battle.spriteHold.who.form, battle.spriteHold.who.ours, battle.spriteHold.who.shiny, false);
            sc["card"] = QJsonObject{{"species", battle.spriteHold.who.species}, {"subtitle", card.subtitle},
                                     {"lines", QJsonArray::fromStringList(card.lines)}, {"ours", card.ours}};
        }
        sc["page_open"] = settingsPage.creditsShown();
        o["sprite_credits"] = sc;
    }
    {
        // Engine 9: the HP boxes' tap areas and the open affix pop-up
        QJsonArray boxes;
        for (const auto& [r, id, ours] : battle.hpBoxRects)
            boxes.append(QJsonObject{{"id", id}, {"ours", ours}, {"rect", QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}}});
        o["hp_boxes"] = boxes;
        o["affix_view"] = QJsonDocument::fromJson(QByteArray::fromStdString(battle.affixJson)).array();   // (the host's view, as read)
        auto it = battle.affixPopup >= 0 ? battle.affixInfo.find(battle.affixPopup) : battle.affixInfo.end();
        if (it != battle.affixInfo.end())
        {
            QJsonArray names;
            for (const QString& n : it->second.affixes) names.append(n);
            const QRectF r = battle.affixPopupRect;
            o["affix_popup"] = QJsonObject{{"id", battle.affixPopup}, {"tier", BattlePanel::TierName(it->second.rarity)}, {"affixes", names}, {"big", battle.affixPopupBig},
                                           {"rect", QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}}};
        }
        else o["affix_popup"] = QJsonValue();
    }
    o["team_preview"] = teamPreview.state();   // Pick four's screen (shown, picks, rects in window pixels)
    o["menus"] = menus.state();
    o["title"] = titleScreen.state();       // the title screen (TitleScreen.h)
    o["loading"] = loadingScreen.state();   // the quick start's loading screen (LoadingScreen.h)
    QJsonObject bianca = story.deckState();   // Bianca's lesson (BiancaLesson.h, screen 96; StoryPages.h)
    bianca["champion"] = battle.champDemo.state();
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
    o["banner_clicks"] = bannerClicks;          // the editor's banner (debug mode): clicks so far
    o["banner_event"] = bannerClickedEvent;     // and the event the last click was for
    o["dialogue"] = textUI.dialogue();   // field messages on the screen (the event editor's debug mode)
    o["menu_rows"] = QJsonArray::fromStringList(textUI.menuRows());
    return o;
}

QString AppShell::controlCoop(const QJsonObject& c)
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
void AppShell::saveBattleLog()
{
    const int id = inst ? inst->getInstanceID() : 0;
    std::string dir = IronDebug::NewFolder("battle");
    int n = dir.empty() ? -1 : IronEngine::SaveBattleLogs(dir);
    IronDebug::Event(id, "engine", "battle log: %d battle(s) saved to %s", n, dir.c_str());
    coop.notice(n > 0 ? "Battle log saved" : n == 0 ? "No engine battles to save yet" : "Couldn't save the battle log");
}

void AppShell::saveReport(const char* why)
{
    const int id = inst ? inst->getInstanceID() : 0;
    // what the panel reads (the flight recorder's last lines): in battle, which Pokemon it thinks
    // is choosing and where it found that, for reports like "the moves were another Pokemon's"
    if (facts.inBattle)
        IronDebug::Event(id, "panel", "report: choosing species %u (chooser %u, mode %d) rec0 %08x ourActive %08x %08x "
                         "frontTable %08x pokeCon %08x (client %d, style %d) battleMailbox %08x ourParty %08x moves %u %u %u %u",
                         unsigned(battle.state.species), unsigned(battle.state.chooser), int(battle.state.mode), battle.ram.rec0, battle.ram.ourActive[0], battle.ram.ourActive[1], battle.ram.frontTable, battle.ram.mbPokeCon,
                         battle.ram.mbMyClient, battle.ram.mbStyle, battle.ram.btlMb, battle.ram.ourParty, unsigned(battle.state.moves[0].id),
                         unsigned(battle.state.moves[1].id), unsigned(battle.state.moves[2].id), unsigned(battle.state.moves[3].id));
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
    std::lock_guard<std::mutex> lock(mutex);
    const bool video = dir.size() > 4 && dir.compare(dir.size() - 4, 4, ".mp4") == 0;   // a recording (F9)
    reportNote.show(video ? QString("Video saved (%1 s)").arg(frames / 30.0, 0, 'f', 1)
                          : ok ? QString("Saved %1 frames").arg(frames) : QString("Couldn't save the frames"), ok, 4000);
    stateVersion++;
}

bool AppShell::typeKey(const QString& text, int qtKey)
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
        took.key.clear();
        const WalkEnd front = keyScreens(qtKey, text, &titleScreen, &loadingScreen);   // the list's part in front of the old chain
        if (front != WalkEnd::Passed) return front == WalkEnd::Taken;   // (stopped: the game gets the key, nothing behind)
        if (menus.typeKey(text, qtKey)) return true;         // our menu screens: Esc, digits
        if (newGame.typeKey(text, qtKey)) return true;       // the setup page: 1-4, arrows, Space, Enter
        if (teamPreview.typeKey(text, qtKey)) return true;   // Pick four: 1-6, Enter, Backspace
        if (caught.typeKey(text, qtKey, textUI)) return true;   // the caught screen: the nickname
        // the pages: the co-op page takes the room code and the address; the open page stops every
        // other key (D12: before, a digit picked a row of a game menu under it, or a move in battle)
        const WalkEnd pageEnd = keyScreens(qtKey, text, &settingsPage, &coopPage);
        if (pageEnd != WalkEnd::Passed) return pageEnd == WalkEnd::Taken;
    }
    return textUI.typeKey(text, qtKey);
}

bool AppShell::takeTouchScreenClose()
{
    std::lock_guard<std::mutex> lock(mutex);
    bool r = touchCloseReq;
    touchCloseReq = false;
    return r;
}

bool AppShell::takeTouchScreenToggle()
{
    std::lock_guard<std::mutex> lock(mutex);
    bool r = touchToggleReq;
    touchToggleReq = false;
    return r;
}

void AppShell::watchMenuKey(u32 mask)
{
    // EmuThread, the buttons as they go to the game (after the panel and the control port): X on
    // the map with no event running opens the game's field menu, which ours takes over a frame or
    // more later (the IRONMENU ask comes after the game has set up its menu's white band and dim):
    // hide them from the next frame on so the band never shows (frame() keeps them hidden until
    // fieldMenuUp(), or 30 frames if no menu of ours comes)
    std::lock_guard<std::mutex> lock(mutex);
    const bool xDown = !(mask & (1u << 10));
    static const bool off = qEnvironmentVariableIsSet("IRON_NO_MENU_PREHIDE");   // (tests: the flash back)
    if (!off && xDown && !xWasDown && facts.field && !facts.fieldEvent && menus.wantsX() && !menus.shown())
        menuPreHide = 30;
    xWasDown = xDown;
}

void AppShell::gamepad(NDS* nds, u32& mask)
{
    std::lock_guard<std::mutex> lock(mutex);
    // Skip the title off (Settings page): L + R held while the game starts, which the game's own
    // check (src/code/save/quick_continue.cpp) reads as "show the title" (it checks at ~4 s)
    if (!skipTitle && nds->NumFrames < 600) mask &= ~((1u << 8) | (1u << 9));
    // the event editor's new debug game without Professor Juniper's introduction
    // (IRON_SKIP_INTRO=1, tools/events/debug.py): Select held while the game starts, which
    // quick_continue.cpp reads as "skip the introduction" (a new game only: Nate, a boy, and Hugh)
    if (skipIntro && nds->NumFrames < 600) mask &= ~(1u << 2);
    if (buttonsScreens(nds, mask, &titleScreen, &loadingScreen)) return;   // the list's part in front of the old chain
    if (loadingScreen.up())   // quick start: the loading screen presses A (LoadingScreen::drive)
    {
        routeDex.update(nds, 0xFFF, facts.inBattle);   // (tracks the zone: how it knows we're on the map)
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
    battle.padAffixWalk(mask);   // Engine 9: in battle L walks the affix pop-ups (BattleScreen.cpp)
    battle.padTapA(mask);   // a tap on the battle screen pressing A (BattleScreen.cpp)
    if (placeBanner.takeButtons(mask))   // the season card (after a quick start): A moves on
    {
        mask = 0xFFF;
        lastPad = 0xFFF;
        stateVersion++;
        return;
    }
    // the route Pokedex's data: tracks the zone every frame; Select + L asks for its page (the game doesn't get them)
    bool hadToast = routeDex.toastVisible();
    if (!training.active() && routeDex.update(nds, mask, facts.inBattle))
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
        if (!facts.inBattle && routeDex.inField() && menus.openLocal(TownMap::ScreenId)) stateVersion++;
        else TownMap::SetMode(TownMap::Browse);
        townMapReq = 0;
    }
    {
        // the story's once-per-save pages (StoryPages.h): "You've beaten Duotone - for now!" after
        // Cheren (screen 95), Bianca's tier deck after her lesson (screen 96)
        StoryPages::Field f;
        f.playerState = (facts.field && !facts.inBattle) ? routeDex.playerState(nds) : 0;
        f.free = !facts.fieldEvent && !menus.busy() && !training.active() && !settingsPage.isOpen() && !roundMenu.isOpen() && !tests.isOpen() && !loadingScreen.up();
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
    // stat training overlay: while open it gets every DS button and the game gets none
    bool wasTraining = training.active();
    if (training.update(nds, mask, facts.inBattle))
    {
        mask = 0xFFF;
        lastPad = 0xFFF;
        stateVersion++;   // animated: redraw every frame
        return;
    }
    if (wasTraining) stateVersion++;
    // the pages: the co-op page, Test battles' list, the Settings page (front to back); every
    // button is the open one's
    if (buttonsScreens(nds, mask, &settingsPage, &coopPage)) return;
    if (buttonsScreens(nds, mask, &roundMenu, &roundMenu)) return;   // the phone menu: every button is its own while open
    textUI.gamepad(mask);   // presses for clicks / number keys on the text overlay
    u32 pressed = lastPad & ~mask;   // active low: just pressed
    lastPad = mask;
    battle.battleButtons(pressed, mask);   // the battle's own buttons: the Bag / Pokemon panel's, the cursor, A / B (BattleScreen.cpp)
}

bool AppShell::isVisible()
{
    std::lock_guard<std::mutex> lock(mutex);
    return std::any_of(screens.begin(), screens.end(), [](const AppScreen* s) { return s->visible(); })   // (the list's)
        || battle.champDemo.showing() || menus.shown() || newGame.shown() || teamPreview.shown() || caught.shown() || affixScreens.shown() || facts.inBattle || (facts.battleLoaded && (battle.state.showMessage || !battle.abilityTabs.empty())) || training.active() || routeDex.toastVisible()
        || textUI.isVisible() || facts.field || !coopLine.isEmpty() || bannerClock.isValid();
}

bool AppShell::wantsPoint(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (const WalkEnd e = pointScreens(QPoint(x, y), &titleScreen, &loadingScreen); e != WalkEnd::Passed) return e == WalkEnd::Taken;   // the list's part in front of the old chain
    if (teamPreview.shown() || newGame.shown() || menus.shown() || caught.shown()) return true;   // Pick four / the setup page / our menus / the caught screen: every touch is the screen's
    if (affixScreens.shown() && affixScreens.covers(x, y)) return true;   // the summary / party affix screens (tabs; the rest does nothing)
    if (TouchFrame::Band(touchOverlay).contains(x, y)) return true;   // portrait: the touch screen's top band (close)
    if (bannerClock.isValid() && bannerRect.contains(x, y)) return true;   // the editor's banner
    if (facts.field && placeBanner.hitTier(x, y)) return true;   // the place banner's NEW tier (opens the route Pokedex)
    if (facts.field && placeBanner.hitCard(x, y)) return true;   // the arrival card (a tap dismisses it)
    if (placeBanner.enabled() && placeBanner.seasonCardUp()) return true;   // the season card: a tap anywhere moves on
    // the co-op page, the VS prompt (Accept / Decline), Test battles' list, the Settings page (Close
    // and its rows); an open page stops the walk (nothing behind is asked)
    if (const WalkEnd e = pointScreens(QPoint(x, y), &settingsPage, &coopPage); e != WalkEnd::Passed) return e == WalkEnd::Taken;
    if (facts.inBattle && (battle.sidePanel || battle.driveHidden)) return true;   // the Bag / Pokemon panel takes every touch
    if (facts.inBattle)
    {
        if (pointScreens(QPoint(x, y), &roundMenu, &roundMenu) == WalkEnd::Taken) return true;   // the round button (Debug report), its open menu
        if (battle.hitFF(x, y)) return true;   // >> (also while a message is up)
        if (pointScreens(QPoint(x, y), &testQuick, &testQuick) == WalkEnd::Taken) return true;   // a test battle's panel
        for (const auto& [r, id, ours] : battle.hpBoxRects)   // Engine 9: an HP box with a rarity (its affix pop-up)
            if (r.contains(x, y) && battle.affixInfo.count(id) && battle.affixInfo.at(id).rarity > 0) return true;
        if (battle.state.mode == BattlePanel::Hidden || battle.overlayVisible || battle.faintShown || battle.state.subMenu) return false;
        for (int i = 0; i < 6; i++) if (battle.hitButton(i, x, y)) return true;
        return battle.hitBack(x, y) || battle.hitShift(x, y) || battle.hitMega(x, y) || battle.nearBattleButton(x, y) >= 0;
    }
    if (pointScreens(QPoint(x, y), &roundMenu, &roundMenu) == WalkEnd::Taken) return true;   // on the map: the button; an open menu: a tap anywhere picks or closes it
    return textUI.wantsPoint(x, y);
}

bool AppShell::tapAnywhere()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (teamPreview.shown() || newGame.shown() || menus.shown()) return false;   // (never Confirm, never A)
    if (settingsPage.isOpen() || tests.isOpen() || coopPage.isOpen() || roundMenu.isOpen() || training.active()) return false;
    if (battle.state.engineEnding && !battle.overlayVisible) { battle.pressTapA(false); return true; }   // the closing's last wait
    // (the battle's opening messages, "A wild Patrat appeared!", come while the battle code is
    // loaded but before the menu is found: inBattle is still false then, and the tap went to the
    // map's text overlay, which has no message, so nothing happened: Kanban 9m4tietj, 2026-12-02)
    if (facts.inBattle || (facts.battleLoaded && battle.state.showMessage))
    {
        if (battle.state.mode != BattlePanel::Hidden || battle.overlayVisible || battle.faintShown || battle.state.subMenu || !battle.state.showMessage) return false;
        battle.pressTapA(true);
        return true;
    }
    return textUI.tapAnywhere();
}

// A hash of the battle message shown (pressTapA: is it still the one tapped?)

bool AppShell::turbo()
{
    std::lock_guard<std::mutex> lock(mutex);
    return std::any_of(screens.begin(), screens.end(), [](const AppScreen* s) { return s->wantsTurbo(); })   // (the list's, hidden or not)
        || controlTurbo || caught.turbo();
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
    std::lock_guard<std::mutex> lock(mutex);
    if (teamPreview.shown() || newGame.shown() || caught.shown()) return true;   // Pick four's screen / the setup page / the caught screen: touch / the controller
    if (menus.shown() && PhoneLayout()) return true;            // our menu screens on a phone: touch-sized, no DS buttons
    for (const AppScreen* s : screens)   // the list's: the pages (played by touch), the phone menu's card
        if (s->visible() && s->hidesControls(viewFor(*s, paintWin.width(), paintWin.height()))) return true;
    if (affixScreens.phoneSummary() && !facts.inBattle) return true;   // Engine 9: the phone summary has its own buttons
    if (facts.inBattle && battle.affixPopup >= 0 && battle.affixPopupBig) return true;   // Engine 9: the phone's affix card in the middle
    if (facts.inBattle && topAspectShown > 0 && topAspectShown < 1.3f) return true;   // upright battles: the battle area replaces them
    // sideways battles (the user's design, 2026-12-01): the battle screen is played by touch (a
    // controller still walks its buttons); the game's own Bag / Pokemon screens keep them
    if (PhoneLayout() && (facts.inBattle || (facts.battleLoaded && battle.state.showMessage)) && !battle.overlayVisible && !battle.faintShown && (!battle.state.subMenu || battle.driveHidden))
        return true;
    return !facts.inBattle && !training.active() && textUI.selectionScreen();
}

bool AppShell::starterOpening()
{
    std::lock_guard<std::mutex> lock(mutex);
    return textUI.starterOpening();
}

bool AppShell::selectionScreen()
{
    std::lock_guard<std::mutex> lock(mutex);
    return !facts.inBattle && !training.active() && textUI.selectionScreen();
}

bool AppShell::trainingOpen()
{
    std::lock_guard<std::mutex> lock(mutex);
    return training.active();
}

void AppShell::trainingTouch(const std::vector<std::pair<int, QPointF>>& points)
{
    std::lock_guard<std::mutex> lock(mutex);
    training.touch(points);
}

bool AppShell::menuShown()
{
    std::lock_guard<std::mutex> lock(mutex);
    return facts.inBattle && battle.state.mode != BattlePanel::Hidden && !battle.overlayVisible && !battle.faintShown;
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
    std::lock_guard<std::mutex> lock(mutex);
    battle.holdTick();
    if (battle.tickerRunning && facts.inBattle && battle.state.mode == BattlePanel::Moves) stateVersion++;   // the description scrolls
    if (bannerClock.isValid())   // the editor's banner slides in / out
    {
        if (bannerClock.elapsed() > 6500) { bannerClock.invalidate(); bannerRect = QRect(); }
        stateVersion++;
    }
    // the list's (hidden or not): the test list rolls, its drawer slides, the phone menu rolls, the
    // quick start's cover (its spinner, its fade), the title's PRESS START
    if (std::any_of(screens.begin(), screens.end(), [](AppScreen* s) { return s->animating(); })) stateVersion++;
    if (menus.animating()) stateVersion++;                                        // so do our menu screens
    if (battle.msgFading || (battle.flashOn && facts.inBattle && battle.state.mode == BattlePanel::Targets) || battle.sideSliding || battle.wideAnim) stateVersion++;   // the battle's message box fades, a damage range flashes
    melonDS::u32 popups = 0;
    melonDS::u32 rest = stateVersion + textUI.version(popups) + teamPreview.version() + newGame.version() + affixScreens.version() + menus.version();   // any one changing redraws
    for (const AppScreen* s : screens) rest += s->version();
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

void AppShell::paintPicture(QPainter& p, int winW, int winH, bool part)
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

void AppShell::drag(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (pressOwner) { pressOwner->drag(QPoint(x, y)); return; }   // an App screen took the press: it gets the drag
    if (menus.shown()) { menus.drag(x, y); return; }   // (a list of ours dragged along)
    if (teamPreview.shown() || newGame.shown()) return;
    if (caught.shown()) { textUI.drag(x, y); return; }
    // (the phone menu: a drag scrolls its tiles, to it as the press's owner, above)
    if (affixScreens.drag(x, y)) { stateVersion++; return; }   // the summary: a move held and dragged onto another (SummaryExtras.inl)
    // (the Settings page's drag: to it as the press's owner, above)
    // (Test battles' list: a drag scrolls it, to it as the press's owner, above)
    if (!facts.inBattle) { textUI.drag(x, y); return; }
    if (battle.movePress < 0) return;
    battle.holdTick();
    const int nearBtn = battle.battleUpright ? -1 : battle.nearBattleButton(x, y);
    if (battle.hitButton(battle.movePress, x, y) || nearBtn == battle.movePress) return;
    for (int i = 0; i < 4; i++)
        if (battle.moveInfoShown && (battle.hitButton(i, x, y) || nearBtn == i)) { battle.movePress = i; stateVersion++; return; }   // slide to another move's details
    if (!battle.moveInfoShown) battle.movePress = -1;   // slid off before it showed: no move
}

void AppShell::release(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (AppScreen* o = pressOwner)   // an App screen took the press: it gets the release (-1, -1 = the finger vanished)
    {
        pressOwner = nullptr;
        o->release(QPoint(x, y), x == -1 && y == -1);
        return;
    }
    if (menus.shown()) { menus.lift(x, y); return; }
    if (newGame.shown()) { newGame.lift(x, y); return; }
    if (teamPreview.shown()) { teamPreview.lift(x, y); return; }
    if (caught.shown()) { textUI.release(x, y); return; }
    if (affixScreens.release(x, y)) { stateVersion++; return; }   // the summary's sprite: a tap flips it, a hold's credits go
    if (battle.spriteHold.on) { battle.spriteHold = BattlePanel::SpriteHold(); stateVersion++; return; }   // a battle sprite's credits go
    // (the Settings page's release: to it as the press's owner, above)
    // (the phone menu: a tap acts, a flick rolls, to it as the press's owner, above)
    // (Test battles' list: a tap acts, a flick rolls, to it as the press's owner, above)
    if (!facts.inBattle) { textUI.release(x, y); return; }
    if (battle.movePress < 0) return;
    battle.holdTick();   // (held long enough by now: its details, never picked)
    if (!battle.moveInfoShown && battle.state.mode == BattlePanel::Moves && (battle.hitButton(battle.movePress, x, y) || (!battle.battleUpright && battle.nearBattleButton(x, y) == battle.movePress)))
        battle.requests.push_back(BattlePanel::ReqMove + battle.movePress);
    if (battle.moveInfoShown) stateVersion++;
    battle.movePress = -1;
    battle.moveInfoShown = false;
}

void AppShell::wheel(int steps)
{
    std::lock_guard<std::mutex> lock(mutex);
    took.wheel.clear();
    if (wheelScreens(steps, &titleScreen, &loadingScreen)) return;   // the list's part in front of the old chain
    if (menus.shown()) { menus.wheel(steps); return; }
    // the pages (the co-op page, Test battles' list, the Settings page): the open one takes every
    // wheel step (D12: before, one the Credits page didn't use scrolled a game menu under it)
    if (wheelScreens(steps, &settingsPage, &coopPage)) return;
    if (roundMenu.wheel(steps)) return;   // the phone menu's page (open, on a phone)
    if (!facts.inBattle) textUI.wheel(steps);
}

int AppShell::takeOverlayRequest()
{
    std::lock_guard<std::mutex> lock(mutex);
    int r = overlayRequest;
    overlayRequest = 0;
    return r;
}

bool AppShell::key(int digit)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (stopsKeys(&titleScreen, &loadingScreen)) return false;   // the loading screen up: the digit is nobody's here (D1)
    if (teamPreview.shown() || newGame.shown()) return true;   // (1-6 went to typeKey; the rest do nothing there)
    if (stopsKeys(&settingsPage, &coopPage)) return false;   // a page open: the digit is nobody's under it (D12)
    if (!facts.inBattle) return textUI.key(digit);   // 1-9: a row of the game's menu
    return battle.keyBattle(digit);   // in battle: 1-9 / Backspace on the battle panel (BattleScreen.cpp)
}

bool AppShell::click(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    battle.lastInputPad = false;   // (a tap: a Bag / Pokemon panel it opens shows no highlight until a press)
    pressOwner = nullptr;          // (a new press: whoever had the last one lets go)
    took.press.clear();
    if (pressScreens(QPoint(x, y), &titleScreen, &loadingScreen)) return true;   // the list's part in front of the old chain
    if (menus.shown()) { menus.press(x, y); return true; }       // our menu screens: decided when lifted
    if (newGame.shown()) { newGame.press(x, y); return true; }   // the setup page: decided when lifted
    if (teamPreview.shown()) { teamPreview.press(x, y); return true; }   // Pick four: decided when lifted
    if (caught.shown()) return caught.click(x, y, textUI);   // the caught screen (its keys: typed when lifted)
    if (affixScreens.shown() && affixScreens.covers(x, y)) { affixScreens.press(x, y); return true; }   // Engine 9: the summary's tabs
    if (TouchFrame::Band(touchOverlay).contains(x, y)) { touchToggleReq = true; return true; }   // portrait: slide the touch screen down
    if (placeBanner.enabled() && placeBanner.seasonCardUp()) { placeBanner.dismissSeason(); stateVersion++; return true; }   // the season card: a tap moves on (A on a phone sits under it)
    if (facts.field && placeBanner.hitTier(x, y)) { routeDex.requestToggle(); return true; }   // the NEW tier
    if (facts.field && placeBanner.hitCard(x, y)) { placeBanner.dismissCard(); stateVersion++; return true; }   // the arrival card: a tap dismisses it
    if (facts.inBattle && battle.affixPopup >= 0 && battle.affixPopupBig) { battle.affixPopup = -1; stateVersion++; return true; }   // the phone's middle card: any tap closes it
    if (facts.inBattle && battle.driveHidden) return true;   // the game's screen is being driven: wait
    if (facts.inBattle && battle.sidePanel) return battle.pressSidePanel(x, y);   // the Bag / Pokemon panel: its parts; outside it closes it
    // Engine 9: a tap on an HP box with a rarity opens / closes its affix pop-up, except while a
    // target is chosen by tapping the glowing HP boxes: then the box is the target (2026-12-01: a
    // Trained foe's box opened the pop-up and the move never went, so the battle waited for ever)
    if (facts.inBattle && !(battle.state.mode == BattlePanel::Targets && !battle.targetsByCircle && !battle.battleUpright)
        && battle.pressHpBox(x, y))
        return true;
    // Sprite credits (SpriteCredits.h): a press on a battle sprite while choosing (not on a button,
    // an HP box or the text box, which come first) is held: after HoldMs its card shows, and goes
    // when let go (release). Settings, Game "Hold a sprite to see its artists" off: nothing.
    if (facts.inBattle && battle.state.mode != BattlePanel::Hidden && SpriteCredits::HoldEnabled() && !roundMenu.isOpen() && !settingsPage.isOpen() && !tests.isOpen()
        && !coopPage.isOpen() && topScreenShown && !battle.battleUpright)
    {
        // (>> and the round button sit over the foes' corner: a tap there is theirs, 2026-12-03: the
        // first >> tap of a battle started a hold on a foe's sprite instead; an HP box only counts
        // while targets are picked on it: else a tap on it does nothing and our own back sprite,
        // under our HP boxes, could never be held)
        // (the message box only once it's half faded in: a box still fading out over our sprite took
        // the hold on Windows, where a hidden window paints, and so fades, slowly)
        const bool textBoxUp = battle.wideTextRect.contains(x, y) && (battle.state.mode != BattlePanel::Actions || battle.msgAlpha >= 0.5);
        bool onPart = battle.nearBattleButton(x, y) >= 0 || textBoxUp || battle.hitFF(x, y) || roundMenu.button().contains(x, y);
        if (battle.state.mode == BattlePanel::Targets)
            for (const auto& [r, id, ours] : battle.hpBoxRects) onPart = onPart || r.contains(x, y);
        for (int i = 0; i < 4 && !onPart; i++) onPart = battle.hitButton(i, x, y);
        for (const QPainterPath* sh : {&battle.backShape, &battle.shiftShape, &battle.megaShape}) onPart = onPart || sh->contains(QPointF(x, y));
        bool inverted = false;
        const QPointF ds = topScreen.inverted(&inverted).map(QPointF(x, y));
        if (!onPart && inverted)
            for (const BattlePanel::CreditSprite& c : battle.creditSprites)
                if (c.ds.adjusted(-4, -4, 4, 4).contains(ds))
                {
                    battle.spriteHold = BattlePanel::SpriteHold();
                    battle.spriteHold.on = true;
                    battle.spriteHold.at = std::chrono::steady_clock::now();
                    battle.spriteHold.who = c;
                    return true;
                }
    }
    if (bannerClock.isValid() && bannerRect.contains(x, y))   // the editor's banner: the editor opens its event
    {
        bannerClicks++; bannerClickedEvent = bannerEvent;
        bannerClock.invalidate(); bannerRect = QRect(); stateVersion++;
        return true;
    }
    // the co-op page, the VS prompt (Accept / Decline answer the challenge; D8 b: in front of the
    // two pages behind it), Test battles' list (decided when lifted), the Settings page (front to
    // back); an open page takes every touch
    if (pressScreens(QPoint(x, y), &settingsPage, &coopPage)) return true;
    // a test battle's panel (top left): tick a problem of the tested Pokemon, or end the battle
    // (not under the phone menu's card: the tap is the card's. An order patch, not visibility: the
    // bar is drawn under the card, and this chain asks it before the round menu, the list's order
    // the other way round; branch 2's one walk ends it)
    if (!(roundMenu.isOpen() && PhoneLayout()) && pressScreens(QPoint(x, y), &testQuick, &testQuick)) return true;
    // the round button (in battle its menu, on the map the X menu), then the open menu: where it
    // shows (RoundMenu::visible: on the map, and in battle with only Debug report there)
    if (pressScreens(QPoint(x, y), &roundMenu, &roundMenu)) return true;
    if (!facts.inBattle) return textUI.click(x, y);
    return battle.pressBattle(x, y);   // the battle's own taps: >>, A through messages, its buttons (BattleScreen.cpp)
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
void AppShell::paintCoop(QPainter& p, int winW, int winH)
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
void AppShell::menuActivate(int i)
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
    else if (i == RoundMenu::TestItem && facts.inBattle) endTestBattle();   // in a test battle: End test battle
    else if (i == RoundMenu::TestItem) { tests.reopen(); }
    else if (i == RoundMenu::ReportItem) saveReport("the player picked Debug report");
    else if (i == RoundMenu::LogItem) saveBattleLog();
    else captureFrames();
    roundMenu.setOpen(false);
    stateVersion++;
}

// The round button, "Report saved" by it (ReportNote.h), then the open menu (RoundMenu.h)
void AppShell::paintMenu(QPainter& p, int winW, int winH)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const RoundMenu::Place at{coop.status().phase != CoopSession::Off, isDevRoomZone(routeDex.zone()), battle.battleRegionTop};
    roundMenu.place(at);
    paintScreens(p, winW, winH, &reportNote, &roundMenu);   // "Report saved", then the button and its open menu (the list's entries, at today's place)
    p.restore();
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
// the window's size, the battle area's place, the fades). asWindow = laid out as a window of that
// size (panel_shot); else as a picture of the window (paintingAs: the top screen at `top`).
void AppShell::paintKeeping(QPainter& p, int w, int h, const QTransform* top, bool asWindow)
{
    struct Keep
    {
        QTransform topScreen; bool topShown = false;
        QRect buttons[6], back, shift, mega;
        QRect banner;
        QPainterPath shapes[6], backS, shiftS, megaS;
        QPoint off;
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
        for (int i = 0; i < 6; i++) { k.buttons[i] = battle.buttonRects[i]; k.shapes[i] = battle.buttonShapes[i]; }
        k.back = battle.backRect; k.shift = battle.shiftRect; k.mega = battle.megaRect;
        k.backS = battle.backShape; k.shiftS = battle.shiftShape; k.megaS = battle.megaShape;
        k.banner = bannerRect;
        k.off = battle.battleOff; k.win = paintWin; k.hp = battle.hpBoxRects;
        k.popupBig = battle.affixPopupBig; k.popup = battle.affixPopupRect; k.upright = battle.battleUpright; k.regionTop = battle.battleRegionTop;
        k.sliding = battle.sideSliding; k.fading = battle.msgFading; k.msgA = battle.msgAlpha; k.btnA = battle.btnAlpha; k.msgClk = battle.msgClock;
        // the App screens' tap areas (AppScreen::saveHits), round the whole picture: a screen's
        // layout() and the shell's clears in paint() change them before any screen paints
        for (AppScreen* sc : screens) sc->saveHits();
        if (top) { topScreen = *top; topScreenShown = true; }
        paintingAs = !asWindow;
        paintingShot = asWindow;
    }
    std::vector<std::pair<QString, QRectF>> keptParts;
    {
        std::lock_guard<std::mutex> lock(mutex);
        keptParts = battle.drawnParts;
    }
    paint(p, w, h);
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (asWindow) battle.shotPartsKept = battle.drawnParts;
        battle.drawnParts = keptParts;
        topScreen = k.topScreen; topScreenShown = k.topShown; paintingAs = false; paintingShot = false;
        for (int i = 0; i < 6; i++) { battle.buttonRects[i] = k.buttons[i]; battle.buttonShapes[i] = k.shapes[i]; }
        battle.backRect = k.back; battle.shiftRect = k.shift; battle.megaRect = k.mega;
        battle.backShape = k.backS; battle.shiftShape = k.shiftS; battle.megaShape = k.megaS;
        bannerRect = k.banner;
        for (AppScreen* sc : screens) sc->restoreHits();
        battle.battleOff = k.off; paintWin = k.win; battle.hpBoxRects = k.hp;
        battle.affixPopupBig = k.popupBig; battle.affixPopupRect = k.popup; battle.battleUpright = k.upright; battle.battleRegionTop = k.regionTop;
        battle.sideSliding = k.sliding; battle.msgFading = k.fading; battle.msgAlpha = k.msgA; battle.btnAlpha = k.btnA; battle.msgClock = k.msgClk;
    }
}

void AppShell::paint(QPainter& p, int winW, int winH)
{
    std::lock_guard<std::mutex> lock(mutex);
    // every overlay's DuoHighlight = the shared selection in this player's colours (MenuStyle)
    {
        const MenuStyle::Theme* mt = &battle.theme().menu;
        PanelStyle::SelectionHook() = [mt](QPainter& q, const QPainterPath& path, qreal w) { MenuStyle::DrawSelection(q, path, w, *mt, false); };
    }
    PanelStyle::LoadGameFont(QString::fromStdString(fontDir));   // every overlay's pixel font
    if (!paintingAs) paintWin = QSize(winW, winH);
    paintNow = QSize(winW, winH);   // (this paint's own size: a recording's may differ from the window's)
    if (!paintingAs && !paintingShot) battle.holdTick();   // (a held move's details: the phone never calls pictureChanges())
    // the quick start's loading screen (LoadingScreen.h): the whole window while the game is
    // being continued, then fading out over the game
    if (loadingScreen.up()) { paintScreens(p, winW, winH, &loadingScreen, &loadingScreen); return; }   // (the list's front)
    // the editor's banner goes over everything, whichever way paint() returns
    struct AtEnd { std::function<void()> f; ~AtEnd() { f(); } } bannerLast{[&] {
        paintScreens(p, winW, winH, &titleScreen, &titleScreen);   // the list's part in front of the old chain
        paintEditorBanner(p, winW, winH); }};
    paintScreens(p, winW, winH, &loadingFade, &loadingFade);   // the list's back: the loading cover's fade
    TouchFrame::Paint(p, touchOverlay);   // portrait: the touch screen's frame (under the other overlays)
    battle.forgetPaintedParts(winH > winW);   // last paint's tap areas and parts: set again as the battle paints
    roundMenu.clearButton();   // (set again when the round button is painted)
    tests.clearHits();
    if (menus.shown()) { menus.paint(p, winW, winH, !paintingAs); return; }       // our menu screens (MenuScreens.h)
    if (menus.ghostShown()) menus.paint(p, winW, winH, false);                   // (the X menu's list sliding out)
    if (newGame.shown()) { newGame.paint(p, winW, winH, !paintingAs); return; }   // the setup page: the whole window
    if (teamPreview.shown()) { teamPreview.paint(p, winW, winH, !paintingAs); return; }   // Pick four: the whole window
    if (caught.shown()) { caught.paint(p, winW, winH, PhoneLayout(), battle.playerSex == 1, textUI, !paintingAs); return; }   // after a catch: the whole window
    if (!facts.inBattle && !paintingAs) affixScreens.paintPlates(p);   // Engine 9: tier words on the party plates / the PC's box grid (touch screen)
    // (the plates first: with both screens shown the party card is on the top screen and the
    // plates beside it on the touch screen; the summary covers them)
    if (affixScreens.shown() && !facts.inBattle) { affixScreens.paint(p, winW, winH, !paintingAs); return; }   // Engine 9: summary / party
    if (!facts.inBattle) { if (paintingAs) affixScreens.paintBoxTop(p, QRectF(0, 0, winW, winH)); else affixScreens.paintBoxTop(p); }   // the PC: the shown one's tier
    if (training.active()) { training.paint(p, winW, winH); return; }
    // on a phone overlays stay clear of the on-screen controls
#ifdef __ANDROID__
    // (a choice screen hides the controls: it has the whole window)
    // (the new game's start: one area on every screen, controls or not: TouchControls::IntroArea)
    const QRectF safe = !facts.inBattle && textUI.introStage() ? TouchControls::IntroArea(winW, winH)
                        : !facts.inBattle && textUI.selectionScreen()
                        ? TouchControls::FullArea(winW, winH) : TouchControls::SafeArea(winW, winH);
#else
    // (a phone's layout on a PC, IRON_PHONE_LAYOUT: the start's area as on the phone, for tests)
    const QRectF safe = PhoneLayout() && !facts.inBattle && textUI.introStage() ? TouchControls::IntroArea(winW, winH)
                                                                               : QRectF(0, 0, winW, winH);
#endif
    // Bianca's demo: the Champion's spotlight under the battle's text, its ribbon and her card over it
    if (battle.champDemo.showing()) battle.champDemo.paintBack(p, topScreen, winW, winH);
    struct ChampFront { std::function<void()> f; ~ChampFront() { f(); } } champLast{[&] {
        if (battle.champDemo.showing()) battle.champDemo.paintFront(p, topScreen, winW, winH, PhoneLayout()); }};
    if (!facts.inBattle)
    {
        if (titleScreen.up()) return;   // the title screen covers the rest (drawn by the list: paintScreens)
        if (pselBottom) return;   // the window shows Bianca's scene (bottom screen): nothing over it
        if (facts.battleLoaded && (battle.state.showMessage || !battle.abilityTabs.empty()) && !battle.battleUpright)   // battle intro (sideways): the battle screen's message box (and an ability tab, also between messages)
        {
            const qreal cm = TouchControls::CornerMargin() * 0.4;
            const QRectF area = TouchControls::FullArea(winW, winH).adjusted(cm, cm, -cm, -cm);
            battle.battleOff = area.topLeft().toPoint();
            p.save();
            p.translate(battle.battleOff);
            battle.paintBattleWide(p, int(area.width()), int(area.height()));
            p.restore();
            if (!paintingAs) for (auto& pr : battle.drawnParts) pr.second.translate(battle.battleOff);   // (window pixels, as in battle)
            for (auto& r : battle.buttonRects) r = QRect();   // (nothing to tap yet)
            for (auto& sh : battle.buttonShapes) sh = QPainterPath();
        }
        else if (facts.battleLoaded && battle.state.showMessage)   // battle intro: the message where the battle shows it
        {
            QRectF area = safe;
            if (battle.battleUpright)   // upright: in the battle's area under the DS's view, as in battle
            {
                const QRectF full = TouchControls::FullArea(winW, winH);
                const qreal top = std::max(full.y() + full.width() * 0.80, full.bottom() - full.width() / 192.0 * 0.85 * 215);
                area = QRectF(full.x(), top, full.width(), full.bottom() - top);
                battle.battleRegionTop = top;
                battle.paintBattleBackdrop(p, area);
            }
            p.save();
            p.translate(area.topLeft());
            BattlePanel::Dock d = battle.dock(int(area.width()), int(area.height()));
            battle.paintMessage(p, d.msg, d);
            p.restore();
        }
        else
        {
            textUI.paint(p, winW, winH, safe);
            if (!placeBanner.enabled()) routeDex.paintToast(p, winW, winH);   // (place banners off: the game's band + the old NEW toast)
            paintCoop(p, winW, winH);
            if (placeBanner.enabled()) placeBanner.paint(p, winW, winH);   // the place banners (PlaceBanner.h), over the co-op line
            if (!paintingAs) vsPrompt.hits = {};   // (a recording's paint keeps the window's; the VS prompt is painted with the pages below)
            paintMenu(p, winW, winH);   // (on the map, not over the season card: RoundMenu::visible)
            // the Settings page, Test battles' list, the VS prompt in front of them (D8 b: bright and
            // answerable over them; the co-op page hides it), the co-op page (the list's entries)
            paintScreens(p, winW, winH, &settingsPage, &coopPage);
        }
        return;
    }
    if (battle.overlayVisible || battle.faintShown || (battle.state.subMenu && !battle.driveHidden)) return;   // the Bag / Pokemon screen is up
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
        battle.battleRegionTop = top;
        battle.paintBattleBackdrop(p, region);
        battle.battleOff = region.topLeft().toPoint();
        p.save();
        p.translate(battle.battleOff);
        battle.paintBattle(p, (int)region.width(), (int)region.height());
        {
            // upright: >> beside the round button (just above the battle panel's left end, the
            // same size), the level-up card above that row, over the bottom of the game's view
            const qreal bd = std::max(28.0, winW * 0.1), gapX = winW * 0.03;
            const qreal by = -bd - winW * 0.02;   // (the round button's row: paintMenu)
            const QPointF c(winW * 0.03 - region.x() + bd + gapX + bd / 2, by + bd / 2);
            const qreal ku = bd / 44.0;
            battle.paintFF(p, c, bd / 2, ku, battle.state.mode == BattlePanel::Hidden ? 0.6 : 1.0);
            const QRectF fr(c.x() - bd / 2, c.y() - bd / 2, bd, bd);
            if (!paintingAs && !paintingShot) battle.ffRect = fr;
            battle.drawnPart("ff", fr);
            battle.drawnPart("menu_row", QRectF(winW * 0.03 - region.x(), by, bd, bd));
            const BattlePanel::Dock du = battle.dock(int(region.width()), int(region.height()));   // (tests: the panel's own parts)
            battle.drawnPart("hp_rows", du.hp);
            if (battle.state.mode == BattlePanel::Hidden) { if (battle.state.showMessage) battle.drawnPart("text_box", du.msg); }
            else { battle.drawnPart("desc", du.desc); battle.drawnPart("grid", du.grid); }
            const qreal kc = std::min<qreal>(region.width() * 0.94 / 452, bd / 34.0);
            battle.paintLevelUp(p, QRectF(region.width() * 0.03, 0, region.width() * 0.94, by - winW * 0.02), kc);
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
        battle.battleOff = area.topLeft().toPoint();
        p.save();
        p.translate(battle.battleOff);
        battle.paintBattleWide(p, (int)area.width(), (int)area.height());
        p.restore();
    }
    battle.partsToWindow();   // the tap areas and parts just painted at battleOff -> window pixels
    if (battle.spriteHold.shown && topScreenShown)   // a held battle sprite's credits (SpriteCredits.h): beside it
    {
        const BattlePanel::CreditSprite& c = battle.spriteHold.who;
        const qreal k = std::min(winW / 1024.0, winH / 576.0);
        SpriteCredits::PaintCard(p, topScreen.mapRect(c.ds), QRectF(16 * k, 16 * k, winW - 32 * k, winH - 32 * k),
                                 SpriteCredits::CardFor(c.species, c.form, c.ours, c.shiny, false), k, rosaSave);
    }
    testQuick.place(battle.state.subMenu, battle.battleRegionTop);
    paintScreens(p, winW, winH, &testQuick, &testQuick);   // a test battle: its problem chips (the list's entry, at today's place)
    paintMenu(p, winW, winH);   // the round button, with only Debug report
}

// --- The list of App screens (AppScreen.h; Refactor 6b design step 5) ---
// Today's screens move onto the interface one by one (design step 6); each walk is called at
// fixed places in the old chains, for the part of the list that sits there (see BattlePanel.h).

bool AppShell::openMenu(u16 id)
{
    return menus.openLocal(id);
}

AppView AppShell::viewFor(const AppScreen& s, int winW, int winH) const
{
    AppView v;
    v.winW = winW;
    v.winH = winH;
    v.phone = PhoneLayout();
    v.upright = winH > winW;
    v.picture = paintingShot ? AppPicture::Shot : paintingAs ? AppPicture::Recording : AppPicture::Window;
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

void AppShell::frameScreens(NDS* nds)
{
    AppFrame f;
    f.nds = nds;
    f.inst = inst;
    f.game = facts;
    for (AppScreen* s : frameOrder) s->frame(f);
}

bool AppShell::part(const AppScreen* first, const AppScreen* last, size_t& a, size_t& b) const
{
    a = size_t(std::find(screens.begin(), screens.end(), first) - screens.begin());
    b = size_t(std::find(screens.begin(), screens.end(), last) - screens.begin());
    return a < screens.size() && b < screens.size() && a <= b;
}

void AppShell::paintScreens(QPainter& p, int winW, int winH, const AppScreen* first, const AppScreen* last)
{
    size_t a = 0, b = 0;
    if (!part(first, last, a, b)) return;
    // from the front-most visible screen that covers the rest (or the first), back to front:
    // first every one lays itself out (a screen may place itself by another's rect), then paints
    size_t from = a;
    for (size_t i = b + 1; i-- > a;)
        if (screens[i]->visible() && screens[i]->covers()) { from = i; break; }
    for (size_t i = from; i <= b; i++)
        if (screens[i]->visible()) screens[i]->layout(viewFor(*screens[i], winW, winH));
    for (size_t i = from; i <= b; i++)
        if (screens[i]->visible())
        {
            p.save();
            screens[i]->paint(p, viewFor(*screens[i], winW, winH));   // (a Recording / Shot: paintKeeping keeps the tap areas)
            p.restore();
        }
}

bool AppShell::pressScreens(QPoint at, const AppScreen* first, const AppScreen* last)
{
    size_t a = 0, b = 0;
    if (!part(first, last, a, b)) return false;
    for (size_t i = b + 1; i-- > a;)
    {
        AppScreen* s = screens[i];
        if (!s->visible()) continue;
        if (s->press(at)) { pressOwner = s; took.press = s->name(); return true; }
        if (s->takesEveryTap() || s->covers()) return false;   // (nothing behind it is asked)
    }
    return false;
}

AppShell::WalkEnd AppShell::pointScreens(QPoint at, const AppScreen* first, const AppScreen* last) const
{
    size_t a = 0, b = 0;
    if (!part(first, last, a, b)) return WalkEnd::Passed;
    for (size_t i = b + 1; i-- > a;)
    {
        const AppScreen* s = screens[i];
        if (!s->visible()) continue;
        if (s->wantsPoint(at)) return WalkEnd::Taken;
        if (s->takesEveryTap()) return WalkEnd::Stopped;   // (an open page: nothing behind is asked)
        if (s->covers()) return WalkEnd::Passed;           // (only this part's walk ends: its old chain goes on)
    }
    return WalkEnd::Passed;
}

bool AppShell::buttonsScreens(NDS* nds, u32& mask, const AppScreen* first, const AppScreen* last)
{
    size_t a = 0, b = 0;
    if (!part(first, last, a, b)) return false;
    AppFrame f;
    f.nds = nds;
    f.inst = inst;
    f.game = facts;
    const AppButtons btn{lastPad & ~mask, mask};
    for (size_t i = b + 1; i-- > a;)
        if (screens[i]->buttons(f, mask, btn))   // (asked also while hidden: it may note what's held)
        {
            // the next frame's presses: a cover forgets what is held, so a button still held when
            // it goes counts as a new press for the screen behind (design section 8, risk 3); any
            // other screen (the pages) remembers this frame's buttons, as the old chain did
            lastPad = screens[i]->covers() ? 0xFFF : btn.held;
            mask = 0xFFF;
            return true;
        }
    return false;
}

bool AppShell::wheelScreens(int steps, const AppScreen* first, const AppScreen* last)
{
    size_t a = 0, b = 0;
    if (!part(first, last, a, b)) return false;
    for (size_t i = b + 1; i-- > a;)
    {
        AppScreen* s = screens[i];
        if (!s->visible()) continue;
        if (s->wheel(steps)) { took.wheel = s->name(); return true; }
        // an every-tap screen takes every wheel step (D1, D12); a cover only stops this part's walk
        if (s->takesEveryTap()) { took.wheel = s->name(); return true; }
        if (s->covers()) return false;
    }
    return false;
}

AppShell::WalkEnd AppShell::keyScreens(int qtKey, const QString& text, const AppScreen* first, const AppScreen* last)
{
    size_t a = 0, b = 0;
    if (!part(first, last, a, b)) return WalkEnd::Passed;
    for (size_t i = b + 1; i-- > a;)
    {
        AppScreen* s = screens[i];
        if (!s->visible()) continue;
        if (s->key(qtKey, text)) { took.key = s->name(); return WalkEnd::Taken; }
        // An every-tap screen ends the walk for every key (D1, D12) but doesn't take it: a key no
        // screen uses must still reach the emulator, where the keyboard plays the DS buttons
        // (MainWindow::keyPressEvent stops at a true: Start on the title screen is a key), and
        // nothing behind it gets it. A cover only stops this part's walk (its old chain goes on).
        if (s->takesEveryTap()) { took.key = s->name(); return WalkEnd::Stopped; }
        if (s->covers()) return WalkEnd::Passed;
    }
    return WalkEnd::Passed;
}

bool AppShell::stopsKeys(const AppScreen* first, const AppScreen* last) const
{
    size_t a = 0, b = 0;
    if (!part(first, last, a, b)) return false;
    for (size_t i = b + 1; i-- > a;)
        if (screens[i]->visible() && (screens[i]->takesEveryTap() || screens[i]->covers())) return screens[i]->takesEveryTap();
    return false;
}
