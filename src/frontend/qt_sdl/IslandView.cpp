/*
    Duotone: the Pocket Dimension's island, drawn off-screen (GPL-3.0, same as melonDS):
    IslandView.h.
*/
#include "IslandView.h"

#include <algorithm>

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
    PocketIsland::Under under(const QJsonObject& pick, const PocketIsland::Ask& ask);

    std::shared_ptr<PocketIsland::Link> link;
    PocketIsland::Answer answer;
    DuoIsland* island = nullptr;    // the one drawn
    DuoIsland* next = nullptr;      // one loading from a newer layout
    int nextNumber = 0;
    int walksNumber = 0;            // the Ask's walks last given to the island drawn (0: none yet)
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
    walksNumber = 0;   // (a new island: the latest walks again)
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
    // where the carriers are, as the store runs them (review B1: no new layout for it)
    if (!ask.walks.isEmpty() && ask.walksNumber != walksNumber)
    {
        duo_island_walks(island, ask.walks.constData());
        walksNumber = ask.walksNumber;
    }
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
        const QJsonObject p = DuoTakeJson(duo_island_pick(island, t, want.width(), want.height(), float(ask.pickAt.x()) * s,
                                                          float(ask.pickAt.y()) * s, ask.moving));
        answer.picked = under(p, ask);
        answer.pickNumber = ask.pick;
    }
    // what is under the aim (a carried Pokemon's: the finger, or the pad's marker), each tick
    answer.aimed = ask.aiming;
    answer.under = {};
    if (ask.aiming)
    {
        const QJsonObject p = DuoTakeJson(duo_island_pick(island, t, want.width(), want.height(), float(ask.aimAt.x()) * s,
                                                          float(ask.aimAt.y()) * s, ask.moving));
        answer.under = under(p, ask);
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

// A ground point in the island's JSON ({place, at [x, z]}, or null: none)
static PlaceSpot GroundAt(const QJsonValue& v)
{
    const QJsonObject g = v.toObject();
    const QJsonArray at = g["at"].toArray();
    return at.size() == 2 ? PlaceSpot{g["place"].toInt(-1), at[0].toInt(), at[1].toInt()} : PlaceSpot{};
}

// A spot in the state's JSON ({place} beside {spot [x, z]})
static PlaceSpot SpotIn(const QJsonObject& v)
{
    const QJsonArray sp = v["spot"].toArray();
    return sp.size() == 2 ? PlaceSpot{v["place"].toInt(-1), sp[0].toInt(), sp[1].toInt()} : PlaceSpot{};
}

// A tile [x, z] of a pick's JSON ((-1, -1): null)
static QPoint TileAt(const QJsonValue& v)
{
    const QJsonArray a = v.toArray();
    return a.size() == 2 ? QPoint(a[0].toInt(), a[1].toInt()) : QPoint(-1, -1);
}

// duo_island_can_place's "why not", as the Under says it
static PocketIsland::Under::Fit FitNamed(const QString& why)
{
    using Fit = PocketIsland::Under::Fit;
    if (why == "covered") return Fit::Covered;
    if (why == "machine") return Fit::Machine;
    if (why == "building") return Fit::Building;
    return Fit::OffLand;
}

// What a pick ({member, own, tile, ground, obstacle, machine, node, land_tile}, duo_island_pick's) found, as
// `ask` wants it: for the carried Pokemon (its `moving`), the free ground nearest the point (none
// off the Places); for a machine being placed (its `placing`), where it would stand and whether it fits
PocketIsland::Under IslandGlView::under(const QJsonObject& pick, const PocketIsland::Ask& ask)
{
    PocketIsland::Under u;
    u.member = pick["member"].isDouble() ? qint64(pick["member"].toDouble()) : -1;
    u.own = pick["own"].toBool();
    u.obstacle = TileAt(pick["obstacle"].toObject()["tile"]);
    u.machine = pick["machine"].isDouble() ? qint64(pick["machine"].toDouble()) : -1;
    u.landTile = TileAt(pick["land_tile"]);
    u.node = TileAt(pick["node"]);
    const QJsonObject taken = pick["tile"].toObject()["taken"].toObject();
    u.house = taken["what"].toString() == "building" && taken["part"].toString() == "house";
    const PlaceSpot at = GroundAt(pick["ground"]);
    uint16_t out[2] = {0, 0};
    if (at.on() && duo_island_free_spot(island, at.place, at.x, at.z, ask.moving, out) == 0) u.spot = {at.place, out[0], out[1]};
    if (!ask.placing.isEmpty())
    {
        using Fit = PocketIsland::Under::Fit;
        u.fit = Fit::OffLand;
        if (u.landTile.x() >= 0)
        {
            u.corner = PocketIsland::CornerFor(u.landTile, ask.placing);
            const int fits = duo_island_can_place(island, u.corner.x(), u.corner.y(), ask.placing.width(), ask.placing.height(),
                                                  int(ask.placingMoved));
            u.fit = fits == 0 ? Fit::Yes : fits == 1 ? FitNamed(QString::fromUtf8(duo_last_error())) : Fit::NotAsked;
        }
    }
    return u;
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
        const QJsonArray foot = m["foot"].toArray();
        PocketIsland::OnScreen on{quint32(m["id"].toDouble()), m["place"].toInt(), {}, SpotIn(m),
                                  QPointF(foot.at(0).toDouble(), foot.at(1).toDouble())};
        if (rectOf(m, on.rect)) answer.members.push_back(on);
    }
    answer.autoSpots.clear();
    for (const auto& v : o["auto"].toArray())
        answer.autoSpots.push_back({quint32(v.toObject()["id"].toDouble()), SpotIn(v.toObject())});
    auto ids = [&o](const char* key, auto id) {
        std::vector<quint32> out;
        for (const auto& v : o[key].toArray()) out.push_back(id(v));
        return out;
    };
    answer.selected = ids("selected", [](const QJsonValue& v) { return quint32(v.toDouble()); });
    answer.poofs = ids("poofs", [](const QJsonValue& v) { return quint32(v.toObject()["id"].toDouble()); });
    answer.swap = ids("swap", [](const QJsonValue& v) { return quint32(v.toDouble()); });
    answer.marker = GroundAt(o["marker"]);
    answer.places.clear();
    for (const auto& v : o["places"].toArray())
    {
        const QJsonObject pl = v.toObject();
        PocketIsland::PlaceShown shown{pl["place"].toInt(), {}, {}};
        // (its house's box, when on the picture: 4c-3b, the Crate Terminal's tap)
        const QJsonArray house = pl["house"].toArray();
        if (house.size() == 4)
            shown.house = QRectF(house[0].toDouble() / s, house[1].toDouble() / s, house[2].toDouble() / s, house[3].toDouble() / s);
        if (rectOf(pl, shown.rect)) answer.places.push_back(shown);
    }
    answer.machines.clear();
    for (const auto& v : o["machines"].toArray())
    {
        const QJsonObject m = v.toObject();
        PocketIsland::MachineShown shown{qint64(m["id"].toDouble()), {}};
        if (rectOf(m, shown.rect)) answer.machines.push_back(shown);
    }
}
}

namespace PocketIsland
{
Link::~Link()
{
    duo_rom_lease_drop(rom);   // (any thread: the island keeps its own share while it builds)
}

QPoint CornerFor(QPoint tile, QSize size)
{
    return QPoint(std::max(0, tile.x() - (size.width() - 1) / 2), std::max(0, tile.y() - (size.height() - 1) / 2));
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
