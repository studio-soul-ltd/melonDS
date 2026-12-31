/*
    Duotone co-op session: see IronCoop.h and docs/COOP.md.
*/
#include "IronDebug.h"
#include "IronCoop.h"
#include "GameData.h"
#include "IronEngine.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "NDS.h"
#include "IRONCOOP_reader.h"
#include "IRONPRIZ_reader.h"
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

// The game-side mailbox (src/code/coop/partner.cpp CoopMailbox, "IRONCOOP"): its layout, the
// versions' history and who writes what are in its Mailbox description (src/mailboxes/IRONCOOP.json,
// made into IRONCOOP_reader.h). We write the partner (position, name, party), the battle starts on
// their game (in*), the room's settings and tests' requests; the game its own starts (out*) and frames.
namespace Coop = IronMailbox::Coop;
namespace Priz = IronMailbox::Priz;
const int PartyBytes = 220;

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
        partySent.reset(); lastPeerCount = 0;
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
        roomLeft = true;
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
        partySent.reset(); lastPeerCount = 0;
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

// Whether our game could join a battle together (IRONCOOP selfBusy): SelfFree, SelfArriving (free
// for the partner; a start waits for the arrival's end), SelfFainted (nobody left who can fight) or
// SelfBusy, also when its field code isn't running (a battle, a screen of its own).
u16 CoopSession::selfState(NDS* nds) const
{
    return mailboxLive() ? Rd16(nds, mailbox + Coop::OffSelfBusy) : Coop::SelfBusy;
}

// The partner (the first other player whose position we know) into the game-side mailbox, or
// "nobody" (present = 0) when there's none.
//
// The mailbox is found by its magic words, but the game loads its code module again when a map
// loads, so old copies (magic words and all) are left behind in RAM. The live one is the copy
// whose frame counter (`frames`, counted by the game code every field frame) is moving: a scan
// notes every copy and its counter, the first one whose counter changes is used, and it's
// dropped again if its counter stops for ~3 s (a battle, a menu: then it's looked for again).
void CoopSession::writeMailbox(NDS* nds)
{
    if (mailbox)
    {
        bool magic = Rd32(nds, mailbox) == Coop::MagicA && Rd32(nds, mailbox + 4) == Coop::MagicB && Rd32(nds, mailbox + Coop::OffVersion) == Coop::Version;
        u32 f = Rd32(nds, mailbox + Coop::OffFrames);
        if (f != mailboxFrames) { mailboxFrames = f; mailboxStill = 0; }
        if (!magic || ++mailboxStill > 180) mailbox = 0;
    }
    if (!mailbox)
    {
        for (auto& c : mailboxCandidates)
            if (Rd32(nds, c.first) == Coop::MagicA && Rd32(nds, c.first + Coop::OffFrames) != c.second) { mailbox = c.first; break; }
        if (mailbox) { mailboxCandidates.clear(); mailboxFrames = Rd32(nds, mailbox + Coop::OffFrames); mailboxStill = 0; }
        else
        {
            if (mailboxScan-- > 0) return;
            mailboxScan = 120;
            mailboxCandidates.clear();
            for (u32 a = 0x02000000; a < 0x02400000 - 0x28; a += 4)
            {
                if (Rd32(nds, a) != Coop::MagicA || Rd32(nds, a + 4) != Coop::MagicB) continue;
                if (Rd32(nds, a + Coop::OffVersion) == Coop::Version) mailboxCandidates.push_back({a, Rd32(nds, a + Coop::OffFrames)});
                else IronDebug::MailboxRefused(Coop::Magic, Rd32(nds, a + Coop::OffVersion), Coop::Version);
            }
            return;
        }
    }
    // Written only while the game code is running it: a copy left behind when the field closed
    // (a battle) may already be the battle's memory
    if (!mailboxLive()) return;
    if (testWild)   // the level first: the game starts the battle when it sees the species
    {
        Wr16(nds, mailbox + Coop::OffDebugWildLevel, testWildLevel);
        Wr16(nds, mailbox + Coop::OffDebugWildMine, testWildTogether ? 2 : testWildMine ? 1 : 0);   // (2: together, tests)
        Wr16(nds, mailbox + Coop::OffDebugWild, testWild);
        IronDebug::Event(debugId, "panel", "test battle: species %u level %u%s", unsigned(testWild), unsigned(testWildLevel),
                         testWildMine ? " (ours, vs. Caterpie)" : "");
        testWild = 0;
    }
    if (testTrainer) { Wr16(nds, mailbox + Coop::OffDebugTrainer, testTrainer); testTrainer = 0; }   // also alone
    // "Jump here": kept until the game has taken it (cleared jump in the copy we wrote to). Only
    // written to a copy whose frame counter is moving now: after a map change the module reloads
    // and the old copy (still holding its magic) is dead for a few seconds before we notice; a
    // request written there was lost (2026-11-26). If the copy changes before it's taken, again.
    if (!jumpWords.empty() && mailboxStill <= 2)
    {
        if (jumpSentTo != mailbox)
        {
            for (u32 i = 0; i < Coop::DevJump::Size / 2; i++) Wr16(nds, mailbox + Coop::OffJumpTo + 2 * i, i < jumpWords.size() ? jumpWords[i] : 0);
            Wr16(nds, mailbox + Coop::OffJump, 1);   // last: the game acts once it sees this
            IronDebug::Event(debugId, "panel", "jump: zone %u (%u, %u)", unsigned(jumpWords[0]), unsigned(jumpWords[1]), unsigned(jumpWords[2]));
            jumpSentTo = mailbox;
        }
        else if (Rd16(nds, mailbox + Coop::OffJump) == 0) { jumpWords.clear(); jumpSentTo = 0; }   // taken
    }
    if (devRoomReq)
    {
        Wr16(nds, mailbox + Coop::OffDevRoom, devRoomReq);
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
        Wr16(nds, mailbox + Coop::OffPartnerBusy, (coop_peer_busy(client, 0) && !pretendPartnerFree) || refused ? 1 : 0);
        CoopSettings cs = {1, 0, 1, 0};
        coop_settings(client, &cs);
        bool host = coop_is_host(client) != 0;
        bool mayRoll = cs.wild_roller == 2 || (cs.wild_roller == 1 ? !host : host);
        Wr16(nds, mailbox + Coop::OffMayRoll, mayRoll ? 1 : 0);
        Wr16(nds, mailbox + Coop::OffFlags, (cs.wild_together ? 1 : 0) | (cs.trainers_together ? 2 : 0));
        Wr16(nds, mailbox + Coop::OffEngine, engineTogetherLocked() ? 1 : 0);
        Wr16(nds, mailbox + Coop::OffZone, p.state.zone);
        Wr16(nds, mailbox + Coop::OffX, p.state.x);
        Wr16(nds, mailbox + Coop::OffZ, p.state.z);
        Wr32(nds, mailbox + Coop::OffHeight, (u32)p.state.height);
        Wr16(nds, mailbox + Coop::OffModel, p.state.model);
        Wr16(nds, mailbox + Coop::OffFacing, p.state.facing);
        Wr16(nds, mailbox + Coop::OffGait, p.state.gait);
        // name (game text is UTF-16) and party, for battles together
        QString nm = QString::fromUtf8(p.name, strnlen(p.name, sizeof p.name)).left(11);
        for (int i = 0; i < 12; i++) Wr16(nds, mailbox + Coop::OffName + 2 * i, i < nm.size() ? nm[i].unicode() : 0xFFFF);
        // (after busy: a "free" read above came after its party. The party our game builds a battle
        // with stays until battleStarts has said which one it was)
        const bool announced = mailbox == outSeenMailbox && Rd32(nds, mailbox + Coop::OffOutBattle) != outSeen;
        if (!announced && !Rd16(nds, mailbox + Coop::OffOutBuilding))
        {
            u8 party[6 * PartyBytes];
            int n = coop_peer_party(client, 0, party, sizeof party);
            Wr16(nds, mailbox + Coop::OffPartyCount, (u16)n);
            memcpy(&nds->MainRAM[(mailbox + Coop::OffPartyData) & nds->MainRAMMask], party, n * PartyBytes);
        }
    }
#endif
    Wr16(nds, mailbox + Coop::OffPresent, present ? 1 : 0);
    Wr32(nds, mailbox + Coop::OffSeq, Rd32(nds, mailbox + Coop::OffSeq) + 1);
}

