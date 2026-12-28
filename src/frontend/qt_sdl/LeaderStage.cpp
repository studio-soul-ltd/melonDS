#include "LeaderStage.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <QJsonArray>
#include <QMutexLocker>

#include "CartLease.h"
#include "DsRam.h"
#include "IronWorld.h"
#include "NDS.h"
#include "PlacePicture.h"
#include "RouteDex.h"

namespace
{
// Where a Leader stands, and the story flags that are set in the moment before the battle (who isn't there yet)
struct Spot
{
    unsigned trainer;
    int zone;
    std::vector<quint16> flags;
    LeaderStage::Shot shot;
    LeaderStage::Look look;
};

const std::vector<Spot>& Spots()
{
    static const std::vector<Spot> spots = {
        {156, 489, {}, {15, 2, 1},
         {"leader.cheren", 0, {0xFFFFE8C0, 0xFF3A2008}, {0xFFE8F0E0, 0xFF0A2018}, 0xFFE8E8E8, 0xFFF0F0E0, 0xFF7A7A68, 0xFF5C5C4C}},
        {157, 502, {0x2D1}, {8, 3, 0},
         {"leader.roxie", 1, {0xFFF8D0FF, 0xFF380848}, {0xFFE8A0F8, 0xFF200830}, 0xFFF0D8F8, 0xFFE898F8, 0xFF902CA8, 0xFF6A1A80}},
        {154, 488, {}, {15, 10, -0.9f},
         {"leader.burgh", 2, {0xFFF0FFC0, 0xFF283C04}, {0xFFC8E880, 0xFF142008}, 0xFFECF8D0, 0xFFD0EC70, 0xFF6A9420, 0xFF4C7010}},
        {153, 63, {}, {15, 4, 5.1f},
         {"leader.elesa", 3, {0xFFFFF8C0, 0xFF584000}, {0xFFF8E060, 0xFF282000}, 0xFFFFF4C0, 0xFFFFF090, 0xFFA88408, 0xFF7C5E00}},
        {158, 97, {}, {46, 17, -0.9f},
         {"leader.clay", 4, {0xFFFFE0A8, 0xFF402000}, {0xFFF0C078, 0xFF201008}, 0xFFF8E4C0, 0xFFF0C070, 0xFF9A6428, 0xFF744614}},
        {155, 108, {}, {11, 2, -2.4f},
         {"leader.skyla", 5, {0xFFFFFFFF, 0xFF104070}, {0xFFE0F4FF, 0xFF103860}, 0xFFE8F4FF, 0xFFD8F0FF, 0xFF5068B0, 0xFF384C90}},
        {159, 121, {}, {15, 13, 59.55f, -2.6f, 45, 0.45f, 45},
         {"leader.drayden", 6, {0xFFE0DCFF, 0xFF141040}, {0xFFB8B4F8, 0xFF080A20}, 0xFFE0DCFF, 0xFFB0A8F8, 0xFF5040B8, 0xFF382A90}},
        {160, 473, {}, {16, 5, -0.9f, -0.64f, 32, 0.42f, 28},
         {"leader.marlon", 7, {0xFFE0FBFF, 0xFF043C60}, {0xFFA8ECFF, 0xFF042040}, 0xFFD8F4FF, 0xFFA0F0F8, 0xFF187C98, 0xFF0C5C78}},
    };
    return spots;
}

const Spot* SpotOf(unsigned trainer)
{
    for (const Spot& s : Spots()) if (s.trainer == trainer) return &s;
    return nullptr;
}

// A computer may draw it this much finer than the window, for smooth edges; a phone starts at its window's own
// size, not at the million pixels other views begin with there (Sharpness.h): the picture is this whole page
constexpr double Finest = 2;

// between the film's marks: slow at both ends
double Ease(double k) { k = std::clamp(k, 0.0, 1.0); return k * k * (3 - 2 * k); }

// Which place it is, in the game's season and at its clock's hour (an open page can be drawn without a game: spring, midday)
PlacePicture::Where Now(melonDS::NDS* nds, melonDS::u32 playerState, int zone)
{
    PlacePicture::Where where{zone};
    if (!playerState) return where;
    int year, month, day, hour, minute, second;
    nds->RTC.GetDateTime(year, month, day, hour, minute, second);
    where.hour = std::clamp(hour, 0, 23);
    where.season = Rd8(nds, GameRam::GameDataOf(playerState) + 0x1C8) & 3;
    return where;
}

// The place round the player, as the game has it at this moment
PlacePicture::Where Here(melonDS::NDS* nds, melonDS::u32 playerState, unsigned trainer, int visitor)
{
    float x = 0, z = 0, height = 0;
    PlayerPlace(nds, playerState, x, z, height);
    static constexpr int Facings[4] = {0, 2, 1, 3};   // the game's quarter turns: up, left, down, right
    const int facing = Facings[(Rd16(nds, playerState + 0x18) + 0x2000) >> 14 & 3];
    PlacePicture::Where here = Now(nds, playerState, Rd16(nds, playerState));
    here.meeting = PlacePicture::Meeting{int(std::floor(x)), int(std::floor(z)), facing, int(trainer), visitor};
    if (const melonDS::u32 work = EventWork(nds, playerState))
        for (int f = 0; f < RouteDex::FlagBytes * 8; f++) if (StoryFlag(nds, work, f)) here.flags.push_back(quint16(f));
    return here;
}

// The camera on somebody it isn't set up for by hand. However steeply it has to look, they stand in the picture
// where the Leaders do: their feet this far over its middle
LeaderStage::Shot ShotOf(const PlacePicture::Subject& s)
{
    constexpr float FeetOverMiddle = 7.25f * float(M_PI) / 180;
    LeaderStage::Shot shot{s.x, s.z, s.floor};
    shot.away = s.away;
    shot.up = s.up;
    shot.down = s.up - (s.away - 1) * std::tan(std::atan(s.up / s.away) + FeetOverMiddle);
    return shot;
}
}

