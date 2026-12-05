/*
    Duotone co-op session: see IronCoop.h and docs/COOP.md.
*/
#include "IronDebug.h"
#include "IronCoop.h"
#include "IronEngine.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "NDS.h"
#include "StatTraining.h"
#include <QString>
#ifdef __ANDROID__
#include <QCoreApplication>   // QNativeInterface::QAndroidApplication (the Wi-Fi lock)
#include <QJniObject>
#endif
#ifdef IRON_COOP
#include "coop.h"   // coop/client/include: the Rust library's C API
#endif

using namespace melonDS;

namespace
{
// The game's player state (the zone mailbox points at it, RouteDex::playerState): u16 zone at
// +0, then the world position as fx32 (4096 = 1, a tile = 16 units, so tile = value >> 16):
// x at +4, height (y) at +8, z at +0xC. Found 2026-11-21 from two save states four tiles apart
// (x 0x358000 -> 0x398000 = tile 53 -> 57).
const u32 PsZone = 0, PsX = 4, PsHeight = 8, PsZ = 0xC;

// A FieldActor (swan field/field_mmodel.h; 0x100 bytes each, in one array): Flags u32 +0
// (bit 0 = in use), ActorUID u16 +8 (0xFF = the player), ModelID u16 +0xC, FaceDir u16 +0x18,
// GPos (s16 x, y, z) +0x3C. The player's own actor has zone 0, so it's found by its UID and
// tile. (Same two states: actor 0x2242084, model 231, tile (53, 726) -> (57, 726).)
const u32 ActFlags = 0, ActUID = 8, ActModel = 0xC, ActFace = 0x18, ActAcmd = 0x26, ActGPos = 0x3C;
const u16 PlayerUID = 0xFF;
// The action command the player's character is running (+0x26) tells walking from running
// (recorded 2026-11-21 holding the D-pad, then B + D-pad): walk 0x0C-0x0F (up, down, left,
// right; 16 frames a tile), run 0x58-0x5B (8 frames a tile), standing 0x00-0x03. The actor's tile
// (GPos) moves to the next tile as a step starts, half a step before the player state's position.
int GaitOf(u16 acmd) { return acmd >= 0x0C && acmd <= 0x0F ? 1 : acmd >= 0x58 && acmd <= 0x5B ? 2 : 0; }

#ifdef __ANDROID__
// Android's Wi-Fi saves power by napping between bursts of traffic and holding packets meanwhile,
// so a phone's positions reached the relay in clumps (2026-11-23: one in six less than 15 ms after
// the one before, sent over 100 ms apart) and pings varied from 4 to 137 ms. While connected we
// hold a WifiManager low-latency lock (WIFI_MODE_FULL_LOW_LATENCY = 4, Android 10+; it only works
// while the app is in front with the screen on, and Android drops it when the app ends); older
// Android gets the high-performance lock (3). Needs the WAKE_LOCK permission.
static void SetWifiLowLatency(bool on)
{
    static QJniObject lock;
    if (on == lock.isValid()) return;
    if (!on)
    {
        if (lock.callMethod<jboolean>("isHeld")) lock.callMethod<void>("release");
        lock = QJniObject();
        return;
    }
    QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject wifi = ctx.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                           QJniObject::fromString("wifi").object<jstring>());
    if (!wifi.isValid()) return;
    jint mode = QNativeInterface::QAndroidApplication::sdkVersion() >= 29 ? 4 : 3;
    QJniObject l = wifi.callObjectMethod("createWifiLock", "(ILjava/lang/String;)Landroid/net/wifi/WifiManager$WifiLock;",
                                         mode, QJniObject::fromString("Duotone co-op").object<jstring>());
    if (!l.isValid()) return;
    l.callMethod<void>("setReferenceCounted", "(Z)V", jboolean(false));
    l.callMethod<void>("acquire");
    lock = l;
}

// Android drops broadcast and multicast packets arriving over Wi-Fi unless an app holds a
// WifiManager.MulticastLock (it saves battery), so games nearby (docs/COOP.md "Local co-op") need
// one while hosting (to hear questions) or looking (to hear announcements). Needs the
// CHANGE_WIFI_MULTICAST_STATE permission (AndroidManifest.xml). Released as soon as neither runs.
static void SetMulticastLock(bool on)
{
    static QJniObject lock;
    if (on == lock.isValid()) return;
    if (!on)
    {
        if (lock.callMethod<jboolean>("isHeld")) lock.callMethod<void>("release");
        lock = QJniObject();
        return;
    }
    QJniObject ctx = QNativeInterface::QAndroidApplication::context();
    QJniObject wifi = ctx.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                           QJniObject::fromString("wifi").object<jstring>());
    if (!wifi.isValid()) return;
    QJniObject l = wifi.callObjectMethod("createMulticastLock", "(Ljava/lang/String;)Landroid/net/wifi/WifiManager$MulticastLock;",
                                         QJniObject::fromString("Duotone co-op nearby").object<jstring>());
    if (!l.isValid()) return;
    l.callMethod<void>("setReferenceCounted", "(Z)V", jboolean(false));
    l.callMethod<void>("acquire");
    lock = l;
}
#endif

const int SendEvery = 1;       // frames between position checks (every frame: a step is sent as soon as it starts)
const int KeepAlive = 60;      // checks without a change before sending anyway (~1 s)

// The game-side mailbox (src/code/coop/partner.cpp CoopMailbox): "IRONCOOP", version 2, then
// what we write: seq +0xC, present +0x10, zone +0x12, x +0x14, z +0x16, height +0x18,
// model +0x1C, facing +0x1E, gait +0x28 (the game code writes its actor +0x20 and frame count
// +0x24).
const u32 MbMagic0 = 0x4E4F5249, MbMagic1 = 0x504F4F43;   // "IRON", "COOP"
// Version 3 adds, for battles together: the partner's name (u16[12] game text, 0xFFFF after the
// last letter) +0x2C, their party count +0x44 and party (6 x 220 bytes) +0x48.
// Version 4 adds the battle start (step 4): written by the game when a battle together starts
// here, outBattle +0x570 (+1 each), outCount +0x574, outWild +0x578 (2 x 220); written by us
// when one started on the partner's game, inBattle +0x730 (last), inCount +0x738, inWild +0x73C;
// inDone +0x734 is the game's (the last inBattle it started).
// Version 5: selfBusy +0x8F4 (the game's: an event runs), partnerBusy +0x8F6 (ours: the partner's
// game can't join a battle together now). Version 6 (rooms): mayRoll +0x8F8 (ours: 1 = this game
// rolls the wild encounters while the two walk together, from the host's "who starts wild
// battles"), flags +0x8FA (ours: bit 0 wild battles together, bit 1 trainer battles together).
// Version 7 (trainer battles together): outKind +0x576 / inKind +0x73A (0 wild, 1 trainer; the
// trainers' Pokemon are then in outFoes +0x908 / inFoes +0xE30, 6 x 220), the two trainer IDs
// outTrainer +0x8FC / inTrainer +0x902 (u16 x 2) and how many foes are the first trainer's
// outSplit +0x900 / inSplit +0x906.
// Version 10 (Engine 5, battles together / VS on the Host's engine): engine +0x1578 (ours: both
// games have engine battles on), inEngine +0x157A (ours, with a start: build the engine's local
// battle), outEngine +0x157C (the game's, with its start: it built one); inKind 2 = VS.
// Version 11 (one player per dungeon; src/code/coop/dungeon.h DungeonMail at +0x1584, docs/COOP.md
// "Dungeons: one player at a time"): the game's held +0, inside +2, ask +4, askId +6; ours coop +8
// (1 = in a co-op room: the way-in triggers run), answer +0xA (0 wait, 1 go, 2 refused, 3 no
// answer) and answerId +0xC (the ask it answers; written after the answer).
const u32 MbVersion = 11;
const u32 MbDungeon = 0x1584;
const u32 MbEngine = 0x1578, MbInEngine = 0x157A, MbOutEngine = 0x157C;
const u32 MbOutKind = 0x576, MbInKind = 0x73A, MbOutTrainer = 0x8FC, MbOutSplit = 0x900, MbInTrainer = 0x902, MbInSplit = 0x906;
const u32 MbOutFoes = 0x908, MbInFoes = 0xE30;
const u32 MbDebugTrainer = 0x1358;   // tests: a trainer battle to start (the control port's coop trainer_battle)
const u32 MbDebugWild = 0x135A, MbDebugWildLevel = 0x135C;   // tests: a wild battle to start ("Test battles")
const u32 MbDevRoom = 0x1360;   // version 8: 1 = go into the dev room, 2 = back out (the game clears it)
// version 9: the event editor's "Jump here": jump +0x1362 (1 = do it, the game clears it), the
// request +0x1364 (src/code/coop/devjump.h DevJump: zone, x, z, dir, badges, count, give[2],
// giveLevel, pad, then (id, value) x 128)
const u32 MbJump = 0x1362, MbJumpTo = 0x1364, MbJumpWords = (0x14 + 128 * 4) / 2;
const u32 MbDebugWildMine = 0x135E;   // tests: 1 = the tested Pokemon is our lead (vs. a wild Caterpie)
const u32 MbSelfBusy = 0x8F4, MbPartnerBusy = 0x8F6, MbMayRoll = 0x8F8, MbFlags = 0x8FA;
const u32 MbOutBattle = 0x570, MbOutCount = 0x574, MbOutWild = 0x578, MbInBattle = 0x730, MbInDone = 0x734, MbInCount = 0x738, MbInWild = 0x73C;
const u32 MbSeq = 0xC, MbPresent = 0x10, MbZone = 0x12, MbX = 0x14, MbZ = 0x16, MbHeight = 0x18, MbModel = 0x1C, MbFacing = 0x1E, MbGait = 0x28;
const u32 MbName = 0x2C, MbPartyCount = 0x44, MbPartyData = 0x48;
const int PartyBytes = 220;

