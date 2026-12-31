/*
    Duotone battle engine host (see IronEngine.h). GPL-3.0, like melonDS.

    Since Refactor 5 (Duotone docs/BATTLE_ENGINE.md "The Battle link") the Battle link's rules live
    in the engine (engine/host/src/link.rs, C interface duo_link_*). This file does four jobs for
    each running game: read Game memory, write Game memory, pass co-op messages, and call the link
    once a frame with the time. It also owns the program's one engine (loaded on a thread) and the
    switches read from the settings and the environment.
*/
#include "IronEngine.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include <QJsonArray>
#include <QJsonDocument>

#include "duo_engine.h"
#include "NDS.h"
#include "Platform.h"
extern QString emuDirectory;   // main.cpp: the data folder (Android/data/<package>/files on the phone)
#include "BattleCaught.h"
#include "DsRam.h"
#include "GameData.h"
#include "IRONENGN_reader.h"

namespace IronEngine
{
namespace
{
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

bool envOn(const char* name)
{
    const char* e = getenv(name);
    return e && e[0] == '1';
}

// Per game: two players can run in one melonDS (co-op pair mode), each with its own NDS and its
// own link. A link isn't used from two threads at once (the emulator thread calls Frame; the
// panel, the co-op session and the control port ask from others): `lock` goes round every call.
struct Game
{
    std::mutex lock;
    DuoLink* link = nullptr;   // made with the entry, freed with it
    unsigned generation = 0;   // this link's number (LinkGeneration), new for each entry made
    Game() = default;
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    ~Game() { duo_link_free(link); }
};
std::mutex g_gamesMutex;   // the map itself
unsigned g_generations = 0;   // entries made so far (under g_gamesMutex)
// Entries are shared: Forget takes a game's out of the map when its NDS is deleted, while a call
// on another thread may still hold it; the last holder frees it (and its link).
std::map<melonDS::NDS*, std::shared_ptr<Game>> g_games;

// This game's entry. `make` false = only if the game has one (null otherwise).
std::shared_ptr<Game> game(melonDS::NDS* nds, bool make)
{
    std::lock_guard<std::mutex> lock(g_gamesMutex);
    auto it = g_games.find(nds);
    if (it != g_games.end()) return it->second;
    if (!make) return nullptr;
    auto entry = std::make_shared<Game>();
    g_games[nds] = entry;
    Game& g = *entry;
    // the link's settings are given once: the developer and test switches of the environment
    DuoLinkSettings s{};
    s.fallback = Fallback() ? 1 : 0;
    s.test_refuse = envOn("IRON_ENGINE_TEST_REFUSE") ? 1 : 0;
    s.test_give_up = envOn("IRON_ENGINE_TEST_GIVEUP") ? 1 : 0;
    s.preview_screen = envOn("IRON_NO_TEAM_PREVIEW") ? 0 : 1;
    g.link = duo_link_new(&s);
    g.generation = ++g_generations;
    return entry;
}

// The link's "write the game's memory" (the reading half is GameData's): `user` is the NDS; only
// main RAM is writable.
int WriteRam(void* user, uint32_t addr, const uint8_t* in, uint32_t len)
{
    const uint32_t MainRam = 0x02000000, MainRamSize = 0x400000;
    auto* nds = static_cast<melonDS::NDS*>(user);
    if (!nds || addr < MainRam || len > MainRamSize || addr - MainRam > MainRamSize - len) return 0;
    std::memcpy(nds->MainRAM + ((addr - MainRam) & nds->MainRAMMask), in, len);
    return 1;
}

DuoGameMemory memory(melonDS::NDS* nds)
{
    DuoGameMemory mem = GameData::Memory(nds);
    mem.write = WriteRam;
    return mem;
}

// The link's lines for the log since the last time, printed as they always were (test tools read
// "[engine f=N] ..." off stderr). Call with the game's lock held.
void printLog(const std::shared_ptr<Game>& g)
{
    if (char* log = duo_link_take_log(g->link))
    {
        fprintf(stderr, "%s\n", log);
        duo_string_free(log);
    }
}

// What the link says about this game now; `mem` true = with the parts read from Game memory.
// false when the game has no link yet (out stays zeroed).
bool state(melonDS::NDS* nds, bool mem, DuoLinkState& out)
{
    out = DuoLinkState{};
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return false;
    DuoGameMemory m = memory(nds);
    std::lock_guard<std::mutex> lock(g->lock);
    duo_link_state(g->link, mem ? &m : nullptr, &out);
    return true;
}

// A JSON string the link returned, copied and freed ("" for null).
std::string takeJson(char* j)
{
    if (!j) return std::string();
    std::string out(j);
    duo_string_free(j);
    return out;
}

void partnerEvent(melonDS::NDS* nds, int event)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return;
    std::lock_guard<std::mutex> lock(g->lock);
    duo_link_partner_event(g->link, event);
    printLog(g);
}

uint64_t nowMs()
{
    using namespace std::chrono;
    return uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

// the program's one engine: defined with its loading below
const DuoEngine* loadedEngine(bool& loading);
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
    std::shared_ptr<Game> g = game(nds, true);
    DuoLinkFrame in{};
    in.now_ms = nowMs();
    in.frame = uint32_t(nds->NumFrames);
    in.mode = g_mode;
    bool loading = false;
    in.engine = loadedEngine(loading);
    in.loading = loading ? 1 : 0;
    DuoGameMemory mem = memory(nds);
    std::lock_guard<std::mutex> lock(g->lock);
    if (uint32_t found = duo_link_frame(g->link, &mem, &in)) g_firstBox = found;
    printLog(g);
}

const DuoEngine* LoadedEngine()
{
    bool loading = false;
    return loadedEngine(loading);
}

DuoGameMemory LinkMemory(melonDS::NDS* nds)
{
    return memory(nds);
}

void Forget(melonDS::NDS* nds)
{
    // (a new NDS may be given the deleted one's address: without this it would take over the old
    // game's link, battle and all)
    std::shared_ptr<Game> g;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        auto it = g_games.find(nds);
        if (it == g_games.end()) return;
        g = std::move(it->second);
        g_games.erase(it);
    }
    std::lock_guard<std::mutex> lock(g->lock);
    printLog(g);   // (its last lines)
}

