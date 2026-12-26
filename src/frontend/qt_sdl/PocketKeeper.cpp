/*
    Duotone: the Pocket Dimension's store file beside each save (PocketKeeper.h).
*/
#include "PocketKeeper.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#if defined(_WIN32)
#include <windows.h>
#endif
#include <QJsonArray>
#include <QJsonDocument>
#include <QStringList>

#include "duo_engine.h"
#include "IronEngine.h"
#include "NDS.h"
#include "SaveManager.h"
#include "DuoStrings.h"

using namespace melonDS;

namespace
{
// The engine's write_sav (duo_pocket_frame, duo_pocket_commit): the save memory to the .sav now
struct SaveOut
{
    SaveManager* save;
    NDS* nds;
};

int WriteSav(void* user)
{
    const SaveOut* out = static_cast<const SaveOut*>(user);
    return out->save->FlushNow(out->nds->GetNDSSave(), out->nds->GetNDSSaveLength()) ? 1 : 0;
}

// The island's clock (duo_pocket_clock): a tick each second of the timer; a gap longer than this
// (the app in the background, the device asleep, the emulator paused) is a wake, so the time
// away counts as time away (capped by the rules)
constexpr u64 WakeGapSeconds = 60;

// Seconds of a timer that keeps counting while the device sleeps (duo_engine.h duo_pocket_clock:
// not a steady clock, which stops in sleep on macOS and Android)
u64 SleepingTimerSeconds()
{
#if defined(_WIN32)
    return GetTickCount64() / 1000;
#elif defined(__APPLE__)
    return clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1000000000ull;
#else
    timespec ts{};
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return u64(ts.tv_sec);
#endif
}

// The device's clock (Unix seconds): the island's other clock
qint64 DeviceSeconds()
{
    return std::time(nullptr);
}
}

namespace SaveFiles
{
bool Rename(const std::string& from, const std::string& to, QString* error)
{
    if (duo_pocket_rename_save(from.c_str(), to.c_str()) == 0) return true;
    if (error) *error = DuoLastError();
    return false;
}
}

PocketKeeper::~PocketKeeper()
{
    close();
}

void PocketKeeper::open(const std::string& sav, const u8* bytes, size_t len)
{
    close();
    handle = duo_pocket_open(sav.c_str(), bytes, bytes ? len : 0);
    if (!handle)
    {
        fprintf(stderr, "Duotone: the store file of %s wasn't opened: %s\n", sav.c_str(), duo_last_error());
        return;
    }
    applyTest();
    opened("opened", true);
}

void PocketKeeper::openCopy(const std::string& sav, const std::string& origin, const u8* bytes, size_t len)
{
    close();
    handle = duo_pocket_open_copy(sav.c_str(), origin.c_str(), bytes, bytes ? len : 0);
    if (!handle)
    {
        fprintf(stderr, "Duotone: the store file of %s wasn't opened: %s\n", sav.c_str(), duo_last_error());
        return;
    }
    applyTest();
    opened("copied from the first window's save", true);
}

void PocketKeeper::retarget(const std::string& sav)
{
    if (handle) duo_pocket_retarget(handle, sav.c_str());
}

QString PocketKeeper::importFrom(const std::string& from, const u8* bytes, size_t len)
{
    if (!handle) return "no store open";
    QString why;
    if (duo_pocket_import(handle, from.c_str(), bytes, bytes ? len : 0) != 0)
    {
        why = DuoLastError();
        fprintf(stderr, "Duotone: the store of %s didn't come with it: %s\n", from.c_str(), why.toUtf8().constData());
    }
    opened("imported", true);
    return why;
}

QString PocketKeeper::commit(u32 trainer, DuoPocketTie* tie, NDS* nds, SaveManager* save)
{
    if (!handle) return "no store open (no game loaded)";
    SaveOut out{save, nds};
    const bool canWrite = save && nds && nds->GetNDSSave();
    if (duo_pocket_commit(handle, trainer, tie, canWrite ? WriteSav : nullptr, &out) == 0) return "";
    const QString why = DuoLastError();
    fprintf(stderr, "Duotone: the store file wasn't written: %s\n", why.toUtf8().constData());
    return why;
}