// The game's battle mailbox (src/code/ai/vgc_ai.cpp BattleMailbox): "IRONBATL", version 1;
// the game writes frames +0xC (counted while it waits), ask +0x10, waiting +0x14 and the question
// (move count +0x22, field count +0x23, the choosing Pokemon +0x24, 4 moves of 6 bytes +0x30,
// 4 field Pokemon of 12 bytes +0x48); we write taken +0x18 (= ask, or 0xFFFFFFFF = declined: the
// AI decides) and the answer: slot +0x20, target +0x21, then answered +0x1C = ask.
const u32 BtMagic1 = 0x4C544142;   // "BATL"
const u32 BtVersion = 1;
const u32 BtFrames = 0xC, BtAsk = 0x10, BtWaiting = 0x14, BtTaken = 0x18, BtAnswered = 0x1C, BtSlot = 0x20, BtTarget = 0x21;
const u32 BtMoveCount = 0x22, BtFieldCount = 0x23, BtUser = 0x24, BtMoves = 0x30, BtField = 0x48;
const u32 BtMonSize = 12, BtMoveSize = 6;

bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
u32 Rd32(NDS* nds, u32 a) { u32 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; }
u8 Rd8(NDS* nds, u32 a) { return nds->MainRAM[a & nds->MainRAMMask]; }
void Wr8(NDS* nds, u32 a, u8 v) { nds->MainRAM[a & nds->MainRAMMask] = v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 2); return v; }
void Wr32(NDS* nds, u32 a, u32 v) { memcpy(&nds->MainRAM[a & nds->MainRAMMask], &v, 4); }
void Wr16(NDS* nds, u32 a, u16 v) { memcpy(&nds->MainRAM[a & nds->MainRAMMask], &v, 2); }
}

CoopSession::~CoopSession()
{
    leave();
}

bool CoopSession::available()
{
#ifdef IRON_COOP
    return true;
#else
    return false;
#endif
}

void CoopSession::toast(const std::string& text)
{
    toasts.push_back({text, 4 * 60});   // ~4 s
    if (toasts.size() > 3) toasts.erase(toasts.begin());
}

static std::mutex g_lastRoomMutex;
static std::string g_lastRoom;

std::string CoopSession::lastCreatedRoom()
{
    std::lock_guard<std::mutex> lock(g_lastRoomMutex);
    return g_lastRoom;
}

void CoopSession::join(const std::string& address, const std::string& name, const std::string& room)
{
    leave();
    myName = name;
#ifdef IRON_COOP
    {
        std::lock_guard<std::mutex> lock(mutex);
        phase = Connecting;
        message = room.empty() ? "Creating a room..." : "Joining room " + room + "...";
    }
    IronDebug::Event(debugId, "room", "%s (relay %s, as %s)", room.empty() ? "creating a room" : ("joining room " + room).c_str(), address.c_str(), name.c_str());
    // coop_connect waits up to 5 s for the relay, so it runs on its own thread
    connector = std::thread([this, address, name, room]() {
        char error[160] = "";
        CoopClient* c = coop_connect(address.c_str(), name.c_str(), room.c_str(), error, sizeof error);
        std::lock_guard<std::mutex> lock(mutex);
        if (phase != Connecting) { coop_disconnect(c); return; }   // left meanwhile
        if (c)
        {
            client = c; phase = Connected; message = "Connected to " + address;
            char code[16] = "";
            coop_room_code(c, code, sizeof code);
            if (coop_is_host(c)) { std::lock_guard<std::mutex> l(g_lastRoomMutex); g_lastRoom = code; }
            IronDebug::Event(debugId, "room", "in room %s as %s (player %d)", code, coop_is_host(c) ? "host" : "partner", coop_player_id(c));
        }
        else { phase = Failed; message = std::string("Couldn't join: ") + error; IronDebug::Event(debugId, "room", "couldn't join: %s", error); }
        lastX = lastZ = lastZone = lastFacing = lastModel = lastGait = -1;
        partyHash = 0; partyCheck = 110; lastPeerCount = 0;
    });
#else
    (void)address; (void)name;
    std::lock_guard<std::mutex> lock(mutex);
    phase = Failed;
    message = "This build has no co-op (the Rust library wasn't built)";
#endif
}

void CoopSession::leave()
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (phase != Off) IronDebug::Event(debugId, "room", "left the room");
        phase = Off;   // a connect still running sees this and hangs up
        message.clear();
        linkOrphan = linkMb != 0;   // left during a battle together: it ends (see frame)
#ifdef IRON_COOP
        coop_disconnect(client);
        coop_host_stop(lanHost);   // after our bye: the others hear the room closed
#endif
        client = nullptr;
        lanHost = nullptr;
        hostPort = 0;
    }
    if (connector.joinable()) connector.join();
#ifdef IRON_COOP
    findStop();
#endif
}

// --- local co-op (no server) --------------------------------------------------------------------

void CoopSession::host(const std::string& name)
{
    leave();
    myName = name;
#ifdef IRON_COOP
    {
        std::lock_guard<std::mutex> lock(mutex);
        phase = Connecting;
        message = "Starting a game on this Wi-Fi...";
    }
    IronDebug::Event(debugId, "room", "hosting on this Wi-Fi as %s", name.c_str());
    connector = std::thread([this, name]() {
        char error[160] = "";
        // the relay inside this game: TCP 7777 like a relay of its own (or any free port: the
        // announcements tell the others which), rooms of 2 (the game shows one partner)
        CoopHost* h = coop_host_start(7777, 2, error, sizeof error);
        CoopClient* c = nullptr;
        const int port = h ? coop_host_port(h) : 0;
        if (h)
        {
            std::string self = "127.0.0.1:" + std::to_string(port);
            c = coop_connect(self.c_str(), name.c_str(), "", error, sizeof error);   // creates the room: the announcements start
        }
        char ip[64] = "", tip[64] = "";
        coop_lan_address(ip, sizeof ip);
        coop_tailscale_address(tip, sizeof tip);
        std::lock_guard<std::mutex> lock(mutex);
        if (phase != Connecting) { coop_disconnect(c); coop_host_stop(h); return; }   // left meanwhile
        if (c)
        {
            client = c; lanHost = h; hostPort = port; lanAddr = ip; tailAddr = tip; lanAddrAge = 0;
            phase = Connected;
            message = std::string("Hosting on ") + (ip[0] ? ip : "this device") + ":" + std::to_string(port);
            char code[16] = "";
            coop_room_code(c, code, sizeof code);
            { std::lock_guard<std::mutex> l(g_lastRoomMutex); g_lastRoom = code; }
            IronDebug::Event(debugId, "room", "hosting room %s on %s:%d", code, ip, port);
        }
        else
        {
            coop_host_stop(h);
            phase = Failed;
            message = std::string("Couldn't host: ") + error;
            IronDebug::Event(debugId, "room", "couldn't host: %s", error);
        }
        lastX = lastZ = lastZone = lastFacing = lastModel = lastGait = -1;
        partyHash = 0; partyCheck = 110; lastPeerCount = 0;
    });
#else
    std::lock_guard<std::mutex> lock(mutex);
    phase = Failed;
    message = "This build has no co-op (the Rust library wasn't built)";
#endif
}

void CoopSession::findStart()
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    if (finder) return;
    char error[160] = "";
    finder = coop_finder_start(error, sizeof error);
    if (!finder) toast(std::string("Can't look for games nearby: ") + error);
    IronDebug::Event(debugId, "room", finder ? "looking for games nearby" : "can't look for games nearby: %s", error);
#endif
}

void CoopSession::findStop()
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    coop_finder_stop(finder);
    finder = nullptr;
#endif
}

std::vector<CoopSession::LanGame> CoopSession::nearby()
{
    std::vector<LanGame> games;
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    const int n = coop_finder_count(finder);
    for (int i = 0; i < n; i++)
    {
        CoopLanGame g;
        if (!coop_finder_game(finder, i, &g)) continue;
        LanGame v;
        v.address = std::string(g.address, strnlen(g.address, sizeof g.address));
        v.name = std::string(g.name, strnlen(g.name, sizeof g.name));
        v.room = std::string(g.room, strnlen(g.room, sizeof g.room));
        v.players = g.players; v.maxPlayers = g.max_players; v.compatible = g.compatible != 0;
        games.push_back(v);
    }
#endif
    return games;
}

void CoopSession::probe(const std::string& ip)
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    if (finder) coop_finder_probe(finder, ip.c_str());
#else
    (void)ip;
#endif
}

u32 CoopSession::findPlayerActor(NDS* nds, int tileX, int tileZ)
{
    auto valid = [&](u32 a) {
        if (!InRAM(a) || !(Rd32(nds, a + ActFlags) & 1) || Rd16(nds, a + ActUID) != PlayerUID) return false;
        int gx = (s16)Rd16(nds, a + ActGPos), gz = (s16)Rd16(nds, a + ActGPos + 4);
        return std::abs(gx - tileX) <= 1 && std::abs(gz - tileZ) <= 1;   // (mid-step they differ by one)
    };
    if (valid(playerActor)) return playerActor;
    playerActor = 0;
    if (scanCooldown > 0) { scanCooldown--; return 0; }
    scanCooldown = 15;   // a full scan at most every 15 checks (~1 s)
    for (u32 a = 0x02000000; a < 0x02400000 - 0x100; a += 4)
        if (Rd16(nds, a + ActUID) == PlayerUID && valid(a)) return playerActor = a;
    return 0;
}