// One player per dungeon (protocol 18; docs/COOP.md "Dungeons: one player at a time"): what the
// game holds and asks goes to the co-op client (coop_dungeon_frame, coop/client/src/dungeon.rs),
// which claims the dungeon with the partner's game and answers; the answer goes back with the
// ask's number. Not in a room (no client): the game's way-in triggers don't run (coop 0), and an
// ask that comes anyway is let through (alone, anything goes).
void CoopSession::dungeonGate(NDS* nds)
{
    const u16 held = Rd16(nds, mailbox + Coop::OffDungeon + Coop::DungeonMail::OffHeld), inside = Rd16(nds, mailbox + Coop::OffDungeon + Coop::DungeonMail::OffInside);
    const u16 ask = Rd16(nds, mailbox + Coop::OffDungeon + Coop::DungeonMail::OffAsk), askId = Rd16(nds, mailbox + Coop::OffDungeon + Coop::DungeonMail::OffAskId);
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
    Wr16(nds, mailbox + Coop::OffDungeon + Coop::DungeonMail::OffCoop, inRoom ? 1 : 0);
    if (ask && answer)
    {
        Wr16(nds, mailbox + Coop::OffDungeon + Coop::DungeonMail::OffAnswer, (u16)answer);
        Wr16(nds, mailbox + Coop::OffDungeon + Coop::DungeonMail::OffAnswerId, askId);   // last: the game takes the answer once the id matches
    }
    if (held != dungeonHeld || (ask && answer && askId != dungeonAnswered))
    {
        static const char* const words[] = {"waiting", "go in", "refused (partner inside / first)", "no answer", "the partner's run can be joined"};
        if (ask && answer)
            IronDebug::Event(debugId, "room", "dungeon %u: ask #%u -> %s", unsigned(ask), unsigned(askId), answer >= 0 && answer <= 4 ? words[answer] : "?");
        if (held != dungeonHeld)
            IronDebug::Event(debugId, "room", "dungeon: holds %u%s", unsigned(held), inside ? " (inside)" : "");
        if (ask && answer) dungeonAnswered = askId;
    }
    dungeonHeld = held;
    dungeonInside = inside != 0;
}

// (the client decides everything: coop/client/src/run.rs; this only holds the session's lock)
#ifdef IRON_COOP
bool CoopSession::runFrame(const CoopRunHere* here, CoopRunOrders& out)
{
    out = CoopRunOrders{};
    std::lock_guard<std::mutex> lock(mutex);
    return client && coop_run_frame(client, here, &out);
}

void CoopSession::followerFrame(const CoopFollower* mine, CoopFollower& theirs)
{
    std::lock_guard<std::mutex> lock(mutex);
    coop_follower_frame(client, mine);
    coop_peer_follower(client, 0, &theirs);   // (all 0 without a client, or a friend)
}

int CoopSession::outfitsFrame(const u8* mine, int count, u8* theirs)
{
    std::lock_guard<std::mutex> lock(mutex);
    coop_outfits_frame(client, mine, count);
    return coop_peer_outfits(client, 0, theirs);   // (0 without a client, or a friend)
}
#endif

