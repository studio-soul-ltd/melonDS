/*
    Duotone: the world effects' looks (GPL-3.0, same as melonDS): the numbers the world shader
    draws the game's map with, by area, time of day and weather, from Duotone's
    shaders/world_look.json (docs/WORLD_EFFECTS.md says how to write one). Pure: a file's text in, a
    look out; what the game shows now is IronWorld's to read.

    The file: {"kinds": {"outdoors": LAYERS, "cave": LAYERS, "indoors": LAYERS},
               "areas": [{"name", "zones": [427, ...], LAYERS ...}, ...]}
    LAYERS: "all", then the part of the day ("morning", "day", "evening", "night", "late_night"),
    then the weather ("clear", "rain", "snow", "sand", "mist"), each a set of numbers over the ones
    before; a kind's layers first, then those of the first area naming the zone. A number: one, or
    [subtle, strong]; a colour "#rrggbb", or ["#...", "#..."]; an [r, g, b] tint, or two of them.
    What nothing names keeps its neutral value: the DS's own picture.
    "skies": the clouds of each season's days (CloudDays.h), laid over an outdoor place's part of the
    day and under its weather and its area.
*/
#ifndef WORLDLOOKS_H
#define WORLDLOOKS_H

#include <array>
#include <map>
#include <string>
#include <vector>

#include <QJsonObject>

#include "CloudDays.h"

namespace WorldLooks
{
enum Kind { Outdoors, Cave, Indoors, Kinds };
enum Part { Morning, Day, Evening, Night, LateNight, Parts };   // the game's numbers (docs/GAME_FACTS.md "Time of day")
enum Weather { Clear, Rain, Snow, Sand, Mist, Weathers };
enum Strength : unsigned char { Off, Subtle, Strong };          // the setting (Duotone.WorldEffects)

// What a device has until its player chooses (Playwright, 2026-12-23): off on phones for now.
#ifdef __ANDROID__
constexpr Strength DeviceDefault = Off;
#else
constexpr Strength DeviceDefault = Subtle;
#endif
// The setting as the config has it. Reading a setting saves its default (Config.cpp Table::GetInt), so
// the config's is this and not a strength: a player who never chose follows DeviceDefault when it changes
// (EffectsStepDown.h: or has none, on a computer too slow for them).
constexpr int NotChosen = -1;
constexpr Strength OfSetting(int saved, Strength device = DeviceDefault) { return saved < Off || saved > Strong ? device : Strength(saved); }

// What of a look has a setting of its own (Playwright, 2026-12-26): the light through a room's windows, the
// shadows people throw in it, and how a room is graded (its darkness, its warmth). The rest is World effects' alone.
enum Piece : unsigned char { Whole, WindowLight, PeopleShadows, RoomMood, Pieces };
using Strengths = std::array<Strength, Pieces>;
constexpr int Same = -1;    // a piece's setting: as World effects is (else a Strength)
using Choices = std::array<int, Pieces>;    // (the settings as saved; Whole's isn't asked)
// What the settings come to: a piece as chosen, nothing without the whole, no shadows without the light.
Strengths StrengthsOf(Strength whole, const Choices& chosen);
constexpr Strengths All(Strength s) { return {s, s, s, s}; }

const char* Name(Kind k);
const char* Name(Part p);
const char* Name(Weather w);

// FieldWeather's number (the IRONEFFX mailbox's `weather`) as one of ours.
Weather OfField(int fieldWeather);

// One number (or colour) of a look. The shader sees it as duo_<group>_<key> (Defines).
struct Param
{
    const char* group;
    const char* key;
    int slot, at, size;             // Values[slot][at ..< at + size]
    std::array<float, 3> neutral;   // the DS's own picture
    bool rate = false;              // a speed, a second: the shader has how far it has come, so a
                                    // new speed never makes what moves jump
    Piece piece = Whole;            // whose setting it follows (PieceOf)
};
const std::vector<Param>& Params();
Piece PieceOf(const Param& p, Kind kind);   // (RoomMood is a room's: the same numbers elsewhere are the whole's)
int ParamNamed(const std::string& name);    // "water.net": its place in Params(), -1 none
constexpr int Slots = 24;           // (melonDS::WorldLook::MaxValues)
using Values = std::array<std::array<float, 4>, Slots>;

Values Neutral();
// A look's number by its name (`at`: which of a colour's three).
float Get(const Values& v, const char* group, const char* key, int at = 0);
// `shown` a step on its way to `wanted` (`by`: of the way, a frame). Clouds of another size can't grow
// into it, the whole pattern would swim: the old ones fade away as they are, then the new ones come.
void Ease(Values& shown, const Values& wanted, float by);
// Whether a look has a glow (the pass's glow stage runs).
bool Glows(const Values& v);
// Whether light comes in through a room's windows (the pass gets the room's lights).
bool Lit(const Values& v);
// Whether its water moves (the polygons' surface kinds are worked out for it).
bool Moves(const Values& v);
// `#define duo_grade_exposure duo_values[0].x` ... for the shader.
std::string Defines();

// The five parts of the day, weighed: how much of each it is at a minute of the day. `hours`: the
// game's table for the season (24 parts). Whole, but for the quarter hour round a change, where one
// goes over into the next.
using PartWeights = std::array<float, Parts>;
PartWeights PartsAt(const std::array<int, 24>& hours, int minute);

// Where the light in the sky stands at a minute of the day: the sun from the first morning hour to
// the last evening one (the game's table, as PartsAt), the moon over the night. It rises in the
// east, so shadows start out to the west.
struct Sky
{
    float side = 0;     // -1 rising, 0 at its highest, 1 setting: the way shadows point, west to east
    float up = 0;       // 0 at the horizon, where sun and moon change over, 1 the rest of the time
};
Sky SkyAt(const std::array<int, 24>& hours, int minute);

class Looks
{
public:
    // The file's text. "" = fine; else what is wrong with it (nothing is changed then).
    std::string load(const std::string& json);
    // A place's look. Neutral (== Neutral()) = nothing to draw.
    Values at(Kind kind, int zone, const PartWeights& parts, Weather weather, const Strengths& strengths,
              const std::optional<DayClouds>& clouds = {}) const;
    // The day's clouds, for `at` (none: the file has no "skies").
    std::optional<DayClouds> cloudsOf(Season season, long long day) const { return days.at(season, day); }
    // The area's name for `zone` ("" none), for the control state.
    std::string areaName(int zone) const;

private:
    // one layer's numbers: the param, its value at each strength
    struct Setting { int param; std::array<std::array<float, 3>, 2> value; };
    using Layer = std::vector<Setting>;
    struct Layers
    {
        Layer all;
        std::array<Layer, Parts> part;
        std::array<Layer, Weathers> weather;
    };
    struct Area { std::string name; Layers layers; };

    static std::string readLayers(const QJsonObject& from, const std::string& where, Layers& out);
    static std::string readLayer(const QJsonObject& from, const std::string& where, Layer& out);
    static void apply(const Layer& layer, Kind kind, const Strengths& strengths, Values& to);

    std::array<Layers, Kinds> kinds;
    std::vector<Area> areas;
    CloudDays days;
    std::map<int, int> areaOf;      // zone -> areas' index
};
}

#endif
