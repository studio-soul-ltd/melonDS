/*
    Duotone: the world effects (IronWorld.h).
*/
#include "IronWorld.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include <QDate>
#include <QJsonArray>

#include "CartLease.h"
#include "DsRam.h"
#include "GPU.h"
#include "IRONEFFX_reader.h"
#include "IronEngine.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PlaceWorld.h"
#include "PokeSprite.h"

namespace Effx = IronMailbox::Effx;
using namespace melonDS;
using namespace WorldLooks;

namespace
{
constexpr u32 ViewSince = 3;            // the mailbox's first version with the camera
constexpr int CheckEvery = 60;          // frames between looks at the files' times
constexpr float EaseIn = 0.05f;         // of the way to a new look, a frame (about a second)
constexpr float ShadowsUp = 0.1f;       // shadows this dark have taken the place of the game's painted ones
constexpr float ViewsIn = 0.08f;        // what lies behind a way out comes up by so much a frame, if it is late
// through a way out to the east or west comes so much more light while the sun is low there, and less on the other side
constexpr float SunsDoor = 0.45f;
// The light on what the wind brings in: the light outside fades with every so many units into the room, and is all
// there so far out of it; the room's own by day and by night.
constexpr float OutsideReaches = 28, OutAfter = 16, AirByDay = 0.92f, AirByNight = 0.12f;
constexpr int GoneFrames = 20;          // no picture of the map for this long: the next look is there at once
constexpr u32 SeasonAt = 0x1C8;         // GameData: the season (PlaceBanner.cpp)
constexpr u32 HoursTable = 0x0208FF98;  // the game's part of the day by season and hour (docs/GAME_FACTS.md "Time of day")
// the ROM's texture sets: the maps', the buildings' outdoors and indoors (docs/MAP_STUDIO.md "Buildings")
const char* const TextureSets[] = {"a/0/1/4", "a/1/7/4", "a/1/7/5"};
// the tests' grid, marks, noise and lights: the last slot's x, y, z and w (no look's number may live there)
constexpr int GridValue = Slots - 1;
constexpr float Block = 512;            // a map file's side, world units

// the core copies the camera from the mailbox as one block
static_assert(Effx::OffCamEye - Effx::OffViewFrames == offsetof(GPU3D::SceneCamera, Eye)
              && Effx::OffCamUp - Effx::OffViewFrames == offsetof(GPU3D::SceneCamera, Up)
              && Effx::OffCamTarget - Effx::OffViewFrames == offsetof(GPU3D::SceneCamera, Target),
              "GPU3D::SceneCamera is the IRONEFFX mailbox's viewFrames .. camTarget");
static_assert(Slots == melonDS::WorldLook::MaxValues, "WorldLooks' slots are the pass's");
static_assert(RoomLights::MostLamps == melonDS::WorldLook::MaxLamps && sizeof(RoomLights::LampNumbers) == sizeof(melonDS::WorldLook::Lamps[0]),
              "the shader's array holds a room's lamps");
static_assert(RoomLights::Most == melonDS::WorldLook::MaxLights && sizeof(RoomLights::Numbers) == sizeof(melonDS::WorldLook::Lights[0]),
              "a room's lights are the pass's");

std::string TestDefines()
{
    const std::string value = " duo_values[" + std::to_string(GridValue) + "].";
    return "#define duo_grid" + value + "x\n#define duo_marks" + value + "y\n#define duo_noise_alone" + value + "z\n#define duo_lights_alone" + value + "w\n";
}

// A room's lights and what burns in it now, as the shader has them.
void PutLights(const RoomLights::Room& room, const Values& values, const PartWeights& parts, const Sky& sun, melonDS::WorldLook& look)
{
    const float slant = Get(values, "room", "slant"), south = Get(values, "room", "south");
    look.NumLights = int(room.lights.size());
    for (size_t i = 0; i < room.lights.size(); i++)
    {
        RoomLights::Numbers n = RoomLights::NumbersOf(room.lights[i], slant, south);
        if (room.lights[i].beyond) n[3][3] *= 1 + SunsDoor * room.lights[i].into[0] * sun.side * sun.up;
        std::memcpy(look.Lights[i], n.data(), sizeof n);
    }
    for (const RoomLights::Lamp& lamp : room.lamps)
    {
        const RoomLights::LampNumbers n = RoomLights::NumbersOf(lamp, parts);
        if (n[1][3] > 0) std::memcpy(look.Lamps[look.NumLamps++], n.data(), sizeof n);     // (out at this hour: not there)
    }
}

void PutValues(const Values& values, melonDS::WorldLook& look)
{
    look.NumValues = Slots;
    for (int s = 0; s < Slots; s++)
        for (int c = 0; c < 4; c++) look.Values[s][c] = values[s][c];
}
}