void PocketKeeper::frame(NDS* nds, SaveManager* save)
{
    if (!handle || !nds) return;
    DuoGameMemory mem = IronEngine::LinkMemory(nds);
    DuoPocketFrame in{};
    in.sav = nds->GetNDSSave();
    in.sav_len = in.sav ? nds->GetNDSSaveLength() : 0;
    in.engine = IronEngine::LoadedEngine();
    SaveOut out{save, nds};
    if (save && in.sav)
    {
        in.write_sav = WriteSav;
        in.write_sav_user = &out;
    }
    u32 bits = duo_pocket_frame(handle, &mem, &in);
    // tests (warnTest): bits put in take the real path from here on
    const bool testing = testFrames > 0;
    if (testing)
    {
        testFrames--;
        bits |= testBits;
    }
    // what the player hears (PocketWarnings.h): a new game forgets what was told; the notices
    // again when the store may have changed them; the save problem's reason while a retry is told
    if (PocketWarnings::NewGame(bits)) said.newGame();
    if (PocketWarnings::MayChangeNotices(bits)) said.opened(info(), false);
    QString problem;
    if (PocketWarnings::Retrying(bits) || said.saveNote().wait == PocketWarnings::SaveWait::Retrying)
    {
        if (char* why = duo_pocket_save_problem(handle))
        {
            problem = QString::fromUtf8(why);
            duo_string_free(why);
        }
        if (problem.isEmpty() && testing) problem = testProblem;
    }
    said.framed(bits, problem);
    runClock();
    if (char* log = duo_pocket_take_log(handle))
    {
        // one "Duotone: pocket: ..." line each (test tools read them off stderr)
        for (const QString& line : QString::fromUtf8(log).split('\n'))
            fprintf(stderr, "Duotone: %s\n", line.toUtf8().constData());
        duo_string_free(log);
    }
}

PocketWarnings::Goes PocketKeeper::whereNow(NDS* nds) const
{
    if (!handle || !nds) return PocketWarnings::Goes::NoStore;
    DuoGameMemory mem = IronEngine::LinkMemory(nds);
    return PocketWarnings::GoesFrom(duo_pocket_where_now(handle, &mem));
}

void PocketKeeper::giveBackProps(NDS* nds, u8* wardrobe, size_t len, u32 party, bool on) const
{
    if (!handle || !nds) return;
    const DuoGameMemory mem = IronEngine::LinkMemory(nds);
    duo_dressing_give_back(wardrobe, len, &mem, party, handle, on);
}

QJsonObject PocketKeeper::pcHead(NDS* nds) const
{
    if (!handle || !nds) return {};
    DuoGameMemory mem = IronEngine::LinkMemory(nds);
    return DuoTakeJson(duo_pocket_pc_head(handle, &mem));
}

QJsonObject PocketKeeper::pcView(NDS* nds) const
{
    if (!handle || !nds) return {};
    DuoGameMemory mem = IronEngine::LinkMemory(nds);
    return DuoTakeJson(duo_pocket_view(handle, &mem));
}

std::vector<u8> PocketKeeper::memberRecord(NDS* nds, u32 member) const
{
    for (const auto& v : pcView(nds)["members"].toArray())
    {
        const QJsonObject o = v.toObject();
        if (u32(o["id"].toDouble()) == member) return RecordBytes(o["mon"].toString());
    }
    return {};
}

bool PocketKeeper::setMemberRecord(u32 member, const std::vector<u8>& record)
{
    return pcChange(SetChange(member, record))["ok"].toBool();
}

void PocketKeeper::memberSeen(NDS* nds, u32 member)
{
    for (const auto& v : pcView(nds)["members"].toArray())
    {
        const QJsonObject o = v.toObject();
        if (u32(o["id"].toDouble()) != member) continue;
        // (refused only while the store can't be written: the "!" stays)
        if (o.contains("unseen_from")) pcChange(SeenChange(member));
        return;
    }
}

QJsonObject PocketKeeper::SetChange(u32 member, const std::vector<u8>& record)
{
    return {{"do", "set"}, {"id", double(member)}, {"mon", RecordText(record)}};
}

QString PocketKeeper::RecordText(const std::vector<u8>& record)
{
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(record.data()), int(record.size())).toHex());
}

std::vector<u8> PocketKeeper::RecordBytes(const QString& text)
{
    const QByteArray b = QByteArray::fromHex(text.toLatin1());
    return std::vector<u8>(b.begin(), b.end());
}

QJsonObject PocketKeeper::SeenChange(u32 member)
{
    return {{"do", "seen"}, {"id", double(member)}};
}

QByteArray PocketKeeper::pcIsland() const
{
    if (!handle) return {};
    return DuoTake(duo_pocket_island_layout(handle));
}

QJsonObject PocketKeeper::pcChange(const QJsonObject& change)
{
    if (!handle) return {{"ok", false}, {"error", "no store open"}};
    const QByteArray request = QJsonDocument(change).toJson(QJsonDocument::Compact);
    char* answer = duo_pocket_pc(handle, request.constData(), IronEngine::LoadedEngine());
    if (!answer) return {{"ok", false}, {"error", DuoLastError()}};
    return DuoTakeJson(answer);
}

QString PocketKeeper::openIsland()
{
    const QJsonObject a = pcChange({{"do", "open_island"}, {"wall", DeviceSeconds()}, {"timer", qint64(SleepingTimerSeconds())}});
    if (a["ok"].toBool())
    {
        fprintf(stderr, "Duotone: pocket: the island is open\n");
        return {};
    }
    return a["error"].toString("refused");
}

QJsonObject PocketKeeper::factory() const
{
    if (!handle) return {};
    char* answer = duo_pocket_factory(handle, IronEngine::LoadedEngine());
    return answer ? DuoTakeJson(answer) : QJsonObject{};
}

