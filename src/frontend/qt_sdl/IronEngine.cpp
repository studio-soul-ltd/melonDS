/*
    Duotone battle engine host (see IronEngine.h). GPL-3.0, like melonDS.
*/
#include "IronEngine.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>

#include <QJsonArray>
#include <QJsonDocument>

#ifdef IRON_ENGINE
#include "duo_engine.h"
#endif
#include "NDS.h"
#include "Platform.h"
extern QString emuDirectory;   // main.cpp: the data folder (Android/data/<package>/files on the phone)
#include "StatTraining.h"

#include <atomic>
#include <deque>
#include <cstring>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace IronEngine
{
// ---- the game's battle relay (works with or without the engine library) -------------------
namespace
{
// mailbox layout: src/code/engine/relay.cpp (static_asserts there; keep these equal)
constexpr uint32_t MagicA = 0x4E4F5249;   // "IRON"
constexpr uint32_t MagicB = 0x4E474E45;   // "ENGN"
constexpr uint32_t OffSelf = 0x0C, OffAttach = 0x10, OffState = 0x14, OffBattle = 0x18;
constexpr uint32_t StateAsk = 4, StateEnding = 3;   // (relay.cpp EngineState)
constexpr uint32_t AttachNo = 2;
// the battle code is loaded: overlay 167's main UI handler bytes (as BattlePanel's battleLoaded)
constexpr uint32_t BattleCodeAddr = 0x021B3628, BattleCodeBytes = 0x1C0DB5F8;

// the mode before the Settings page's choice is applied (UseSetting, at start): mode 0 (the game's
// own code) until then. IRON_ENGINE_BATTLES in the environment wins over the setting (tests):
// "1" = battles on the engine (mode 2), "0" (or anything else not empty) = the game's own code.
// Battles are on the engine by default since 2026-11-30 (the user): that default is the setting's
// (Config.cpp Duotone.EngineBattles), so a test that needs the game's code sets IRON_ENGINE_BATTLES=0.
int startMode()
{
    const char* e = getenv("IRON_ENGINE_BATTLES");
    return e && e[0] == '1' ? 2 : 0;
}
std::atomic<int> g_mode{startMode()};
std::atomic<uint32_t> g_firstBox{0};   // for engine_relay's report
// per game: two players can run in one melonDS (co-op pair mode), each with its own NDS
struct Game
{
    void* host = nullptr;         // the engine's host for this battle (DuoHost*), mode 2 only
    int monsRound = 0;            // the host's last "wants mons" round handed in (1 = setup, then after level-ups)
    uint32_t box = 0;             // the live mailbox (0 = not found)
    uint32_t answeredBattle = 0;  // the battle stamp last answered (once per battle)
    int scanBudget = 0;           // frames left to look for the mailbox in this battle
    bool inBattle = false;
    bool asked = false;           // this battle's Ask was seen (before it the box still holds the last battle's state)
    bool keyStone = true;         // the bag holds a Key Stone (relay v5: +0x1EC bit 8 = none), read at Ask
    // Pick four's screen (guarded by g_gamesMutex: the panel reads it on other threads)
    Preview preview;
    // the ability pop-ups (server command 0x57 AbilityPopupIn, its Pokemon ID) in the queues handed
    // to the game, in order, not yet taken by the battle panel (TakeAbilityPopups; g_gamesMutex)
    std::vector<unsigned char> popups;
    std::vector<unsigned char> pendingPicks;   // the screen's picks, not handed to the host yet
    bool picksPending = false;
    // Engine 5: a battle shared with the other player's game (SetShared). `shared*` = the one
    // asked for (pending until this game's next battle asks), `running` = the one now played.
    void* guest = nullptr;        // DuoGuest*: the host's engine plays this battle for us
    uint32_t sharedBattle = 0;    // the pending shared battle's number (0 none)
    bool sharedHost = false;      // we run the engine for it
    int sharedKind = 0;           // 0 together, 1 VS
    bool sharedLevel50 = true;
    QString sharedPartner;        // the other player's name (the VS team preview's title)
    bool sharedPanel = false;     // the other game takes / sends battle panel numbers (protocol 16, Engine 7)
    bool sharedAffixes = false;   // the other game takes the host's affix view and wild rolls (protocol 17, Engine 9)
    int sharedAge = 0;            // frames it has waited for a battle (forgotten after SharedWait)
    uint32_t running = 0;         // the shared battle being played (0 = none / an ordinary one)
    int runningRole = 0;          // 1 host, 2 guest
    int runningKind = 0;
    int winner = -2;              // VS: 1 we won, 0 lost, -1 draw, -2 not known (kept after the battle)
    int waitFrames = 0;           // frames our relay has waited for a request (the other game's pace)
    // the host of a shared battle that is over here while the guest hasn't caught up (its or our
    // connection dropped): kept after the battle so the guest's late resume still gets everything
    // up to its end (2026-12-02, Kanban ad9z5fr1: the host finished alone during its own drop and
    // the guest waited for ever). 0 = none; dropped once the guest caught up, or after LingerMs.
    uint32_t lingerBattle = 0;
    std::chrono::steady_clock::time_point lingerSince;
    // the host's end request is written but the guest is behind: the host is kept (not stepped:
    // its battle is over, only fed and drained) through the game's closing sequence, and
    // hostLinger takes it on the map (2026-12-02: the end request freed it at once, so the
    // linger never ran and the late guest waited for ever)
    bool hostOver = false;
    // Engine 12: a battle the engine can't take, refused (no Game rules for players): 1 = it ends
    // as "ran away" at the relay's first wait, 2 = the engine was still loading: wait for it (up
    // to RefuseWait frames), then host the battle after all, or end it as ran
    int refuse = 0;
    int refuseFrames = 0;
    std::deque<std::string> inbox;     // pieces from the other game, not handed in yet
    std::vector<std::pair<unsigned, std::string>> outbox;   // pieces for the other game (TakeOutgoing), by battle
    int received = 0, sent = 0;   // counts, for the control port
};
constexpr int SharedWait = 1800;   // frames a pending shared battle waits for this game's battle (30 s)
std::mutex g_gamesMutex;
std::map<melonDS::NDS*, Game> g_games;

// mode 2 (battles on the engine): decide Ask / drive the relay; defined with the engine below
bool hostAsk(melonDS::NDS* nds, Game* g, uint32_t box);
// Engine 12: a battle the engine can't take (not hostable, the engine not loaded) is refused:
// attach anyway, then end it as ran at the first wait (refuseFrame). false = not refused (a build
// without the engine: the game's own code)
bool refuseAsk(melonDS::NDS* nds, Game* g, uint32_t box);
void refuseFrame(melonDS::NDS* nds, Game* g, uint32_t box);
void hostFrame(melonDS::NDS* nds, Game* g, uint32_t box);
void hostDrop(Game* g);
// outside a battle: keep a finished shared battle's host while its guest catches up (true = kept)
bool hostLinger(melonDS::NDS* nds, Game* g);
// in the battle's closing frames, a finished shared battle's host kept for its guest (hostOver):
// the guest's pieces in, ours out, never stepped
void hostOverFrame(melonDS::NDS* nds, Game* g);

uint32_t rd32(melonDS::NDS* nds, uint32_t a)
{
    uint32_t v;
    std::memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4);
    return v;
}
void wr32(melonDS::NDS* nds, uint32_t a, uint32_t v) { std::memcpy(&nds->MainRAM[a & nds->MainRAMMask], &v, 4); }

// a live mailbox: the magic, and +0x0C holding its own address (the module file's stale image
// elsewhere in RAM has 0 there)
bool live(melonDS::NDS* nds, uint32_t a)
{
    return a && rd32(nds, a) == MagicA && rd32(nds, a + 4) == MagicB && rd32(nds, a + OffSelf) == a;
}
}

