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
#include <string>
#include <thread>
#include <vector>

#include "types.h"

namespace melonDS { class NDS; }
struct CoopClient;
struct CoopHost;
struct CoopFinder;

class CoopSession
{
public:
    enum Phase { Off, Connecting, Connected, Failed };
    struct Peer { std::string name; bool hasState = false; int zone = 0, x = 0, z = 0, facing = 1, model = 0, height = 0;
                  int smoothMs = -1; };   // how long their steps are held back to smooth the network (ms, -1 unknown)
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
                    // our tile and facing
                    int myZone = -1, myX = 0, myZ = 0;
                    // where the partner's character is drawn relative to ours, in tiles, from both
                    // characters' world positions this frame (smooth while either walks); valid
                    // while the game shows the partner
                    bool tagValid = false; double tagDx = 0, tagDz = 0; std::string tagName;
                    // in a battle together: our game has answered the battle's last command and
                    // nothing new has come for a while, so it waits for the other player (their
                    // name; empty when not waiting)
                    std::string waitingFor;
                    bool battleTogether = false;   // our game's battle is a battle together (its link mailbox, 2 machines)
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

    // Battles together (phase 5b): a question from the game running the battle, "what does your
    // Pokemon do?" (positions are battle positions 0-3; the asking side's Pokemon come first)
    struct BattleMon { melonDS::u16 species = 0, hp = 0, maxHp = 0; melonDS::u8 pos = 0, level = 0, status = 0; bool foe = false; };
    struct BattleMove { melonDS::u16 id = 0; melonDS::u8 pp = 0, maxPp = 0; bool usable = false; };
    struct BattleAsk { melonDS::u32 ask = 0; BattleMon user; int moveCount = 0, fieldCount = 0; BattleMove moves[4]; BattleMon field[4]; };
    // any thread: the newest question for us (each one is returned once), and our answer to it
    bool takeBattleAsk(BattleAsk& out);
    void sendBattleChoice(melonDS::u32 ask, int slot, int target);

    // Engine 5 (docs/BATTLE_ENGINE.md "Engine 5"): battles together and VS battles on the Host's
    // battle engine. engineTogether: both games have engine battles on (then a battle together is
    // a local battle on each game, driven by the starter's engine; else today's link battle).
    bool engineTogether() { std::lock_guard<std::mutex> lock(mutex); return engineTogetherLocked(); }
    // any thread: challenge the partner to a VS battle (needs engineTogether); the room's host
    // runs it, whoever asked. incomingVs: a challenge waiting for our answer (answerVs).
    struct VsAsk { bool pending = false; std::string name; bool level50 = true; };
    void askVs(bool level50 = true);
    VsAsk incomingVs() { std::lock_guard<std::mutex> lock(mutex); return VsAsk{inVsPending, inVsName, inVsLevel50}; }
    void answerVs(bool accept);
    bool vsAsked() { std::lock_guard<std::mutex> lock(mutex); return myVs != 0; }   // ours, unanswered
    // Engine 12: how a battle together / VS with the partner can run now (coop_together_route: 0 no
    // partner, 1 the engine, 2 waiting for their word, 3 refused: our game has no engine battles,
    // 4 refused: theirs hasn't, 5 a developer's link battle, IRON_COOP_LINK_BATTLES=1) and the
    // player's "update your game" message when refused (else empty)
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
    // partner is near and free (the game decides: on the engine or the link battle)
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
    // item names (battle_data.tsv I lines, loaded with the battle panel's data): a trainer battle
    // together gives the partner's game its prize item without the game's own message, so we show one
    void addItemName(int id, const std::string& name) { std::lock_guard<std::mutex> lock(mutex); itemNames[id] = name; }