QJsonObject PocketKeeper::materials() const
{
    if (!handle) return {};
    char* answer = duo_pocket_materials(handle);
    return answer ? DuoTakeJson(answer) : QJsonObject{};
}

QJsonObject PocketKeeper::away() const
{
    if (!handle) return {};
    char* answer = duo_pocket_away(handle);
    return answer ? DuoTakeJson(answer) : QJsonObject{};
}

void PocketKeeper::awaySeen()
{
    if (handle) duo_pocket_away_seen(handle);
}

QJsonObject PocketKeeper::recommend(const QJsonObject& asked) const
{
    if (!handle) return {};
    const QByteArray request = QJsonDocument(asked).toJson(QJsonDocument::Compact);
    char* answer = duo_pocket_recommend(handle, IronEngine::LoadedEngine(), request.constData());
    return answer ? DuoTakeJson(answer) : QJsonObject{};
}

bool PocketKeeper::fitTip() const
{
    return handle && duo_pocket_fit_tip(handle) == 1;
}

QByteArray PocketKeeper::walks() const
{
    if (!handle) return {};
    return DuoTake(duo_pocket_island_walks(handle, IronEngine::LoadedEngine()));
}

QJsonObject PocketKeeper::obstacle(int x, int z) const
{
    if (!handle || x < 0 || z < 0 || x > 0xFFFF || z > 0xFFFF) return {};
    char* answer = duo_pocket_obstacle(handle, IronEngine::LoadedEngine(), uint16_t(x), uint16_t(z));
    return answer ? DuoTakeJson(answer) : QJsonObject{};
}

bool PocketKeeper::play(int what)
{
    if (!handle || duo_pocket_play(handle, IronEngine::LoadedEngine(), what) < 0) return false;
    clockSteps++;
    return true;
}

void PocketKeeper::runClock()
{
    const u64 timer = SleepingTimerSeconds();
    if (clockAt != NoClock && timer < clockAt + 1) return;   // (once a second)
    const bool woke = clockAt == NoClock || timer > clockAt + WakeGapSeconds;
    clockAt = timer;
    duo_pocket_clock(handle, IronEngine::LoadedEngine(), DeviceSeconds(), timer, woke ? 1 : 0);
    clockSteps++;
}

void PocketKeeper::forgetGame()
{
    if (handle) duo_pocket_forget_game(handle);
}

QString PocketKeeper::badgesTest(int badges)
{
    if (!handle) return "no store open";
    if (duo_pocket_test_badges(handle, badges) == 0) return {};
    const char* e = duo_last_error();
    return e ? QString::fromUtf8(e) : QString("refused");
}

QString PocketKeeper::materialsTest(int material, int count)
{
    if (!handle) return "no store open";
    if (duo_pocket_test_materials(handle, material, count) == 0) return {};
    const char* e = duo_last_error();
    return e ? QString::fromUtf8(e) : QString("refused");
}

void PocketKeeper::linkTest(bool serve, long long roomCap)
{
    testServe = serve;
    testRoomCap = roomCap;
    applyTest();
}

void PocketKeeper::warnTest(u32 bits, const QStringList& notices, const QString& problem, int frames)
{
    said.injectNotices(notices);
    testBits = bits;
    testFrames = bits ? std::max(1, frames) : 0;
    testProblem = problem;
}

void PocketKeeper::applyTest()
{
    if (handle) duo_pocket_link_test(handle, testServe ? 1 : 0, testRoomCap);
}

void PocketKeeper::close()
{
    duo_pocket_free(handle);
    handle = nullptr;
    clockAt = NoClock;
    said.clear();
    testBits = 0;
    testFrames = 0;
    testProblem.clear();
}

void PocketKeeper::opened(const char* how, bool fresh)
{
    logOpened(how);
    said.opened(info(), fresh);
}

QJsonObject PocketKeeper::info() const
{
    return handle ? DuoTakeJson(duo_pocket_info(handle)) : QJsonObject{};
}

// One line for the log (and the debug report): where the store came from, and anything kept
// aside or refused, and the notices for the player (piece 4 shows them).
void PocketKeeper::logOpened(const char* how) const
{
    const QJsonObject i = info();
    QStringList notices;
    for (const auto& n : i["notices"].toArray()) notices << n.toString();
    fprintf(stderr, "Duotone: store file %s (%s): from %s, save %s, generation %u, %u Pokemon%s%s%s\n",
            i["files"].toObject()["pocket"].toString().toUtf8().constData(), how,
            i["from"].toString().toUtf8().constData(), i["save"].toString().toUtf8().constData(),
            unsigned(i["generation"].toDouble()), unsigned(i["pokemon"].toDouble()),
            i["kept"].toArray().isEmpty() ? "" : QString(", %1 file(s) kept aside").arg(i["kept"].toArray().size()).toUtf8().constData(),
            i["refused"].isString() ? (", writes refused: " + i["refused"].toString()).toUtf8().constData() : "",
            notices.isEmpty() ? "" : (", notices: " + notices.join(" ")).toUtf8().constData());
}