void SetRelayMode(int mode) { g_mode = mode; }
bool DevSwitches()
{
#if defined(IRON_RELEASE)
    return false;   // the player build (docs/RELEASE.md)
#elif defined(IRON_DEV_BUILD)
    return true;
#else
    const char* e = getenv("IRON_DEV");
    return e && e[0] == '1';
#endif
}
bool Fallback()
{
    const char* e = getenv("IRON_ENGINE_FALLBACK");
    return e && e[0] == '1';
}
void UseSetting(bool on)
{
    const char* e = getenv("IRON_ENGINE_BATTLES");
    if (e && *e) return;   // the environment wins (tests)
    if (!DevSwitches()) on = true;   // Engine 12: players always battle on the engine (the setting is hidden)
    g_mode = on ? 2 : 0;
    if (on) StartLoading();   // (once) ready by the first battle: ~1 s on the user's phone, ~2.5 s on the Mac
}
int RelayMode() { return g_mode; }
unsigned RelayMailbox() { return g_firstBox; }

void Frame(melonDS::NDS* nds)
{
    if (!nds) return;
    if (g_mode == 2) StartLoading();   // (once) so the engine is ready by the first battle
    Game* g;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        g = &g_games[nds];   // (std::map never moves its entries: the pointer stays good)
    }
    bool inBattle = rd32(nds, BattleCodeAddr) == BattleCodeBytes;
    if (inBattle && !g->inBattle)   // a new battle: look for up to 2 s
    {
        g->scanBudget = 120;
        g->asked = false;
        if (g->lingerBattle) hostDrop(g);   // (an older shared battle's host, kept for its guest)
    }
    g->inBattle = inBattle;
    if (!inBattle)
    {
        if (!hostLinger(nds, g)) hostDrop(g);
        g->box = 0;
        g->waitFrames = 0;
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        g->running = 0;
        if (g->sharedBattle && ++g->sharedAge > SharedWait)   // its battle never started here
        {
            fprintf(stderr, "[engine] shared battle #%u never started here: forgotten\n", g->sharedBattle);
            g->sharedBattle = 0;
        }
        return;
    }
    if (!live(nds, g->box))
    {
        g->box = 0;
        // the module (and its mailbox) is loaded with the battle code, so it can move between
        // battles: scan main RAM, but only for a while after the battle code appears
        if (g->scanBudget <= 0) return;
        g->scanBudget--;
        const uint32_t size = nds->MainRAMMask + 1;
        for (uint32_t o = 0; o + 0x20 <= size; o += 4)
            if (live(nds, 0x02000000 + o)) { g->box = 0x02000000 + o; break; }
        if (!g->box) return;
        g_firstBox = g->box;
    }
    if (g_mode == 1) return;   // a test script answers
    uint32_t box = g->box, battle = rd32(nds, box + OffBattle);
    if (rd32(nds, box + OffState) == StateAsk && rd32(nds, box + OffAttach) == 0 && battle != g->answeredBattle)
    {
        hostDrop(g);   // (a host left from an earlier battle)
        g->answeredBattle = battle;
        g->asked = true;
        // relay v5 (Engine 13): level cap word +0x1EC bit 8 = no Key Stone in the bag (the host
        // then refuses Mega Evolution; the panel hides its button)
        g->keyStone = !(rd32(nds, box + 0x08) >= 5 && (rd32(nds, box + 0x1EC) & 0x100));
        // mode 2: the engine plays it if it can; otherwise (mode 0, or not hostable) the game's
        // own server, at once
        // Engine 12: in mode 2 a battle the engine can't take is refused (ends as ran away), not
        // handed to the game's code, unless the developer switch IRON_ENGINE_FALLBACK=1 is on
        g->refuse = 0;
        if (!(g_mode == 2 && hostAsk(nds, g, box)) && !(g_mode == 2 && !Fallback() && refuseAsk(nds, g, box)))
            wr32(nds, box + OffAttach, AttachNo);
        return;
    }
    if (g->hostOver) hostOverFrame(nds, g);   // (over here: its late guest still fed, until the map)
    else if (g->host || g->guest) hostFrame(nds, g, box);
    else if (g->refuse) refuseFrame(nds, g, box);
}

bool HasKeyStone(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    return it == g_games.end() || it->second.keyStone;
}

bool Ending(melonDS::NDS* nds)
{
    uint32_t box;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        auto it = g_games.find(nds);
        // (only once this battle has asked: until then the mailbox is the last battle's, in Ending)
        if (it == g_games.end() || !it->second.inBattle || !it->second.asked) return false;
        box = it->second.box;
    }
    return live(nds, box) && rd32(nds, box + OffState) == StateEnding;
}

#ifdef IRON_ENGINE
namespace
{
std::mutex g_mutex;
std::condition_variable g_ready;
bool g_started = false, g_done = false;
DuoEngine* g_engine = nullptr;   // freed never: lives as long as the program
QString g_error;
double g_loadMs = 0;

// A string the engine returned, copied and freed.
QString take(char* s)
{
    if (!s) return QString();
    QString out = QString::fromUtf8(s);
    duo_string_free(s);
    return out;
}
}

bool Available() { return true; }

void StartLoading(const QString& dataDir)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_started) return;
    g_started = true;
    QString dir = dataDir;
    if (dir.isEmpty()) dir = QString::fromUtf8(getenv("IRON_ENGINE_DATA") ? getenv("IRON_ENGINE_DATA") : "");
#if defined(IRON_ENGINE_DATA_DEFAULT) && !defined(__ANDROID__)
    if (dir.isEmpty()) dir = IRON_ENGINE_DATA_DEFAULT;   // the build's battler checkout (a Mac path)
#else
    // the phone / the player build: the app's copy, put in the data folder by main.cpp
    // (IronPrepareEngineData / the bundle's engine-data)
    if (dir.isEmpty()) dir = emuDirectory + "/engine-data";
#endif
    std::thread([dir] {
        auto t0 = std::chrono::steady_clock::now();
        DuoEngine* e = duo_engine_load(dir.toUtf8().constData());
        QString err = e ? QString() : QString::fromUtf8(duo_last_error());
        std::lock_guard<std::mutex> lock(g_mutex);
        g_engine = e;
        g_error = err;
        g_loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        g_done = true;
        g_ready.notify_all();
        melonDS::Platform::Log(melonDS::Platform::LogLevel::Info, "Duotone engine: %s in %.0f ms from %s%s%s\n",
                               e ? "loaded" : "failed to load", g_loadMs, dir.toUtf8().constData(),
                               e ? "" : ": ", err.toUtf8().constData());
    }).detach();
}

bool WaitReady(int timeoutMs)
{
    StartLoading();
    std::unique_lock<std::mutex> lock(g_mutex);
    g_ready.wait_for(lock, std::chrono::milliseconds(timeoutMs), [] { return g_done; });
    return g_engine != nullptr;
}

QJsonObject SelfTest()
{
    QJsonObject out;
    if (!WaitReady(60000))
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        out["ok"] = false;
        out["error"] = g_done ? "load failed: " + g_error : QString("still loading");
        return out;
    }
    out["load_ms"] = g_loadMs;
    // Mega Charizard X against a Venusaur, Flare Blitz until one faints.
    const char* setup = R"({"format":"singles","seed":5,"mega":true,"sides":[
        [{"id":"me","name":"Nate","kind":"player","team":{"members":[{"name":"Charizard","species":"Charizard",
          "ability":"Blaze","item":"Charizardite X","moves":["Flare Blitz"],"nature":"Adamant","level":50}]}}],
        [{"id":"foe","name":"Hugh","kind":"trainer","team":{"members":[{"name":"Venusaur","species":"Venusaur",
          "ability":"Overgrow","moves":["Tackle"],"nature":"Bold","level":50}]}}]]})";
    auto t0 = std::chrono::steady_clock::now();
    DuoBattle* b = duo_battle_start(g_engine, setup);
    if (!b)
    {
        out["ok"] = false;
        out["error"] = QString::fromUtf8(duo_last_error());
        return out;
    }
    int turns = 0, lines = 0;
    bool mega = false;
    bool first = true;
    while (duo_battle_ended(b) == 0 && turns < 50)
    {
        duo_battle_choose(b, "me", first ? "move 0,mega" : "move 0");
        duo_battle_choose(b, "foe", "move 0");
        first = false;
        turns++;
        for (const QJsonValue& v : QJsonDocument::fromJson(take(duo_battle_new_log(b)).toUtf8()).array())
        {
            lines++;
            if (v.toString().startsWith("mega|")) mega = true;
        }
    }
    out["ok"] = duo_battle_ended(b) == 1 && mega;
    out["battle_ms"] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    out["turns"] = turns;
    out["mega"] = mega;
    out["log_lines"] = lines;
    duo_battle_free(b);
    return out;
}