void IronWorld::readFiles(const std::string& dir)
{
    const std::string helpers = dir + "/include/duo.glsl", shader = dir + "/world_look.glsl", data = dir + "/world_look.json",
        made = dir + "/surfaces.json", lit = dir + "/room_lights.json";
    if (!files.changed({helpers, shader, data, made, lit})) return;
    timesRead++;
    const std::string before = why;
    why.clear();
    source.clear();
    toldRenderer = nullptr;
    readOf = nullptr;
    litZone = -1;
    std::string a, b, json, kindsJson, roomsJson;
    if (!WatchedFiles::Read(helpers, a) || !WatchedFiles::Read(shader, b) || !WatchedFiles::Read(data, json) || !WatchedFiles::Read(made, kindsJson)
        || !WatchedFiles::Read(lit, roomsJson))
        why = "can't read the world look's files in " + dir;
    else if (const std::string wrong = looks.load(json); !wrong.empty()) why = "world_look.json: " + wrong;
    else if (const std::string wrong = surfaces.load(kindsJson); !wrong.empty()) why = "surfaces.json: " + wrong;
    else if (const std::string wrong = rooms.load(roomsJson); !wrong.empty()) why = "room_lights.json: " + wrong;
    else source = Defines() + surfaces.defines() + TestDefines() + a + "\n#line 1 1\n" + b + "\n";
    if (why.empty()) return;
    files.refused();
    if (why != before) std::fprintf(stderr, "Duotone: world effects: %s\n", why.c_str());
}

// Each zone's kind, from the ROM (docs/MAP_STUDIO.md): the zone headers (a/0/1/2 file 0, 48 bytes a
// zone): field 1 the area, field 15 bits 5-9 the battle field (9 = a room); the areas (a/0/1/3, 10
// bytes each): +6 1 = outdoors.
void IronWorld::readZones(const u8* rom, u32 romLen)
{
    kinds.clear();
    u32 areasLen = 0, narcLen = 0, len = 0;
    const u8* areas = PokeSprite::RomFile(rom, romLen, "a/0/1/3", areasLen);
    const u8* narc = PokeSprite::RomFile(rom, romLen, "a/0/1/2", narcLen);
    const u8* zones = narc ? PokeSprite::NarcMemberAt(narc, narcLen, 0, len) : nullptr;
    if (!areas || !zones) return;
    for (u32 z = 0; z + 48 <= len; z += 48)
    {
        const u32 area = zones[z + 2] | zones[z + 3] << 8;
        const u32 battleField = (zones[z + 30] | zones[z + 31] << 8) >> 5 & 31;
        const bool outdoors = area * 10 + 6 < areasLen && areas[area * 10 + 6] == 1;
        kinds.push_back(outdoors ? Outdoors : battleField == 9 ? Indoors : Cave);
    }
}

// What the ROM says of the game's zones and pictures: once a game, and when the files changed.
void IronWorld::readRom(NDS* nds)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    const u8* rom = cart ? cart->GetROM() : nullptr;
    if (rom == readOf) return;
    readOf = rom;
    toldRenderer = nullptr;
    litZone = -1;
    readZones(rom, rom ? cart->GetROMLength() : 0);
    surfaceKinds = {};
    for (const char* archive : TextureSets)
    {
        u32 len = 0;
        const u8* narc = PokeSprite::RomFile(rom, rom ? cart->GetROMLength() : 0, archive, len);
        PokeSprite::EachNarcMember(narc, len, [&](int, const u8* set, u32 size) { surfaces.read(set, size, surfaceKinds); });
    }
}

