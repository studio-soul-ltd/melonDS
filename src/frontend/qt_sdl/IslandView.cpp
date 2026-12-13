/*
    Duotone: the Pocket Dimension's island, drawn off-screen (GPL-3.0, same as melonDS):
    IslandView.h.
*/
#include "IslandView.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "DuoStrings.h"
#include "OffscreenView.h"
#include "Platform.h"

namespace
{
using melonDS::Platform::Log;
using melonDS::Platform::LogLevel;

// Where the camera was (duo_island_state's "camera"), to put it back on an island built again
struct Look
{
    float x = 0, z = 0, zoom = 0;
};

// The island's renderer (OffscreenView.h: its own context, the timer, the end). Lives until the
// page asks it to stop (or it fails).
class IslandGlView : public OffscreenView
{
public:
    explicit IslandGlView(std::shared_ptr<PocketIsland::Link> link) : OffscreenView("Island"), link(std::move(link)) { clock.start(); }
    ~IslandGlView() override { releaseQuietly(); }

private:
    void tick() override;
    bool holds() const override { return island || next; }
    void freeGpu() override { duo_island_gl_free(island); }
    void loseGpu() override { duo_island_gl_lost(island); }
    void freeHandles() override;
    void fail(const QString& why);
    void publish();
    // the island built from a new layout: loading, then in place of the old one (its camera kept,
    // as it is at `size`)
    void loadNext(const PocketIsland::Ask& ask);
    bool takeNext(QSize size);
    void readState(float t, QSize size);
    PocketIsland::Ground freeSpot(const QJsonValue& ground, qint64 moving);