// ---- mode 2: battles on the engine (docs/BATTLE_ENGINE.md "Engine 2: the host (Rust)") ---------
namespace
{
// relay mailbox v2 (Engine 3: level cap +0x1EC, rewards +0x1F0 / +0x1F4); v1 boxes are 0x1EC bytes,
// and the extra bytes copied then are just whatever follows (the host reads the version)
constexpr uint32_t MailboxSize = 0x284;
constexpr uint32_t OffVersion = 0x08, OffRewardCount = 0x1F0, OffRewards = 0x1F4;
constexpr uint32_t OffWaitSeq = 0x1C, OffMain = 0x28, OffSetup = 0x2C, OffDataAddr = 0x30, OffClientMask = 0x38, OffSent = 0x44;
constexpr uint32_t OffHostSeq = 0x108, OffRequest = 0x10C, OffCmd = 0x110, OffSize = 0x114, OffSendMask = 0x118;
constexpr uint32_t OffResult = 0x11C, OffEndFlags = 0x120, OffCaughtPos = 0x124, OffMonCount = 0x128, OffMons = 0x12C;
constexpr uint32_t AttachYes = 1;
constexpr uint32_t FormatTable = 0x021D6E50, FormatTableSize = 0x60;   // ov167: server command formats
constexpr uint32_t MainPokeCon = 0xC8;                                 // the clients' PokeCon, inline
constexpr uint32_t BattleMonSize = 0x224, PartyMonSize = 220;

void readBytes(melonDS::NDS* nds, uint32_t a, uint8_t* out, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) out[i] = nds->MainRAM[(a + i) & nds->MainRAMMask];
}
void writeBytes(melonDS::NDS* nds, uint32_t a, const uint8_t* in, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) nds->MainRAM[(a + i) & nds->MainRAMMask] = in[i];
}
// Engine 9 (docs/BATTLE_ENGINE.md "Engine 9: affixes"): a wild Pokemon's rolled rarity and
// affixes go into every copy of its record in main RAM (the battle setup's party, the server's and
// the clients' copies), found by its PID and checked by the record's checksum (duo_affix_patch
// refuses anything else). The game builds a caught Pokemon from those copies, so it keeps them.
// The affixes live in bytes Black 2 never uses (blocks B / C +0x1B..0x1F: docs/SAVE_BLOCK.md).
// A guest's game (coop protocol 17) gets the host's rolls in an `affixes` piece and writes them into
// its own copies the same way (duo_guest_take_affix_writes), so it keeps them if it catches it.
void writeAffixes(char* w, melonDS::NDS* nds)
{
    if (!w) return;
    QJsonArray list = QJsonDocument::fromJson(QByteArray(w)).array();
    duo_string_free(w);
    const uint32_t size = nds->MainRAMMask + 1;
    for (const QJsonValue& v : list)
    {
        uint32_t pid = (uint32_t)(qint64)v.toObject()["pid"].toDouble();
        // the whole entry: its affixes and (2026-12-02) a dungeon patch Pokemon's hand set
        // (moves, item, ability, nature, IVs, EVs: docs/BATTLE_ENGINE.md "Patch Pokemon with hand sets")
        QByteArray affixes = QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact);
        int written = 0;
        for (uint32_t off = 0; off + 136 <= size; off += 4)
        {
            uint32_t word;
            std::memcpy(&word, &nds->MainRAM[off], 4);
            if (word != pid) continue;
            uint8_t rec[136];
            std::memcpy(rec, &nds->MainRAM[off], sizeof rec);
            if (duo_record_patch(rec, sizeof rec, pid, affixes.constData()) == 1)
            {
                std::memcpy(&nds->MainRAM[off], rec, sizeof rec);
                written++;
            }
        }
        fprintf(stderr, "[engine f=%u] record write %s written into %d copies of PID %08x\n", (unsigned)nds->NumFrames,
                affixes.constData(), written, pid);
    }
}

void hostLog(DuoHost* h, melonDS::NDS* nds)
{
    // the host's notes go to stderr for now, with the frame they were decided on (tests line them
    // up with a recording: tools/engine/host_video.py)
    if (char* s = duo_host_take_log(h))
    {
        if (s[0] && strcmp(s, "[]")) fprintf(stderr, "[engine f=%u] %s\n", (unsigned)nds->NumFrames, s);
        duo_string_free(s);
    }
}
}

namespace
{
// The Pokemon IDs of the ability pop-ups (0x57 AbilityPopupIn) in a server command queue (adapter
// command 8's data), in order. The queue = u16 id (big-endian) + its arguments packed by a format
// (engine/host/src/scq.rs FORMAT_OF / fields: here only each format's size in bytes); messages
// 0x5A-0x5D = u16 number (0x5C / 0x5D + u16 sound), u32 arguments, u32 0xFFFF0000; 0x5F n = skip.
// A command we can't size stops the walk (what was found so far stands).
void popupIds(const uint8_t* d, size_t n, std::vector<unsigned char>& out)
{
    static const uint8_t formatOf[0x60] = {
        0, 0x12, 0x12, 0x01, 0x03, 0x03, 0x42, 0x03, 0x03, 0x03, 0x03, 0x08, 0x01, 0x01, 0x22, 0x53,
        0x01, 0x12, 0x04, 0x33, 0x12, 0x53, 0x12, 0x12, 0x26, 0x02, 0x02, 0x02, 0x02, 0x12, 0x12, 0x15,
        0x01, 0x22, 0x02, 0x01, 0x01, 0x33, 0x02, 0x12, 0x01, 0x32, 0x01, 0x01, 0x02, 0x26, 0x01, 0x01,
        0x24, 0x42, 0x43, 0x43, 0x01, 0x02, 0x01, 0x23, 0x23, 0x01, 0x01, 0x02, 0x12, 0x14, 0x07, 0x02,
        0x01, 0x01, 0x01, 0x42, 0x23, 0x22, 0x16, 0x12, 0x32, 0x12, 0x54, 0x01, 0x11, 0x12, 0x43, 0x02,
        0x14, 0x01, 0x01, 0x02, 0x13, 0x11, 0x01, 0x01, 0x01, 0x12, 0x00, 0x00, 0x10, 0x10, 0, 0};
    auto sizeOf = [](uint8_t f) -> int {
        switch (f)
        {
        case 0x01: case 0x32: case 0x42: return 1;
        case 0x02: case 0x03: case 0x11: case 0x14: case 0x23: return 2;
        case 0x12: case 0x13: case 0x16: case 0x25: case 0x33: return 3;
        case 0x04: case 0x06: case 0x24: case 0x43: case 0x44: return 4;
        case 0x22: case 0x34: return 5;
        case 0x05: case 0x15: case 0x53: case 0x54: return 6;
        case 0x07: case 0x26: return 7;
        case 0x08: return 8;
        default: return -1;
        }
    };
    size_t pos = 0;
    while (pos + 2 <= n)
    {
        const unsigned cmd = (d[pos] << 8) | d[pos + 1];
        pos += 2;
        if (cmd == 0x5F) { if (pos >= n) return; pos += 1 + d[pos]; continue; }
        if (cmd >= 0x5A && cmd <= 0x5D)
        {
            pos += cmd >= 0x5C ? 4 : 2;
            while (pos + 4 <= n)
            {
                const uint32_t v = (uint32_t(d[pos]) << 24) | (d[pos + 1] << 16) | (d[pos + 2] << 8) | d[pos + 3];
                pos += 4;
                if (v == 0xFFFF0000u) break;
            }
            continue;
        }
        const int size = cmd < 0x60 ? sizeOf(formatOf[cmd]) : -1;
        if (size < 0 || pos + size > n) return;
        if (cmd == 0x57) out.push_back(d[pos] & 0x1F);
        if (cmd == 0x33) pos += d[pos];   // (damage to several: its count, then one ID byte each after the fields)
        pos += size;
    }
}

// The pieces the host / guest has for the other game, into the outbox (sent by the co-op session).
void drain(Game* g)
{
    static char buf[16 * 1024];   // (the emulator thread only)
    for (;;)
    {
        int n = g->host ? duo_host_next_outgoing((DuoHost*)g->host, buf, sizeof buf)
              : g->guest ? duo_guest_next_outgoing((DuoGuest*)g->guest, buf, sizeof buf) : 0;
        if (n <= 0) break;
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        g->outbox.emplace_back(g->running ? g->running : g->lingerBattle, std::string(buf, size_t(n)));
        g->sent++;
    }
}

// The other game's pieces, into the host / guest (before its step).
void feed(Game* g)
{
    std::deque<std::string> in;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        in.swap(g->inbox);
    }
    for (const std::string& b : in)
    {
        int ok = g->host ? duo_host_receive((DuoHost*)g->host, b.c_str()) : g->guest ? duo_guest_receive((DuoGuest*)g->guest, b.c_str()) : 1;
        if (ok != 1) fprintf(stderr, "[engine] a piece from the other game wasn't taken: %s\n", duo_last_error());
    }
}