// The map files a zone is made of and where they stand, from the ROM (docs/MAP_STUDIO.md): the zone
// header's field 2 = its matrix (a/0/0/9): u32 1 = a list of zones follows, u16 width, height, a u32 map file a
// block row by row (0xFFFFFFFF none), then that list, a u32 zone a block: of those the zone has its own blocks only.
std::vector<RoomLights::Block> IronWorld::blocksOf(NDS* nds, int zone) const
{
    std::vector<RoomLights::Block> out;
    auto* cart = nds->NDSCartSlot.GetCart();
    if (!cart) return out;
    const u8* rom = cart->GetROM();
    const auto half = [](const u8* p) { return u32(p[0] | p[1] << 8); };
    const auto word = [&](const u8* p) { return half(p) | half(p + 2) << 16; };
    u32 headersLen = 0, matricesLen = 0, len = 0;
    const u8* headers = PokeSprite::RomFile(rom, cart->GetROMLength(), "a/0/1/2", headersLen);
    const u8* matrices = PokeSprite::RomFile(rom, cart->GetROMLength(), "a/0/0/9", matricesLen);
    const u8* zones = headers ? PokeSprite::NarcMemberAt(headers, headersLen, 0, len) : nullptr;
    if (!zones || !matrices || u32(zone) * 48 + 48 > len) return out;
    const u8* matrix = PokeSprite::NarcMemberAt(matrices, matricesLen, int(half(zones + zone * 48 + 4)), len);
    if (!matrix || len < 8) return out;
    const u32 wide = half(matrix + 4);
    const u64 blocks = u64(wide) * half(matrix + 6);     // (64 bits: a damaged ROM's numbers must not wrap round the check)
    const bool shared = word(matrix) == 1;
    if (len < 8 + blocks * (shared ? 8 : 4)) return out;
    for (u64 b = 0; b < blocks; b++)
    {
        const u32 map = word(matrix + 8 + b * 4);
        if (map == 0xFFFFFFFF || (shared && word(matrix + 8 + (blocks + b) * 4) != u32(zone))) continue;
        out.push_back({int(map), float(b % wide) * Block, float(b / wide) * Block});
    }
    return out;
}

// The lights of the zone the player is in, there at once with it: they are the room's, not on their way from another's.
void IronWorld::lightRoom(NDS* nds, const PartWeights& parts, const Sky& sun, melonDS::WorldLook& look)
{
    if (now.zone != litZone)
    {
        room = rooms.of(now.zone, blocksOf(nds, now.zone));
        ways = {};
        drift.enter(unsigned(now.zone + pictures));
    }
    litZone = now.zone;
    const bool lit = lightsAlone || Lit(shown), shaded = Get(shown, "room", "shadow") > 0;
    look.Standing = !(room.lights.empty() && room.lamps.empty()) && (lit || shaded);
    if (shaded) shadeRoom(parts, sun, look.Shadows);
    if (!lit) return;
    PutLights(room, shown, parts, sun, look);
    if (Get(shown, "sky", "there") > 0) lookOut(nds, look);
}

// The places behind the room's ways out, but for the one at the near end: the camera looks away from it.
void IronWorld::lookOut(NDS* nds, melonDS::WorldLook& look)
{
    if (ways[0].light < 0)
    {
        size_t n = 0;
        for (size_t i = 0; i < room.lights.size() && n < ways.size(); i++)
        {
            const RoomLights::Light& l = room.lights[i];
            if (!l.beyond || l.into[2] < 0) continue;
            const RoomLights::Vec at = l.middle();
            const Outlook::Door door {now.zone, int(now.season), {at[0], l.floor, at[2]}, {-l.into[0], -l.into[2]}};
            ways[n].light = int(i);
            ways[n++].ask = Outlook::Look(cart ? cart->share(nds) : nullptr, door);
        }
    }
    for (size_t w = 0; w < ways.size(); w++)
    {
        if (ways[w].light < 0 || !ways[w].ask) continue;
        look.Views[w] = ways[w].ask->view();
        now.views[w] = look.Views[w] ? look.Views[w]->Zone : -1;
        if (!look.Views[w]) continue;
        ways[w].up = std::min(ways[w].up + ViewsIn, 1.0f);
        // (the shader: which view lies behind the light, 1 the first, and how far it has come up)
        look.Lights[ways[w].light][5][2] = float(w + 1);
        look.Lights[ways[w].light][5][3] = ways[w].up;
    }
}

