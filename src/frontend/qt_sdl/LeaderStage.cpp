#include "LeaderStage.h"

#include <algorithm>
#include <cmath>

#include <QMutexLocker>

#include "CartLease.h"
#include "PlacePicture.h"

namespace
{
// Where a Leader stands: the zone, their tile, the floor's height there (tiles), and the story flags that are set in
// the moment before the battle (who isn't there yet)
struct Spot
{
    unsigned trainer;
    int zone;
    float x, z, floor, phoneFloor;
    std::vector<quint16> flags;
    float down = -1.5f, fov = 45, phoneLift = 0, phoneFov = 45;
    LeaderStage::Look look;
};
constexpr float Away = 13.4f, Up = 4.6f;   // the camera's distance and height over the floor

const std::vector<Spot>& Spots()
{
    static const std::vector<Spot> spots = {
        {157, 502, 8, 3, 0, 0, {0x2D1}, -1.5f, 45, 0, 45,
         {"leader.roxie", 1, {0xFFF8D0FF, 0xFF380848}, {0xFFE8A0F8, 0xFF200830}, 0xFFF0D8F8, 0xFFE898F8, 0xFF902CA8, 0xFF6A1A80}},
    };
    return spots;
}

const Spot* SpotOf(unsigned trainer)
{
    for (const Spot& s : Spots()) if (s.trainer == trainer) return &s;
    return nullptr;
}

// between the film's marks: slow at both ends
double Ease(double k) { k = std::clamp(k, 0.0, 1.0); return k * k * (3 - 2 * k); }
}

const LeaderStage::Look& LeaderStage::LookOf(unsigned trainer)
{
    static const Look plain = {nullptr, -1, {0xFFD8E0F8, 0xFF101420}, {0xFFC0C8E0, 0xFF0C0E18}, 0xFFF8D8D8, 0xFFF08080, 0xFFA01818, 0xFF801010};
    const Spot* s = SpotOf(trainer);
    return s ? s->look : plain;
}

void LeaderStage::open(CartLease* cart, melonDS::NDS* nds, unsigned who, const QString& shaderDir)
{
    close();
    opened = true;
    trainer = who;
    startedMs = -1;
    clock.start();
    const Spot* s = SpotOf(who);
    DuoRomLease* rom = s && cart ? cart->share(nds) : nullptr;
    if (!rom) return;
    link = std::make_shared<PlacePicture::Link>(rom, shaderDir, PlacePicture::Where{s->zone, 0, {}, s->flags});
    PlacePicture::Start(link);
}

void LeaderStage::close()
{
    opened = false;
    if (!link) return;
    {
        QMutexLocker g(&link->lock);
        link->ask.stop = true;
    }
    link.reset();
}

PlacePicture::Answer LeaderStage::answer() const
{
    if (!link) { PlacePicture::Answer none; none.status = PlacePicture::Status::Failed; return none; }
    QMutexLocker g(&link->lock);
    return link->answer;
}

double LeaderStage::seconds() const
{
    if (startedMs < 0)
    {
        if (answer().status == PlacePicture::Status::Loading && clock.elapsed() < WaitMs) return 0;
        startedMs = clock.elapsed();
    }
    return double(clock.elapsed() - startedMs) / 1000;
}

qreal LeaderStage::away() const
{
    if (!opened) return 0;
    const double k = std::clamp((seconds() - WindowAt) / WindowFor, 0.0, 1.0);
    return std::pow(1 - k, 3);
}

PlacePicture::Camera LeaderStage::camera(bool phone, double at) const
{
    const Spot& s = *SpotOf(trainer);
    const float x = s.x + 0.4f, floor = phone ? s.phoneFloor : s.floor;
    // At rest: the Leader in the strip over the window. The sway: half a tile to each side in 7.5 seconds
    const float sway = 0.5f * float(std::sin(std::max(0.0, at - 2.5) * 2 * M_PI / 7.5));
    const std::array<float, 3> eye = {x + sway, floor + Up, s.z + Away - (phone ? 0.8f : 0)};
    const std::array<float, 3> look = {x + sway * 0.4f, floor + s.down + (phone ? 0.2f + s.phoneLift : 0), s.z + 1};
    // Alone: higher, the Leader in the middle of the picture; then, from 1.1 to 2.5 seconds, down to rest
    const std::array<float, 3> highEye = {x, floor + 6.0f - 0.5f * float(std::min(at, 1.1) / 1.1), s.z + Away + 2.8f - 1.4f * float(std::min(at, 1.1) / 1.1)};
    const std::array<float, 3> highLook = {x, floor + 2.0f, s.z + 1};
    const float k = float(Ease((at - 1.1) / 1.4));
    PlacePicture::Camera c;
    for (int i = 0; i < 3; i++)
    {
        c.eye[i] = highEye[i] + (eye[i] - highEye[i]) * k;
        c.look[i] = highLook[i] + (look[i] - highLook[i]) * k;
    }
    c.fov = phone ? s.phoneFov : s.fov;
    return c;
}

QImage LeaderStage::picture(QSize pixels, bool phone, bool ask)
{
    if (!link) return {};
    const double at = seconds();
    QMutexLocker g(&link->lock);
    if (ask)
    {
        link->ask.pixels = pixels;
        link->ask.seconds = float(at);
        link->ask.camera = camera(phone, at);
    }
    return link->answer.image;
}

QJsonObject LeaderStage::state() const
{
    const PlacePicture::Answer a = answer();
    return {{"place", link ? PlacePicture::Name(a.status) : "none"}, {"error", a.error}, {"gl", a.gl}, {"pictures", a.pictures},
            {"draw_ms", a.drawMs}, {"drawn", QString("%1x%2").arg(a.drawn.width()).arg(a.drawn.height())}, {"settled", settled()}};
}