bool hostAsk(melonDS::NDS* nds, Game* g, uint32_t box)
{
    uint32_t setup = rd32(nds, box + OffSetup);
    // Engine 5: this battle is the one shared with the other player's game
    bool shared = false, sharedHost = false, level50 = true;
    int sharedKind = 0;
    uint32_t battleNo = 0;
    QString partner;
    bool partnerPanel = false, partnerAffixes = false;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        if (g->sharedBattle)
        {
            shared = true; sharedHost = g->sharedHost; sharedKind = g->sharedKind; level50 = g->sharedLevel50;
            battleNo = g->sharedBattle; partner = g->sharedPartner; partnerPanel = g->sharedPanel;
            partnerAffixes = g->sharedAffixes;
            g->sharedBattle = 0;   // (used once)
        }
    }
    if (shared && !sharedHost)
    {
        // the guest: no engine here, the host's requests drive our relay (attach at once)
        DuoGuest* gu = duo_guest_new();
        if (!gu) return false;
        duo_guest_set_host_panel(gu, partnerPanel ? 1 : 0);   // Engine 7: the host sends our panel numbers
        g->guest = gu;
        g->monsRound = 0;
        {
            std::lock_guard<std::mutex> lock(g_gamesMutex);
            g->preview = Preview();
            g->preview.trainer = 0xFFFFFFFFu;
            g->preview.style = rd32(nds, setup + 4);
            g->preview.title = partner;
            g->picksPending = false;
            g->running = battleNo; g->runningRole = 2; g->runningKind = sharedKind; g->winner = -2;
        }
        fprintf(stderr, "[engine f=%u] [\"shared battle #%u: we're the guest (%s)\"]\n", (unsigned)nds->NumFrames, battleNo,
                sharedKind == 1 ? "VS" : "together");
        wr32(nds, box + OffAttach, AttachYes);
        return true;
    }
    DuoEngine* engine;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        engine = g_done ? g_engine : nullptr;
    }
    if (!engine) { StartLoading(); return false; }   // not loaded yet: this battle stays the game's
    uint8_t table[FormatTableSize];
    readBytes(nds, FormatTable, table, FormatTableSize);
    if (duo_host_check_formats(table, FormatTableSize) != 1) return false;
    // tests (Engine 12): IRON_ENGINE_TEST_REFUSE=1 = as if the layout were one the host doesn't take
    if (const char* tr = getenv("IRON_ENGINE_TEST_REFUSE"); tr && tr[0] == '1' && !shared)
    {
        fprintf(stderr, "[engine] not hostable: IRON_ENGINE_TEST_REFUSE\n");
        return false;
    }
    DuoHost* h = shared
        ? duo_host_new_remote(engine, rd32(nds, setup + 0), rd32(nds, setup + 4), rd32(nds, box + OffClientMask), 0, 1,
                              uint32_t(sharedKind), level50 ? 1 : 0)
        : duo_host_new(engine, rd32(nds, setup + 0), rd32(nds, setup + 4), rd32(nds, box + OffClientMask), 0, 1);
    if (!h)
    {
        fprintf(stderr, "[engine] not hostable%s: %s\n", shared ? " (a shared battle: the layouts don't match)" : "", duo_last_error());
        return false;
    }
    duo_host_set_take_items(h, 1);   // used bag items leave the bag (relay request 3)
    duo_host_set_fallback(h, Fallback() ? 1 : 0);   // Engine 12: a give-up before command 1 ends as ran (players)
    if (const char* tg = getenv("IRON_ENGINE_TEST_GIVEUP"); tg && tg[0] == '1')
        duo_host_test_give_up(h);   // tests: the host gives up at the first wait (watch the ran-away end)
    if (shared) duo_host_set_guest_panel(h, partnerPanel ? 1 : 0);   // Engine 7: the guest's panel numbers too
    if (shared) duo_host_set_guest_affixes(h, partnerAffixes ? 1 : 0);   // Engine 9: the guest's tier words and wild rolls
    // the Foe AI's level comes from the trainer (src/vgc/ai_levels.json): BtlSetup +0x4C =
    // trainerSetups[1] (the foe; +0x54 a pair's second trainer), TrainerBattleSetup +0 = trainerID
    {
        uint32_t ts = rd32(nds, setup + 0x4C);
        uint32_t trainer = (ts >= 0x02000000 && ts < 0x02400000) ? rd32(nds, ts) : 0xFFFFFFFFu;
        if (!(shared && sharedKind == 1)) duo_host_set_foe(h, trainer, 0);   // (VS: the foe is a player; Challenge Mode: not read yet)
        // Pick four's team preview: the battle panel shows the screen and hands in the picks
        // (TeamPreview / SendTeamPreview); IRON_NO_TEAM_PREVIEW=1 = the first four, no screen
        const char* np = getenv("IRON_NO_TEAM_PREVIEW");
        duo_host_set_preview_wait(h, np && np[0] == '1' ? 0 : 1);
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        g->preview = Preview();
        g->preview.trainer = shared && sharedKind == 1 ? 0xFFFFFFFFu : trainer;
        g->preview.style = rd32(nds, setup + 4);
        if (shared && sharedKind == 1) g->preview.title = partner;
        g->picksPending = false;
        g->running = shared ? battleNo : 0; g->runningRole = shared ? 1 : 0; g->runningKind = sharedKind; g->winner = -2;
    }
    if (shared)
        fprintf(stderr, "[engine f=%u] [\"shared battle #%u: we host it (%s%s)\"]\n", (unsigned)nds->NumFrames, battleNo,
                sharedKind == 1 ? "VS" : "together", sharedKind == 1 && level50 ? ", level 50" : "");
    g->host = h;
    g->monsRound = 0;
    wr32(nds, box + OffAttach, AttachYes);
    return true;
}

// The relay's first wait answered with an end request: the battle ends as "ran away" before
// anything reached the clients (the Pokemon as they were, nothing earned). Used for a shared battle
// that fails before command 1 and, since Engine 12, for every battle the engine can't take.
void endAsRan(melonDS::NDS* nds, uint32_t box, uint32_t waitSeq)
{
    wr32(nds, box + OffResult, 3);
    wr32(nds, box + OffEndFlags, 1);   // END_COPY_CLIENTS
    wr32(nds, box + OffCaughtPos, 6);
    wr32(nds, box + OffMonCount, 0);
    if (rd32(nds, box + OffVersion) >= 2) wr32(nds, box + OffRewardCount, 0);
    wr32(nds, box + OffRequest, 2);
    wr32(nds, box + OffHostSeq, waitSeq);
}