// The partner (the first other player whose position we know) into the game-side mailbox, or
// "nobody" (present = 0) when there's none.
//
// The mailbox is found by its magic words, but the game loads its code module again when a map
// loads, so old copies (magic words and all) are left behind in RAM. The live one is the copy
// whose frame counter (+0x24, counted by the game code every field frame) is moving: a scan
// notes every copy and its counter, the first one whose counter changes is used, and it's
// dropped again if its counter stops for ~3 s (a battle, a menu: then it's looked for again).
void CoopSession::writeMailbox(NDS* nds)
{
    const u32 MbFrames = 0x24;
    if (mailbox)
    {
        bool magic = Rd32(nds, mailbox) == MbMagic0 && Rd32(nds, mailbox + 4) == MbMagic1 && Rd32(nds, mailbox + 8) == MbVersion;
        u32 f = Rd32(nds, mailbox + MbFrames);
        if (f != mailboxFrames) { mailboxFrames = f; mailboxStill = 0; }
        if (!magic || ++mailboxStill > 180) mailbox = 0;
    }
    if (!mailbox)
    {
        for (auto& c : mailboxCandidates)
            if (Rd32(nds, c.first) == MbMagic0 && Rd32(nds, c.first + MbFrames) != c.second) { mailbox = c.first; break; }
        if (mailbox) { mailboxCandidates.clear(); mailboxFrames = Rd32(nds, mailbox + MbFrames); mailboxStill = 0; }
        else
        {
            if (mailboxScan-- > 0) return;
            mailboxScan = 120;
            mailboxCandidates.clear();
            for (u32 a = 0x02000000; a < 0x02400000 - 0x28; a += 4)
                if (Rd32(nds, a) == MbMagic0 && Rd32(nds, a + 4) == MbMagic1 && Rd32(nds, a + 8) == MbVersion)
                    mailboxCandidates.push_back({a, Rd32(nds, a + MbFrames)});
            return;
        }
    }
    // Written only while the game code is running it: a copy left behind when the field closed
    // (a battle) may already be the battle's memory
    if (!mailboxLive()) return;
    if (testWild)   // the level first: the game starts the battle when it sees the species
    {
        Wr16(nds, mailbox + MbDebugWildLevel, testWildLevel);
        Wr16(nds, mailbox + MbDebugWildMine, testWildTogether ? 2 : testWildMine ? 1 : 0);   // (2: together, tests)
        Wr16(nds, mailbox + MbDebugWild, testWild);
        IronDebug::Event(debugId, "panel", "test battle: species %u level %u%s", unsigned(testWild), unsigned(testWildLevel),
                         testWildMine ? " (ours, vs. Caterpie)" : "");
        testWild = 0;
    }
    if (testTrainer) { Wr16(nds, mailbox + MbDebugTrainer, testTrainer); testTrainer = 0; }   // also alone
    // "Jump here": kept until the game has taken it (cleared jump in the copy we wrote to). Only
    // written to a copy whose frame counter is moving now: after a map change the module reloads
    // and the old copy (still holding its magic) is dead for a few seconds before we notice; a
    // request written there was lost (2026-11-26). If the copy changes before it's taken, again.
    if (!jumpWords.empty() && mailboxStill <= 2)
    {
        if (jumpSentTo != mailbox)
        {
            for (u32 i = 0; i < MbJumpWords; i++) Wr16(nds, mailbox + MbJumpTo + 2 * i, i < jumpWords.size() ? jumpWords[i] : 0);
            Wr16(nds, mailbox + MbJump, 1);   // last: the game acts once it sees this
            IronDebug::Event(debugId, "panel", "jump: zone %u (%u, %u)", unsigned(jumpWords[0]), unsigned(jumpWords[1]), unsigned(jumpWords[2]));
            jumpSentTo = mailbox;
        }
        else if (Rd16(nds, mailbox + MbJump) == 0) { jumpWords.clear(); jumpSentTo = 0; }   // taken
    }
    if (devRoomReq)
    {
        Wr16(nds, mailbox + MbDevRoom, devRoomReq);
        IronDebug::Event(debugId, "panel", "dev room: %s", devRoomReq == 1 ? "in" : "out");
        devRoomReq = 0;
    }
    dungeonGate(nds);
    bool present = false;
#ifdef IRON_COOP
    CoopPeer p;
    if (client && coop_peer_count(client) > 0 && coop_peer(client, 0, &p) && p.has_state)
    {
        present = true;
        // Engine 12: a partner we can't battle together with (no engine on one of the games) counts
        // as busy, so our game never starts a battle together with them (partner.cpp partnerJoins)
        // and rolls its own encounters; the player is told once why
        std::string refusal;
        const int route = togetherRouteLocked(&refusal);
        const bool refused = route == 2 || route == 3 || route == 4;
        if (route != lastRoute)
        {
            if (!refusal.empty()) toast(refusal);
            IronDebug::Event(debugId, "start", "battles together: route %d%s%s", route, refusal.empty() ? "" : " - ", refusal.c_str());
            lastRoute = route;
        }
        Wr16(nds, mailbox + MbPartnerBusy, (coop_peer_busy(client, 0) && !pretendPartnerFree) || refused ? 1 : 0);
        CoopSettings cs = {1, 0, 1, 0};
        coop_settings(client, &cs);
        bool host = coop_is_host(client) != 0;
        bool mayRoll = cs.wild_roller == 2 || (cs.wild_roller == 1 ? !host : host);
        Wr16(nds, mailbox + MbMayRoll, mayRoll ? 1 : 0);
        Wr16(nds, mailbox + MbFlags, (cs.wild_together ? 1 : 0) | (cs.trainers_together ? 2 : 0));
        Wr16(nds, mailbox + MbEngine, engineTogetherLocked() ? 1 : 0);
        Wr16(nds, mailbox + MbZone, p.state.zone);
        Wr16(nds, mailbox + MbX, p.state.x);
        Wr16(nds, mailbox + MbZ, p.state.z);
        Wr32(nds, mailbox + MbHeight, (u32)p.state.height);
        Wr16(nds, mailbox + MbModel, p.state.model);
        Wr16(nds, mailbox + MbFacing, p.state.facing);
        Wr16(nds, mailbox + MbGait, p.state.gait);
        // name (game text is UTF-16) and party, for battles together
        QString nm = QString::fromUtf8(p.name, strnlen(p.name, sizeof p.name)).left(11);
        for (int i = 0; i < 12; i++) Wr16(nds, mailbox + MbName + 2 * i, i < nm.size() ? nm[i].unicode() : 0xFFFF);
        u8 party[6 * PartyBytes];
        int n = coop_peer_party(client, 0, party, sizeof party);
        Wr16(nds, mailbox + MbPartyCount, (u16)n);
        memcpy(&nds->MainRAM[(mailbox + MbPartyData) & nds->MainRAMMask], party, n * PartyBytes);
    }
#endif
    Wr16(nds, mailbox + MbPresent, present ? 1 : 0);
    Wr32(nds, mailbox + MbSeq, Rd32(nds, mailbox + MbSeq) + 1);
}

// One player per dungeon (protocol 18; docs/COOP.md "Dungeons: one player at a time"): what the
// game holds and asks goes to the co-op client (coop_dungeon_frame, coop/client/src/dungeon.rs),
// which claims the dungeon with the partner's game and answers; the answer goes back with the
// ask's number. Not in a room (no client): the game's way-in triggers don't run (coop 0), and an
// ask that comes anyway is let through (alone, anything goes).
void CoopSession::dungeonGate(NDS* nds)
{
    const u16 held = Rd16(nds, mailbox + MbDungeon), inside = Rd16(nds, mailbox + MbDungeon + 2);
    const u16 ask = Rd16(nds, mailbox + MbDungeon + 4), askId = Rd16(nds, mailbox + MbDungeon + 6);
    int answer = ask ? 1 : 0;
    bool inRoom = false;
#ifdef IRON_COOP
    if (client)
    {
        inRoom = true;
        answer = coop_dungeon_frame(client, held, inside, ask, askId);
    }
#endif
    dungeonFed = true;
    Wr16(nds, mailbox + MbDungeon + 8, inRoom ? 1 : 0);
    if (ask && answer)
    {
        Wr16(nds, mailbox + MbDungeon + 0xA, (u16)answer);
        Wr16(nds, mailbox + MbDungeon + 0xC, askId);   // last: the game takes the answer once the id matches
    }
    if (held != dungeonHeld || (ask && answer && askId != dungeonAnswered))
    {
        static const char* const words[] = {"waiting", "go in", "refused (partner inside / first)", "no answer"};
        if (ask && answer)
            IronDebug::Event(debugId, "room", "dungeon %u: ask #%u -> %s", unsigned(ask), unsigned(askId), answer >= 0 && answer <= 3 ? words[answer] : "?");
        if (held != dungeonHeld)
            IronDebug::Event(debugId, "room", "dungeon: holds %u%s", unsigned(held), inside ? " (inside)" : "");
        if (ask && answer) dungeonAnswered = askId;
    }
    dungeonHeld = held;
    dungeonInside = inside != 0;
}

// Where the partner's character stands relative to ours, from both characters' world positions
// (FieldActor WPos, fx32 at +0x44 x / +0x4C z; a tile is 16 units): these move smoothly through
// each step, so the name tag drawn from them glides with the sprite. The partner's character is
// the one the game code reports in the mailbox (+0x20), checked by its UID (0xF0).
void CoopSession::readTag(NDS* nds)
{
    const u32 MbActor = 0x20, ActWPosX = 0x44, ActWPosZ = 0x4C;
    tagValid = false;
    if (!mailbox || !playerActor) return;
    u32 partner = Rd32(nds, mailbox + MbActor);
    if (!InRAM(partner) || !(Rd32(nds, partner + ActFlags) & 1) || Rd16(nds, partner + ActUID) != 0xF0) return;
    if (!(Rd32(nds, playerActor + ActFlags) & 1) || Rd16(nds, playerActor + ActUID) != PlayerUID) return;
    const double unit = 16.0 * 4096.0;
    tagDx = ((s32)Rd32(nds, partner + ActWPosX) - (s32)Rd32(nds, playerActor + ActWPosX)) / unit;
    tagDz = ((s32)Rd32(nds, partner + ActWPosZ) - (s32)Rd32(nds, playerActor + ActWPosZ)) / unit;
    tagValid = true;
}

