/*
    Duotone: the world effects (GPL-3.0, same as melonDS): the game's map in a light of ours, drawn by
    the GL renderer's world pass (GPU3D_OpenGL_World.h) on the 3D picture, under every 2D layer.
    Duotone's docs/WORLD_EFFECTS.md.

    This works out, each frame, what the pass draws with: the place (the zone, and from the ROM's zone
    headers whether it is outdoors, a cave or a room), the time of day (the DS's clock through the
    game's own table), the weather (the IRONEFFX mailbox), and from them the look
    (WorldLooks, shaders/world_look.json) at the player's strength (Settings, Video: Duotone.WorldEffects,
    a device's default in WorldLooks.h). It tells the core where the game writes the camera of the picture it draws
    (GPU3D::IronCameraAddr), so only a picture of the game's map is touched: no battle, no menu.

    Off, no file, ROM table or mailbox is read. A look that changes nothing isn't drawn at all.
    Where the look changes while the player walks (an area's edge, a weather coming up), it goes
    over in about a second; through a door it is there at once.

    One per instance (AppShell's `world`), as IronObjects. Emulator thread only, but setStrengths.
*/
#ifndef IRONWORLD_H
#define IRONWORLD_H

#include <QJsonObject>
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "GPU3D.h"
#include "BattlePass.h"
#include "BattlePlace.h"
#include "Drift.h"
#include "Outlook.h"
#include "MegaWorld.h"
#include "OverlayClock.h"
#include "RoomLights.h"
#include "Surfaces.h"
#include "WatchedFiles.h"
#include "WorldLooks.h"
#include "types.h"

namespace melonDS { class NDS; }
class CartLease;
struct PlaceLook;

class IronWorld
{
public:
    explicit IronWorld(const OverlayClock& c) : clock(c) {}     // (what the wind and the stars run by)

    // One emulated frame. `shaderDir` = IronFx::ShaderDir(); `effectsMailbox` = the live IRONEFFX copy
    // (IronObjects::mailboxAt(), 0 none); `playerState` = the field's (RouteDex, 0 none yet).
    void frame(melonDS::NDS* nds, const std::string& shaderDir, melonDS::u32 effectsMailbox, melonDS::u32 playerState);
    void setStrengths(const WorldLooks::Strengths& s) { strengths = s; }
    void setCart(CartLease* c) { cart = c; }    // where a room's ways out are looked up (Outlook.h)
    void setHeld(bool on) { held = on; }        // off for now, whatever the strength (EffectsStepDown.h)
    MegaWorld mega;                             // Mega Evolution's scene lights its place with the same pass
    BattlePlace battlePlace;                    // ... and a battle in a real place is drawn with it
    // Another game is in memory (a save state): the battle there has a place, a moment and opponents of its own.
    void forgetGame() { battlePlace.forgetGame(); fought.reset(); foughtBy.reset(); }
    void setTimed(bool on) { timed = on; }      // the pass times itself (WorldStatus: GpuMs, CpuMs)
    const melonDS::WorldStatus& did() const { return now.did; }     // the last picture's

    // The same effects for a place of the game's drawn by the app itself (PlaceWorld.h): `zone` as it looks now, in clear
    // weather, at the player's strength. Null: they are off, this renderer has none, or they change nothing there
    std::shared_ptr<const PlaceLook> lookAt(melonDS::NDS* nds, const std::string& shaderDir, melonDS::u32 playerState, int zone);

    // Control state "world": strength, drawn (the last picture went through the pass), pictures (the
    // frames so far whose picture did), kind, zone, area, part, weather,
    // lights (how many the room has: RoomLights.h), lamps, views (the zone behind each way out one looks through, -1: not there
    // yet), pieces, lines (Drift.h), seconds (the wind and the stars moved), files_read, gpu_ms, cpu_ms, cpu_most_ms (while timed, or with IRON_WORLD_TIMING=1), error; the look's numbers by name.
    QJsonObject state() const;
    WorldLooks::Strengths strengthsNow() const { return held ? WorldLooks::All(WorldLooks::Off) : strengths.load(); }
    // Tests (control "world"): {"strength": 0-2} for this run (not saved), {"window_light" / "people_shadows" / "room_mood": 0-2, -1 as it},
    // {"weather": a name, "" the
    // game's own}, {"part": a part of the day, "" the clock's}, {"minute": of the day, -1 the clock's},
    // {"day": "2026-07-14", "season": "summer"} whose clouds, "" the game's own;
    // {"grid": true} the map's tiles drawn
    // over it from the pass's own idea of each pixel's place; {"marks": true} water in magenta;
    // {"lights": true} the room's lights alone: their panes yellow, what they fall on blue-green;
    // {"noise": true} the shaders' noise alone; {"unfogged": true} see-through polygons without their fog bit,
    // with the effects off too;
    // {"look": {"water.net": 0.2, ...}} numbers over the look's own, {} none. "" = done; else what's wrong.
    std::string set(const QJsonObject& how);

private:
    void readFiles(const std::string& shaderDir);
    void readRom(melonDS::NDS* nds);
    void readZones(const melonDS::u8* rom, melonDS::u32 romLen);
    std::vector<RoomLights::Block> blocksOf(melonDS::NDS* nds, int zone) const;
    void lightRoom(melonDS::NDS* nds, const WorldLooks::PartWeights& parts, const WorldLooks::Sky& sky, melonDS::WorldLook& look);
    void shadeRoom(const WorldLooks::PartWeights& parts, const WorldLooks::Sky& sky, melonDS::WorldLook::RoomShadows& shadows) const;
    void lookOut(melonDS::NDS* nds, melonDS::WorldLook& look);
    std::vector<Drift::Door> windDoors() const;
    RoomLights::Vec lightAt(const Drift::Piece& piece, const std::vector<Drift::Door>& doors, const melonDS::WorldLook& look) const;
    void blowIn(float seconds, melonDS::WorldLook& look);
    void easeTo(const WorldLooks::Values& wanted);
    int minuteNow(melonDS::NDS* nds) const;
    // When a battle is fought: the game's season, hour and weather as the place was first shown, whatever
    // the clock does meanwhile. What a test asked for wins. Empty until the engine knows who fights: they are
    // left out of the crowd.
    std::optional<BattlePlace::Moment> battleMoment(melonDS::NDS* nds, melonDS::u32 effectsMailbox, melonDS::u32 playerState);
    std::optional<BattlePlace::Moment> fought;      // (battleMoment's; empty outside a battle)
    std::optional<std::array<int, 3>> foughtBy;     // ... and by whom, once that is known
    long long dayNow(melonDS::NDS* nds) const;
    static std::array<int, 24> hoursNow(melonDS::NDS* nds, WorldLooks::Season season);