constexpr int RefuseWait = 600;   // frames a refused battle waits for the engine to finish loading (10 s)

bool refuseAsk(melonDS::NDS* nds, Game* g, uint32_t box)
{
    bool loading;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        loading = !g_done;
    }
    g->refuse = loading ? 2 : 1;
    g->refuseFrames = 0;
    fprintf(stderr, "[engine f=%u] [\"%s\"]\n", (unsigned)nds->NumFrames,
            loading ? "the engine is still loading: the battle waits for it (Engine 12: no Game rules for players)"
                    : "the engine can't take this battle: it ends as ran away (Engine 12: no Game rules for players)");
    wr32(nds, box + OffAttach, AttachYes);
    return true;
}

void refuseFrame(melonDS::NDS* nds, Game* g, uint32_t box)
{
    if (!live(nds, box) || rd32(nds, box + OffState) != 1) return;   // (the relay's first wait: WaitHost)
    if (g->refuse == 2)
    {
        bool done;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            done = g_done;
        }
        if (!done && ++g->refuseFrames < RefuseWait) return;
        g->refuse = 1;
        if (done && hostAsk(nds, g, box))   // loaded now: the engine plays it after all
        {
            g->refuse = 0;
            fprintf(stderr, "[engine f=%u] [\"the engine has loaded: it plays this battle\"]\n", (unsigned)nds->NumFrames);
            return;
        }
    }
    uint32_t waitSeq = rd32(nds, box + OffWaitSeq);
    if (waitSeq == 0 || rd32(nds, box + OffHostSeq) == waitSeq) return;
    if (rd32(nds, box + OffSent) == 0)
    {
        // the set-up (command 1) first: the game's closing sequence hangs when the clients never
        // loaded the battle (seen 2026-12-01: the relay in Ending, the game stuck); the end follows
        // at the next wait
        wr32(nds, box + OffRequest, 1);
        wr32(nds, box + OffCmd, 1);
        wr32(nds, box + OffSize, 0);
        wr32(nds, box + OffSendMask, 0);
        wr32(nds, box + OffHostSeq, waitSeq);
        return;
    }
    fprintf(stderr, "[engine f=%u] [\"refused: the battle ends as ran away\"]\n", (unsigned)nds->NumFrames);
    endAsRan(nds, box, waitSeq);
    g->refuse = 0;
}

void hostDrop(Game* g)
{
    drain(g);   // (the guest's end and the winner may be the last pieces)
    if (g->host)
    {
        int w = duo_host_winner((DuoHost*)g->host);   // 0 the host's side, 1 the other, -1 tie, -2 not yet
        if (g->runningRole == 1 && w != -2) g->winner = w == 0 ? 1 : w == 1 ? 0 : -1;
        duo_host_free((DuoHost*)g->host);
        g->host = nullptr;
    }
    if (g->guest)
    {
        int w = duo_guest_winner((DuoGuest*)g->guest);   // 1 we won, 0 lost, -1 tie, -2 not known
        if (w != -2) g->winner = w;
        duo_guest_free((DuoGuest*)g->guest);
        g->guest = nullptr;
    }
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    g->preview.status = 0;   // (no screen without a battle on the engine)
    g->picksPending = false;
    g->lingerBattle = 0;
    g->hostOver = false;
}

void hostOverFrame(melonDS::NDS* nds, Game* g)
{
    if (!g->host) { g->hostOver = false; return; }
    feed(g);
    drain(g);
    hostLog((DuoHost*)g->host, nds);
}

constexpr int LingerMs = 130 * 1000;   // the relay keeps a dropped player's place 120 s

bool hostLinger(melonDS::NDS* nds, Game* g)
{
    DuoHost* h = (DuoHost*)g->host;
    if (!h) return false;
    if (!g->lingerBattle)
    {
        uint32_t battle;
        {
            std::lock_guard<std::mutex> lock(g_gamesMutex);
            battle = g->runningRole == 1 ? g->running : 0;
        }
        if (!battle || duo_host_guest_behind(h) != 1) return false;
        {
            std::lock_guard<std::mutex> lock(g_gamesMutex);
            g->lingerBattle = battle;
        }
        g->lingerSince = std::chrono::steady_clock::now();
        fprintf(stderr, "[engine f=%u] [\"shared battle #%u is over here; the guest hasn't caught up: its host stays for it\"]\n",
                (unsigned)nds->NumFrames, battle);
    }
    feed(g);
    drain(g);
    hostLog(h, nds);
    const bool behind = duo_host_guest_behind(h) == 1;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g->lingerSince).count();
    if (behind && ms < LingerMs) return true;
    fprintf(stderr, "[engine f=%u] [\"shared battle #%u: %s\"]\n", (unsigned)nds->NumFrames, g->lingerBattle,
            behind ? "the guest never caught up: its host is let go" : "the guest has caught up: its host is let go");
    return false;
}

// Pick four (Engine 14): hand the screen's picks to the host, then keep the panel's copy of the
// preview up to date. Our nicknames come from the clients' PokeCon party[our client], still in
// party order at the first wait (the arrange comes after the picks). The guest of a VS battle has
// the same screen (its own team as ours), through duo_guest_*.
void hostPreview(melonDS::NDS* nds, Game* g, uint32_t box, bool beforeStep)
{
    DuoHost* h = (DuoHost*)g->host;
    DuoGuest* gu = (DuoGuest*)g->guest;
    if (beforeStep)
    {
        std::vector<unsigned char> picks;
        {
            std::lock_guard<std::mutex> lock(g_gamesMutex);
            if (!g->picksPending) return;
            picks = g->pendingPicks;
            g->picksPending = false;
        }
        int ok = h ? duo_host_set_team_preview(h, picks.data(), picks.size()) : duo_guest_set_team_preview(gu, picks.data(), picks.size());
        QString err = ok == 1 ? QString() : QString::fromUtf8(duo_last_error());
        // (a JSON array like the host's notes: tools/engine/*.py read these lines)
        QString picksText;
        for (unsigned char pk : picks) picksText += QString::number(pk) + " ";
        fprintf(stderr, "[engine f=%u] [\"team preview screen: picks %s%s%s\"]\n", (unsigned)nds->NumFrames,
                picksText.trimmed().toUtf8().constData(), ok == 1 ? " taken" : " refused: ",
                ok == 1 ? "" : err.replace('"', '\'').toUtf8().constData());
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        g->preview.lastSend = ok == 1 ? 1 : 0;
        g->preview.error = err;
        return;
    }
    DuoTeamPreview tp{};
    int st = h ? duo_host_team_preview(h, &tp) : duo_guest_team_preview(gu, &tp);
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    Preview& p = g->preview;
    if (st != 1) { p.status = st < 0 ? 0 : st; return; }
    if (p.status != 1)   // the screen comes up: the teams once
    {
        p.pick = tp.pick;
        p.ourCount = std::min<uint32_t>(tp.our_count, 6);
        p.theirCount = std::min<uint32_t>(tp.their_count, 6);
        auto copy = [](const DuoPreviewMon& a, PreviewMon& b) {
            b = PreviewMon();
            b.species = a.species; b.form = a.form; b.level = a.level; b.gender = a.gender;
            b.item = a.item; b.hp = a.hp; b.maxHP = a.max_hp;
        };
        for (unsigned i = 0; i < 6; i++) { copy(tp.ours[i], p.ours[i]); copy(tp.theirs[i], p.theirs[i]); }
        uint32_t main = rd32(nds, box + OffMain);
        uint32_t client = nds->MainRAM[(main + 0x46C) & nds->MainRAMMask];
        uint32_t party = main + MainPokeCon + 4 + 0x1C * (client & 3);
        uint32_t count = nds->MainRAM[(party + 0x18) & nds->MainRAMMask];
        for (uint32_t i = 0; i < count && i < p.ourCount; i++)
        {
            uint32_t bm = rd32(nds, party + 4 * i), pp = bm ? rd32(nds, bm) : 0;
            if (pp < 0x02000000 || pp + PartyMonSize > 0x02400000) continue;
            if ((rd32(nds, bm + 0xC) & 0xFFFF) != p.ours[i].species) continue;   // (not the same order: no names)
            uint8_t pmon[PartyMonSize];
            readBytes(nds, pp, pmon, PartyMonSize);
            uint16_t nick[11] = {};
            if (StatTraining::Nickname(pmon, nick)) std::memcpy(p.ours[i].nick, nick, sizeof(nick));
        }
    }
    p.status = 1;
}