const LeaderStage::Look& LeaderStage::LookOf(unsigned trainer)
{
    static const Look plain = {nullptr, -1, {0xFFD8E0F8, 0xFF101420}, {0xFFC0C8E0, 0xFF0C0E18}, 0xFFF8D8D8, 0xFFF08080, 0xFFA01818, 0xFF801010, 0xFF46506C};
    const Spot* s = SpotOf(trainer);
    return s ? s->look : plain;
}

void LeaderStage::open(CartLease* cart, melonDS::NDS* nds, melonDS::u32 playerState, unsigned trainer, int visitor, const QString& shaderDir, IronWorld* world)
{
    close();
    opened = true;
    startedMs = -1;
    clock.start();
    const Spot* s = visitor < 0 ? SpotOf(trainer) : nullptr;
    aimed = s != nullptr;
    shot = s ? s->shot : Shot();
    DuoRomLease* rom = (s || playerState) && cart ? cart->share(nds) : nullptr;
    if (!rom) return;
    PlacePicture::Where where = s ? Now(nds, playerState, s->zone) : Here(nds, playerState, trainer, visitor);
    if (s) where.flags = s->flags;
    if (world) where.world = world->lookAt(nds, shaderDir.toStdString(), playerState, where.zone);
    link = std::make_shared<PlacePicture::Link>(rom, shaderDir, std::move(where));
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
    const Shot& s = shot;
    const float x = s.x + 0.4f, floor = s.floor;
    // At rest: the Leader in the strip over the window. The sway: half a tile to each side in 7.5 seconds
    const float sway = 0.5f * float(std::sin(std::max(0.0, at - Rest) * 2 * M_PI / 7.5));
    const std::array<float, 3> eye = {x + sway, floor + s.up, s.z + s.away - (phone ? 0.8f : 0)};
    const std::array<float, 3> look = {x + sway * 0.4f, floor + s.down + (phone ? 0.2f + s.phoneLift : 0), s.z + 1};
    // Alone: higher, the Leader in the middle of the picture; then, from 1.1 to 2.5 seconds, down to rest
    const std::array<float, 3> highEye = {x, floor + s.up + 1.4f - 0.5f * float(std::min(at, 1.1) / 1.1), s.z + s.away + 2.8f - 1.4f * float(std::min(at, 1.1) / 1.1)};
    const std::array<float, 3> highLook = {x, floor + 2.0f, s.z + 1};
    const float k = float(Ease((at - 1.1) / (Rest - 1.1)));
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
    double at = seconds();
    // (at rest it moves less than a pixel in a sixtieth of a second: every other picture is enough)
    if (at > Rest) at = std::floor(at * 30) / 30;
    QMutexLocker g(&link->lock);
    if (!aimed && link->answer.subject)
    {
        shot = ShotOf(*link->answer.subject);
        aimed = true;
    }
    if (ask && aimed)
    {
        link->ask.pixels = pixels;
        link->ask.finest = phone ? 1 : Finest;
        link->ask.seconds = float(at);
        link->ask.camera = camera(phone, at);
        link->ask.about = {shot.x, shot.floor, shot.z};
        link->ask.rested = at >= Rest;
    }
    return link->answer.image;
}

// The picture's mean colour [red, green, blue], from 16 x 16 places in it: how bright and how blue the hour makes it (tests)
static QJsonArray MeanColour(const QImage& image)
{
    constexpr int Steps = 16;
    if (image.isNull()) return {};
    std::array<int, 3> sum{};
    for (int i = 0; i < Steps * Steps; i++)
    {
        const QRgb at = image.pixel(image.width() * (i % Steps) / Steps, image.height() * (i / Steps) / Steps);
        sum[0] += qRed(at); sum[1] += qGreen(at); sum[2] += qBlue(at);
    }
    return {sum[0] / (Steps * Steps), sum[1] / (Steps * Steps), sum[2] / (Steps * Steps)};
}

QJsonObject LeaderStage::state() const
{
    const PlacePicture::Answer a = answer();
    const auto met = [&a]() -> QJsonValue {
        if (!a.subject) return {};
        const auto& s = *a.subject;
        return QJsonObject{{"x", s.x}, {"z", s.z}, {"floor", s.floor}, {"away", s.away}, {"up", s.up}, {"somebody", s.somebody}};
    };
    return {{"place", link ? PlacePicture::Name(a.status) : "none"}, {"error", a.error}, {"gl", a.gl},
            {"pictures", a.pictures}, {"draw_ms", a.drawMs}, {"calls_ms", a.callsMs}, {"chip_ms", a.chipMs},
            {"read_ms", a.readMs}, {"judged_ms", a.judgedMs}, {"later", a.later}, {"effects", a.effects},
            {"effects_error", a.effectsError}, {"finer", a.finer}, {"met", met()},
            {"drawn", QString("%1x%2").arg(a.drawn.width()).arg(a.drawn.height())},
            {"hour", link ? link->where.hour : -1}, {"mean", MeanColour(a.image)}, {"settled", settled()}, {"rested", rested()}};
}