bool HasKeyStone(melonDS::NDS* nds)
{
    DuoLinkState s;
    return !state(nds, false, s) || s.key_stone;
}

bool Ending(melonDS::NDS* nds)
{
    DuoLinkState s;
    return state(nds, true, s) && s.ending;
}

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

namespace
{
const DuoEngine* loadedEngine(bool& loading)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    loading = !g_done;
    return g_done ? g_engine : nullptr;
}
}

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

// --- the co-op session's side: shared battles (docs/BATTLE_ENGINE.md "Engine 5") ----------------
void SetShared(melonDS::NDS* nds, unsigned battle, bool host, int kind, bool level50, const SharedPartner& partner)
{
    std::shared_ptr<Game> g = game(nds, true);
    const QByteArray name = partner.name.toUtf8();
    DuoShared s{};
    s.battle = battle;
    s.host = host ? 1 : 0;
    s.kind = uint32_t(kind);
    s.level50 = level50 ? 1 : 0;
    s.partner_panel = partner.panel ? 1 : 0;
    s.partner_affixes = partner.affixes ? 1 : 0;
    s.partner = name.constData();
    s.partner_level_cap = uint32_t(partner.levelCap);
    s.partner_level_cap_off = partner.levelCapOff ? 1 : 0;
    std::lock_guard<std::mutex> lock(g->lock);
    duo_link_set_shared(g->link, &s);
    printLog(g);
}

bool Receive(melonDS::NDS* nds, unsigned battle, const char* body)
{
    std::shared_ptr<Game> g = game(nds, true);
    std::lock_guard<std::mutex> lock(g->lock);
    const bool taken = duo_link_receive(g->link, battle, body) != 0;
    printLog(g);
    return taken;
}

void RefuseShared(melonDS::NDS* nds, unsigned battle)
{
    std::shared_ptr<Game> g = game(nds, true);
    std::lock_guard<std::mutex> lock(g->lock);
    duo_link_refuse_shared(g->link, battle);
    printLog(g);
}