// The ways out one looks through, as the wind finds them.
std::vector<Drift::Door> IronWorld::windDoors() const
{
    std::vector<Drift::Door> doors;
    for (const Way& w : ways)
    {
        if (w.light < 0) continue;
        const RoomLights::Light& l = room.lights[w.light];
        const auto view = w.ask ? w.ask->view() : nullptr;      // (the room holds it: it stays good)
        const RoomLights::Vec at = l.middle();
        const bool across = l.along[0] != 0;        // (its wall runs east; else south)
        Drift::Door d {{at[0], l.floor, at[2]}, {l.into[0], l.into[2]}, {l.along[0], l.along[2]}, l.posts, l.high,
                       {across ? l.air[0] - at[0] : l.air[1] - at[2], across ? l.air[2] - at[0] : l.air[3] - at[2]}};
        // the room's other end: a way out that faces this one, or its wall
        const auto deep = [&](float x, float z) { return (x - at[0]) * l.into[0] + (z - at[2]) * l.into[2]; };
        d.through = std::max(deep(l.air[0], l.air[1]), deep(l.air[2], l.air[3]));
        for (const RoomLights::Light& o : room.lights)
        {
            if (!o.beyond || o.into[0] * l.into[0] + o.into[2] * l.into[2] > -0.9f) continue;
            d.through = deep(o.at[0], o.at[2]);
            const auto seen = [&](const Way& other) { return other.light >= 0 && &room.lights[other.light] == &o && other.ask && other.ask->view(); };
            d.end = std::any_of(ways.begin(), ways.end(), seen) ? Drift::Door::Seen : Drift::Door::Open;
        }
        d.outside = view.get();
        doors.push_back(d);
    }
    return doors;
}

// The light on something in the air: outside a door that place's, further in the room's, by night the lamps' too.
RoomLights::Vec IronWorld::lightAt(const Drift::Piece& piece, const std::vector<Drift::Door>& doors, const melonDS::WorldLook& look) const
{
    const float day = std::min(Get(shown, "room", "pool"), 1.0f), lamps = Get(shown, "room", "lamps");
    float closeness = 0, out = 0;       // how much of the light outside is still there; whether it is out in it
    for (const Drift::Door& d : doors)
    {
        const float in = (piece.At[0] - d.at[0]) * d.into[0] + (piece.At[2] - d.at[2]) * d.into[1];
        closeness = std::max(closeness, std::exp(-std::max(in, 0.0f) / OutsideReaches));
        out = std::max(out, std::clamp(-in / OutAfter, 0.0f, 1.0f));
    }
    RoomLights::Vec light {};
    for (int c = 0; c < 3; c++)
    {
        const float outside = std::min(Get(shown, "outside", "light", c), 1.1f);
        light[c] = day * (AirByDay + (outside - AirByDay) * closeness) + (1 - day) * (AirByNight + 0.75f * outside * closeness);
        light[c] += (outside - light[c]) * out;
    }
    if (day >= 1 || piece.Outside) return light;
    for (int i = 0; i < look.NumLamps; i++)
    {
        const auto& l = look.Lamps[i];
        const float x = piece.At[0] - l[0][0], z = piece.At[2] - l[0][2];
        const float part = std::max(1 - (x * x + z * z) / (l[0][3] * l[0][3]), 0.0f);
        for (int c = 0; c < 3; c++) light[c] += (1 - day) * lamps * l[1][c] * part * part;
    }
    return light;
}

// What the wind brings in at the ways out one looks through, in the light where it is.
void IronWorld::blowIn(float seconds, melonDS::WorldLook& look)
{
    const std::vector<Drift::Door> doors = windDoors();
    const float clear = Get(shown, "wind", "lines");
    drift.run(seconds, doors, {Get(shown, "wind", "many"), clear, Get(shown, "wind", "gusts")});
    for (Drift::Piece piece : drift.pieces())
    {
        if (look.NumPieces == melonDS::WorldLook::MaxPieces) break;
        const RoomLights::Vec light = lightAt(piece, doors, look);
        for (int c = 0; c < 3; c++) piece.Colour[c] *= light[c];
        look.Pieces[look.NumPieces++] = piece;
    }
    // (the lines are pale in the light outside, by night bluer)
    for (Drift::Line line : drift.lines())
    {
        if (look.NumLines == melonDS::WorldLook::MaxLines) break;
        for (int c = 0; c < 3; c++) line.Colour[c] = std::min(0.42f + 0.58f * Get(shown, "outside", "light", c), 1.0f);
        line.Strength *= clear;
        look.Lines[look.NumLines++] = line;
    }
}