    std::atomic<WorldLooks::Strengths> strengths {WorldLooks::All(WorldLooks::Off)};   // (set from the Settings page's thread too)
    int askedWeather = -1, askedPart = -1, askedMinute = -1;    // tests (-1: the game's)
    int askedSeason = -1;
    long long askedDay = -1;                    // ... (the calendar's count of days)
    bool grid = false, marks = false, noise = false, lightsAlone = false, unfogged = false;
    std::map<int, std::array<float, 3>> askedLook;      // by Params()' index
    bool timed = false, held = false;

    WorldLooks::Looks looks;
    RoomLights rooms;                           // where daylight comes into the rooms
    RoomLights::Room room;                      // ... into this one
    int litZone = -1;                           // the zone `room` is of (-1 none yet)
    // what lies behind its ways out: asked for on entering, then coming up over a few frames
    struct Way
    {
        int light = -1;                         // of `room`
        std::shared_ptr<Outlook::Ask> ask;
        float up = 0;
    };
    std::array<Way, melonDS::WorldLook::MaxViews> ways {};
    Drift drift;                                // what the wind carries in there
    CartLease* cart = nullptr;
    BattlePass battlePass;      // the one that draws in a battle has it: mega, else battlePlace
    Surfaces surfaces;                          // which of the game's textures are water
    melonDS::SurfaceKinds surfaceKinds;         // ... and how they look in this ROM
    std::string source;                         // the pass's GLSL ("" none)
    int timesRead = 0;                          // how often the files were read (a test that changes one waits for it)
    std::string why;                            // why a file couldn't be used ("" = fine)
    WatchedFiles files;                         // the pass's files
    int checkIn = 0;
    melonDS::Renderer3D* toldRenderer = nullptr;// the renderer `source` was handed to

    const melonDS::u8* readOf = nullptr;        // the ROM `kinds` and `surfaceKinds` were read from
    std::vector<WorldLooks::Kind> kinds;        // by zone

    OverlayClock::Timer clock;                  // since the last frame with a look
    double seconds = 0;                         // ... all of them so far
    WorldLooks::Values moved {};   // the look's speeds, summed since the start (Param::rate)
    WorldLooks::Values shown = WorldLooks::Neutral();   // the look now, on its way to the place's
    int shownKind = -1;
    int sinceDrawn = 0;                         // frames since a picture went through the pass
    qint64 pictures = 0;                        // frames whose picture went through the pass, since the start

    // what the last frame worked out (state())
    struct Now
    {
        bool camera = false;                    // the game hands out its camera (a ROM with IRONEFFX 3)
        bool looked = false;                    // the rest is known: on the map, with the setting on
        bool on = false;
        int pieces = 0, lines = 0;              // what the wind has in the air
        std::array<int, melonDS::WorldLook::MaxViews> views {};     // of each way out one looks through, the zone behind it (-1: not there yet, 0: no way out, or the light is off)
        float sun = 0;                          // how far the sun's shadows are up (WorldLook::Sun)
        float fall[2] {};                       // where they fall (WorldLook::SunFall)
        melonDS::WorldStatus did;
        int zone = 0, part = 0;
        WorldLooks::Kind kind = WorldLooks::Indoors;
        WorldLooks::Weather weather = WorldLooks::Clear;
        WorldLooks::Season season = WorldLooks::Spring;     // whose clouds: the game's, unless a test asked
        bool cloudless = false;                 // the day has none
        float target[3] {};                     // the point the camera looks at, world units
    } now;
};

#endif