    // GUI thread: join the relay at `address` as `name` (connects in the background), or leave
    // room empty: create a room (we're its host); else join the room with that code
    void join(const std::string& address, const std::string& name, const std::string& room = "");
    // host only: change the room's settings (both games follow them)
    void setSettings(const Settings& s);
    // the emulator thread, every frame: whether to fast-forward. Not in a room: `mine` (this
    // window's own key / toggle). The host: `mine`, and the partner is told when it changes. The
    // partner: the host's, whatever its own keys say.
    bool fastForward(bool mine);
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
    bool wasReconnecting = false; int lastAway = 0;   // for the debug recorder's events   // the partner's next step comes out of its queue every 2nd frame (the field's 30 a second)
    // our last state sent (to send changes at once and the rest once a second)
    int lastX = -1, lastZ = -1, lastZone = -1, lastFacing = -1, lastModel = -1, lastGait = -1, sinceSend = 0;
    melonDS::u32 playerActor = 0;   // cached address of our FieldActor (found by scanning)
    std::string myName;
    std::vector<Toast> toasts;
    bool lastA = false;
    int partyCheck = 0;
    melonDS::u32 partyHash = 0;   // the party we sent last (FNV-1a)
    int lastPeerCount = 0;        // others in the room last frame (a newcomer gets our party again)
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
    // the game's battle mailbox (src/code/ai/vgc_ai.cpp, "IRONBATL"), while we run a battle
    // together: its questions go to the partner, their answers come back into it
    melonDS::u32 battleMb = 0;
    int battleScan = 0;
    std::vector<std::pair<melonDS::u32, melonDS::u32>> battleCandidates;   // address, its frame count when found
    bool haveAsk = false;
    BattleAsk pendingAsk;   // a question from the partner's game, not yet taken by the panel
    void battleHost(melonDS::NDS* nds, bool onMap);
    // battles on both games (step 4): a battle together that started on our game goes to the
    // partner; one that started on theirs waits here until our game's mailbox can take it
    melonDS::u32 outSeen = 0;        // the mailbox's outBattle we last sent (per mailbox copy)
    melonDS::u32 outSeenMailbox = 0;
    bool startPending = false;
    int startWild = 0, startAge = 0, startLimit = 120;   // startWild: how many foe Pokemon
    melonDS::u8 startKind = 0;             // 0 wild, 1 trainer
    melonDS::u8 startSplit = 0;            // trainer battles: how many foes are the first trainer's
    melonDS::u16 startTrainer[2] = {0, 0};
    melonDS::u32 startNumber = 0;          // the partner's battle we're joining
    bool declinePending = false;           // the partner declined our current battle together
    int declineAge = 0;
    std::vector<melonDS::u8> startData;
    std::map<int, std::string> itemNames;
    melonDS::u32 linkPrizeSeen = 0;        // the link mailbox's prize count we last showed
    melonDS::u32 prizeMb = 0;              // the link mailbox watched for it (also a while after the battle)
    int prizeAge = 0;
    bool linkTogether = false;             // the battle mailbox in use says 2 machines
    melonDS::u32 linkEndSeen = 0;          // debugging: the link mailbox's end count we last logged
    void battleStarts(melonDS::NDS* nds);
    // one battle on both games (step 5): the battle's link traffic, between the game's
    // "IRONLINK" mailbox (src/code/ai/link.cpp) and the network
    melonDS::u32 linkMb = 0;
    int linkScan = 0;
    std::vector<std::pair<melonDS::u32, melonDS::u32>> linkCandidates;   // address, its frame count when found
    std::vector<melonDS::u8> linkHeld;   // a piece from the other game that didn't fit in the ring yet
    int linkAge = 0;          // frames since this battle's mailbox was found
    bool linkOrphan = false;  // the connection dropped during a battle: still end that battle
    bool linkHeard = false;   // anything from the other game in this battle yet
    melonDS::u32 linkMbFrames = 0; int linkMbStill = 0;   // the live link mailbox's frame counter, frames it stood still
    int linkMapFrames = 0;
    melonDS::u32 linkSession = 0, linkSessionDone = 0;   // the battle's session stamp we serve / the last finished one    // frames back on the map (leftover link data goes after 2 s)
    int linkIdle = 0;         // frames our game has had nothing to do in this battle (waiting for the other)
    int linkPeerFree = 0;     // frames the other player has been back on the map during our battle together
    melonDS::u32 linkErrorSeen = 0;   // the battle's link error we last logged
    bool lastBusy = false;    // what we last told the others (protocol 8 busy)
    int busyAge = 0;
    // the game-side mailbox is live: its frame counter moved in the last half second
    bool mailboxLive() const { return mailbox && mailboxStill < 30; }
    std::map<melonDS::u32, melonDS::u32> enginePrizeSeen;   // battles together on the engine: each IRONLINK copy's prize count (battleLink)
    void battleLink(melonDS::NDS* nds, bool onMap);
    // Engine 5: the engine's pieces between IronEngine and the network, the VS challenge, and what
    // a dropped connection means for a shared battle
    bool engineTogetherLocked();
    int togetherRouteLocked(std::string* message);
    int lastRoute = -1;   // the route last seen (a toast when it turns to refused)
    // one player per dungeon (dungeonGate): what the game last said, the last ask answered, and
    // whether the game's mailbox fed the client this frame (else frame() keeps it answering)
    melonDS::u16 dungeonHeld = 0, dungeonAnswered = 0;
    bool dungeonInside = false, dungeonFed = false;
    void dungeonGate(melonDS::NDS* nds);
    void enginePump(melonDS::NDS* nds);
    void startVs(melonDS::u32 battle, bool level50);   // the room's host: the VS start, sent and ours
    int engineOnSent = -1;            // what we last told the others (protocol 15 engine)
    bool startEngine = false;         // the pending start is on the engine (no link battle)
    bool startLevel50 = true;
    bool startSelf = false;           // the pending start is our own (a VS battle we host)
    melonDS::u32 myVs = 0;            // our VS challenge waiting for its answer (its battle number)
    bool myVsLevel50 = true;
    int myVsAge = 0;
    melonDS::u32 vsCount = 0;
    bool inVsPending = false;         // a challenge for us
    melonDS::u32 inVs = 0;
    bool inVsLevel50 = true;
    std::string inVsName;
    int inVsAge = 0;
    std::vector<std::pair<melonDS::u32, std::string>> engineEarly;   // pieces for a battle not started here yet
    std::vector<int> engineEarlyAge;
    int reconnectFrames = 0;          // frames our connection has been coming back (a guest gives up after 120 s)
    bool engineWasReconnecting = false;
    int engineLastAway = 0, engineLastPeers = 0;
    std::string partnerName();
    bool partnerPanel();                // the partner's game takes battle panel numbers (protocol 16, Engine 7)
    bool partnerAffixes();              // the partner's game takes the affix view and wild rolls (protocol 17, Engine 9)
};

#endif
