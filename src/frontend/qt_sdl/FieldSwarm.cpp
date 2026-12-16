/*
    Duotone: Unown streaming round a boss and its ruin (GPL-3.0, same as melonDS). FieldSwarm.h.
*/
#include "FieldSwarm.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLineF>
#include <algorithm>
#include <cmath>

#include "DsRam.h"
#include "DuoPaint.h"
#include "FieldPlace.h"
#include "IronDebug.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "RouteDex.h"
#include "UnownFlock.h"

using namespace melonDS;

namespace
{
const char* SwarmFile = "duo/swarms.json";   // (Duotone's tools/data/area_swarms.py SWARM_FILE)

// A Unown's height on screen against a person's (FieldPlace::BodyPx for a 32-pixel walking
// sprite): its 32-pixel frame at this share
const double UnownScale = 0.8;
// the boss's ring is an ellipse, flatter across the camera's view (a vortex seen from above)
const double DepthSquash = 0.85;
// beyond the top screen by this many DS pixels a Unown isn't drawn
const float Margin = 24;

// A ring's Unown fly in streams: ribbons of Unown one behind another along the same tilted orbit
// (a swarm streaming round, not a cloud of dots). Each stream has its own speed, radius and tilt.
const int BossStreams = 5, PillarStreams = 2;
// the angle between one Unown and the next in a stream (rad), and how far each strays from it
const double StreamGap = 0.17, StreamJitter = 0.05;

struct Stream
{
    double angle0, speed, radius, tilt, tiltPhase;
};

Stream StreamOf(int ring, int k)
{
    DuoPaint::Rng r{0xC2B2AE3D27D4EB4FULL ^ (unsigned long long)(ring * 97531u + k * 2246822519u)};
    Stream s;
    s.angle0 = r(0, 2 * M_PI);
    s.speed = r(0.6, 1.0) * ((ring + k) & 1 ? -1 : 1);   // rad / s; neighbouring streams cross each other
    s.radius = r(0.75, 1.25);
    s.tilt = r(0.2, 0.7);   // rises and falls over a lap (tiles): the orbit leans, as in a vortex
    s.tiltPhase = r(0, 2 * M_PI);
    return s;
}

}

FieldSwarm::Flyer FieldSwarm::FlyerOf(int ring, int i, int streams)
{
    const int k = i % streams, at = i / streams;
    const Stream st = StreamOf(ring, k);
    DuoPaint::Rng r{0x9E3779B97F4A7C15ULL ^ (unsigned long long)(ring * 1315423911u + i * 2654435761u)};
    FieldSwarm::Flyer f;
    f.angle0 = st.angle0 - (st.speed > 0 ? 1 : -1) * at * StreamGap + r(-StreamJitter, StreamJitter);
    f.speed = st.speed;
    f.radius = st.radius * r(0.94, 1.06);
    f.lift = r(-0.15, 0.25);
    f.tilt = st.tilt;
    f.tiltPhase = st.tiltPhase;
    f.bobAmp = r(0.04, 0.1);
    f.bobHz = r(0.8, 1.4);
    f.bobPhase = r(0, 2 * M_PI);
    f.letter = int(r(0, 1000));
    f.beat = int(r(0, 360));
    return f;
}

namespace
{
// one Unown as painted (sorted back to front)
struct Drawn
{
    double depth;
    QPointF at;
    qreal h;
    int letter, beat;
    UnownFlock::Look look;
    double alpha;
};
}

void FieldSwarm::readFile(NDS* nds)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    const u8* rom = cart ? cart->GetROM() : nullptr;
    if (rom == readRom) return;
    readRom = rom;
    zones.clear();
    if (!rom) return;
    u32 len = 0;
    const u8* f = PokeSprite::RomFile(rom, cart->GetROMLength(), SwarmFile, len);
    if (!f) return;   // (a ROM without swarms: a vanilla game, an older Duotone)
    const QJsonObject all = QJsonDocument::fromJson(QByteArray((const char*)f, int(len))).object()["zones"].toObject();
    for (auto it = all.begin(); it != all.end(); ++it)
    {
        const QJsonObject z = it.value().toObject();
        Zone out;
        out.goneFlag = u32(z["gone_flag"].toInt());
        for (const QJsonValue v : z["files"].toArray()) out.files.push_back(v.toInt());
        for (const QJsonValue v : z["rings"].toArray())
        {
            const QJsonObject r = v.toObject();
            Ring ring;
            ring.x = float(r["x"].toDouble());
            ring.z = float(r["z"].toDouble());
            ring.h = float(r["h"].toDouble());
            ring.radius = float(r["radius"].toDouble(1));
            ring.lift = float(r["lift"].toDouble(1));
            ring.boss = r["boss"].toBool();
            const int count = std::clamp(r["count"].toInt(), 0, 200);
            for (int i = 0; i < count; i++)
                ring.flyers.push_back(FlyerOf(int(out.rings.size()), i, ring.boss ? BossStreams : PillarStreams));
            out.rings.push_back(ring);
        }
        zones[it.key().toInt()] = std::move(out);
    }
    IronDebug::Event(0, "field", "swarms: %d zone(s) from %s", int(zones.size()), SwarmFile);
}

