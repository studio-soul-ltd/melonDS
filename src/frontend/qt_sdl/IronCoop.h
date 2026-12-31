/*
    Duotone co-op session (phase 1, docs/COOP.md): joins a co-op game through the Rust client
    library (coop/, linked in as libcoop_client.a when IRON_COOP is defined), sends this player's
    position from RAM a few times a second, and keeps the other players' latest positions for the
    overlay to show. GPL-3.0, like melonDS.
*/
#ifndef IRON_COOP_H
#define IRON_COOP_H

#include <mutex>
#include <map>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "CoopFree.h"
#include "CoopVs.h"
#include "FastForward.h"
#include "types.h"
#include "IronEngine.h"   // IronEngine::SharedPartner

namespace melonDS { class NDS; }
struct CoopClient;
struct CoopRunHere;
struct CoopRunOrders;
struct CoopHost;
struct CoopFinder;
struct CoopFollower;

class CoopSession
{
public:
    enum Phase { Off, Connecting, Connected, Failed };
    // A tutorial a player is in (coop protocol 21, coop.h COOP_LESSON_*): the partner's game says
    // so while it waits for them
    enum class Lesson { None = 0, PickFour = 1, Other = 255 };   // (PickFour: Pick four's question and tutorial, PickLesson.h)
    // What a lesson teaches, for "<Name> is learning <topic>…" ("how picking works"); empty for
    // none, or one this build doesn't know (the plain "Waiting for <Name>…" then)
    static const char* LessonTopic(Lesson l) { return l == Lesson::PickFour ? "how picking works" : ""; }
    // Our level cap as the game publishes it (IronLevelCap(), IRONCOOP v12 levelCap: 1-100, 100 =
    // none: the Champion beaten or the new-game setting off; 0 = not read yet). Read by frame()
    // every frame the mailbox is live, in every build (co-op or not), kept through battles, cleared
    // by forgetGame (Duotone card zds40j8i: the screens' cap line).
    int gameLevelCap() { std::lock_guard<std::mutex> lock(mutex); return ourLevelCap; }
    // Another save, a save state or a new boot (AppShell): what the last game's mailbox said is
    // forgotten (the cap).
    void forgetGame() { std::lock_guard<std::mutex> lock(mutex); ourLevelCap = 0; ourCapOff = false; mailbox = 0; }
    struct Peer { std::string name; bool hasState = false; int zone = 0, x = 0, z = 0, facing = 1, model = 0, height = 0;
                  int smoothMs = -1;      // how long their steps are held back to smooth the network (ms, -1 unknown)
                  std::string learning;   // coop protocol 20: the Pokemon of theirs whose move offer is up in a battle together (empty: none)
                  Lesson lesson = Lesson::None; };   // coop protocol 21: the tutorial they are in
    // messages to show for a few seconds (incoming chats, "You wave at ...")
    struct Toast { std::string text; int framesLeft = 0; };
    // the room's settings (protocol 10): the host decides, both games follow (roller: 0 host,
    // 1 partner, 2 either)
    struct Settings { bool wildTogether = true; int roller = 0; bool trainersTogether = true; bool fastForward = false; };
    struct Status { Phase phase = Off; std::string message; int playerId = 0; std::vector<Peer> peers; std::vector<Toast> toasts;
                    int rttMs = -1;   // round trip to the relay and back (ms, -1 not known yet)
                    // our connection dropped and the client is getting our place back (protocol 14);
                    // others whose connection dropped and who may come back
                    bool reconnecting = false; std::vector<std::string> away;
                    std::string room; bool host = false; Settings settings;
                    bool oneSpeed = true;   // both games fast-forward at the host's speed (an older host's shares only on / off)
                    // our tile and facing
                    int myZone = -1, myX = 0, myZ = 0;
                    // where the partner's character is drawn relative to ours, in tiles, from both
                    // characters' world positions this frame (smooth while either walks); valid
                    // while the game shows the partner
                    bool tagValid = false; double tagDx = 0, tagDz = 0; std::string tagName;
                    // local co-op (host()): this game runs the relay; its port and this device's
                    // address on the Wi-Fi (what the others connect to; "" no network)
                    bool lanHost = false; int hostPort = 0; std::string lanAddress;
                    // Tailscale's address (100.x.y.z) when it's up ("" if not), and whether 7777 was taken so
                    // the game hosts on another port (the host page says so)
                    std::string tailAddress; bool portMoved = false; };