// ... and where they are for the shadows people throw (PeopleShadows.h).
void IronWorld::shadeRoom(const PartWeights& parts, const Sky& sun, melonDS::WorldLook::RoomShadows& shadows) const
{
    const float lamps = Get(shown, "room", "lamps");
    for (const RoomLights::Lamp& l : room.lamps)
    {
        const float bright = RoomLights::NumbersOf(l, parts)[1][3] * l.strength * lamps;
        if (l.shades > 0 && bright > 0) shadows.Lamps[shadows.NumLamps++] = {l.at[0], l.at[2], l.at[1] - l.floor, l.shades, bright};
    }
    shadows.Day = Get(shown, "room", "day");
    for (const RoomLights::Light& l : room.lights)
    {
        const float x = l.at[0] + l.along[0] * l.wide, z = l.at[2] + l.along[2] * l.wide;
        shadows.Windows[shadows.NumWindows++] = {std::min(l.at[0], x), std::min(l.at[2], z), std::max(l.at[0], x), std::max(l.at[2], z),
                                                 {l.into[0], l.into[2]}, {l.inside[0], l.inside[1], l.inside[2], l.inside[3]}, l.strength, l.beyond.has_value()};
    }
    shadows.Up = std::min(Get(shown, "room", "shadow") / ShadowsUp, 1.0f);
    shadows.Sun = sun.side;                 // (the sun of the shadows outdoors: the two agree)
    shadows.SunUp = sun.up;
    shadows.Side = Get(shown, "room", "side");
    shadows.Tall = Get(shown, "room", "tall");
    shadows.Lean = Get(shown, "room", "lean");
    shadows.Fades = Get(shown, "room", "fades");
}

int IronWorld::minuteNow(NDS* nds) const
{
    if (askedMinute >= 0) return askedMinute;
    int year, month, day, hour, minute, second;
    nds->RTC.GetDateTime(year, month, day, hour, minute, second);
    return hour * 60 + minute;
}

// The DS's date, as the calendar's count of days.
long long IronWorld::dayNow(NDS* nds) const
{
    if (askedDay >= 0) return askedDay;
    int year, month, day, hour, minute, second;
    nds->RTC.GetDateTime(year, month, day, hour, minute, second);
    return std::max(0LL, (long long)QDate(year, month, day).toJulianDay());   // (a date there isn't: 0)
}

// The part of the day in each hour, this season.
std::array<int, 24> IronWorld::hoursNow(NDS* nds, Season season)
{
    std::array<int, 24> hours;
    for (int h = 0; h < 24; h++) hours[h] = Rd8(nds, HoursTable + season * 24 + h);
    return hours;
}

std::optional<BattlePlace::Moment> IronWorld::battleMoment(NDS* nds, u32 effectsMailbox, u32 playerState)
{
    using Moment = BattlePlace::Moment;
    const auto falls = [](Weather w) { return w == Rain ? Moment::Rain : w == Snow ? Moment::Snow : w == Sand ? Moment::Sand : w == Mist ? Moment::Mist : Moment::Fair; };
    if (!fought)
        fought = {playerState ? Rd8(nds, GameRam::GameDataOf(playerState) + SeasonAt) & 3 : 0, minuteNow(nds) / 60,
                  falls(effectsMailbox ? OfField(Rd16(nds, effectsMailbox + Effx::OffWeather)) : Clear)};
    if (!foughtBy)
    {
        foughtBy = IronEngine::BattleTrainers(nds);     // (the engine learns of the battle a little later)
        if (!foughtBy) return std::nullopt;
        fought->trainers = *foughtBy;
    }
    Moment moment = *fought;
    if (askedSeason >= 0) moment.season = askedSeason;
    if (askedMinute >= 0) moment.hour = askedMinute / 60;
    if (askedWeather >= 0) moment.weather = falls(Weather(askedWeather));
    return moment;
}