// Engine 11: the game's view of the Pokemon on the field (species, HP as the game's battle has them)
// for the battle record, so a report shows where the game and the engine disagree. Read when the
// host waits for a turn's choices (the turn's events all played): each client's PokeCon party, its
// first members are the ones out (1 a place per client in a multi / together battle, else the rule's).
void noteView(melonDS::NDS* nds, DuoHost* h, uint32_t box)
{
    uint32_t main = rd32(nds, box + OffMain);
    uint32_t setup = rd32(nds, box + OffSetup);
    if (main < 0x02000000 || main >= 0x02400000 || setup < 0x02000000 || setup >= 0x02400000) return;
    uint32_t mask = rd32(nds, box + OffClientMask);
    int clients = 0;
    for (uint32_t c = 0; c < 4; c++) clients += (mask >> c) & 1;
    uint32_t places = clients > 2 ? 1 : std::min<uint32_t>(rd32(nds, setup + 4) + 1, 3);
    std::vector<uint32_t> e;
    for (uint32_t c = 0; c < 4; c++)
    {
        if (!(mask & (1u << c))) continue;
        uint32_t party = main + MainPokeCon + 4 + 0x1C * c;
        uint32_t count = nds->MainRAM[(party + 0x18) & nds->MainRAMMask];
        for (uint32_t i = 0; i < count && i < places; i++)
        {
            uint32_t bm = rd32(nds, party + 4 * i);
            if (bm < 0x02000000 || bm >= 0x02400000) continue;
            uint32_t w = rd32(nds, bm + 0xC);   // +0xC species, +0xE max HP
            uint32_t hp = rd32(nds, bm + 0x10) & 0xFFFF;
            e.insert(e.end(), {c, i, w & 0xFFFF, hp, w >> 16});
        }
    }
    duo_host_note_view(h, e.data(), e.size() / 5);
}

// One frame of an engine battle on this game: the host's (Engine 2; Engine 5's host also sends the
// guest's requests) or the guest's (Engine 5: the host's requests, carried out by our relay exactly
// as the host's own: the relay can't tell the difference).
void hostFrame(melonDS::NDS* nds, Game* g, uint32_t box)
{
    DuoHost* h = (DuoHost*)g->host;
    DuoGuest* gu = (DuoGuest*)g->guest;
    feed(g);
    uint8_t mb[MailboxSize];
    readBytes(nds, box, mb, MailboxSize);
    int round = h ? duo_host_wants_mons(h) : duo_guest_wants_mons(gu);   // 1 at setup, 2, 3 … after level-up move screens
    if (round > 0 && round != g->monsRound)
    {
        // every client's Pokémon in battle order: PokeCon party[c] = 6 BattleMon* + u8 count (+0x18)
        uint32_t pokecon = rd32(nds, box + OffMain) + MainPokeCon;
        uint32_t mask = rd32(nds, box + OffClientMask);   // (multi battles: clients 2 and 3 too)
        for (uint32_t c = 0; c < 4; c++)
        {
            if (!(mask & (1u << c))) continue;
            uint32_t party = pokecon + 4 + 0x1C * c;
            uint32_t count = nds->MainRAM[(party + 0x18) & nds->MainRAMMask];
            for (uint32_t i = 0; i < count && i < 6; i++)
            {
                uint32_t bm = rd32(nds, party + 4 * i);
                if (!bm) continue;
                uint8_t bmon[BattleMonSize], pmon[PartyMonSize];
                readBytes(nds, bm, bmon, BattleMonSize);
                uint32_t pp = rd32(nds, bm);
                if (pp) readBytes(nds, pp, pmon, PartyMonSize);
                if (h) duo_host_add_mon(h, c, bmon, BattleMonSize, pp ? pmon : nullptr, pp ? PartyMonSize : 0);
                else duo_guest_add_mon(gu, c, bmon, BattleMonSize, pp ? pmon : nullptr, pp ? PartyMonSize : 0);
            }
        }
        g->monsRound = round;
    }
    hostPreview(nds, g, box, true);    // Pick four: the screen's picks, before the step
    DuoHostRequest r{};
    int kind = h ? duo_host_step(h, mb, MailboxSize, &r) : duo_guest_step(gu, mb, MailboxSize, &r);
    if (h)
    {
        hostLog(h, nds);
        writeAffixes(duo_host_take_affix_writes(h), nds);   // Engine 9: a wild roll into the game's copies of the Pokemon
        if (duo_host_wants_view(h)) noteView(nds, h, box);  // Engine 11: the game's view of the field, once a turn
    }
    else
    {
        if (char* s = duo_guest_take_log(gu))
        {
            if (s[0] && strcmp(s, "[]")) fprintf(stderr, "[engine f=%u] %s\n", (unsigned)nds->NumFrames, s);
            duo_string_free(s);
        }
        writeAffixes(duo_guest_take_affix_writes(gu), nds);   // Engine 9: the host's wild rolls into our copies too
    }
    hostPreview(nds, g, box, false);   // the screen's copy (shown while the host waits for the picks)
    drain(g);                          // Engine 5: the other game's pieces
    uint32_t waitSeq = rd32(nds, box + OffWaitSeq);
    bool shared = g->runningRole != 0;
    // our relay waits for a request that doesn't come (the other player still choosing, or their
    // game still showing the turn): counted for the panel's "Waiting for …"
    if (rd32(nds, box + OffState) == 1 && rd32(nds, box + OffHostSeq) != waitSeq && kind == 0) g->waitFrames++;
    else g->waitFrames = 0;
    if (kind == 1)
    {
        if (r.size && r.data) writeBytes(nds, rd32(nds, box + OffDataAddr), r.data, r.size);
        if (r.cmd == 8 && r.size && r.data)   // (the server commands: the ability pop-ups for the battle panel)
        {
            std::vector<unsigned char> ids;
            popupIds(r.data, r.size, ids);
            if (!ids.empty())
            {
                std::lock_guard<std::mutex> lock(g_gamesMutex);
                g->popups.insert(g->popups.end(), ids.begin(), ids.end());
                if (g->popups.size() > 32) g->popups.erase(g->popups.begin(), g->popups.end() - 32);
            }
        }
        wr32(nds, box + OffRequest, 1);
        wr32(nds, box + OffCmd, r.cmd);
        wr32(nds, box + OffSize, r.size);
        wr32(nds, box + OffSendMask, r.send_mask);
        wr32(nds, box + OffHostSeq, waitSeq);   // the commit: written last
    }
    else if (kind == 4)   // take a used item out of the bag: the game's own function, through the relay
    {
        wr32(nds, box + OffRequest, 3);
        wr32(nds, box + OffCmd, r.cmd);    // the item
        wr32(nds, box + OffSize, r.size);  // how many
        wr32(nds, box + OffSendMask, 0);
        wr32(nds, box + OffHostSeq, waitSeq);
    }
    else if (kind == 2)
    {
        wr32(nds, box + OffResult, r.result);
        wr32(nds, box + OffEndFlags, r.end_flags);
        wr32(nds, box + OffCaughtPos, r.caught_pos);
        wr32(nds, box + OffMonCount, r.mon_count);
        writeBytes(nds, box + OffMons, (const uint8_t*)r.mons, 16 * std::min<uint32_t>(r.mon_count, 12));
        if (rd32(nds, box + OffVersion) >= 2)   // the rewards (EXP bank, EVs) for the party data
        {
            uint32_t n = std::min<uint32_t>(r.reward_count, 12);
            wr32(nds, box + OffRewardCount, n);
            writeBytes(nds, box + OffRewards, (const uint8_t*)r.rewards, 12 * n);
        }
        wr32(nds, box + OffRequest, 2);
        wr32(nds, box + OffHostSeq, waitSeq);
        // a shared battle's guest that hasn't caught up (its or our connection dropped and we
        // finished alone): keep the host for its late resume (hostLinger on the map), else free it
        if (h && shared && g->runningRole == 1 && duo_host_guest_behind(h) == 1)
        {
            g->hostOver = true;
            fprintf(stderr, "[engine f=%u] [\"shared battle #%u ends here; the guest is behind: its host is kept\"]\n",
                    (unsigned)nds->NumFrames, g->running);
        }
        else
            hostDrop(g);
    }
    else if (kind == 3 || kind < 0)
    {
        fprintf(stderr, "[engine] %s: %s\n", g->guest ? "the shared battle ends" : "gave up", duo_last_error());
        if (shared && rd32(nds, box + OffSent) != 0)
            // after command 1 the relay ends it as "ran away" itself at its next wait (abandon:
            // the clients' Pokemon as they show them), whatever it's doing now (a detach that came
            // while the clients played a command was lost when written as a request, 2026-11-30)
            wr32(nds, box + OffAttach, AttachNo);
        else if (shared || (rd32(nds, box + OffSent) == 0 && !Fallback()))
            // a shared battle never goes to the game's own server (it would be a battle of its
            // own with an AI ally), and since Engine 12 neither does a player's: before command 1
            // it ends as "ran away" here (a shared battle's other game ends too: the host's detach
            // piece): refuseFrame sends the set-up, then the end. (The host itself answers a
            // give-up before command 1 that way; this is for a mailbox it couldn't read.)
            g->refuse = 1;
        else
            wr32(nds, box + OffAttach, AttachNo);   // the relay ends it as ran (or, a developer's fallback, hands it back)
        hostDrop(g);
    }
}

}   // namespace