// Running a battle together, we're the host: the ally's Pokemon is the partner's, and the game
// code asks for its move through the battle mailbox. The mailbox lives in the AI code module,
// loaded with each battle (copies from earlier battles stay in RAM), so while not on a map we
// look for a copy that's waiting (+0x14 = 1) and whose wait counter (+0xC) moves. Each new
// question goes to the partner once (`taken`), or is declined when nobody's there to answer;
// their answer is written back when it's for the question still waiting.
void CoopSession::battleHost(NDS* nds, bool onMap)
{
#ifdef IRON_COOP
    if (onMap) { battleMb = 0; battleCandidates.clear(); return; }   // a battle ended: look again in the next one
    if (battleMb && (Rd32(nds, battleMb) != MbMagic0 || Rd32(nds, battleMb + 4) != BtMagic1)) battleMb = 0;
    if (!battleMb)
    {
        for (auto& c : battleCandidates)
            if (Rd32(nds, c.first + BtWaiting) == 1 && Rd32(nds, c.first + BtFrames) != c.second) { battleMb = c.first; break; }
        if (!battleMb)
        {
            if (battleScan-- > 0) return;
            battleScan = 15;
            battleCandidates.clear();
            for (u32 a = 0x02000000; a < 0x02400000 - 0x78; a += 4)
                if (Rd32(nds, a) == MbMagic0 && Rd32(nds, a + 4) == BtMagic1 && Rd32(nds, a + 8) == BtVersion && Rd32(nds, a + BtWaiting) == 1)
                    battleCandidates.push_back({a, Rd32(nds, a + BtFrames)});
            return;
        }
        battleCandidates.clear();
    }
    u32 ask = Rd32(nds, battleMb + BtAsk);
    bool waiting = Rd32(nds, battleMb + BtWaiting) == 1;
    if (waiting && Rd32(nds, battleMb + BtTaken) != ask)
    {
        bool partner = client && coop_peer_count(client) > 0;
        CoopBattleAsk q = {};
        q.ask = ask;
        auto mon = [&](u32 a) {
            CoopBattleMon m = {};
            m.species = Rd16(nds, a); m.hp = Rd16(nds, a + 2); m.max_hp = Rd16(nds, a + 4);
            m.pos = Rd8(nds, a + 6); m.level = Rd8(nds, a + 7); m.status = Rd8(nds, a + 8); m.foe = Rd8(nds, a + 9) ? 1 : 0;
            return m;
        };
        q.user = mon(battleMb + BtUser);
        q.move_count = std::min<u8>(Rd8(nds, battleMb + BtMoveCount), 4);
        q.field_count = std::min<u8>(Rd8(nds, battleMb + BtFieldCount), 4);
        for (int i = 0; i < 4; i++)
        {
            u32 m = battleMb + BtMoves + BtMoveSize * i;
            q.moves[i] = {Rd16(nds, m), Rd8(nds, m + 2), Rd8(nds, m + 3), Rd8(nds, m + 4)};
            q.field[i] = mon(battleMb + BtField + BtMonSize * i);
        }
        bool sent = partner && coop_send_battle_ask(client, &q);
        Wr32(nds, battleMb + BtTaken, sent ? ask : 0xFFFFFFFFu);
    }
    CoopBattleChoice c;
    while (client && coop_take_battle_choice(client, &c))
        if (waiting && c.ask == ask && c.slot < 4)
        {
            Wr8(nds, battleMb + BtSlot, c.slot);
            Wr8(nds, battleMb + BtTarget, c.target & 3);
            Wr32(nds, battleMb + BtAnswered, ask);
        }
#else
    (void)nds; (void)onMap;
#endif
}

// A battle together started on one game: it starts on the other too. Ours: the game counts
// outBattle up after writing the wild Pokemon, and we send them (only counts that changed while we
// watched this mailbox copy: a new copy starts at 0). Theirs: kept until our mailbox is found,
// then written, the number last (inDone + 1, so the game sees a new one); dropped after ~10 s
// (the moment has passed).
void CoopSession::battleStarts(NDS* nds)
{
#ifdef IRON_COOP
    if (mailboxLive() && client)
    {
        u32 out = Rd32(nds, mailbox + MbOutBattle);
        if (mailbox != outSeenMailbox) { outSeenMailbox = mailbox; outSeen = out; }
        else if (out != outSeen)
        {
            outSeen = out;
            u8* ram = nds->MainRAM;
            bool engine = Rd16(nds, mailbox + MbOutEngine) == 1;
            if (engine)
            {
                // Engine 5: our game built a local battle for the engine (partner.cpp): we host it,
                // the partner's game joins as the guest. A trainer's whole team goes with it.
                bool trainer = Rd16(nds, mailbox + MbOutKind) == 1;
                int n = std::min<int>(Rd16(nds, mailbox + MbOutCount), trainer ? 6 : 2);
                u32 at = mailbox + (trainer ? MbOutFoes : MbOutWild);
                u16 t1 = Rd16(nds, mailbox + MbOutTrainer);
                if (n > 0) coop_send_engine_start(client, out, trainer ? 1 : 0, &ram[at & nds->MainRAMMask], n, trainer ? t1 : 0, 0);
                IronEngine::SetShared(nds, out, true, 0, true, QString::fromStdString(partnerName()), partnerPanel(), partnerAffixes());
                IronDebug::Event(debugId, "start", "our %s battle together #%u on the engine: sent to the partner (%d Pokemon)",
                                 trainer ? "trainer" : "wild", out, n);
            }
            else if (Rd16(nds, mailbox + MbOutKind) == 1)
            {
                // a trainer battle: the trainers' teams, their IDs, how many are the first one's
                int n = std::min<int>(Rd16(nds, mailbox + MbOutCount), 6);
                u16 t1 = Rd16(nds, mailbox + MbOutTrainer), t2 = Rd16(nds, mailbox + MbOutTrainer + 2);
                u8 split = (u8)Rd16(nds, mailbox + MbOutSplit);
                if (n > 1)
                    coop_send_battle_start(client, out, 1, &ram[(mailbox + MbOutFoes) & nds->MainRAMMask], n, t1, t2, split);
                IronDebug::Event(debugId, "start", "our trainer battle together #%u started: sent to the partner (trainers %u/%u, %d Pokemon, %u first)", out, t1, t2, n, split);
            }
            else
            {
                int n = std::min<int>(Rd16(nds, mailbox + MbOutCount), 2);
                if (n > 0)
                    coop_send_battle_start(client, out, 0, &ram[(mailbox + MbOutWild) & nds->MainRAMMask], n, 0, 0, 0);
                IronDebug::Event(debugId, "start", "our battle together #%u started: sent to the partner (%d wild)", out, n);
            }
        }
    }
    if (client)
    {
        u8 foes[6 * PartyBytes];
        CoopBattleStart info = {};
        int n = coop_take_engine_start(client, &info, foes, sizeof foes);   // (-1 none; a VS start has no foes)
        if (n >= 0 && !info.engine && togetherRouteLocked(nullptr) != 5)
        {
            // Engine 12: a link battle together (the partner's game has no engine battles, or an
            // older one) is refused: declined at once, their game calls it off
            IronDebug::Event(debugId, "start", "the partner's link battle together #%u: refused (no link battles: Engine 12)", info.battle);
            coop_send_battle_decline(client, info.battle);
        }
        else if ((n > 0 && info.kind <= 1) || (n >= 0 && info.kind == 2 && info.engine))
        {
            if (info.kind == 1)
                IronDebug::Event(debugId, "start", "the partner's trainer battle together #%u started (trainers %u/%u): joining%s", info.battle, info.trainer1, info.trainer2, lastBusy ? " (we're busy)" : "");
            else
                IronDebug::Event(debugId, "start", "the partner's battle together #%u started: joining%s", info.battle, lastBusy ? " (we're busy)" : "");
            if (info.engine) IronDebug::Event(debugId, "start", "the partner's %s #%u is on the engine (we're the guest)",
                                              info.kind == 2 ? "VS battle" : "battle together", info.battle);
            startPending = true;
            startEngine = info.engine != 0;
            startLevel50 = info.level50 != 0;
            startSelf = false;
            startWild = n;
            startKind = info.kind;
            startTrainer[0] = info.trainer1;
            startTrainer[1] = info.trainer2;
            startSplit = info.split;
            startAge = 0;
            startNumber = info.battle;
            // busy already (a battle or encounter of our own, a menu): a short wait, then decline
            startLimit = lastBusy ? 45 : 120;
            startData.assign(foes, foes + n * PartyBytes);
        }
    // the partner declined OUR battle together (it was busy): call it off now (battleLink)
        u32 declined = 0;
        if (coop_take_battle_decline(client, &declined))
        {
            IronDebug::Event(debugId, "start", "the partner declined our battle together #%u%s", declined, declined == outSeen ? "" : " (an old one: ignored)");
            if (declined == outSeen) { declinePending = true; declineAge = 0; }
            // on the engine: the guest's game never came, so ours ends as ran away
            int role = 0;
            if (IronEngine::SharedBattle(nds, &role) == declined && role == 1) IronEngine::Abandon(nds);
        }
    }
    if (declinePending && ++declineAge > 15 * 60) declinePending = false;
    // A start our game can't take within the limit (busy: a battle or encounter of its own, a menu)
    // is declined, so the host's game calls its battle off at once instead of waiting 10 s for us
    // ("either player": both found a Pokemon at the same moment, 2026-11-22)
    if (startPending && ++startAge > startLimit)
    {
        startPending = false;
        IronDebug::Event(debugId, "start", "our game couldn't take the partner's battle #%u: declined", startNumber);
        if (!startSelf) coop_send_battle_decline(client, startNumber);
    }
    // handed over only while our game is free (else it would drop it silently after a moment)
    if (startPending && mailboxLive() && !lastBusy)
    {
        if (startKind == 1)
        {
            memcpy(&nds->MainRAM[(mailbox + MbInFoes) & nds->MainRAMMask], startData.data(), startData.size());
            Wr16(nds, mailbox + MbInTrainer, startTrainer[0]);
            Wr16(nds, mailbox + MbInTrainer + 2, startTrainer[1]);
            Wr16(nds, mailbox + MbInSplit, startSplit);
        }
        else
            memcpy(&nds->MainRAM[(mailbox + MbInWild) & nds->MainRAMMask], startData.data(), startData.size());
        Wr16(nds, mailbox + MbInKind, startKind);
        Wr16(nds, mailbox + MbInCount, (u16)startWild);
        Wr16(nds, mailbox + MbInEngine, startEngine ? 1 : 0);
        Wr32(nds, mailbox + MbInBattle, Rd32(nds, mailbox + MbInDone) + 1);
        // Engine 5: our game's next battle is this shared one (the guest's, or a VS battle we host)
        if (startEngine)
            IronEngine::SetShared(nds, startNumber, startSelf, startKind == 2 ? 1 : 0, startLevel50, QString::fromStdString(partnerName()),
                                  partnerPanel(), partnerAffixes());
        IronDebug::Event(debugId, "start", "handed the partner's battle to our game%s", startEngine ? " (on the engine)" : "");
        startPending = false;
    }
#else
    (void)nds;
#endif
}