// Where the partner's character stands relative to ours, from both characters' world positions
// (FieldActor WPos, fx32 at +0x44 x / +0x4C z; a tile is 16 units): these move smoothly through
// each step, so the name tag drawn from them glides with the sprite. The partner's character is
// the one the game code reports in the mailbox (+0x20), checked by its UID (0xF0).
void CoopSession::readTag(NDS* nds)
{
    const u32 ActWPosX = 0x44, ActWPosZ = 0x4C;
    tagValid = false;
    if (!mailbox || !playerActor) return;
    u32 partner = Rd32(nds, mailbox + Coop::OffActor);
    if (!InRAM(partner) || !(Rd32(nds, partner + ActFlags) & 1) || Rd16(nds, partner + ActUID) != 0xF0) return;
    if (!(Rd32(nds, playerActor + ActFlags) & 1) || Rd16(nds, playerActor + ActUID) != PlayerUID) return;
    const double unit = 16.0 * 4096.0;
    tagDx = ((s32)Rd32(nds, partner + ActWPosX) - (s32)Rd32(nds, playerActor + ActWPosX)) / unit;
    tagDz = ((s32)Rd32(nds, partner + ActWPosZ) - (s32)Rd32(nds, playerActor + ActWPosZ)) / unit;
    tagValid = true;
}

// A battle together started on one game: it starts on the other too. Ours: the game counts
// outBattle up after writing the wild Pokemon, and we send them (only counts that changed while we
// watched this mailbox copy: a new copy starts at 0). Theirs: kept until our game is free, then
// written, the number last (inDone + 1, so the game sees a new one); declined when our game hasn't
// taken it within its limit (2 s, 0.75 s if we were busy).
void CoopSession::battleStarts(NDS* nds)
{
#ifdef IRON_COOP
    if (mailboxLive() && client)
    {
        u32 out = Rd32(nds, mailbox + Coop::OffOutBattle);
        if (mailbox != outSeenMailbox) { outSeenMailbox = mailbox; outSeen = out; }
        else if (out != outSeen)
        {
            outSeen = out;
            u8* ram = nds->MainRAM;
            // our game built a local battle for the engine (partner.cpp): we host it, the
            // partner's game joins as the guest. A trainer's whole team goes with it.
            bool trainer = Rd16(nds, mailbox + Coop::OffOutKind) == 1;
            int n = std::min<int>(Rd16(nds, mailbox + Coop::OffOutCount), trainer ? 6 : 2);
            u32 at = mailbox + (trainer ? Coop::OffOutFoes : Coop::OffOutWild);
            CoopBattleStart said = {};
            said.battle = out;
            said.kind = trainer ? 1 : 0;
            said.trainer = trainer ? Rd16(nds, mailbox + Coop::OffOutTrainer) : 0;
            said.guest_party = duo_party_print(&ram[(mailbox + Coop::OffPartyData) & nds->MainRAMMask], Rd16(nds, mailbox + Coop::OffPartyCount));
            if (n > 0) coop_send_engine_start(client, &said, &ram[at & nds->MainRAMMask], n);
            IronEngine::SetShared(nds, out, true, 0, true, partnerInfo());
            // Our game counted them in some frames ago: nobody here by now means they have just left, or
            // a connection dropped (theirs, or ours). Later changes are enginePump's.
            if (coop_peer_count(client) == 0)
            {
                if (coop_away(client, nullptr, 0) > 0 || coop_is_reconnecting(client)) IronEngine::GuestAway(nds, true);
                else IronEngine::GuestGone(nds);
                IronDebug::Event(debugId, "start", "the partner is gone since our game counted them in");
            }
            IronDebug::Event(debugId, "start", "our %s battle together #%u on the engine: sent to the partner (%d Pokemon)",
                             trainer ? "trainer" : "wild", out, n);
        }
    }
    if (client)
    {
        u8 foes[6 * PartyBytes];
        CoopBattleStart info = {};
        int n = coop_take_engine_start(client, &info, foes, sizeof foes);   // (-1 none; a VS start has no foes)
        const bool valid = (n > 0 && info.kind <= 1) || (n == 0 && info.kind == 2);
        // (our own engine only: the partner's `engine` word may still be on its way)
        const bool oursOn = IronEngine::RelayMode() == 2;
        if (valid && !oursOn)
        {
            // our game can't run it (engine battles off here: a developer's build or setting), and
            // there is no other way to battle together since the link battle went: declined at once,
            // so the partner's engine ends its battle as ran away
            IronDebug::Event(debugId, "start", "the partner's battle #%u: declined (no engine battles here)", info.battle);
            decline(info.battle);
        }
        else if (valid)
        {
            const char* what = info.kind == 2 ? "VS battle" : info.kind == 1 ? "trainer battle together" : "battle together";
            IronDebug::Event(debugId, "start", "the partner's %s #%u started (trainer %u): joining on the engine as the guest%s",
                             what, info.battle, info.trainer, freeWord.lastTold() ? " (we're busy)" : "");
            // (a new battle under a number we declined: the numbers begin again on every map)
            declines.erase(std::remove_if(declines.begin(), declines.end(), [&](const Declined& d) { return d.number == info.battle; }), declines.end());
            start.emplace();
            start->number = info.battle;
            start->kind = info.kind;
            start->level50 = info.level50 != 0;
            start->trainer = info.trainer;
            start->guestParty = info.guest_party;
            start->foes = n;
            start->data.assign(foes, foes + n * PartyBytes);
            // busy already (a battle or encounter of our own, a menu): a short wait, then decline
            start->limit = freeWord.lastTold() ? 45 : 120;
        }
        // the partner declined OUR battle together (it was busy): the guest's game never came, so
        // ours ends as ran away
        u32 declined = 0;
        if (coop_take_battle_decline(client, &declined))
        {
            int role = 0;
            const bool hosted = IronEngine::SharedBattle(nds, &role) == declined && role == 1;
            // (a VS battle we host that our game hasn't taken yet: it must not start any more)
            const bool waiting = start && start->self && start->number == declined;
            IronDebug::Event(debugId, "start", "the partner declined our battle together #%u%s", declined, hosted || waiting ? "" : " (an old one: ignored)");
            if (waiting) forgetStart(nds);
            else if (hosted) IronEngine::Abandon(nds);
        }
    }
    // Our game took the start handed over below (inDone caught up): the battle is on its way
    if (start && start->handedTo && start->handedTo == mailbox && Rd32(nds, mailbox + Coop::OffInDone) == Rd32(nds, mailbox + Coop::OffInBattle))
        start.reset();
    if (client && vs.isAgreed()) startVs(nds);
    // A start our game doesn't take within the limit (busy: a battle or encounter of its own, a
    // menu; an arrival that ran into a scene) is declined, so the host's game calls its battle off at
    // once instead of waiting for us ("either player": both found a Pokemon at the same moment,
    // 2026-11-22).
    if (start && ++start->age > start->limit)
    {
        IronDebug::Event(debugId, "start", start->self ? "our game couldn't take the VS battle #%u we host: the partner's ends too"
                                                       : "our game couldn't take the partner's battle #%u: declined", start->number);
        giveUpStart(nds);
    }
    // Built with an old party of ours (it changed while the start was on its way): what the battle's
    // end writes back would undo the change, so it's called off as one we can't come to
    if (start && start->guestParty && partyPrint && partyPrint != start->guestParty)
    {
        IronDebug::Event(debugId, "start", "the partner's battle #%u was built with an old party of ours: declined", start->number);
        giveUpStart(nds);
    }
    // One of our two fainted since we agreed (on a VS battle the partner hosts, or ours that waited), or
    // the partner's app started it with too few of theirs (an older one doesn't count)
    if (start && start->kind == 2 && (refuseTooFew(true) || (!start->self && !start->handedTo && partnerTooFew()))) giveUpStart(nds);
    sendDeclines();
    // handed over only while nothing runs in our game (arriving: once the arrival is over), and our
    // party is known: the one it was built with, or (VS) counted this frame
    if (start && !start->handedTo && selfState(nds) == Coop::SelfFree && (partyPrint || (start->kind != 2 && !start->guestParty)))
    {
        if (start->kind == 1)
        {
            memcpy(&nds->MainRAM[(mailbox + Coop::OffInFoes) & nds->MainRAMMask], start->data.data(), start->data.size());
            Wr16(nds, mailbox + Coop::OffInTrainer, start->trainer);
            Wr16(nds, mailbox + Coop::OffInTrainer + 2, start->trainer);   // (a lone trainer: in both slots, as s0085 gives the host)
        }
        else
            memcpy(&nds->MainRAM[(mailbox + Coop::OffInWild) & nds->MainRAMMask], start->data.data(), start->data.size());
        Wr16(nds, mailbox + Coop::OffInKind, start->kind);
        Wr16(nds, mailbox + Coop::OffInCount, (u16)start->foes);
        // (always 1: only matters for a mismatched developer build, an older ROM reading 0 as a link
        // battle; players get the app and the ROM together through the pin)
        Wr16(nds, mailbox + Coop::OffInEngine, 1);
        Wr32(nds, mailbox + Coop::OffInBattle, Rd32(nds, mailbox + Coop::OffInDone) + 1);
        // Engine 5: our game's next battle is this shared one (the guest's, or a VS battle we host)
        IronEngine::SetShared(nds, start->number, start->self, start->kind == 2 ? 1 : 0, start->level50, partnerInfo());
        if (start->missed)
        {
            if (start->self) IronEngine::GuestAway(nds, false);
            else IronEngine::Resume(nds);
        }
        IronDebug::Event(debugId, "start", "handed the partner's battle to our game (on the engine)");
        start->handedTo = mailbox;
    }
#else
    (void)nds;
#endif
}