// --- Engine 5: the co-op session's side -------------------------------------------------------
void SetShared(melonDS::NDS* nds, unsigned battle, bool host, int kind, bool level50, const QString& partner, bool partnerPanel,
               bool partnerAffixes)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    Game& g = g_games[nds];
    g.sharedBattle = battle; g.sharedHost = host; g.sharedKind = kind; g.sharedLevel50 = level50; g.sharedPanel = partnerPanel;
    g.sharedAffixes = partnerAffixes;
    g.sharedPartner = partner; g.sharedAge = 0;
    g.inbox.clear();   // (pieces of an older battle)
    fprintf(stderr, "[engine] shared battle #%u next: we %s it (%s)\n", battle, host ? "host" : "join", kind == 1 ? "VS" : "together");
}

void Receive(melonDS::NDS* nds, const char* body)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    Game& g = g_games[nds];
    g.inbox.emplace_back(body);
    g.received++;
}

std::vector<std::pair<unsigned, std::string>> TakeOutgoing(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    std::vector<std::pair<unsigned, std::string>> out;
    auto it = g_games.find(nds);
    if (it != g_games.end()) out.swap(it->second.outbox);
    return out;
}

void GuestAway(melonDS::NDS* nds, bool away)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it != g_games.end() && it->second.host) duo_host_set_guest_away((DuoHost*)it->second.host, away ? 1 : 0);
}

void GuestGone(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it != g_games.end() && it->second.host) duo_host_set_guest_gone((DuoHost*)it->second.host);
}

void Abandon(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end()) return;
    it->second.sharedBattle = 0;
    if (it->second.host && it->second.runningRole == 1) duo_host_abandon((DuoHost*)it->second.host);
    if (it->second.guest) duo_guest_host_gone((DuoGuest*)it->second.guest);   // (we left: the same, ran away)
}

void Resume(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it != g_games.end() && it->second.guest) duo_guest_resume((DuoGuest*)it->second.guest);
}

void HostGone(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end()) return;
    if (!it->second.sharedHost) it->second.sharedBattle = 0;
    if (it->second.guest) duo_guest_host_gone((DuoGuest*)it->second.guest);
}

unsigned SharedBattle(melonDS::NDS* nds, int* role, int* kind)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end()) return 0;
    const Game& g = it->second;
    if (g.running)
    {
        if (role) *role = g.runningRole;
        if (kind) *kind = g.runningKind;
        return g.running;
    }
    if (g.lingerBattle && !g.sharedBattle)   // (over here, its guest catching up: hostLinger)
    {
        if (role) *role = 1;
        if (kind) *kind = g.runningKind;
        return g.lingerBattle;
    }
    if (role) *role = g.sharedBattle ? (g.sharedHost ? 1 : 2) : 0;
    if (kind) *kind = g.sharedKind;
    return g.sharedBattle;
}

bool WaitingForPartner(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    return it != g_games.end() && it->second.running && it->second.waitFrames > 20;
}

int SharedWinner(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end()) return -2;
    // (live while the battle runs: the host knows once the engine has decided)
    if (it->second.host && it->second.runningRole == 1)
    {
        int w = duo_host_winner((DuoHost*)it->second.host);
        if (w != -2) return w == 0 ? 1 : w == 1 ? 0 : -1;
    }
    if (it->second.guest)
    {
        int w = duo_guest_winner((DuoGuest*)it->second.guest);
        if (w != -2) return w;
    }
    return it->second.winner;
}

QJsonObject SharedState(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    QJsonObject o;
    auto it = g_games.find(nds);
    if (it == g_games.end()) return o;
    const Game& g = it->second;
    static const char* roles[] = {"none", "host", "guest"};
    o["role"] = roles[g.running ? g.runningRole : g.sharedBattle ? (g.sharedHost ? 1 : 2) : 0];
    o["battle"] = int(g.running ? g.running : g.sharedBattle);
    o["pending"] = g.sharedBattle != 0;
    o["running"] = g.running != 0;
    o["kind"] = (g.running ? g.runningKind : g.sharedKind) == 1 ? "vs" : "together";
    o["inbox"] = int(g.inbox.size());
    o["outbox"] = int(g.outbox.size());
    o["received"] = g.received;
    o["sent"] = g.sent;
    o["winner"] = g.winner;
    o["waiting"] = g.running != 0 && g.waitFrames > 20;
    return o;
}

bool Hosting()
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    for (auto& [nds, g] : g_games)
        if (g.host) return true;
    return false;
}

int OurHeldItem(melonDS::NDS* nds, unsigned species)
{
    uint32_t box;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        auto it = g_games.find(nds);
        if (it == g_games.end() || !(it->second.host || it->second.guest)) return -1;
        box = it->second.box;
    }
    uint32_t party = rd32(nds, box + OffMain) + MainPokeCon + 4;   // our client's party[0]
    uint32_t count = nds->MainRAM[(party + 0x18) & nds->MainRAMMask];
    for (uint32_t i = 0; i < count && i < 6; i++)
    {
        uint32_t bm = rd32(nds, party + 4 * i);
        if (!bm || (rd32(nds, bm + 0xC) & 0xFFFF) != species) continue;
        uint32_t pp = rd32(nds, bm);
        if (pp < 0x02000000 || pp + PartyMonSize > 0x02400000) continue;
        uint8_t pmon[PartyMonSize];
        readBytes(nds, pp, pmon, PartyMonSize);
        return StatTraining::HeldItem(pmon);
    }
    return -1;
}