// One battle on both games: the battle's link traffic. The game (src/code/ai/link.cpp) keeps
// two byte rings in its "IRONLINK" mailbox: `out` (+0x30, its records for the other game; it
// moves the head +0x1C, we move the tail +0x20) and `in` (+0x30 + 8192, records for it; we and
// its own loopback move the head +0x24, it moves the tail +0x28). A record is an 8-byte header
// (u16 data size, kind, sender, to, pad, u16 command) then the data, padded to 4 bytes. We send
// each `out` record as one `link` message, and append each arriving one to `in` whole (if it
// doesn't fit yet, it waits for the next frame). The mailbox lives in the battle's code module,
// loaded with each battle (copies of earlier ones stay in RAM): the live one has its frame count
// (+0xC) moving. On the map there's no battle: what's left over is forgotten.
void CoopSession::battleLink(NDS* nds, bool onMap)
{
#ifdef IRON_COOP
    const u32 LkMagic1 = 0x4B4E494C, LkFrames = 0xC, LkError = 0x18, LkOutHead = 0x1C, LkOutTail = 0x20, LkInHead = 0x24, LkInTail = 0x28;
    const u32 LkOut = 0x30, LkIn = 0x30 + 8192, Ring = 8192;
    const u32 LkMachines = 0x14;
    const u32 LkPrizeCount = 0x30 + 2 * 8192 + 0x114, LkPrizeItem = LkPrizeCount + 4;   // + 4: the trainers
    if (onMap)
    {
        // What's left of a finished battle is thrown away, but only once we've really been back on
        // the map for 2 s: "on the map" can flicker on for a frame while a battle starts, and
        // throwing the other game's first messages away then stalled the start-up on both games
        // (the second battle together in a session, both "waiting", 2026-11-22)
        if (++linkMapFrames == 120) { coop_clear_link(client); if (!linkHeld.empty()) IronDebug::Event(debugId, "link", "dropped a leftover record"); linkHeld.clear(); }
        if (linkSession) linkSessionDone = linkSession;   // the battle we served is over
        linkMb = 0; linkCandidates.clear();
        if (linkMapFrames >= 600) enginePrizeSeen.clear();   // (10 s on the map: that battle's copies are gone)
        linkAge = 0; linkHeard = false; linkIdle = 0; linkPeerFree = 0; linkErrorSeen = 0;
        return;
    }
    linkMapFrames = 0;
    // A copy is only used while it looks like the live mailbox, checked every frame: its words in
    // range and its frame counter moving (the battle counts it every frame). The battle's code module
    // is unloaded when the battle ends and its memory reused, magic words and all: still writing the
    // other game's traffic there corrupted the game (2026-11-22, a log showed "link error 1621116824")
    auto sane = [&](u32 a) {
        return Rd32(nds, a) == MbMagic0 && Rd32(nds, a + 4) == LkMagic1 && Rd32(nds, a + 8) == 1
            && Rd32(nds, a + 0x10) <= 1 && (Rd32(nds, a + LkMachines) == 0 || Rd32(nds, a + LkMachines) == 2)
            && Rd32(nds, a + LkError) < 16 && Rd32(nds, a + LkOutHead) < Ring && Rd32(nds, a + LkOutTail) < Ring
            && Rd32(nds, a + LkInHead) < Ring && Rd32(nds, a + LkInTail) < Ring;
    };
    if (linkMb)
    {
        u32 f = Rd32(nds, linkMb + LkFrames);
        if (f != linkMbFrames) { linkMbFrames = f; linkMbStill = 0; }
        if (!sane(linkMb) || ++linkMbStill > 60) { IronDebug::Event(debugId, "link", "battle mailbox %08x dropped (%s)", linkMb, sane(linkMb) ? "its counter stopped" : "no longer valid"); linkMb = 0; }   // (a record held for the game stays held)
    }
    // What a trainer battle together gave our game (the partner's: its prize items, link.cpp). Given
    // in the battle's very last step, when the mailbox's counter may have stopped a while ago, so the
    // last mailbox is watched for 10 s more (read only, while its magic words are there)
    if (prizeMb)
    {
        if (Rd32(nds, prizeMb) == MbMagic0 && Rd32(nds, prizeMb + 4) == LkMagic1)
        {
            u32 prizes = Rd32(nds, prizeMb + LkPrizeCount);
            if (prizes != linkPrizeSeen)
            {
                linkPrizeSeen = prizes;
                for (int k = 0; k < 2; k++)
                {
                    u16 item = Rd16(nds, prizeMb + LkPrizeItem + 2 * k);
                    if (!item) continue;
                    auto it = itemNames.find(item);
                    toast("You received " + (it != itemNames.end() ? it->second : std::string("an item")) + "!");
                    IronDebug::Event(debugId, "link", "trainer battle together won: prize item %u from trainer %u", item, Rd16(nds, prizeMb + LkPrizeItem + 4 + 2 * k));
                }
            }
        }
        // (debugging: how the last battle together ended here, link.cpp)
        if (Rd32(nds, prizeMb) == MbMagic0 && Rd32(nds, prizeMb + LkPrizeCount + 0xC) != linkEndSeen)
        {
            linkEndSeen = Rd32(nds, prizeMb + LkPrizeCount + 0xC);
            IronDebug::Event(debugId, "link", "battle together ended: result %u (before the last step %u), type %u",
                             Rd32(nds, prizeMb + LkPrizeCount + 0x14), Rd32(nds, prizeMb + LkPrizeCount + 0x10), Rd32(nds, prizeMb + LkPrizeCount + 0x18));
        }
        if (linkMb == prizeMb) prizeAge = 0;
        else if (++prizeAge > 600) prizeMb = 0;
    }
    if (!linkMb)
    {
        for (auto& c : linkCandidates)
            if (sane(c.first) && Rd32(nds, c.first + LkFrames) != c.second)
            {
                linkMb = c.first; linkMbFrames = Rd32(nds, linkMb + LkFrames); linkMbStill = 0;
                prizeMb = linkMb; prizeAge = 0;
                linkEndSeen = Rd32(nds, linkMb + LkPrizeCount + 0xC);
                linkPrizeSeen = Rd32(nds, linkMb + LkPrizeCount);
                IronDebug::Event(debugId, "link", "battle mailbox at %08x (network ID %u, %u machines)", linkMb, Rd32(nds, linkMb + 0x10), Rd32(nds, linkMb + LkMachines));
                break;
            }
        if (!linkMb)
        {
            // A battle together on the battle engine has no link traffic, so no copy is ever taken
            // as the live one; link.cpp still hands out the partner's prize items there (a90a0b0,
            // givePartnerPrizes). Every copy's prize count is watched: the one that changes is it
            // (an item number past the game's items, or a copy whose magic went, is never shown)
            for (auto& [addr, seen] : enginePrizeSeen)
            {
                if (Rd32(nds, addr) != MbMagic0 || Rd32(nds, addr + 4) != LkMagic1) continue;
                const u32 now = Rd32(nds, addr + LkPrizeCount);
                if (now == seen) continue;
                const bool fresh = now == seen + 1 || now == seen + 2;
                seen = now;
                if (!fresh) continue;
                for (int k = 0; k < 2; k++)
                {
                    u16 item = Rd16(nds, addr + LkPrizeItem + 2 * k);
                    if (!item || item > 1023) continue;
                    auto it = itemNames.find(item);
                    toast("You received " + (it != itemNames.end() ? it->second : std::string("an item")) + "!");
                    IronDebug::Event(debugId, "link", "trainer battle together won (engine): prize item %u from trainer %u", item, Rd16(nds, addr + LkPrizeItem + 4 + 2 * k));
                }
            }
            if (linkScan-- > 0) return;
            linkScan = 10;
            linkCandidates.clear();
            for (u32 a = 0x02000000; a < 0x02400000 - LkIn - Ring; a += 4)
                if (Rd32(nds, a) == MbMagic0 && Rd32(nds, a + 4) == LkMagic1 && Rd32(nds, a + 8) == 1)
                {
                    linkCandidates.push_back({a, Rd32(nds, a + LkFrames)});
                    if (!enginePrizeSeen.count(a)) enginePrizeSeen[a] = Rd32(nds, a + LkPrizeCount);
                }
            return;
        }
        linkCandidates.clear();
    }
    linkTogether = Rd32(nds, linkMb + LkMachines) == 2;
    auto rd = [&](u32 ring, u32 pos) { return Rd8(nds, linkMb + ring + pos % Ring); };
    // ours -> the other game
    u32 head = Rd32(nds, linkMb + LkOutHead) % Ring, tail = Rd32(nds, linkMb + LkOutTail) % Ring;
    std::vector<u8> rec;
    while (tail != head)
    {
        u32 size = rd(LkOut, tail) | (rd(LkOut, tail + 1) << 8);
        u32 total = (8 + size + 3) & ~3u;
        u32 waiting = (head - tail + Ring) % Ring;
        if (total > waiting) { tail = head; break; }   // not a whole record: drop what's there
        rec.resize(total);
        for (u32 i = 0; i < total; i++) rec[i] = rd(LkOut, tail + i);
        coop_send_link(client, rec.data(), rec.size());
        IronDebug::Event(debugId, "link", "sent %s %x (%zu bytes)", rec[2] == 1 ? "sync" : "cmd", rec[6] | (rec[7] << 8), rec.size());
        tail = (tail + total) % Ring;
    }
    Wr32(nds, linkMb + LkOutTail, tail);
    // the other game's -> ours, but only once this battle's start-up has reset the rings (its
    // session stamp is new); until then they wait in the queue
    const u32 LkSession = LkIn + Ring + 0x110;
    u32 session = Rd32(nds, linkMb + LkSession);
    bool ready = session != 0 && session != linkSessionDone;
    if (ready && linkSession != session) IronDebug::Event(debugId, "link", "battle start-up done (session %08x): handing over records", session);
    if (ready) linkSession = session;
    static u8 piece[8192];
    for (;;)
    {
        if (!ready) break;
        if (linkHeld.empty())
        {
            int n = coop_next_link(client, piece, sizeof piece);
            if (n <= 0) break;
            linkHeld.assign(piece, piece + n);
            linkHeard = true;
            IronDebug::Event(debugId, "link", "got %s %x (%d bytes)", piece[2] == 1 ? "sync" : "cmd", piece[6] | (piece[7] << 8), n);
        }
        u32 h = Rd32(nds, linkMb + LkInHead) % Ring, t = Rd32(nds, linkMb + LkInTail) % Ring;
        u32 freeBytes = Ring - 1 - ((h - t + Ring) % Ring);
        if (linkHeld.size() > freeBytes) break;   // the game catches up first
        for (u32 i = 0; i < linkHeld.size(); i++) Wr8(nds, linkMb + LkIn + (h + i) % Ring, linkHeld[i]);
        Wr32(nds, linkMb + LkInHead, (h + (u32)linkHeld.size()) % Ring);
        linkHeld.clear();
    }
    // Waiting for the other player: a battle together, and our game has answered the battle's last
    // command (btl_net's "command waiting" flag, work +0xD, is clear: link.cpp) with nothing new to
    // hand it. Our own choosing keeps the flag set, so this counts only time spent on the other one
    {
        const u32 BtlNetWorkPtr = 0x21DB06C;
        u32 w = Rd32(nds, BtlNetWorkPtr);
        bool idle = Rd32(nds, linkMb + LkMachines) == 2 && InRAM(w) && !Rd8(nds, w + 0xD)
            && Rd32(nds, linkMb + LkInHead) == Rd32(nds, linkMb + LkInTail) && linkHeld.empty();
        linkIdle = idle ? linkIdle + 1 : 0;
    }
    // the other game is gone (it left, went quiet for 8 s, or we lost the relay ourselves): the
    // battle's error check sees it
    if (coop_peer_count(client) == 0 && Rd32(nds, linkMb + LkMachines) == 2 && !Rd32(nds, linkMb + LkError))
    {
        Wr32(nds, linkMb + LkError, 1);
        if (client) toast("Your partner left the battle");   // (our own loss shows in the status line)
    }
    // ... or it declined this battle (it was in one of its own): called off at once
    if (declinePending && Rd32(nds, linkMb + LkMachines) == 2 && !Rd32(nds, linkMb + LkError))
    {
        declinePending = false;
        Wr32(nds, linkMb + LkError, 5);
        CoopPeer p;
        std::string who = coop_peer_count(client) > 0 && coop_peer(client, 0, &p) ? std::string(p.name, strnlen(p.name, sizeof p.name)) : "Your partner";
        toast(who + " was already in a battle");
    }
    // ... or its battle ended without ours (the start-up failed there, 2026-11-22: the partner's
    // game then sat in the battle with a white screen): the other player is back on the map,
    // free (protocol 8 busy off), for 4 s while we're still in a battle together
    {
        bool together = Rd32(nds, linkMb + LkMachines) == 2;
        bool peerFree = client && coop_peer_count(client) > 0 && !coop_peer_busy(client, 0);
        // (only while our game has nothing left to do: one game can reach the map seconds before the
        // other at the end of a battle, a level-up or a new move still showing there)
        linkPeerFree = together && peerFree && linkIdle > 0 ? linkPeerFree + 1 : 0;
        if (linkPeerFree == 240 && !Rd32(nds, linkMb + LkError))
        {
            Wr32(nds, linkMb + LkError, 4);
            toast("Your partner's battle ended");
        }
    }
    // the cause of a battle together ending early, for bug reports: 1 the other player left,
    // 2 both games started as the host, 3 nothing came from the other game, 4 its battle ended
    {
        u32 e = Rd32(nds, linkMb + LkError);
        if (e && e != linkErrorSeen)
        {
            static const char* why[] = {"", "the other player left", "both games started as the host", "nothing came from the other game",
                                        "the other game's battle ended", "the other player was busy (declined)"};
            char d[160];
            snprintf(d, sizeof d, "battle together ended early: link error %u (%s)", e, e < 6 ? why[e] : "?");
            fprintf(stderr, "Duotone co-op: %s\n", d);
            IronDebug::Event(debugId, "link", "%s", d);
            IronDebug::Report(debugId, "linkerror", d);
        }
        linkErrorSeen = e;
    }
    // stuck waiting for 10 s: what the battle waits on, for bug reports
    if (linkIdle == 600)
    {
        const u32 LkSync = LkIn + Ring + 0x104;
        u32 w = Rd32(nds, 0x21DB06C);
        char d[256];
        snprintf(d, sizeof d, "waiting 10 s in a battle together: net %u, sync %d (mine %u, theirs %u), out %u/%u, in %u/%u, command waiting %u",
                 Rd32(nds, linkMb + 0x10), (int)Rd32(nds, linkMb + LkSync), Rd32(nds, linkMb + LkSync + 4), Rd32(nds, linkMb + LkSync + 8),
                 Rd32(nds, linkMb + LkOutHead), Rd32(nds, linkMb + LkOutTail), Rd32(nds, linkMb + LkInHead), Rd32(nds, linkMb + LkInTail),
                 InRAM(w) ? Rd8(nds, w + 0xD) : 255);
        fprintf(stderr, "Duotone co-op: %s\n", d);
        IronDebug::Event(debugId, "link", "%s", d);
        IronDebug::Report(debugId, "stall", d);
    }
    // ... or it never came: a battle together (the game code wrote 2 machines) with nothing from
    // the other game ~10 s after we found it (the partner's game was busy after all: 2026-11-22,
    // P2 started one next to P1, who was in a battle of their own)
    if (Rd32(nds, linkMb + LkMachines) == 2 && !linkHeard && ++linkAge == 600)
    {
        Wr32(nds, linkMb + LkError, 3);   // the battle code then ends the battle (back on the map)
        toast("Your partner couldn't join the battle");
    }
#else
    (void)nds; (void)onMap;
#endif
}