    // Local co-op, no server (docs/COOP.md "Local co-op"): one game hosts the relay itself
    // (coop/client/src/lan.rs Host) and the others find it on the same Wi-Fi (Finder: UDP
    // broadcast / multicast on port 7778). A game found nearby: where to connect, the host's
    // name, the room code; compatible = false: another protocol version (can't be joined).
    struct LanGame { std::string address, name, room; int players = 0, maxPlayers = 0; bool compatible = true; };
    // GUI / emulator thread: host a game here as `name` (starts the relay on TCP 7777, or any
    // free port, connects to it and creates the room; in the background, like join)
    void host(const std::string& name);
    // games nearby: start / stop looking (asks the network once a second), what's been heard,
    // and an address to ask directly (networks that drop broadcasts)
    void findStart();
    void findStop();
    bool finding() { std::lock_guard<std::mutex> lock(mutex); return finder != nullptr; }
    std::vector<LanGame> nearby();
    void probe(const std::string& ip);

    // The game's own stamp of its party while none of its Pokemon is open (Duotone's docs/COOP.md "The
    // party a battle together uses"): a reading of the party with this stamp is whole. 0 = not known now.
    melonDS::u32 partyStamp(melonDS::NDS* nds);

    // One dungeon run for two players (Duotone's docs/DUNGEON_REVAMP.md "Built: run-coop";
    // coop.h coop_run_frame): RunLink's frame, once per emulated frame, also in battles and menus.
    // here: our run as the game says it, null = the game in memory has no runs. False and an empty
    // `out` when not in a room.
#ifdef IRON_COOP
    bool runFrame(const CoopRunHere* here, CoopRunOrders& out);
    // The players' follower Pokemon (docs/FOLLOWERS_PLAN.md "Built: co-op"; coop.h coop_follower_frame): FollowerCoop's
    // frame, once per emulated frame, also in battles and menus. mine: null = our game has none. theirs: the friend's, all 0
    // = in its ball, or nobody's.
    void followerFrame(const CoopFollower* mine, CoopFollower& theirs);
    // What the Pokemon in the players' parties wear (docs/DRESS_UP.md "In co-op"; coop.h coop_outfits_frame): OutfitCoop's.
    // mine: `count` entries (-1: our game has no outfits). theirs: the friend's, room for COOP_OUTFITS; how many.
    int outfitsFrame(const melonDS::u8* mine, int count, melonDS::u8* theirs);
    // every frame: A would start a talk with a follower now, so it isn't a wave at the partner behind it
    void setFollowerAnswers(bool answers) { std::lock_guard<std::mutex> lock(mutex); followerAnswers = answers; }
#endif

    // Engine 5 (docs/BATTLE_ENGINE.md "Engine 5"): battles together and VS battles on the Host's
    // battle engine. engineTogether: both games have engine battles on (then a battle together is
    // a local battle on each game, driven by the starter's engine; else none: Engine 12).
    bool engineTogether() { std::lock_guard<std::mutex> lock(mutex); return engineTogetherLocked(); }
    // any thread: challenge the partner to a VS battle (needs engineTogether); the room's host
    // runs it, whoever asked. incomingVs: a challenge waiting for our answer (answerVs).
    struct VsAsk { bool pending = false; std::string name; bool level50 = true; melonDS::u32 number = 0; bool quiet = false; };   // (number: each question its own; quiet: CoopVs)
    void askVs(bool level50 = true);
    VsAsk incomingVs()
    {
        std::lock_guard<std::mutex> lock(mutex);
        const CoopVs::Theirs* q = vs.waiting();
        return q ? VsAsk{true, q->name, q->level50, q->number, q->quiet} : VsAsk{};
    }
    void answerVs(bool accept);
    int ableToFight() { std::lock_guard<std::mutex> lock(mutex); return able; }   // tests (duo_party_able)
    void endVsQuiet() { std::lock_guard<std::mutex> lock(mutex); vs.endQuiet(); }   // tests (CoopVs)
    bool vsAsked() { std::lock_guard<std::mutex> lock(mutex); return vs.asked(); }   // ours, unanswered
    // any thread, every frame: our own Pokemon's move offer in a battle together (the Moves
    // screen's, MoveOfferScreen::coopOffer: species, its name as shown; species 0 = none). The partner
    // shows "<us> is choosing a move for <name>" (coop protocol 20, docs/MOVES_SCREEN.md "Co-op").
    void setLearning(int species, const std::string& name) { std::lock_guard<std::mutex> lock(mutex); learnSpecies = species; learnName = name; }
    // any thread, every frame: the tutorial our player is in (Pick four's question and tutorial).
    // The partner, waiting for us, shows "<us> is learning how picking works…" (coop protocol 21).
    void setLesson(Lesson l) { std::lock_guard<std::mutex> lock(mutex); lesson = l; }
    // Engine 12: how a battle together / VS with the partner can run now (coop_together_route: 0 no
    // partner, 1 the engine, 2 waiting for their word, 3 refused: our game has no engine battles,
    // 4 refused: theirs hasn't) and the player's "update your game" message when refused (else empty)
    int togetherRoute() { std::lock_guard<std::mutex> lock(mutex); return togetherRouteLocked(nullptr); }
    std::string togetherMessage() { std::lock_guard<std::mutex> lock(mutex); std::string m; togetherRouteLocked(&m); return m; }