bool OurOnField(melonDS::NDS* nds, unsigned place, unsigned& species, int& item)
{
    uint32_t box;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        auto it = g_games.find(nds);
        if (it == g_games.end() || !(it->second.host || it->second.guest)) return false;
        box = it->second.box;
    }
    // the game reorders party[0]'s members on a switch: the first ones are on the field
    uint32_t party = rd32(nds, box + OffMain) + MainPokeCon + 4;
    if (place >= nds->MainRAM[(party + 0x18) & nds->MainRAMMask]) return false;
    uint32_t bm = rd32(nds, party + 4 * place), pp = bm ? rd32(nds, bm) : 0;
    if (pp < 0x02000000 || pp + PartyMonSize > 0x02400000) return false;
    species = rd32(nds, bm + 0xC) & 0xFFFF;
    uint8_t pmon[PartyMonSize];
    readBytes(nds, pp, pmon, PartyMonSize);
    item = StatTraining::HeldItem(pmon);
    return true;
}

bool ClientPokeCon(melonDS::NDS* nds, unsigned& pokeCon, unsigned& myClient, unsigned& style)
{
    uint32_t box;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        auto it = g_games.find(nds);
        if (it == g_games.end() || !it->second.inBattle || !it->second.asked) return false;
        box = it->second.box;
    }
    // the engine plays this battle (attach 1), to its end: the host is let go at the end request,
    // the closing still shows the engine's Pokemon
    if (!live(nds, box) || rd32(nds, box + OffAttach) != 1) return false;
    uint32_t main = rd32(nds, box + OffMain);
    if (main < 0x02000000 || main >= 0x02400000) return false;
    uint32_t setup = rd32(nds, main);   // MainModule +0: BtlSetup*
    pokeCon = main + MainPokeCon;
    myClient = nds->MainRAM[(main + 0x46C) & nds->MainRAMMask];
    style = (setup >= 0x02000000 && setup < 0x02400000) ? rd32(nds, setup + 4) : 0;
    return myClient < 4;
}

unsigned BattleBag(melonDS::NDS* nds)
{
    unsigned pc = 0, me = 0, style = 0;
    if (!ClientPokeCon(nds, pc, me, style)) return 0;
    const uint32_t main = pc - MainPokeCon, setup = rd32(nds, main);   // MainModule +0: BtlSetup*
    if (setup < 0x02000000 || setup >= 0x02400000) return 0;
    const uint32_t bag = rd32(nds, setup + 0x78);
    return (bag >= 0x02000000 && bag < 0x02400000) ? bag : 0;
}

bool TeamPreview(melonDS::NDS* nds, Preview& out)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end() || !(it->second.host || it->second.guest)) { out = Preview(); return false; }
    out = it->second.preview;
    return out.status == 1;
}

void SendTeamPreview(melonDS::NDS* nds, const std::vector<unsigned char>& picks)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end() || !(it->second.host || it->second.guest)) return;
    it->second.pendingPicks = picks;
    it->second.picksPending = true;
}

void SetMega(melonDS::NDS* nds, unsigned place, bool on)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    // (this game's battle only: two players can run in one melonDS)
    for (auto& [n, g] : g_games)
    {
        if (nds && n != nds) continue;
        if (g.host) duo_host_set_mega((DuoHost*)g.host, place, on ? 1 : 0);
        if (g.guest) duo_guest_set_mega((DuoGuest*)g.guest, place, on ? 1 : 0);
    }
}

void SetPanelMega(melonDS::NDS* nds, unsigned place, bool on)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end()) return;
    if (it->second.host) duo_host_set_panel_mega((DuoHost*)it->second.host, place, on ? 1 : 0);
    if (it->second.guest) duo_guest_set_panel_mega((DuoGuest*)it->second.guest, place, on ? 1 : 0);   // (sent to the host on a change)
}

std::string AffixJson(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end() || !(it->second.host || it->second.guest)) return std::string();
    // (a guest's game: the host's view from our side, coop protocol 17; null from an older host)
    char* j = it->second.host ? duo_host_affixes((DuoHost*)it->second.host) : duo_guest_affixes((DuoGuest*)it->second.guest);
    if (!j) return std::string();
    std::string out(j);
    duo_string_free(j);
    return out;
}

int SaveBattleLogs(const std::string& dir)
{
    int n = duo_records_save(dir.c_str());
    if (n < 0) fprintf(stderr, "[engine] battle logs not saved: %s\n", duo_last_error());
    return n;
}

std::string BattleLogsJson()
{
    char* j = duo_records_json();
    if (!j) return "[]";
    std::string out(j);
    duo_string_free(j);
    return out;
}

std::string PanelJson(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end() || !(it->second.host || it->second.guest)) return std::string();
    // (the host works it out on a thread when the player is asked; null until it's done. A
    // guest's game gets its numbers from the host's engine: Engine 7, coop protocol 16)
    char* j = it->second.host ? duo_host_panel((DuoHost*)it->second.host) : duo_guest_panel((DuoGuest*)it->second.guest);
    if (!j) return std::string();
    std::string out(j);
    duo_string_free(j);
    return out;
}

std::vector<unsigned char> TakeAbilityPopups(melonDS::NDS* nds)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it == g_games.end()) return {};
    std::vector<unsigned char> out;
    out.swap(it->second.popups);
    return out;
}

#else   // built without the engine library

namespace
{
bool hostAsk(melonDS::NDS*, Game*, uint32_t) { return false; }
bool refuseAsk(melonDS::NDS*, Game*, uint32_t) { return false; }
void refuseFrame(melonDS::NDS*, Game*, uint32_t) {}
void hostFrame(melonDS::NDS*, Game*, uint32_t) {}
void hostDrop(Game*) {}
bool hostLinger(melonDS::NDS*, Game*) { return false; }
void hostOverFrame(melonDS::NDS*, Game*) {}
}
void SetMega(melonDS::NDS*, unsigned, bool) {}
void SetPanelMega(melonDS::NDS*, unsigned, bool) {}
bool Hosting() { return false; }
int OurHeldItem(melonDS::NDS*, unsigned) { return -1; }
bool OurOnField(melonDS::NDS*, unsigned, unsigned&, int&) { return false; }
bool ClientPokeCon(melonDS::NDS*, unsigned&, unsigned&, unsigned&) { return false; }
std::string PanelJson(melonDS::NDS*) { return std::string(); }
std::vector<unsigned char> TakeAbilityPopups(melonDS::NDS*) { return {}; }
int SaveBattleLogs(const std::string&) { return 0; }
std::string BattleLogsJson() { return "[]"; }
std::string AffixJson(melonDS::NDS*) { return std::string(); }
bool TeamPreview(melonDS::NDS*, Preview& out) { out = Preview(); return false; }
void SetShared(melonDS::NDS*, unsigned, bool, int, bool, const QString&, bool, bool) {}
void Receive(melonDS::NDS*, const char*) {}
std::vector<std::pair<unsigned, std::string>> TakeOutgoing(melonDS::NDS*) { return {}; }
void GuestAway(melonDS::NDS*, bool) {}
void GuestGone(melonDS::NDS*) {}
void Abandon(melonDS::NDS*) {}
void Resume(melonDS::NDS*) {}
void HostGone(melonDS::NDS*) {}
unsigned SharedBattle(melonDS::NDS*, int*, int*) { return 0; }
bool WaitingForPartner(melonDS::NDS*) { return false; }
int SharedWinner(melonDS::NDS*) { return -2; }
QJsonObject SharedState(melonDS::NDS*) { return QJsonObject(); }
// (HasKeyStone: one definition for both builds, above: g_games exists without the engine too)
unsigned BattleBag(melonDS::NDS*) { return 0; }
void SendTeamPreview(melonDS::NDS*, const std::vector<unsigned char>&) {}
bool Available() { return false; }
void StartLoading(const QString&) {}
bool WaitReady(int) { return false; }
QJsonObject SelfTest() { return QJsonObject{{"ok", false}, {"error", "this build has no battle engine"}}; }

#endif
}