void IronWorld::frame(NDS* nds, const std::string& shaderDir, u32 effectsMailbox, u32 playerState)
{
    Renderer3D& renderer = nds->GPU.GetRenderer3D();
    now = Now();
    now.did = renderer.GetWorldStatus();
    battlePlace.lookRound(nds, playerState);
    if (!battlePlace.wanted()) { fought.reset(); foughtBy.reset(); }
    if (mega.frame(nds, battlePass, shaderDir, battlePlace.held())
        || battlePlace.frame(nds, battlePass, shaderDir, cart, battlePlace.wanted() ? battleMoment(nds, effectsMailbox, playerState) : std::nullopt))
    {
        renderer.SetWorldTimed(timed);
        nds->GPU.GPU3D.IronCameraAddr = 0;
        nds->GPU.GPU3D.IronKeepSent = battlePlace.wanted();     // (who fights throws a shadow into it)
        toldRenderer = nullptr;     // (its shader is in the pass now: ours is handed over again after it)
        return;
    }
    battlePass.close(nds);
    const Strengths strong = strengthsNow();
    // Off, or a renderer without the pass: nothing is read, asked or copied; all of it is
    // there again a frame after it's on
    if (strong[Whole] == Off || !renderer.HasWorldPass())
    {
        nds->GPU.GPU3D.IronCameraAddr = 0;
        nds->GPU.GPU3D.IronKeepSent = false;
        melonDS::WorldLook none;
        none.Unfogged = unfogged;
        renderer.SetWorldLook(none);
        checkIn = 0;
        toldRenderer = nullptr;
        shownKind = -1;
        return;
    }
    if (!shaderDir.empty() && --checkIn <= 0)
    {
        checkIn = CheckEvery;
        readFiles(shaderDir);
    }
    readRom(nds);

    if (&renderer != toldRenderer)   // (a new shader, or the renderer was replaced: a settings change)
    {
        renderer.SetWorldShader(source);
        renderer.SetWorldSurfaces(surfaceKinds);
        toldRenderer = &renderer;
    }
    sinceDrawn = now.did.Drawn ? 0 : sinceDrawn + 1;
    pictures += now.did.Drawn;

    now.camera = effectsMailbox && Rd32(nds, effectsMailbox + Effx::OffVersion) >= ViewSince;
    nds->GPU.GPU3D.IronCameraAddr = now.camera ? effectsMailbox + Effx::OffViewFrames : 0;

    melonDS::WorldLook look;
    look.Unfogged = unfogged;
    if (now.camera && !source.empty() && InMainRam(playerState))
    {
        now.looked = true;
        now.zone = Rd16(nds, playerState);
        now.kind = now.zone < int(kinds.size()) ? kinds[now.zone] : Indoors;
        now.weather = askedWeather >= 0 ? Weather(askedWeather) : OfField(Rd16(nds, effectsMailbox + Effx::OffWeather));
        const Season season = Season(Rd8(nds, GameRam::GameDataOf(playerState) + SeasonAt) & 3);
        const std::array<int, 24> hours = hoursNow(nds, season);
        PartWeights parts {};
        if (askedPart >= 0) parts[askedPart] = 1;
        else parts = PartsAt(hours, minuteNow(nds));
        now.part = int(std::max_element(parts.begin(), parts.end()) - parts.begin());
        for (int i = 0; i < 3; i++) now.target[i] = s32(Rd32(nds, effectsMailbox + Effx::OffCamTarget + 4 * i)) / 4096.0f;
        now.season = askedSeason >= 0 ? Season(askedSeason) : season;
        const std::optional<DayClouds> clouds = looks.cloudsOf(now.season, dayNow(nds));
        now.cloudless = clouds && clouds->clear;
        Values wanted = looks.at(now.kind, now.zone, parts, now.weather, strong, clouds);
        for (const auto& [param, value] : askedLook)
            for (int i = 0; i < Params()[param].size; i++) wanted[Params()[param].slot][Params()[param].at + i] = value[i];
        easeTo(wanted);

        look.On = grid || marks || noise || lightsAlone || shown != Neutral();
        look.Glow = Glows(shown);
        look.Surfaces = marks || Moves(shown);
        const Sky sky = SkyAt(hours, minuteNow(nds));
        look.Sun = sky.up * std::min(Get(shown, "sun", "dark") / ShadowsUp, 1.0f);
        look.SunFall[0] = sky.side * Get(shown, "sun", "long");
        look.SunFall[1] = Get(shown, "sun", "south");
        PutValues(shown, look);
        // (by the game's frames, as what they lie on moves; the stars and the wind by the overlay clock: at any speed of the game they are as calm)
        static const int twinkle = ParamNamed("sky.twinkle");
        const float real = clock.isValid() ? std::min(float(clock.elapsed()) / 1000.0f, 0.1f) : 0;
        clock.start();
        seconds += real;
        for (const Param& p : Params())
        {
            const float passed = &p == &Params()[twinkle] ? real : 1 / 60.0f;
            for (int i = p.at; p.rate && i < p.at + p.size; i++)
                look.Values[p.slot][i] = moved[p.slot][i] += shown[p.slot][i] * passed;
        }
        look.Values[GridValue][0] = grid ? 1 : 0;
        look.Values[GridValue][1] = marks ? 1 : 0;
        look.Values[GridValue][2] = noise ? 1 : 0;
        look.Values[GridValue][3] = lightsAlone ? 1 : 0;
        lightRoom(nds, parts, sky, look);
        blowIn(real, look);
    }
    now.on = look.On;
    now.pieces = look.NumPieces;
    now.lines = look.NumLines;
    now.sun = look.Sun;
    for (int i = 0; i < 2; i++) now.fall[i] = look.SunFall[i];
    nds->GPU.GPU3D.IronKeepSent = look.Sun > 0 || look.Shadows.Any();
    renderer.SetWorldTimed(timed);
    renderer.SetWorldLook(look);
}