    ~CoopSession();
    static bool available();   // built with the Rust library
    int debugId = 0;           // our player window, for the flight recorder (IronDebug.h)
    bool pretendPartnerFree = false;   // tests only (the control port): ignore the partner's busy flag
    melonDS::u16 testTrainer = 0;      // tests only: a trainer battle for our game to start (handed over once)
    // any thread: a wild battle for our game to start, against `species` at `level` (the feature
    // menu's "Test battles"; handed to the game's mailbox once, with or without a partner)
    // mine: the tested Pokemon is ours instead (our lead for the battle, shown from the back),
    // against a wild Caterpie; the game puts our real lead back afterwards (partner.cpp)
    void requestTestWild(melonDS::u16 species, melonDS::u16 level, bool mine = false)
    {
        std::lock_guard<std::mutex> lock(mutex);
        testWild = species;
        testWildLevel = level;
        testWildMine = mine;
        testWildTogether = false;
    }
    // tests (the control port's coop wild_together): the same, as a battle together when the
    // partner is near and free (on the engine; the game decides whether it's together)
    void requestTestWildTogether(melonDS::u16 species, melonDS::u16 level)
    {
        std::lock_guard<std::mutex> lock(mutex);
        testWild = species; testWildLevel = level; testWildMine = false; testWildTogether = true;
    }
    // any thread: go into the dev room (enter = true) or back to where we were before it (the
    // feature menu's "Dev room"; handed to the game's mailbox once, src/code/coop/devroom.cpp)
    void requestDevRoom(bool enter) { std::lock_guard<std::mutex> lock(mutex); devRoomReq = enter ? 1 : 2; }
    // any thread: the event editor's "Jump here" (debug mode): `words` = the game's DevJump
    // (src/code/coop/devjump.h) as u16s, written into the mailbox once (+0x1364), then jump = 1
    void requestJump(const std::vector<melonDS::u16>& words) { std::lock_guard<std::mutex> lock(mutex); jumpWords = words; jumpSentTo = 0; }
    void notice(const std::string& text) { std::lock_guard<std::mutex> lock(mutex); toast(text); }   // a message on screen
    // GUI thread: join the relay at `address` as `name` (connects in the background), or leave
    // room empty: create a room (we're its host); else join the room with that code
    void join(const std::string& address, const std::string& name, const std::string& room = "");
    // host only: change the room's settings (both games follow them)
    void setSettings(const Settings& s);
    // the emulator thread, every frame (FastForward::frame): in a room both games run as the host's (coop_speed_frame).
    // The guest gets it (fps 0: an older host doesn't say how fast). Nothing for the host, whose `own` the guest is
    // told, and when not in a room.
    std::optional<FastForward::Speed> fastForward(const FastForward::Speed& own);
    // the code of the room this process created last ("" none): two players in one melonDS
    // (make coop-play) use it so the second joins the first's room
    static std::string lastCreatedRoom();
    void leave();