std::vector<std::pair<unsigned, std::string>> TakeOutgoing(melonDS::NDS* nds)
{
    std::vector<std::pair<unsigned, std::string>> out;
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return out;
    // (a piece is at most the co-op relay's 12 KB; a bigger one grows the buffer, so the queue
    // never jams behind it)
    static thread_local std::vector<char> buffer(16 * 1024);
    std::lock_guard<std::mutex> lock(g->lock);
    uint32_t battle = 0;
    for (;;)
    {
        const int n = duo_link_next_outgoing(g->link, &battle, buffer.data(), buffer.size());
        if (n < 0)
        {
            buffer.resize(size_t(-n));   // -n = the room it needs; it stays queued: ask again
            continue;
        }
        if (n == 0) break;
        out.emplace_back(battle, std::string(buffer.data(), size_t(n)));
    }
    return out;
}

void GuestAway(melonDS::NDS* nds, bool away) { partnerEvent(nds, away ? DUO_GUEST_AWAY : DUO_GUEST_BACK); }
void GuestGone(melonDS::NDS* nds) { partnerEvent(nds, DUO_GUEST_GONE); }
void Abandon(melonDS::NDS* nds) { partnerEvent(nds, DUO_ABANDON); }
void Resume(melonDS::NDS* nds) { partnerEvent(nds, DUO_RESUME); }
void HostGone(melonDS::NDS* nds) { partnerEvent(nds, DUO_HOST_GONE); }

unsigned SharedBattle(melonDS::NDS* nds, int* role, int* kind)
{
    DuoLinkState s;
    if (!state(nds, false, s)) return 0;
    if (role) *role = int(s.shared_role);
    if (kind) *kind = int(s.shared_kind);
    return s.shared_battle;
}

bool WaitingForPartner(melonDS::NDS* nds)
{
    DuoLinkState s;
    return state(nds, false, s) && s.waiting_for_partner;
}

int SharedWinner(melonDS::NDS* nds)
{
    DuoLinkState s;
    return state(nds, false, s) ? s.winner : -2;
}

QJsonObject SharedState(melonDS::NDS* nds)
{
    QJsonObject o;
    DuoLinkState s;
    if (!state(nds, false, s)) return o;
    static const char* roles[] = {"none", "host", "guest"};
    o["role"] = roles[s.report_role < 3 ? s.report_role : 0];
    o["battle"] = int(s.report_battle);
    o["pending"] = s.report_pending != 0;
    o["running"] = s.report_running != 0;
    o["kind"] = s.report_versus ? "vs" : "together";
    o["inbox"] = int(s.inbox);
    o["outbox"] = int(s.outbox);
    o["received"] = int(s.received);
    o["sent"] = int(s.sent);
    o["winner"] = s.report_winner;
    o["waiting"] = s.report_waiting != 0;
    return o;
}

// --- the battle panel's side -----------------------------------------------------------------
bool Hosting()
{
    std::vector<std::shared_ptr<Game>> games;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        for (auto& [nds, g] : g_games) games.push_back(g);
    }
    for (const auto& g : games)
    {
        DuoLinkState s{};
        std::lock_guard<std::mutex> lock(g->lock);
        duo_link_state(g->link, nullptr, &s);
        if (s.hosting) return true;
    }
    return false;
}

int OurHeldItem(melonDS::NDS* nds, unsigned species)
{
    DuoLinkState s;
    if (!state(nds, true, s)) return -1;
    for (uint32_t i = 0; i < s.our_count && i < 6; i++)
        if (s.ours[i].present && s.ours[i].valid && s.ours[i].species == species) return s.ours[i].item;
    return -1;
}

bool OurOnField(melonDS::NDS* nds, unsigned place, unsigned& species, int& item)
{
    DuoLinkState s;
    // the game reorders the party's members on a switch: the first ones are on the field
    if (!state(nds, true, s) || place >= s.our_count || !s.ours[place].present || !s.ours[place].valid) return false;
    species = s.ours[place].species;
    item = s.ours[place].item;
    return true;
}