std::shared_ptr<const PlaceLook> IronWorld::lookAt(NDS* nds, const std::string& shaderDir, u32 playerState, int zone)
{
    const Strengths strong = strengthsNow();
    if (strong[Whole] == Off || !nds->GPU.GetRenderer3D().HasWorldPass() || shaderDir.empty() || !InMainRam(playerState)) return nullptr;
    readFiles(shaderDir);
    readRom(nds);
    if (source.empty()) return nullptr;
    const Season season = Season(Rd8(nds, GameRam::GameDataOf(playerState) + SeasonAt) & 3);
    const std::array<int, 24> hours = hoursNow(nds, season);
    const int minute = minuteNow(nds);
    const PartWeights parts = PartsAt(hours, minute);
    const Kind kind = zone >= 0 && zone < int(kinds.size()) ? kinds[zone] : Indoors;
    const Values values = looks.at(kind, zone, parts, Clear, strong, looks.cloudsOf(season, dayNow(nds)));
    if (values == Neutral()) return nullptr;

    auto place = std::make_shared<PlaceLook>();
    place->source = source;
    place->look.On = true;
    place->look.Glow = Glows(values);
    PutValues(values, place->look);
    for (const Param& p : Params())
        for (int i = p.at; p.rate && i < p.at + p.size; i++) place->runs.push_back({p.slot, i, values[p.slot][i]});
    if (Lit(values)) PutLights(rooms.of(zone, blocksOf(nds, zone)), values, parts, SkyAt(hours, minute), place->look);
    return place;
}

// The look on its way to `wanted`: there at once through a door, or after a while without the map.
void IronWorld::easeTo(const Values& wanted)
{
    const bool atOnce = now.kind != shownKind || sinceDrawn > GoneFrames;
    shownKind = now.kind;
    if (atOnce) shown = wanted;
    else Ease(shown, wanted, EaseIn);
}

static QJsonArray shadowsState(const melonDS::WorldStatus& did)
{
    QJsonArray all;
    for (const melonDS::PersonShadow& s : did.Player)
        if (s.Dark > 0) all.append(QJsonObject {{"east", s.East}, {"south", s.South}, {"dark", s.Dark}, {"soft", s.Soft}});
    return all;
}

QJsonObject IronWorld::state() const
{
    const Strengths s = strengthsNow();
    QJsonObject st {{"strength", int(s[Whole])}, {"window_light", int(s[WindowLight])}, {"people_shadows", int(s[PeopleShadows])}, {"room_mood", int(s[RoomMood])}, {"camera", now.camera}, {"on", now.on}, {"drawn", now.did.Drawn},
                    {"pictures", pictures}, {"files_read", timesRead}, {"gpu_ms", now.did.GpuMs}, {"mega_look", mega.look()}, {"battle_place", battlePlace.state()}, {"compiled_late", now.did.Late},
                    {"cpu_ms", now.did.CpuMs}, {"cpu_most_ms", now.did.CpuMostMs}, {"error", QString::fromStdString(why.empty() ? now.did.Error : why)}};
    if (battlePlace.wanted())
    {
        const BattlePlace::Moment& m = battlePlace.moment();
        st["battle_moment"] = QJsonObject {{"season", m.season}, {"hour", m.hour}, {"weather", m.weather}, {"trainers", QJsonArray {m.trainers[0], m.trainers[1], m.trainers[2]}}};
        st["battle_shadows"] = now.did.Fighters;
        st["battle_place_kept"] = now.did.PlaceKept;
    }
    if (!now.looked) return st;
    QJsonArray views;
    for (const int zone : now.views) if (zone != 0) views.append(zone);
    st["zone"] = now.zone;
    st["kind"] = Name(now.kind);
    st["area"] = QString::fromStdString(looks.areaName(now.zone));
    st["part"] = Name(Part(now.part));
    st["weather"] = Name(now.weather);
    st["lights"] = int(room.lights.size());
    st["lamps"] = int(room.lamps.size());
    st["views"] = views;
    st["pieces"] = now.pieces;
    st["lines"] = now.lines;
    st["seconds"] = seconds;
    st["shadows"] = QJsonObject {{"people", now.did.People}, {"discs", now.did.Discs}, {"player", shadowsState(now.did)}};
    st["surfaces"] = now.did.Surfaces;
    st["season"] = Name(now.season);
    st["cloudless"] = now.cloudless;
    st["sun"] = QJsonObject {{"up", now.sun}, {"fall", QJsonArray {now.fall[0], now.fall[1]}}, {"casters", now.did.Casters}, {"painted", now.did.Painted}};
    st["target"] = QJsonArray {now.target[0], now.target[1], now.target[2]};
    QJsonObject numbers;
    for (const Param& p : Params())
    {
        QJsonArray v;
        for (int i = 0; i < p.size; i++) v.append(shown[p.slot][p.at + i]);
        numbers[QString(p.group) + "." + p.key] = p.size == 1 ? v[0] : QJsonValue(v);
    }
    st["look"] = numbers;
    return st;
}