    // emulator thread, every frame: `playerState` = the game's player state (RouteDex's mailbox),
    // 0 when not on a map
    void frame(melonDS::NDS* nds, melonDS::u32 playerState);

    Status status();

private:
    std::mutex mutex;
    melonDS::u16 testWild = 0, testWildLevel = 30;   // requestTestWild
    bool testWildMine = false;
    bool testWildTogether = false;
    melonDS::u16 devRoomReq = 0;   // requestDevRoom: 1 in, 2 out
    std::vector<melonDS::u16> jumpWords;   // requestJump: empty = none
    melonDS::u32 jumpSentTo = 0;   // the mailbox copy the pending jump was written to (0 = not yet)
    CoopClient* client = nullptr;   // owned; freed with coop_disconnect
    CoopHost* lanHost = nullptr;    // owned while we host (coop_host_stop when leaving)
    CoopFinder* finder = nullptr;   // owned while looking for games nearby (coop_finder_stop)
    int hostPort = 0;
    std::string lanAddr;            // this device's Wi-Fi address, looked up when hosting starts
    std::string tailAddr;           // its Tailscale address ("" = Tailscale is off), looked up with it
    int lanAddrAge = 0;             // status() calls since (looked up again now and then: the network may change)
    std::thread connector;
    Phase phase = Off;
    std::string message;
    int frameCount = 0;
    int playTick = 0;
    bool oneSpeed = true;           // Status::oneSpeed, as the last frame had it
    bool wasReconnecting = false; int lastAway = 0;   // for the debug recorder's events   // the partner's next step comes out of its queue every 2nd frame (the field's 30 a second)
    // our last state sent (to send changes at once and the rest once a second)
    int lastX = -1, lastZ = -1, lastZone = -1, lastFacing = -1, lastModel = -1, lastGait = -1, sinceSend = 0;
    melonDS::u32 playerActor = 0;   // cached address of our FieldActor (found by scanning)
    std::string myName;
    std::vector<Toast> toasts;
    bool lastA = false;
    std::optional<std::vector<melonDS::u8>> partySent;   // the party the others have from us (none: they have nothing yet)
    int able = -1;             // how many of our party can fight (HP left, no Egg; -1 = not read yet)
    melonDS::u32 partyPrint = 0;   // which version of our party our game has now (duo_party_print; 0 = not read this frame)
    bool shareParty(melonDS::NDS* nds, melonDS::u32 playerState);
    melonDS::u32 stampOfParty(melonDS::NDS* nds) const;   // (partyStamp, under the lock)
    int lastPeerCount = 0;        // others in the room last frame, for the debug recorder
    int waveCooldown = 0;
    void toast(const std::string& text);
    int scanCooldown = 0;
    melonDS::u32 findPlayerActor(melonDS::NDS* nds, int tileX, int tileZ);
    // the game-side mailbox (src/code/coop/partner.cpp, "IRONCOOP"): we write the partner there
    melonDS::u32 mailbox = 0;
    int mailboxScan = 0, mailboxStill = 0;
    melonDS::u32 mailboxFrames = 0;
    std::vector<std::pair<melonDS::u32, melonDS::u32>> mailboxCandidates;   // address, its frame count when found
    void writeMailbox(melonDS::NDS* nds);
    bool tagValid = false;
    double tagDx = 0, tagDz = 0;
    void readTag(melonDS::NDS* nds);
    // battles on both games (step 4): a battle together that started on our game goes to the
    // partner; one that started on theirs waits here until our game's mailbox can take it
    melonDS::u32 outSeen = 0;        // the mailbox's outBattle we last sent (per mailbox copy)
    melonDS::u32 outSeenMailbox = 0;
    struct PendingStart
    {
        melonDS::u32 number = 0;        // the partner's battle we're joining (self: the VS battle we host)
        melonDS::u8 kind = 0;           // 0 wild, 1 trainer, 2 VS
        bool self = false;
        bool level50 = false;
        melonDS::u16 trainer = 0;       // trainer battles: the trainer
        melonDS::u32 guestParty = 0;    // which version of our party the partner's game built it with (0 = not said)
        int foes = 0;                   // how many foe Pokemon, and their bytes
        std::vector<melonDS::u8> data;
        int limit = 120, age = 0;       // frames our game has to take it
        melonDS::u32 handedTo = 0;      // the mailbox it was written to (0 = not yet), until our game takes it
        bool missed = false;            // a connection was new meanwhile: pieces of the battle may be lost
    };
    std::optional<PendingStart> start;
    void battleStarts(melonDS::NDS* nds);
    void forgetStart(melonDS::NDS* nds);
    void giveUpStart(melonDS::NDS* nds);   // ... and the partner's game is told that it won't come
    // the room's host: a VS battle both players agreed on. battleStarts starts it on both games, as
    // that takes the console: a start that still waits is given up for it
    void startVs(melonDS::NDS* nds);
    // battles of the partner's we can't join: said once the connection takes it, and their pieces
    // (the host's set-up and end, sent before it hears) dropped for 15 s
    struct Declined { melonDS::u32 number; bool said; int age; };
    std::vector<Declined> declines;
    void decline(melonDS::u32 number);
    void sendDeclines();
    bool isDeclined(melonDS::u32 number) const;
    // the room is behind us (left, closed, a new one): nothing of its battles may reach the next
    bool roomLeft = false;            // leave() has no game at hand: the next frame ends it
    void roomEnded(melonDS::NDS* nds);
    CoopFree freeWord;        // busy or free, as we tell the others
    int lastSelf = -1;        // selfState last frame (the debug recorder's events)
    melonDS::u16 selfState(melonDS::NDS* nds) const;
    // the game-side mailbox is live: its frame counter moved in the last half second
    bool mailboxLive() const { return mailbox && mailboxStill < 30; }
    // a won trainer battle with no script: the prize items our game gave (src/code/ai/battle_end.cpp,
    // "IRONPRIZ"): each copy's prize count, frames back on the map, frames to the next scan
    std::map<melonDS::u32, melonDS::u32> prizeSeen;
    int prizeMapFrames = 0, prizeScan = 0;
    void battlePrizes(melonDS::NDS* nds, bool onMap);
    // Engine 5: the engine's pieces between IronEngine and the network, the VS challenge, and what
    // a dropped connection means for a shared battle
    bool engineTogetherLocked();
    int togetherRouteLocked(std::string* message);
    int lastRoute = -1;   // the route last seen (a toast when it turns to refused)
    // one player per dungeon (dungeonGate): what the game last said, the last ask answered, and
    // whether the game's mailbox fed the client this frame (else frame() keeps it answering)
    melonDS::u16 dungeonHeld = 0, dungeonAnswered = 0;
    bool followerAnswers = false;  // (setFollowerAnswers)
    int learnSpecies = 0;          // our move offer for the partner (setLearning; sent by frame)
    std::string learnName;
    Lesson lesson = Lesson::None;  // the tutorial our player is in (setLesson; sent by frame)
    bool dungeonInside = false, dungeonFed = false;
    void dungeonGate(melonDS::NDS* nds);
    void enginePump(melonDS::NDS* nds);
    void tellArrival();
    bool refuseTooFew(bool partnerWaits);
    bool partnerTooFew();
    bool partnerHears() const;   // someone is here and our connection is up: what we send now arrives
    // what we last told the others in our `engine` message (protocol 15 `on`, 22 our level cap
    // and "level cap off"; -1 = not said), and the cap the game last published (IRONCOOP v12
    // levelCap / capOff: kept while the mailbox is gone, in a battle)
    int engineOnSent = -1, engineCapSent = -1, engineCapOffSent = -1;
    int ourLevelCap = 0;
    bool ourCapOff = false;
    CoopVs vs;                        // the VS challenges that wait for an answer, ours and theirs (by their battle's number)
    melonDS::u32 vsCount = 0;
    std::vector<std::pair<melonDS::u32, std::string>> engineEarly;   // pieces for a battle not started here yet
    std::vector<int> engineEarlyAge;
    int reconnectFrames = 0;          // frames our connection has been coming back (a guest gives up after 120 s)
    bool engineWasReconnecting = false;
    int engineLastAway = 0, engineLastPeers = 0;
    melonDS::u32 engineLastArrivals = 0;   // coop_arrivals: the other player's connection, or ours, is new
    std::string partnerName();
    // the partner as their game said it (name, protocol 16 panel, 17 affixes, 22 level cap), for
    // the shared battle (IronEngine::SetShared)
    IronEngine::SharedPartner partnerInfo();
};

#endif