bool ClientPokeCon(melonDS::NDS* nds, unsigned& pokeCon, unsigned& myClient, unsigned& style)
{
    DuoLinkState s;
    if (!state(nds, true, s) || !s.attached) return false;
    pokeCon = s.poke_con;
    myClient = s.my_client;
    style = s.style;
    return true;
}

unsigned BattleBag(melonDS::NDS* nds)
{
    DuoLinkState s;
    return state(nds, true, s) ? s.bag : 0;
}

// The game's BtlSetup of the battle on the engine; 0: not known (yet)
static melonDS::u32 BattleSetup(melonDS::NDS* nds)
{
    DuoLinkState s;
    if (!state(nds, false, s) || !s.on_engine || !s.mailbox) return 0;
    const melonDS::u32 setup = Rd32(nds, s.mailbox + IronMailbox::Engn::OffSetup);
    return InMainRam(setup) ? setup : 0;
}

std::optional<bool> WildBattle(melonDS::NDS* nds)
{
    const melonDS::u32 setup = BattleSetup(nds);
    if (!setup) return std::nullopt;
    return WildSetup(Rd32(nds, setup));
}

std::optional<std::array<int, 3>> BattleTrainers(melonDS::NDS* nds)
{
    // (BtlSetup: a TrainerBattleSetup per client, ours first; in one: the trainer's class. The
    // game's table of the classes: 4 bytes each, the first the picture)
    const melonDS::u32 SetupTrainers = 0x48, TrainerClass = 4, Classes = 236, ClassTable = 0x02092394;
    const melonDS::u32 setup = BattleSetup(nds);
    if (!setup) return std::nullopt;
    std::array<int, 3> pictures {-1, -1, -1};
    for (int client = 1; client <= 3; client++)
    {
        const melonDS::u32 trainer = Rd32(nds, setup + SetupTrainers + 4 * client);
        if (!InMainRam(trainer)) continue;
        const melonDS::u32 cls = Rd32(nds, trainer + TrainerClass);
        if (cls < Classes) pictures[client - 1] = Rd8(nds, ClassTable + 4 * cls);
    }
    return pictures;
}

bool TeamPreview(melonDS::NDS* nds, Preview& out)
{
    out = Preview();
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return false;
    DuoLinkPreview p{};
    {
        std::lock_guard<std::mutex> lock(g->lock);
        duo_link_team_preview(g->link, &p);
    }
    auto mon = [](const DuoLinkPreviewMon& m) {
        PreviewMon o;
        o.species = m.species; o.form = m.form; o.level = m.level; o.gender = m.gender;
        o.item = m.item; o.hp = m.hp; o.maxHP = m.max_hp;
        std::memcpy(o.nick, m.nick, sizeof(o.nick));
        o.egg = m.egg;
        return o;
    };
    out.status = p.status;
    out.trainer = p.trainer;
    out.style = p.style;
    out.pick = p.pick;
    out.ourCount = p.our_count;
    out.theirCount = p.their_count;
    for (int i = 0; i < 6; i++)
    {
        out.ours[i] = mon(p.ours[i]);
        out.theirs[i] = mon(p.theirs[i]);
    }
    out.lastSend = p.last_send;
    out.error = QString::fromUtf8(p.error);
    out.title = QString::fromUtf8(p.title);
    return out.status == 1;
}

void SendTeamPreview(melonDS::NDS* nds, const std::vector<unsigned char>& picks)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return;
    std::lock_guard<std::mutex> lock(g->lock);
    duo_link_send_team_preview(g->link, picks.data(), picks.size());
}

void SetMega(melonDS::NDS* nds, unsigned place, bool on)
{
    // (this game's battle only: two players can run in one melonDS; null = every game's)
    std::vector<std::shared_ptr<Game>> games;
    {
        std::lock_guard<std::mutex> lock(g_gamesMutex);
        for (auto& [n, g] : g_games)
            if (!nds || n == nds) games.push_back(g);
    }
    for (const auto& g : games)
    {
        std::lock_guard<std::mutex> lock(g->lock);
        duo_link_set_mega(g->link, place, on ? 1 : 0, 0);
    }
}