void FieldSwarm::frame(const AppFrame& f)
{
    readFile(f.nds);
    const bool was = active;
    active = false;
    const u32 ps = f.game.field ? routeDex.playerState(f.nds) : 0;
    const u32 ew = EventWork(f.nds, ps);
    zone = -1;   // (off the map: no zone)
    if (ew && !zones.empty())
    {
        zone = Rd16(f.nds, ps);   // (the player state's first u16: the zone)
        auto it = zones.find(zone);
        if (it != zones.end())
        {
            const Zone& z = it->second;
            const bool gone = z.goneFlag && StoryFlag(f.nds, ew, z.goneFlag);
            if (!gone && PlayerPlace(f.nds, ps, px, pz, ph))
            {
                if (auto* cart = f.nds->NDSCartSlot.GetCart()) flock.load(cart->GetROM(), cart->GetROMLength(), z.files);
                active = flock.ready();
                view = host.topViewGiven();
            }
        }
    }
    // the swarm's own clock
    const qint64 now = host.clock().nowMs();
    swarmMs += std::clamp<double>(double(now - lastMs), 0, 100);
    lastMs = now;
    if (active != was) ver++;
}

void FieldSwarm::paint(QPainter& p, const AppView& v)
{
    drawnCount = 0;
    if (!active || !v.topScreenShown) return;
    auto it = zones.find(zone);
    if (it == zones.end()) return;
    const qreal dsW = QLineF(v.topScreen.map(QPointF(0, 0)), v.topScreen.map(QPointF(256, 0))).length();
    const qreal dsH = QLineF(v.topScreen.map(QPointF(0, 0)), v.topScreen.map(QPointF(0, 192))).length();
    if (dsW <= 0 || dsH <= 0) return;
    const qreal perPx = dsH / 192.0;   // window pixels per DS pixel
    const double t = swarmMs / 1000.0;
    std::vector<Drawn> all;
    const std::vector<Ring>& rings = it->second.rings;
    for (const Ring& r : rings)
    {
        for (const Flyer& fl : r.flyers)
        {
            const double a = fl.angle0 + fl.speed * t;
            const double rad = r.radius * fl.radius;
            const double s = std::sin(a), c = std::cos(a);
            const double wx = r.x + rad * c, wz = r.z + rad * s * (r.boss ? DepthSquash : 1.0);
            const double wh = r.h + r.lift + fl.lift + fl.tilt * std::sin(a + fl.tiltPhase) + fl.bobAmp * std::sin(2 * M_PI * fl.bobHz * t + fl.bobPhase);
            float x = 0, y = 0, size = 0;
            FieldPlace::Place(float(wx - px), float(wz - pz), float(wh - ph), view, x, y, size);
            if (x < -Margin || x > 256 + Margin || y < -Margin || y > 192 + Margin || size <= 0) continue;
            Drawn d;
            d.depth = wz;   // (south = nearer the camera: drawn later)
            d.at = v.topScreen.map(QPointF(x, y));
            d.h = size * (32.0 / FieldPlace::BodyPx) * UnownScale * perPx * (0.85 + 0.3 * std::max(0.0, s));
            d.letter = fl.letter;
            d.beat = fl.beat;
            d.look = s > 0.3 ? UnownFlock::Near : s < -0.3 ? UnownFlock::Far : UnownFlock::Mid;
            d.alpha = d.look == UnownFlock::Near ? 0.95 : d.look == UnownFlock::Mid ? 0.8 : 0.4;
            all.push_back(d);
        }
    }
    std::sort(all.begin(), all.end(), [](const Drawn& a, const Drawn& b) { return a.depth < b.depth; });
    for (const Drawn& d : all) flock.paint(p, d.at, d.h, d.letter, d.look, qint64(swarmMs), d.beat, d.alpha);
    drawnCount = int(all.size());
}

QJsonObject FieldSwarm::state() const
{
    QJsonObject o;
    o["active"] = active;
    o["zone"] = zone;
    o["zones"] = int(zones.size());
    o["letters"] = flock.count();
    o["drawn"] = drawnCount;
    int unown = 0;
    if (auto it = zones.find(zone); it != zones.end())
        for (const Ring& r : it->second.rings) unown += int(r.flyers.size());
    o["unown"] = unown;
    return o;
}