bool CoopSession::fastForward(bool mine)
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    if (!client || phase != Connected) return mine;
    CoopSettings cs = {1, 0, 1, 0};
    coop_settings(client, &cs);
    if (!coop_is_host(client)) return cs.fast_forward != 0;
    if ((cs.fast_forward != 0) != mine) { cs.fast_forward = mine ? 1 : 0; coop_send_settings(client, &cs); }
    return mine;
#else
    return mine;
#endif
}

void CoopSession::setSettings(const Settings& st)
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    if (!client || !coop_is_host(client)) return;
    CoopSettings cs = {(uint8_t)st.wildTogether, (uint8_t)std::clamp(st.roller, 0, 2), (uint8_t)st.trainersTogether, (uint8_t)st.fastForward};
    coop_send_settings(client, &cs);
#else
    (void)st;
#endif
}

bool CoopSession::takeBattleAsk(BattleAsk& out)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!haveAsk) return false;
    out = pendingAsk;
    haveAsk = false;
    return true;
}

void CoopSession::sendBattleChoice(u32 ask, int slot, int target)
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    CoopBattleChoice c = {};
    c.ask = ask; c.slot = (u8)slot; c.target = (u8)target;
    if (client) coop_send_battle_choice(client, &c);
#else
    (void)ask; (void)slot; (void)target;
#endif
}

void CoopSession::frame(NDS* nds, u32 playerState)
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    // The partner's steps wait in the client's queue and come out at the pace they were taken
    // (protocol 13, coop/client/src/playout.rs: Wi-Fi delivers them in bursts), at most one per
    // call: once per field frame, so the game code sees every tile.
    if (client && (++playTick & 1) == 0) coop_play_states(client);
#ifdef __ANDROID__
    SetWifiLowLatency(client != nullptr);   // only while connected (see SetWifiLowLatency)
    SetMulticastLock(lanHost != nullptr || finder != nullptr);   // hosting or looking: hear the network's broadcasts