// Drops the pending start; handed over already: taken back, so our game can't start it later, and
// our next battle is our own.
void CoopSession::forgetStart(NDS* nds)
{
    if (!start) return;
    if (start->handedTo)
    {
        if (start->handedTo == mailbox) Wr32(nds, mailbox + Coop::OffInBattle, Rd32(nds, mailbox + Coop::OffInDone));
        if (IronEngine::SharedBattle(nds) == start->number) IronEngine::Abandon(nds);
    }
    start.reset();
}

// The pending start won't be played here: dropped, and the partner's battle ends too (theirs:
// declined, their game hosts it; a VS battle we host: its end).
void CoopSession::giveUpStart(NDS* nds)
{
    if (!start) return;
    const u32 number = start->number;
    const bool self = start->self;
    forgetStart(nds);
    if (self) IronEngine::RefuseShared(nds, number);
    else decline(number);
}

void CoopSession::decline(u32 number)
{
    declines.push_back({number, false, 0});
    for (size_t i = engineEarly.size(); i-- > 0;)
        if (engineEarly[i].first == number)
        {
            engineEarly.erase(engineEarly.begin() + i);
            engineEarlyAge.erase(engineEarlyAge.begin() + i);
        }
}

bool CoopSession::isDeclined(u32 number) const
{
    return std::any_of(declines.begin(), declines.end(), [&](const Declined& d) { return d.number == number; });
}

// (a decline sent into a dropped connection never arrives: it waits until we're back)
void CoopSession::sendDeclines()
{
#ifdef IRON_COOP
    if (!client) return;
    for (Declined& d : declines)
    {
        if (!d.said && !coop_is_reconnecting(client)) d.said = coop_send_battle_decline(client, d.number) != 0;
        if (d.said) d.age++;
    }
    declines.erase(std::remove_if(declines.begin(), declines.end(), [](const Declined& d) { return d.age > 900; }), declines.end());
#endif
}