std::string IronWorld::set(const QJsonObject& how)
{
    auto named = [&](const char* key, int count, auto name, int& to) -> bool {
        if (!how.contains(key)) return true;
        const QString asked = how[key].toString();
        to = -1;
        for (int i = 0; i < count; i++) if (asked == name(i)) to = i;
        return to >= 0 || asked.isEmpty();
    };
    if (how.contains("strength"))
    {
        const int s = how["strength"].toInt(-1);
        if (s < Off || s > Strong) return "strength: 0 off, 1 subtle, 2 strong";
        strengths = All(Strength(s));
    }
    for (const auto& [key, piece] : {std::pair {"window_light", WindowLight}, std::pair {"people_shadows", PeopleShadows}, std::pair {"room_mood", RoomMood}})
        if (how.contains(key))
        {
            const Strengths before = strengths;
            Choices chosen {};
            for (int p = WindowLight; p < Pieces; p++) chosen[p] = before[p];
            chosen[piece] = how[key].toInt(Same);
            strengths = StrengthsOf(before[Whole], chosen);
        }
    if (!named("weather", Weathers, [](int i) { return Name(Weather(i)); }, askedWeather)) return "no such weather";
    if (!named("part", Parts, [](int i) { return Name(Part(i)); }, askedPart)) return "no such part of the day";
    if (!named("season", Seasons, [](int i) { return Name(Season(i)); }, askedSeason)) return "no such season";
    if (how.contains("day"))
    {
        const QString asked = how["day"].toString();
        const QDate day = QDate::fromString(asked, Qt::ISODate);
        if (!asked.isEmpty() && !day.isValid()) return "day: a date (2026-07-14), or \"\"";
        askedDay = asked.isEmpty() ? -1 : day.toJulianDay();
    }
    if (how.contains("minute")) askedMinute = std::min(how["minute"].toInt(-1), 24 * 60 - 1);
    if (how.contains("mega_look")) mega.asked = how["mega_look"].toInt(-1);
    if (how.contains("battle_place")) battlePlace.ask(how["battle_place"].toString());
    if (how.contains("grid")) grid = how["grid"].toBool();
    if (how.contains("marks")) marks = how["marks"].toBool();
    if (how.contains("noise")) noise = how["noise"].toBool();
    if (how.contains("lights")) lightsAlone = how["lights"].toBool();
    if (how.contains("unfogged")) unfogged = how["unfogged"].toBool();
    if (how.contains("look"))
    {
        askedLook.clear();
        const QJsonObject numbers = how["look"].toObject();
        for (auto n = numbers.begin(); n != numbers.end(); ++n)
        {
            const int param = ParamNamed(n.key().toStdString());
            const QJsonArray given = n.value().isArray() ? n.value().toArray() : QJsonArray {n.value()};
            if (param < 0 || given.size() != Params()[param].size) return "look: " + n.key().toStdString() + ": no such number, or not that many";
            for (int i = 0; i < given.size(); i++) askedLook[param][i] = float(given[i].toDouble());
        }
    }
    return "";
}