void SetPanelMega(melonDS::NDS* nds, unsigned place, bool on)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return;
    std::lock_guard<std::mutex> lock(g->lock);
    duo_link_set_mega(g->link, place, on ? 1 : 0, 1);
}

std::string AffixJson(melonDS::NDS* nds)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return std::string();
    std::lock_guard<std::mutex> lock(g->lock);
    return takeJson(duo_link_affixes(g->link));
}

std::string SyncedJson(melonDS::NDS* nds)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return std::string();
    std::lock_guard<std::mutex> lock(g->lock);
    return takeJson(duo_link_synced(g->link));
}

int MadeRoom(melonDS::NDS* nds, unsigned pid)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return 0;
    std::lock_guard<std::mutex> lock(g->lock);
    return duo_link_made_room(g->link, pid);
}

std::string PanelJson(melonDS::NDS* nds)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return std::string();
    std::lock_guard<std::mutex> lock(g->lock);
    return takeJson(duo_link_panel(g->link));
}

std::vector<unsigned char> TakeAbilityPopups(melonDS::NDS* nds)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return {};
    std::vector<unsigned char> out(32);   // (the link keeps at most 32)
    std::lock_guard<std::mutex> lock(g->lock);
    out.resize(duo_link_take_popups(g->link, out.data(), out.size()));
    return out;
}

std::vector<AffixAct> TakeAffixActs(melonDS::NDS* nds)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return {};
    DuoAffixAct got[32];   // (the link keeps at most 32)
    std::vector<AffixAct> out;
    std::lock_guard<std::mutex> lock(g->lock);
    const size_t n = duo_link_take_affix_acts(g->link, got, std::size(got));
    for (size_t i = 0; i < n; i++) out.push_back({got[i].pokemon, got[i].affix, got[i].changed, got[i].spent != 0});
    return out;
}

// --- dungeon runs (RunLink.h) --------------------------------------------------------------------
unsigned SetRun(melonDS::NDS* nds, unsigned dungeon, const unsigned short* codes, int count, bool own)
{
    std::shared_ptr<Game> g = game(nds, true);
    std::lock_guard<std::mutex> lock(g->lock);
    duo_link_set_run(g->link, uint16_t(dungeon), codes, size_t(count), own);
    printLog(g);   // ("[engine] the run: ...": tests read it)
    return g->generation;
}

unsigned LinkGeneration(melonDS::NDS* nds)
{
    std::shared_ptr<Game> g = game(nds, false);
    return g ? g->generation : 0;
}

std::vector<std::pair<unsigned short, unsigned short>> TakeRunFinds(melonDS::NDS* nds)
{
    std::shared_ptr<Game> g = game(nds, false);
    if (!g) return {};
    DuoRunFind got[16];
    std::lock_guard<std::mutex> lock(g->lock);
    const size_t n = duo_link_take_run_finds(g->link, got, 16);   // (more wait for the next call)
    std::vector<std::pair<unsigned short, unsigned short>> out;
    for (size_t i = 0; i < n; i++) out.push_back({got[i].item, got[i].count});
    return out;
}

bool RunRefusesItems(melonDS::NDS* nds)
{
    DuoLinkState s;
    return state(nds, false, s) && s.run_refuses_items;
}

bool MegaTaken(melonDS::NDS* nds)
{
    DuoLinkState s;
    return state(nds, false, s) && s.mega_taken;
}

bool CalledOff(melonDS::NDS* nds)
{
    DuoLinkState s;
    return state(nds, false, s) && s.called_off;
}

int RunDraw(unsigned dungeon, unsigned long long seed, unsigned index, unsigned short out[4])
{
    const int n = duo_run_draw(uint16_t(dungeon), seed, index, out);
    if (n < 0) for (int i = 0; i < 4; i++) out[i] = 0;
    return n;
}

QJsonObject RunView(unsigned dungeon, const unsigned short* codes, int count)
{
    return QJsonDocument::fromJson(QByteArray::fromStdString(takeJson(duo_run_view(uint16_t(dungeon), codes, size_t(count))))).object();
}

std::string RunOpenAgain(unsigned reopened) { return takeJson(duo_run_open_again(reopened)); }

// --- battle logs (Engine 11) ------------------------------------------------------------------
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

}