#endif
    writeMailbox(nds);   // every frame, also "nobody" when not connected
    // the dungeon claim must answer the partner's asks also while the field code isn't running
    // (a battle, a menu): with what the game last said, and no ask of ours
    if (!dungeonFed && client) coop_dungeon_frame(client, dungeonHeld, dungeonInside ? 1 : 0, 0, 0);
    dungeonFed = false;
    readTag(nds);
    // Our connection lost in the middle of a battle together: the battle must end here too (with
    // nobody to answer it would wait forever). battleLink without a connection still finds the
    // battle's link mailbox and sets its error flag (no other player); back on the map it stops.
    if (!client)
    {
        if (linkOrphan) { battleLink(nds, InRAM(playerState)); if (InRAM(playerState)) linkOrphan = false; }
        // Engine 5: no connection (we left, or it's gone): a shared battle ends as ran away here
        // (the host's: abandon, which also tells nobody; the guest's: the host is out of reach)
        int role = 0;
        if (IronEngine::SharedBattle(nds, &role))
        {
            if (role == 1) IronEngine::Abandon(nds);
            else IronEngine::HostGone(nds);
        }
        engineOnSent = -1; myVs = 0; inVsPending = false;
        return;
    }
    if (!coop_is_connected(client))
    {
        // why, asked before the client is freed (asking afterwards always gave "lost the
        // connection", even when the host had closed the room); since protocol 14 a dropped
        // connection is only given up on after the relay's grace time or a refused rejoin
        char why[160] = "";
        message = coop_closed_reason(client, why, sizeof why) && why[0] ? std::string(why) : std::string("Lost the connection to the relay");
        coop_disconnect(client);
        client = nullptr;
        phase = Failed;
        IronDebug::Event(debugId, "net", "connection gone: %s", message.c_str());
        linkOrphan = !InRAM(playerState);
        if (linkOrphan) battleLink(nds, false);
        return;
    }
    // Connections that drop come back by themselves (protocol 14): note it for debug reports
    {
        bool rc = coop_is_reconnecting(client) != 0;
        if (rc != wasReconnecting)
            IronDebug::Event(debugId, "net", rc ? "connection dropped: getting our place back" : "back in the room");
        wasReconnecting = rc;
        char who[64] = "";
        int away = coop_away(client, who, sizeof who);
        if (away != lastAway)
            IronDebug::Event(debugId, "room", away > lastAway ? "%s's connection dropped (place kept)" : "a player came back or left for good", who);
        lastAway = away;
    }
    // battles together: starting on both games; ours (questions to the partner), and theirs (a
    // question for us)
    // Someone new in the room (a friend joined, or we joined theirs): they haven't heard our party
    // or whether we're busy, which we only send when they change, so send both again. (Without the
    // party their game can't join a battle together: after the host made a new room and the friend
    // joined it, the host's battles started alone and gave up, 2026-11-22.)
    {
        int peers = coop_peer_count(client);
        if (peers != lastPeerCount) IronDebug::Event(debugId, "room", "%d other player(s) in the room", peers);
        if (peers > lastPeerCount) { partyHash = 0; partyCheck = 1000; busyAge = 1000; }
        lastPeerCount = peers;
    }
    // whether we could join a battle together now: on the map, the game code running and no event
    // of its own (menu, conversation, encounter); sent when it changes, and every ~2 s
    {
        bool busy = !InRAM(playerState) || !mailboxLive() || Rd16(nds, mailbox + MbSelfBusy) != 0;
        if (busy != lastBusy) IronDebug::Event(debugId, "busy", "we're %s", busy ? "busy" : "free");
        if (busy != lastBusy || ++busyAge >= 120) { coop_send_busy(client, busy ? 1 : 0); lastBusy = busy; busyAge = 0; }
    }
    battleStarts(nds);
    battleLink(nds, InRAM(playerState));
    battleHost(nds, InRAM(playerState));
    enginePump(nds);
    {
        CoopBattleAsk q;
        if (coop_take_battle_ask(client, &q))
        {
            BattleAsk& a = pendingAsk;
            auto mon = [](const CoopBattleMon& m) { return BattleMon{m.species, m.hp, m.max_hp, m.pos, m.level, m.status, m.foe != 0}; };
            a.ask = q.ask;
            a.user = mon(q.user);
            a.moveCount = std::min<int>(q.move_count, 4);
            a.fieldCount = std::min<int>(q.field_count, 4);
            for (int i = 0; i < 4; i++)
            {
                a.moves[i] = {q.moves[i].id, q.moves[i].pp, q.moves[i].max_pp, q.moves[i].usable != 0};
                a.field[i] = mon(q.field[i]);
            }
            haveAsk = true;
        }
    }

    // toasts count down; chats from the others become toasts
    for (Toast& t : toasts) t.framesLeft--;
    toasts.erase(std::remove_if(toasts.begin(), toasts.end(), [](const Toast& t) { return t.framesLeft <= 0; }), toasts.end());
    {
        u8 from = 0;
        char name[32], text[128];
        while (coop_next_chat(client, &from, name, sizeof name, text, sizeof text)) toast(text);
    }

    // Waving: A pressed while standing still, facing the partner on the next tile
    bool aDown = !(nds->KeyInput & 1);   // KeyInput is active low, bit 0 = A
    bool aPressed = aDown && !lastA;
    lastA = aDown;
    if (waveCooldown > 0) waveCooldown--;
    if (aPressed && waveCooldown == 0 && playerActor && lastGait == 0 && InRAM(playerState))
    {
        static const int stepX[4] = {0, 0, -1, 1}, stepZ[4] = {-1, 1, 0, 0};   // up, down, left, right
        int face = lastFacing & 3;
        CoopPeer p;
        if (coop_peer_count(client) > 0 && coop_peer(client, 0, &p) && p.has_state && p.state.zone == lastZone
            && p.state.x == lastX + stepX[face] && p.state.z == lastZ + stepZ[face])
        {
            coop_send_chat(client, (myName + " waves at you!").c_str());
            toast(std::string("You wave at ") + std::string(p.name, strnlen(p.name, sizeof p.name)) + ".");
            waveCooldown = 60;
        }
    }

    // our party, for battles together: every ~2 s on a map, sent when it changed
    if (InRAM(playerState) && ++partyCheck >= 120)
    {
        partyCheck = 0;
        auto parties = StatTraining::FindPartiesInRAM(nds);
        if (!parties.empty())
        {
            u32 base = parties[0];
            u32 n = std::min<u32>(Rd32(nds, base + 4), 6);
            const u8* data = &nds->MainRAM[(base + 8) & nds->MainRAMMask];
            u32 hash = 2166136261u;   // FNV-1a of the party, to notice changes
            for (u32 i = 0; i < n * PartyBytes; i++) hash = (hash ^ data[i]) * 16777619u;
            if (hash != partyHash && coop_send_party(client, data, (int)n)) partyHash = hash;
        }
    }

    if (++frameCount % SendEvery) return;
    if (!InRAM(playerState)) return;   // not on a map (battle, menus): nothing to send

    CoopState st = {};
    st.zone = Rd16(nds, playerState + PsZone);
    int x = (s32)Rd32(nds, playerState + PsX) >> 16, z = (s32)Rd32(nds, playerState + PsZ) >> 16;
    if (x < 0 || z < 0) return;
    st.x = (u16)x;
    st.z = (u16)z;
    st.height = (s32)Rd32(nds, playerState + PsHeight);
    u32 actor = findPlayerActor(nds, x, z);
    if (actor)
    {
        // the character's own tile: it moves on as a step starts (the player state only halfway)
        x = Rd16(nds, actor + ActGPos);
        z = Rd16(nds, actor + ActGPos + 4);
        st.x = (u16)x;
        st.z = (u16)z;
    }
    st.facing = actor ? (u8)Rd16(nds, actor + ActFace) : (lastFacing >= 0 ? (u8)lastFacing : 1);
    st.model = actor ? Rd16(nds, actor + ActModel) : (lastModel >= 0 ? (u16)lastModel : 0);
    st.gait = actor ? (u8)GaitOf(Rd16(nds, actor + ActAcmd)) : 0;

    bool changed = st.zone != lastZone || x != lastX || z != lastZ || st.facing != lastFacing || st.model != lastModel || st.gait != lastGait;
    if (changed || ++sinceSend >= KeepAlive)
    {
        coop_send_state(client, &st);
        sinceSend = 0;
    }
    lastZone = st.zone; lastX = x; lastZ = z; lastFacing = st.facing; lastModel = st.model; lastGait = st.gait;
#else
    (void)nds; (void)playerState;
#endif
}

// --- Engine 5: battles together and VS battles on the Host's engine ---------------------------
// (docs/BATTLE_ENGINE.md "Engine 5"; IronEngine.h runs the battle, this part talks to the others)

std::string CoopSession::partnerName()
{
#ifdef IRON_COOP
    CoopPeer p;
    if (client && coop_peer_count(client) > 0 && coop_peer(client, 0, &p)) return std::string(p.name, strnlen(p.name, sizeof p.name));
#endif
    return "your partner";
}

// the partner's game takes / sends battle panel numbers in a shared battle (coop protocol 16's
// `engine` `panel`; a protocol 15 game doesn't: its panel keeps reading RAM). Engine 7.
bool CoopSession::partnerPanel()
{
#ifdef IRON_COOP
    return client && coop_peer_count(client) > 0 && coop_peer_engine_panel(client, 0);
#else
    return false;
#endif
}

// the partner's game takes the host's affix view and wild rolls in a shared battle (coop protocol
// 17's `engine` `affixes`; a 15 / 16 game doesn't: no tier words there). Engine 9.
bool CoopSession::partnerAffixes()
{
#ifdef IRON_COOP
    return client && coop_peer_count(client) > 0 && coop_peer_engine_affixes(client, 0);
#else
    return false;
#endif
}

bool CoopSession::engineTogetherLocked()
{
#ifdef IRON_COOP
    return client && IronEngine::RelayMode() == 2 && IronEngine::Available() && coop_peer_count(client) > 0 && coop_peer_engine(client, 0);
#else
    return false;
#endif
}

// Engine 12 (the user's decision, 2026-12-01): a battle together / VS runs on the engine of one of
// the games, so both need it; without it on both it's refused ("update your game"), no link battle
// on the game's own code, except with the developer switch IRON_COOP_LINK_BATTLES=1 (the old link
// battle scenarios). The rule itself: coop/client/src/together.rs.
int CoopSession::togetherRouteLocked(std::string* message)
{
#ifdef IRON_COOP
    if (!client || coop_peer_count(client) <= 0) { if (message) message->clear(); return 0; }
    const char* e = getenv("IRON_COOP_LINK_BATTLES");
    const bool allowLink = e && e[0] == '1';
    const bool ours = IronEngine::RelayMode() == 2 && IronEngine::Available();
    char text[200] = {};
    int route = coop_together_route(client, 0, ours ? 1 : 0, allowLink ? 1 : 0, text, sizeof text);
    if (message) *message = text;
    return route;
#else
    if (message) message->clear();
    return 0;
#endif
}