// We left the room, it closed, or we're in another one by now: its battles end here as ran away (the
// host's: abandon, which also tells nobody; the guest's: the host is out of reach), and a start or a
// piece still waiting is dropped (battle numbers begin again at 1).
void CoopSession::roomEnded(NDS* nds)
{
    forgetStart(nds);
    int role = 0;
    if (IronEngine::SharedBattle(nds, &role))
    {
        if (role == 1) IronEngine::Abandon(nds);
        else IronEngine::HostGone(nds);
    }
    engineEarly.clear();
    engineEarlyAge.clear();
    declines.clear();
    engineLastArrivals = 0;
    engineOnSent = -1; vs = {};
    roomLeft = false;
}

// What a won trainer battle with no trainer script gave our game (the partner's side of a trainer
// battle together: its prize items, src/code/ai/battle_end.cpp "IRONPRIZ"). The mailbox lives in the
// battle's code module, loaded with each battle (copies of earlier ones stay in RAM), and the items
// are given in the battle's very last step: every copy's prize count is watched, and the one that
// moves by 1 or 2 is it (an item number past the game's items, or a copy whose magic went, is never
// shown). After 10 s on the map that battle's copies are gone and forgotten.
void CoopSession::battlePrizes(NDS* nds, bool onMap)
{
#ifdef IRON_COOP
    if (onMap)
    {
        if (++prizeMapFrames >= 600) prizeSeen.clear();
    }
    else prizeMapFrames = 0;
    for (auto& [addr, seen] : prizeSeen)
    {
        if (Rd32(nds, addr) != Priz::MagicA || Rd32(nds, addr + 4) != Priz::MagicB) continue;
        const u32 now = Rd32(nds, addr + Priz::OffPrizeCount);
        if (now == seen) continue;
        const bool fresh = now == seen + 1 || now == seen + 2;
        seen = now;
        if (!fresh) continue;
        for (int k = 0; k < 2; k++)
        {
            u16 item = Rd16(nds, addr + Priz::OffPrizeItem + 2 * k);
            if (!item || item > 1023) continue;
            // a trainer battle together gives the partner's game its prize item without the game's
            // own message: ours, with the item's name from the game data reader (GameData.h)
            const QString name = GameData::ItemName(item);
            toast("You received " + (name.isEmpty() ? std::string("an item") : name.toStdString()) + "!");
            IronDebug::Event(debugId, "prize", "trainer battle won: prize item %u from trainer %u", item, Rd16(nds, addr + Priz::OffPrizeTrainer + 2 * k));
        }
    }
    if (onMap || prizeScan-- > 0) return;   // (a new copy appears only with a battle)
    prizeScan = 10;
    for (u32 a = 0x02000000; a < 0x02400000 - 0x18; a += 4)
    {
        if (Rd32(nds, a) != Priz::MagicA || Rd32(nds, a + 4) != Priz::MagicB || prizeSeen.count(a)) continue;
        if (Rd32(nds, a + Priz::OffVersion) == Priz::Version) prizeSeen[a] = Rd32(nds, a + Priz::OffPrizeCount);
        else IronDebug::MailboxRefused(Priz::Magic, Rd32(nds, a + Priz::OffVersion), Priz::Version);
    }
#else
    (void)nds; (void)onMap;
#endif
}

std::optional<FastForward::Speed> CoopSession::fastForward(const FastForward::Speed& own, const FastForward::Ask& ask)
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    if (!client || phase != Connected) { fastForwardOurs = true; return std::nullopt; }
    const auto whole = [](double fps) { return uint16_t(std::clamp(std::lround(fps), 1L, 1000L)); };
    const CoopSpeedAsk said = {whole(own.fps), ask.fps ? whole(*ask.fps) : uint16_t(0), uint8_t(own.on), uint8_t(ask.on ? 1 + *ask.on : 0)};
    CoopSpeed rooms = {};
    if (!coop_speed_frame(client, &said, &rooms)) return std::nullopt;
    fastForwardOurs = rooms.ours_to_switch != 0;
    return FastForward::Speed{rooms.on != 0, double(rooms.fps)};
#else
    (void)own; (void)ask;
    return std::nullopt;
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

u32 CoopSession::partyStamp(NDS* nds)
{
    std::lock_guard<std::mutex> lock(mutex);
    return stampOfParty(nds);
}

u32 CoopSession::stampOfParty(NDS* nds) const
{
    return mailboxLive() ? Rd32(nds, mailbox + Coop::OffPartyStamp) : 0;
}

// Our party as the game has it now, to the others when it changed: true = they have it (as far as our
// connection knows). False: not on a map, a Pokemon of it is half open or it has just changed (the
// game's stamp says so), or it couldn't be sent.
bool CoopSession::shareParty(NDS* nds, u32 playerState)
{
    partyPrint = 0;
#ifdef IRON_COOP
    const DuoGameMemory mem = GameData::Memory(nds);
    u8 records[6 * PartyBytes];
    const int n = duo_party_read(&mem, playerState, stampOfParty(nds), records, &partyPrint, &able);
    if (n < 0) return false;
    std::vector<u8> party(records, records + n * PartyBytes);
    if (partySent == party) return true;
    if (!coop_send_party(client, records, n)) return false;
    partySent = std::move(party);
    return true;
#else
    (void)nds; (void)playerState;
    return false;
#endif
}