    std::shared_ptr<PocketIsland::Link> link;
    PocketIsland::Answer answer;
    DuoIsland* island = nullptr;    // the one drawn
    DuoIsland* next = nullptr;      // one loading from a newer layout
    int nextNumber = 0;
    QElapsedTimer clock;
    QString lastDrawError;
};

void IslandGlView::freeHandles()
{
    // (each free waits for its loading thread: at most the stage it is in)
    duo_island_free(next);
    duo_island_free(island);
    next = island = nullptr;
    Log(LogLevel::Info, "Island: freed\n");
}

void IslandGlView::publish()
{
    QMutexLocker g(&link->lock);
    link->answer = answer;
}

void IslandGlView::fail(const QString& why)
{
    Log(LogLevel::Error, "Island: %s\n", why.toUtf8().constData());
    answer.status = PocketIsland::Status::Failed;
    answer.error = why;
    publish();
}

void IslandGlView::loadNext(const PocketIsland::Ask& ask)
{
    duo_island_free(next);   // (a newer layout came before it finished: that one is out of date)
    next = duo_island_load(link->rom, ask.layout.constData(), nullptr, link->shaderDir.toUtf8().constData());
    nextNumber = ask.layoutNumber;
    if (!next) Log(LogLevel::Error, "Island: layout %d refused: %s\n", nextNumber, DuoLastError().toUtf8().constData());
    else Log(LogLevel::Info, "Island: building layout %d\n", nextNumber);
}

// The island loading from a newer layout, once it has loaded, in place of the one drawn (the GL
// context current: the old one's GPU side is freed), with the old one's camera at `size`. False
// while there is nothing to draw yet.
bool IslandGlView::takeNext(QSize size)
{
    if (!next) return island != nullptr;
    const int status = duo_island_status(next);
    if (status == 0)
    {
        if (!island) answer.progress = duo_island_progress(next);
        return island != nullptr;
    }
    if (status < 0)
    {
        const QString why = QString::fromUtf8(DuoTake(duo_island_error(next)));
        duo_island_free(next);
        next = nullptr;
        if (!island) { fail("loading: " + why); return false; }
        Log(LogLevel::Error, "Island: layout %d didn't build (the last one stays): %s\n", nextNumber, why.toUtf8().constData());
        return true;
    }
    Log(LogLevel::Info, "Island: layout %d built: %s\n", nextNumber, DuoTake(duo_island_info(next)).constData());
    if (island)
    {
        // the camera as it is, put on the island replacing this one
        const QJsonObject cam = DuoTakeJson(duo_island_state(island, 0, size.width(), size.height()))["camera"].toObject();
        const QJsonArray at = cam["target"].toArray();
        if (at.size() == 2) duo_island_look(next, size.width(), size.height(), float(at[0].toDouble()), float(at[1].toDouble()), float(cam["zoom"].toDouble()));
        if (gpuReady) duo_island_gl_free(island);
        duo_island_free(island);
    }
    island = next;
    next = nullptr;
    gpuReady = false;
    answer.layoutNumber = nextNumber;
    answer.status = PocketIsland::Status::Ready;
    answer.progress = 100;
    return true;
}

void IslandGlView::tick()
{
    PocketIsland::Ask ask;
    {
        QMutexLocker g(&link->lock);
        ask = link->ask;
        link->ask.pan = QPointF();
        link->ask.zooms.clear();
        link->ask.whole = false;   // (a pick stays asked till it is answered)
    }
    if (ask.stop || answer.status == PocketIsland::Status::Failed) { finish(); return; }
    if (!ask.layout.isEmpty() && ask.layoutNumber != answer.layoutNumber && ask.layoutNumber != nextNumber) loadNext(ask);
    if (ask.pixels.isEmpty() || (!island && !next)) { publish(); return; }   // nothing painted yet, or nothing to draw
    bool noGl = false;
    if (!contextReady(answer.gl, noGl))
    {
        if (noGl) fail("no OpenGL context for the island");
        return;
    }
    const QSize want = drawSize(ask.pixels, 0);
    if (!takeNext(want)) { gl.done(); publish(); return; }
    if (!gpuReady)
    {
        if (duo_island_gl_init(island, OffscreenGl::Loader, gl.context()) != 0)
        {
            gl.done();
            fail("the island's upload: " + DuoLastError());
            return;
        }
        gpuReady = true;
        Log(LogLevel::Info, "Island: OpenGL %s, ready\n", answer.gl.toUtf8().constData());
    }

    // the gestures, in the picture's pixels
    const float s = sharp.scale;
    if (ask.whole) duo_island_whole(island, want.width(), want.height());
    if (!ask.pan.isNull()) duo_island_pan(island, want.width(), want.height(), float(ask.pan.x()) * s, float(ask.pan.y()) * s);
    for (const PocketIsland::Zoom& z : ask.zooms)
        duo_island_zoom(island, want.width(), want.height(), z.factor, float(z.at.x()) * s, float(z.at.y()) * s);

    // (each tick: the island keeps it, and only changes what it draws when it differs)
    duo_island_fade(island, ask.faded.data(), ask.faded.size());
    answer.faded = ask.faded;
    duo_island_select(island, ask.selected.data(), ask.selected.size());
    duo_island_swap(island, ask.swap.data(), ask.swap.size());
    duo_island_marker(island, ask.marker.place, ask.marker.x, ask.marker.z);
    // (a poof stays asked till it reaches the island drawn here: the page asks once this island
    // shows the Pokemon where it landed)
    if (ask.poof != 0 && ask.poof != answer.poofNumber)
    {
        duo_island_poof(island, ask.poofId);
        answer.poofNumber = ask.poof;
    }

    const float t = float(clock.elapsed()) / 1000.f;
    if (ask.pick != 0 && ask.pick != answer.pickNumber)
    {
        const QJsonObject p = DuoTakeJson(duo_island_pick(island, t, want.width(), want.height(), float(ask.pickAt.x()) * s, float(ask.pickAt.y()) * s, ask.moving));
        answer.picked = p["member"].isDouble() ? qint64(p["member"].toDouble()) : -1;
        const QJsonValue tile = p["tile"];
        answer.pickedPlace = tile.isObject() ? tile.toObject()["place"].toInt(-1) : -1;
        answer.pickedSpot = freeSpot(p["ground"], ask.moving);
        answer.pickNumber = ask.pick;
    }
    // what is under the aim (a carried Pokemon's: the finger, or the pad's marker), each tick
    answer.aimed = ask.aiming;
    answer.under = {};
    if (ask.aiming)
    {
        const QJsonObject p = DuoTakeJson(duo_island_pick(island, t, want.width(), want.height(), float(ask.aimAt.x()) * s, float(ask.aimAt.y()) * s, ask.moving));
        answer.under.member = p["member"].isDouble() ? qint64(p["member"].toDouble()) : -1;
        answer.under.spot = freeSpot(p["ground"], ask.moving);
    }

    QElapsedTimer draw;
    draw.start();
    gl.bind(want);
    if (duo_island_draw(island, t, want.width(), want.height()) != 0)
    {
        const QString e = DuoLastError();
        if (e != lastDrawError) Log(LogLevel::Warn, "Island: draw: %s\n", e.toUtf8().constData());
        lastDrawError = e;
    }
    answer.image = gl.readBack();
    answer.pixels = ask.pixels;
    gl.done();
    const double ms = draw.nsecsElapsed() / 1.0e6;
    answer.drawMs = answer.frames ? answer.drawMs + (ms - answer.drawMs) * 0.1 : ms;
    answer.frames++;
    readState(t, want);
    publish();
}

// The free ground nearest a pick's `ground` ({place, at [x, z]}, or null) for the Pokemon `moving`
// (its store id, -1: not on the island): none when off the Places
PocketIsland::Ground IslandGlView::freeSpot(const QJsonValue& ground, qint64 moving)
{
    if (!ground.isObject()) return {};
    const QJsonObject g = ground.toObject();
    const QJsonArray at = g["at"].toArray();
    const int place = g["place"].toInt(-1);
    uint16_t out[2] = {0, 0};
    if (place < 0 || at.size() != 2 || duo_island_free_spot(island, place, at[0].toInt(), at[1].toInt(), moving, out) != 0) return {};
    return {place, out[0], out[1]};
}

// A spot in the state's JSON ({place} beside {spot [x, z]})
static PocketIsland::Ground GroundOf(const QJsonObject& v)
{
    const QJsonArray sp = v["spot"].toArray();
    return sp.size() == 2 ? PocketIsland::Ground{v["place"].toInt(-1), sp[0].toInt(), sp[1].toInt()} : PocketIsland::Ground{};
}

// The Pokemon on the picture and the camera (duo_engine.h's state JSON), in the page's pixels
void IslandGlView::readState(float t, QSize size)
{
    const QJsonObject o = DuoTakeJson(duo_island_state(island, t, size.width(), size.height()));
    const QJsonObject cam = o["camera"].toObject();
    answer.zoom = float(cam["zoom"].toDouble());
    answer.zoomMin = float(cam["zoom_min"].toDouble());
    answer.zoomMax = float(cam["zoom_max"].toDouble());
    const double s = sharp.scale;
    auto rectOf = [s](const QJsonObject& v, QRectF& out) {
        const QJsonArray r = v["rect"].toArray();
        if (r.size() != 4) return false;
        out = QRectF(r[0].toDouble() / s, r[1].toDouble() / s, r[2].toDouble() / s, r[3].toDouble() / s);
        return true;
    };
    answer.members.clear();
    for (const auto& v : o["members"].toArray())
    {
        const QJsonObject m = v.toObject();
        PocketIsland::OnScreen on{quint32(m["id"].toDouble()), m["place"].toInt(), {}, GroundOf(m)};
        if (rectOf(m, on.rect)) answer.members.push_back(on);
    }
    answer.autoSpots.clear();
    answer.autoIds.clear();
    for (const auto& v : o["auto"].toArray())
    {
        answer.autoIds.push_back(quint32(v.toObject()["id"].toDouble()));
        answer.autoSpots.push_back(GroundOf(v.toObject()));
    }
    auto ids = [&o](const char* key, auto id) {
        std::vector<quint32> out;
        for (const auto& v : o[key].toArray()) out.push_back(id(v));
        return out;
    };
    answer.selected = ids("selected", [](const QJsonValue& v) { return quint32(v.toDouble()); });
    answer.poofs = ids("poofs", [](const QJsonValue& v) { return quint32(v.toObject()["id"].toDouble()); });
    answer.swap = ids("swap", [](const QJsonValue& v) { return quint32(v.toDouble()); });
    const QJsonObject marker = o["marker"].toObject();   // ({place, at [x, z]}: a ground point)
    const QJsonArray markerAt = marker["at"].toArray();
    answer.marker = markerAt.size() == 2 ? PocketIsland::Ground{marker["place"].toInt(-1), markerAt[0].toInt(), markerAt[1].toInt()}
                                         : PocketIsland::Ground{};
    answer.places.clear();
    for (const auto& v : o["places"].toArray())
    {
        const QJsonObject pl = v.toObject();
        PocketIsland::PlaceShown shown{pl["place"].toInt(), {}};
        if (rectOf(pl, shown.rect)) answer.places.push_back(shown);
    }
}
}

namespace PocketIsland
{
Link::~Link()
{
    duo_rom_lease_drop(rom);   // (any thread: the island keeps its own share while it builds)
}

const char* Name(Status s)
{
    return s == Status::Ready ? "ready" : s == Status::Failed ? "failed" : "loading";
}

void Start(const std::shared_ptr<Link>& link)
{
    // made on the GUI thread (a context belongs to the thread that made it)
    QMetaObject::invokeMethod(qApp, [link]() { new IslandGlView(link); }, Qt::QueuedConnection);
}
}