void CoopSession::askVs(bool level50)
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    if (!client || !engineTogetherLocked())
    {
        // Engine 12: refused with the reason ("… update your game")
        std::string why;
        togetherRouteLocked(&why);
        toast(why.empty() ? std::string("VS battles need battles on the engine on both games") : why);
        return;
    }
    // a number of its own (the out-battle numbers of battles together count from 1 on each game)
    myVs = 0x80000000u | (u32(coop_player_id(client) & 0xFF) << 16) | (++vsCount & 0xFFFF);
    myVsLevel50 = level50;
    myVsAge = 0;
    coop_send_vs_ask(client, myVs, level50 ? 1 : 0);
    toast("You challenge " + partnerName() + " to a VS battle" + (level50 ? " (Lv. 50)" : "") + ".");
    IronDebug::Event(debugId, "start", "VS challenge #%u sent%s", myVs, level50 ? " (level 50)" : "");
#else
    (void)level50;
#endif
}

void CoopSession::answerVs(bool accept)
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    if (!client || !inVsPending) return;
    inVsPending = false;
    coop_send_vs_answer(client, inVs, accept ? 1 : 0);
    IronDebug::Event(debugId, "start", "VS challenge #%u %s", inVs, accept ? "accepted" : "declined");
    // the room's host runs every VS battle: when that's us, it starts now; else the host starts it
    // when our answer arrives (its engine_start kind 2 comes to us)
    if (accept && coop_is_host(client)) startVs(inVs, inVsLevel50);
#else
    (void)accept;
#endif
}

void CoopSession::startVs(u32 battle, bool level50)
{
#ifdef IRON_COOP
    coop_send_engine_start(client, battle, 2, nullptr, 0, 0, level50 ? 1 : 0);
    // and on our own game: the same start as the partner's (partner.cpp startPartnerBattle, kind 2)
    startPending = true;
    startEngine = true;
    startLevel50 = level50;
    startSelf = true;
    startWild = 0;
    startKind = 2;
    startAge = 0;
    startNumber = battle;
    startLimit = 120;
    startData.clear();
    IronDebug::Event(debugId, "start", "VS battle #%u starts (we host it%s)", battle, level50 ? ", level 50" : "");
#else
    (void)battle; (void)level50;
#endif
}

void CoopSession::enginePump(NDS* nds)
{
#ifdef IRON_COOP
    // tell the others whether engine battles are on here (after joining, when it changes, and to
    // newcomers: lastPeerCount went up resets engineOnSent)
    int on = IronEngine::RelayMode() == 2 && IronEngine::Available() ? 1 : 0;
    int peers = coop_peer_count(client);
    if (peers > engineLastPeers) engineOnSent = -1;
    if (on != engineOnSent && coop_send_engine_on(client, on)) engineOnSent = on;

    // VS challenges and answers
    {
        u32 b = 0;
        int l50 = 1, acc = 0;
        if (coop_take_vs_ask(client, &b, &l50))
        {
            inVsPending = true; inVs = b; inVsLevel50 = l50 != 0; inVsName = partnerName(); inVsAge = 0;
            toast(inVsName + " wants a VS battle" + (inVsLevel50 ? " (Lv. 50)" : "") + "!");
            IronDebug::Event(debugId, "start", "VS challenge #%u from %s", b, inVsName.c_str());
        }
        if (coop_take_vs_answer(client, &b, &acc) && b == myVs)
        {
            IronDebug::Event(debugId, "start", "our VS challenge #%u was %s", b, acc ? "accepted" : "declined");
            if (!acc) toast(partnerName() + " declined the VS battle.");
            else if (coop_is_host(client)) startVs(b, myVsLevel50);
            myVs = 0;
        }
        if (myVs && ++myVsAge > 60 * 60) myVs = 0;                 // no answer in a minute
        if (inVsPending && ++inVsAge > 60 * 60) inVsPending = false;
    }

    // the pieces of the shared battle, both ways (others wait a while: their battle may not have
    // started here yet)
    int role = 0;
    u32 shared = IronEngine::SharedBattle(nds, &role);
    {
        static char buf[16 * 1024];
        u32 b = 0;
        int n;
        while ((n = coop_next_engine(client, &b, buf, sizeof buf)) > 0)
        {
            if (shared && b == shared) IronEngine::Receive(nds, buf);
            else { engineEarly.emplace_back(b, std::string(buf, size_t(n))); engineEarlyAge.push_back(0); }
        }
        for (size_t i = 0; i < engineEarly.size();)
        {
            if (shared && engineEarly[i].first == shared) IronEngine::Receive(nds, engineEarly[i].second.c_str());
            else if (++engineEarlyAge[i] < 900) { i++; continue; }
            engineEarly.erase(engineEarly.begin() + i);
            engineEarlyAge.erase(engineEarlyAge.begin() + i);
        }
        for (const auto& [battle, body] : IronEngine::TakeOutgoing(nds))
            if (!coop_send_engine(client, battle, body.c_str()))
                IronDebug::Event(debugId, "net", "an engine piece of battle #%u wasn't sent (%zu bytes)", battle, body.size());
    }

    // a dropped connection in a shared battle (protocol 14: places are kept for 120 s)
    // (an away player isn't among the peers: a drop = peers - 1, away + 1; back = the other way;
    // gone for good = away - 1 with nobody back, or peers - 1 with nobody away: left on purpose)
    int away = coop_away(client, nullptr, 0);
    bool reconnecting = coop_is_reconnecting(client) != 0;
    // (while OUR connection is coming back the peer list empties and fills again: that's nobody
    // leaving; 2026-11-30 the guest took its own drop for the host leaving and ran away)
    bool ours = reconnecting || engineWasReconnecting;
    bool otherLeft = !ours && ((peers < engineLastPeers && away <= engineLastAway) || (away < engineLastAway && peers <= engineLastPeers));
    // the other player came back after a drop of theirs (its place was kept: away - 1, peers + 1)
    bool otherBack = !ours && away < engineLastAway && peers > engineLastPeers;
    if (shared && role == 1)
    {
        if (!ours && away > engineLastAway) { IronEngine::GuestAway(nds, true); IronDebug::Event(debugId, "net", "the guest's connection dropped: its Pokemon wait"); }
        // OUR connection dropped (the host's): the guest's answers can't reach us meanwhile, so the
        // engine stops waiting for them (its Pokemon pass) and goes on; the battle never stops here.
        // Back in the room, the guest hears we're back and asks for what it missed (resume), which
        // also ends "away" (2026-11-30: before this the engine waited 2 minutes for an answer lost
        // in the drop)
        if (reconnecting && !engineWasReconnecting) { IronEngine::GuestAway(nds, true); IronDebug::Event(debugId, "net", "our connection dropped: the guest's Pokemon wait until it catches up"); }
        if (otherLeft) { IronEngine::GuestGone(nds); IronDebug::Event(debugId, "net", "the guest left for good"); }
    }
    if (shared && role == 2)
    {
        if (engineWasReconnecting && !reconnecting) { IronEngine::Resume(nds); IronDebug::Event(debugId, "net", "back: asking the host for what we missed"); }
        // the HOST's connection dropped and came back (its engine never stopped): what it sent
        // meanwhile was lost, so we ask for everything from our next request, as after our own drop
        if (otherBack) { IronEngine::Resume(nds); IronDebug::Event(debugId, "net", "the host is back: asking it for what we missed"); }
        reconnectFrames = reconnecting ? reconnectFrames + 1 : 0;
        bool hostLeft = otherLeft;
        if (hostLeft || reconnectFrames > 120 * 60)
        {
            IronEngine::HostGone(nds);
            IronDebug::Event(debugId, "net", "%s: the shared battle ends", hostLeft ? "the host left" : "no connection for 120 s");
        }
    }
    engineWasReconnecting = reconnecting;
    engineLastAway = away;
    engineLastPeers = peers;
#else
    (void)nds;
#endif
}

CoopSession::Status CoopSession::status()
{
    std::lock_guard<std::mutex> lock(mutex);
    Status s;
    s.phase = phase;
    s.message = message;
    s.toasts = toasts;
    s.myZone = lastZone; s.myX = lastX; s.myZ = lastZ;
    s.tagValid = tagValid && client; s.tagDx = tagDx; s.tagDz = tagDz;
#ifdef IRON_COOP
    if (client)
    {
        s.playerId = coop_player_id(client);
        char code[16] = "";
        coop_room_code(client, code, sizeof code);
        s.room = code;
        s.host = coop_is_host(client) != 0;
        s.rttMs = coop_rtt_ms(client);
        s.reconnecting = coop_is_reconnecting(client) != 0;
        char awayName[64] = "";
        if (coop_away(client, awayName, sizeof awayName) > 0) s.away.push_back(awayName);
        CoopSettings cs = {};
        if (coop_settings(client, &cs)) s.settings = {cs.wild_together != 0, cs.wild_roller, cs.trainers_together != 0, cs.fast_forward != 0};
        int n = coop_peer_count(client);
        for (int i = 0; i < n; i++)
        {
            CoopPeer p;
            if (!coop_peer(client, i, &p)) continue;
            Peer v;
            v.name = std::string(p.name, strnlen(p.name, sizeof p.name));
            v.hasState = p.has_state;
            v.zone = p.state.zone; v.x = p.state.x; v.z = p.state.z; v.facing = p.state.facing; v.model = p.state.model; v.height = p.state.height;
            v.smoothMs = coop_peer_smoothing_ms(client, i);
            s.peers.push_back(v);
            if (s.tagName.empty()) s.tagName = v.name;   // the game draws the first partner
        }
        // waiting for them in a battle together (45 frames: a short animation doesn't count)
        if (linkMb && linkIdle > 45 && !s.peers.empty()) s.waitingFor = s.peers[0].name;
        s.battleTogether = linkMb && linkTogether;
        if (lanHost)
        {
            // the address shown to the host: looked up again every ~10 s (Wi-Fi changed)
            if (++lanAddrAge > 600)
            {
                char ip[64] = "", tip[64] = "";
                coop_lan_address(ip, sizeof ip);
                coop_tailscale_address(tip, sizeof tip);
                lanAddr = ip; tailAddr = tip; lanAddrAge = 0;
            }
            s.lanHost = true; s.hostPort = hostPort; s.lanAddress = lanAddr;
            s.tailAddress = tailAddr; s.portMoved = hostPort != 7777;
        }
    }
#endif
    return s;
}