void CoopSession::frame(NDS* nds, u32 playerState)
{
    std::lock_guard<std::mutex> lock(mutex);
#ifdef IRON_COOP
    // The partner's steps wait in the client's queue and come out at the pace they were taken
    // (protocol 13, coop/client/src/playout.rs: Wi-Fi delivers them in bursts), at most one per
    // call: once per field frame, so the game code sees every tile.
    if (client && (++playTick & 1) == 0) coop_play_states(client);
#ifdef __ANDROID__
    SetWifiLowLatency(client != nullptr);   // only while connected (see SetWifiLowLatency)
    SetMulticastLock(lanHost != nullptr || finder != nullptr);   // hosting or looking: hear the network's broadcasts
#endif
#endif
    // every frame and in every build (a build without co-op too, since 2026-12-17: before, such a
    // build never wrote the mailbox): "nobody" when not connected, the tests' and the dev room's
    // requests, the dungeon door's answer (dungeonGate: alone, always "go in"), and the cap the
    // game publishes (IRONCOOP v12): our engine message says it to the others (enginePump), the
    // party, summary and card screens show it (gameLevelCap). No shipped build lacks co-op (the
    // engine needs the same Rust setup); a build without it is untested beyond compiling.
    writeMailbox(nds);
    if (mailboxLive())
    {
        ourLevelCap = Rd8(nds, mailbox + Coop::OffLevelCap);
        ourCapOff = Rd8(nds, mailbox + Coop::OffCapOff) != 0;
    }
#ifdef IRON_COOP
    // the dungeon claim must answer the partner's asks also while the field code isn't running
    // (a battle, a menu): with what the game last said, and no ask of ours
    if (!dungeonFed && client) coop_dungeon_frame(client, dungeonHeld, dungeonInside ? 1 : 0, 0, 0);
    dungeonFed = false;
    readTag(nds);
    if (roomLeft || !client) roomEnded(nds);
    if (!client) return;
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
    {
        int peers = coop_peer_count(client);
        if (peers != lastPeerCount) IronDebug::Event(debugId, "room", "%d other player(s) in the room", peers);
        lastPeerCount = peers;
    }
    // whether we could join a battle together now: on the map, the game code running and no event
    // of its own (menu, conversation, encounter), or only arriving; sent when it changes, and
    // every ~2 s. Our party goes first: whoever hears "free" has the party that goes with it
    // (docs/COOP.md "The party a battle together uses"). On a frame it can't be read we stay as we
    // were, and nobody hears "free" before they have it.
    {
        const bool shared = shareParty(nds, playerState);
        const u16 self = InRAM(playerState) ? selfState(nds) : Coop::SelfBusy;
        const bool free = self == Coop::SelfFree || self == Coop::SelfArriving;
        const bool busy = freeWord.busy(free, shared, partySent.has_value());
        if (freeWord.gaveUp())
            IronDebug::Event(debugId, "busy", "our party can't be read or sent: we tell the partner we're busy until it can");
        if (self != lastSelf)
        {
            const u32 at = mailboxLive() ? mailbox : 0;   // (what decides whether our battles are together: partner.cpp partnerJoins)
            IronDebug::Event(debugId, "busy", "we're %s (the partner: present %d, busy %d, party %d, figure %d)",
                             self == Coop::SelfFainted ? "without a Pokemon that can fight" : !free ? "busy" : self == Coop::SelfArriving ? "arriving" : "free", at ? Rd16(nds, at + Coop::OffPresent) : -1,
                             at ? Rd16(nds, at + Coop::OffPartnerBusy) : -1, at ? Rd16(nds, at + Coop::OffPartyCount) : -1,
                             at ? Rd32(nds, at + Coop::OffActor) != 0 : -1);
            lastSelf = self;
        }
        if (freeWord.tell(shared)) coop_send_busy(client, busy ? 1 : 0);
    }
    // our own Pokemon's move offer in a battle together (protocol 20: rides on busy, sent when it
    // changes and repeated by every busy; the partner's battle says who is choosing)
    coop_set_learning(client, u16(learnSpecies), learnName.c_str());
    // the tutorial our player is in (protocol 21: rides on busy as the move offer does)
    coop_set_lesson(client, int(lesson));
    // battles together: starting on both games, and the prizes of the partner's side
    battleStarts(nds);
    battlePrizes(nds, InRAM(playerState));
    enginePump(nds);

    // toasts count down; chats from the others become toasts
    for (Toast& t : toasts) t.framesLeft--;
    toasts.erase(std::remove_if(toasts.begin(), toasts.end(), [](const Toast& t) { return t.framesLeft <= 0; }), toasts.end());
    {
        u8 from = 0;
        char name[32], text[128];
        while (coop_next_chat(client, &from, name, sizeof name, text, sizeof text)) toast(text);
    }

    // Waving: A pressed while standing still, facing the partner on the next tile (a follower there answers first)
    bool aDown = !(nds->KeyInput & 1);   // KeyInput is active low, bit 0 = A
    bool aPressed = aDown && !lastA;
    lastA = aDown;
    if (waveCooldown > 0) waveCooldown--;
    if (aPressed && !followerAnswers && waveCooldown == 0 && playerActor && lastGait == 0 && InRAM(playerState))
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

// The partner as their game said it, for a shared battle: their name; their game takes / sends
// battle panel numbers (coop protocol 16's `engine` `panel`; a 15 game doesn't: its panel keeps
// reading RAM, Engine 7) and the host's affix view and wild rolls (17's `affixes`; a 15 / 16 game
// doesn't: no tier words there, Engine 9); their level cap (22's `level_cap`; 0 = not said: an
// older app or ROM, whose Pokemon then battle at their own levels; docs/COOP.md "The partner's
// level cap").
IronEngine::SharedPartner CoopSession::partnerInfo()
{
    IronEngine::SharedPartner p;
    p.name = QString::fromStdString(partnerName());
#ifdef IRON_COOP
    if (client && coop_peer_count(client) > 0)
    {
        int off = 0;
        p.panel = coop_peer_engine_panel(client, 0) != 0;
        p.affixes = coop_peer_engine_affixes(client, 0) != 0;
        p.levelCap = coop_peer_level_cap(client, 0, &off);
        p.levelCapOff = off != 0;
    }
#endif
    return p;
}

bool CoopSession::engineTogetherLocked()
{
#ifdef IRON_COOP
    return client && IronEngine::RelayMode() == 2 && coop_peer_count(client) > 0 && coop_peer_engine(client, 0);
#else
    return false;
#endif
}

// Engine 12 (the user's decision, 2026-12-01): a battle together / VS runs on the engine of one of
// the games, so both need it; without it on both it's refused ("update your game"). The rule
// itself: coop/client/src/together.rs.
int CoopSession::togetherRouteLocked(std::string* message)
{
#ifdef IRON_COOP
    if (!client || coop_peer_count(client) <= 0) { if (message) message->clear(); return 0; }
    const bool ours = IronEngine::RelayMode() == 2;
    char text[200] = {};
    int route = coop_together_route(client, 0, ours ? 1 : 0, text, sizeof text);
    if (message) *message = text;
    return route;
#else
    if (message) message->clear();
    return 0;
#endif
}

// A VS battle is a double: it can't start on a game with fewer than two left to send out (able: how
// many, -1 = not known).
static bool TooFew(int able) { return able >= 0 && able < 2; }
static std::string TooFewLine(const std::string& name, int able)
{
    return name + (able == 0 ? " has no Pok\u00e9mon that can fight." : " needs two Pok\u00e9mon that can fight.");
}

static const char* const CalledOffLine = "The battle was called off.";

// Ours are too few: said here, and to a partner who has already agreed to the battle.
bool CoopSession::refuseTooFew(bool partnerWaits)
{
#ifdef IRON_COOP
    if (!TooFew(able)) return false;
    toast(able == 0 ? "None of your Pok\u00e9mon can fight." : "You need two Pok\u00e9mon that can fight for a VS battle.");
    if (partnerWaits) coop_send_chat(client, TooFewLine(myName, able).c_str());
    IronDebug::Event(debugId, "start", "no VS battle: %d of our Pokemon can fight", able);
    return true;
#else
    (void)partnerWaits;
    return false;
#endif
}

// The partner's are, by the party they last sent (their own app may be too old to say so): said on both.
bool CoopSession::partnerTooFew()
{
#ifdef IRON_COOP
    u8 party[6 * PartyBytes];
    const int n = coop_peer_party(client, 0, party, sizeof party);
    const int theirs = n > 0 ? duo_party_able(party, n) : -1;
    if (!TooFew(theirs)) return false;
    const std::string line = TooFewLine(partnerName(), theirs);
    toast(line);
    coop_send_chat(client, line.c_str());
    IronDebug::Event(debugId, "start", "no VS battle: %d of the partner's Pokemon can fight", theirs);
    return true;
#else
    return false;
#endif
}

bool CoopSession::partnerHears() const
{
#ifdef IRON_COOP
    return client && !coop_is_reconnecting(client) && coop_peer_count(client) > 0;
#else
    return false;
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
    if (refuseTooFew(false)) return;
    // a number of its own (the out-battle numbers of battles together count from 1 on each game)
    const u32 number = 0x80000000u | (u32(coop_player_id(client) & 0xFF) << 16) | (++vsCount & 0xFFFF);
    vs.ask(number, level50);
    coop_send_vs_ask(client, number, level50 ? 1 : 0);
    toast("You challenge " + partnerName() + " to a VS battle" + (level50 ? " (Lv. 50)" : "") + ".");
    IronDebug::Event(debugId, "start", "VS challenge #%u sent%s", number, level50 ? " (level 50)" : "");
#else
    (void)level50;
#endif
}

void CoopSession::answerVs(bool accept)
{
#ifdef IRON_COOP
    std::lock_guard<std::mutex> lock(mutex);
    if (!client) return;
    // (an answer sent now is lost, and only our game would start the battle: the question stays)
    if (accept && vs.waiting() && !partnerHears())
    {
        toast("No connection right now. Accept again when it's back.");
        return;
    }
    const auto question = vs.answer(accept);
    if (!question) return;
    accept = accept && !refuseTooFew(true);
    coop_send_vs_answer(client, question->number, accept ? 1 : 0);
    IronDebug::Event(debugId, "start", "VS challenge #%u %s", question->number, accept ? "accepted" : "declined");
    // the room's host runs every VS battle: when that's us, it starts on the next frame; else the
    // host starts it when our answer arrives (its engine_start kind 2 comes to us)
    if (accept && coop_is_host(client)) vs.agree({question->number, question->level50});
#else
    (void)accept;
#endif
}

void CoopSession::startVs(NDS* nds)
{
#ifdef IRON_COOP
    // (either player may have changed since they asked or accepted)
    const auto agreed = vs.start(partnerHears());
    if (!agreed)
    {
        toast(CalledOffLine);
        IronDebug::Event(debugId, "start", "the partner is gone since we agreed on a VS battle: not started");
        return;
    }
    const auto [battle, level50] = *agreed;
    if (refuseTooFew(true) || partnerTooFew()) return;
    if (start)
    {
        IronDebug::Event(debugId, "start", "battle #%u still waited for our game: given up for the VS battle", start->number);
        giveUpStart(nds);
    }
    CoopBattleStart said = {};
    said.battle = battle;
    said.kind = 2;
    said.level50 = level50 ? 1 : 0;
    coop_send_engine_start(client, &said, nullptr, 0);
    // and on our own game: the same start as the partner's (partner.cpp startPartnerBattle, kind 2)
    start.emplace();
    start->number = battle;
    start->kind = 2;
    start->self = true;
    start->level50 = level50;
    IronDebug::Event(debugId, "start", "VS battle #%u starts (we host it%s)", battle, level50 ? ", level 50" : "");
#else
    (void)nds;
#endif
}

// Someone is here who hasn't heard us (they joined, or a connection is new: their client forgot us):
// all we otherwise send only when it changes goes out again on the next frame, once per arrival. The
// one place for it. (Without our party and `engine` their game can't join our battles, nor we theirs:
// 2026-11-22 after a new room, 2026-12-22 after a drop too short to change the number of players. The
// name comes with the arrival, the room's settings from the relay, the dungeon claim from the client.)
void CoopSession::tellArrival()
{
#ifdef IRON_COOP
    partySent.reset();
    freeWord.tellAgain();      // (busy, with the dungeon claim, the move offer and the lesson)
    engineOnSent = -1;         // (engine battles on, our level cap)
    sinceSend = KeepAlive;     // (where we are)
#endif
}

void CoopSession::enginePump(NDS* nds)
{
#ifdef IRON_COOP
    // tell the others whether engine battles are on here and our level cap (protocol 22: the game's
    // own, IRONCOOP v12, read by frame() and kept through battles), after joining, when either
    // changes, and to whoever arrives (tellArrival)
    int on = IronEngine::RelayMode() == 2 ? 1 : 0;
    int peers = coop_peer_count(client);
    if ((on != engineOnSent || ourLevelCap != engineCapSent || int(ourCapOff) != engineCapOffSent)
        && coop_send_engine_on(client, on, ourLevelCap, ourCapOff ? 1 : 0))
    {
        engineOnSent = on;
        engineCapSent = ourLevelCap;
        engineCapOffSent = ourCapOff ? 1 : 0;
    }

    // VS challenges and answers
    {
        u32 b = 0;
        int l50 = 1, acc = 0;
        if (coop_take_vs_ask(client, &b, &l50))
        {
            const std::string name = partnerName();
            vs.asks({b, l50 != 0, name});
            toast(name + " wants a VS battle" + (l50 ? " (Lv. 50)" : "") + "!");
            IronDebug::Event(debugId, "start", "VS challenge #%u from %s", b, name.c_str());
        }
        if (const auto ours = coop_take_vs_answer(client, &b, &acc) ? vs.answered(b) : std::nullopt)
        {
            IronDebug::Event(debugId, "start", "our VS challenge #%u was %s", b, acc ? "accepted" : "declined");
            if (!acc) toast(partnerName() + " declined the VS battle.");
            else if (coop_is_host(client)) vs.agree(*ours);
        }
        // (peers first: the client moves a player from one to the other in one step)
        vs.frame(coop_peer_count(client) > 0 || coop_away(client, nullptr, 0) > 0 || coop_is_reconnecting(client) != 0);
        if (vs.owesWord(partnerHears())) coop_send_chat(client, CalledOffLine);
    }

    // the pieces of the shared battle, both ways (others wait a while: their battle may not have
    // started here yet). The link also answers a partner who asks for a battle that is over here, so
    // it isn't shown the pieces of a VS battle we host and haven't handed to our game yet.
    int role = 0;
    u32 shared = IronEngine::SharedBattle(nds, &role);
    {
        static char buf[16 * 1024];
        u32 b = 0;
        int n;
        const auto taken = [&](u32 battle, const char* body)
        {
            const bool notStarted = start && start->self && !start->handedTo && start->number == battle;
            return !notStarted && IronEngine::Receive(nds, battle, body);
        };
        while ((n = coop_next_engine(client, &b, buf, sizeof buf)) > 0)
        {
            if (!taken(b, buf) && !isDeclined(b)) { engineEarly.emplace_back(b, std::string(buf, size_t(n))); engineEarlyAge.push_back(0); }
        }
        for (size_t i = 0; i < engineEarly.size();)
        {
            if (!taken(engineEarly[i].first, engineEarly[i].second.c_str()) && ++engineEarlyAge[i] < 900) { i++; continue; }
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
    // Their connection is a new one, or ours is and they are here: what was sent meanwhile may be
    // lost. Counted by the client: a player back before the relay missed them never shows as away.
    const u32 arrivals = coop_arrivals(client);
    const bool arrived = arrivals != engineLastArrivals;
    if (arrived)
    {
        tellArrival();
        if (start) start->missed = true;
    }
    if (shared && role == 1)
    {
        if (!ours && away > engineLastAway) { IronEngine::GuestAway(nds, true); IronDebug::Event(debugId, "net", "the guest's connection dropped: its Pokemon wait"); }
        // OUR connection dropped (the host's): the guest's answers can't reach us meanwhile, so the
        // engine stops waiting for them (its Pokemon pass) and goes on; the battle never stops here.
        // Back in the room, the guest hears we're back and asks for what it missed (resume), which
        // also ends "away" (2026-11-30: before this the engine waited 2 minutes for an answer lost
        // in the drop)
        if (reconnecting && !engineWasReconnecting) { IronEngine::GuestAway(nds, true); IronDebug::Event(debugId, "net", "our connection dropped: the guest's Pokemon wait until it catches up"); }
        // The guest asks to resume at once if it has this battle. One that never heard of it (the
        // start was lost), or couldn't tell us it can't come, doesn't: the link stops waiting for its
        // set-up after 10 s (RESUME_MS) and the battle ends as ran away.
        if (arrived || (engineWasReconnecting && !reconnecting)) { IronEngine::GuestAway(nds, false); IronDebug::Event(debugId, "net", "a new connection: waiting for the guest to ask for what it missed"); }
        if (otherLeft) { IronEngine::GuestGone(nds); IronDebug::Event(debugId, "net", "the guest left for good"); }
    }
    if (shared && role == 2)
    {
        // our connection or the HOST's dropped and is back (its engine never stopped): what it sent
        // meanwhile was lost, so we ask for everything from our next request
        if (arrived) { IronEngine::Resume(nds); IronDebug::Event(debugId, "net", "a new connection: asking the host for what we missed"); }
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
    engineLastArrivals = arrivals;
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
        s.fastForwardOurs = fastForwardOurs;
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
            char learning[64] = "";
            if (coop_peer_learning(client, i, learning, sizeof learning) > 0) v.learning = learning;
            const int lesson = coop_peer_lesson(client, i);
            v.lesson = lesson == COOP_LESSON_PICK_FOUR ? Lesson::PickFour : lesson == COOP_LESSON_NONE ? Lesson::None : Lesson::Other;
            s.peers.push_back(v);
            if (s.tagName.empty()) s.tagName = v.name;   // the game draws the first partner
        }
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

