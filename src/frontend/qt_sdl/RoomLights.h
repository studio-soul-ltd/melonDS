/*
    Duotone: the lights of the game's rooms (GPL-3.0, same as melonDS): where daylight comes in, from
    Duotone's hand-written shaders/room_lights.json (docs/WORLD_EFFECTS.md "Light in rooms" says how to
    write one). The world shader draws them (duo_room_lit); how bright and what colour is the look's
    ("room", WorldLooks.h). Pure: a file's text and a zone's map files in, the shader's numbers out;
    which zone and which files is IronWorld's to read.

    The file: {"rooms": [{"name", "maps": [827, ...] and / or "zones": [435, ...], "inside": [x, z, x, z], "air": [x, z, x, z],
                          "lights": [{"window": {"into", "at", "size", "panes", "glass"}, "strength", "floor", "way"},
                                     {"opening": {"into", "at", "size", "beyond", "posts"}, ...},
                                     {"lamp": {"at", "reach", "colour", "drawn", "floor", "shades"}, "strength", "hours"},
                                     {"screen": {"faces", "at", "size", "reach", "colour", "fill"}, "strength", "hours"}, ...]}]}
    A window is a rectangle in a wall: "into" is the way its light goes ("north", "south", "east", "west"),
    "at" [x, y, z] its lower corner with the least x and z, "size" [along the wall, up]; "panes" [across, up]
    (1, 1) and "glass", the clear share of each pane's width (1). "strength" is times the look's (1); the
    light falls as far as the height "floor" (0). "way" [into the room, towards the camera], a unit down: a
    light that keeps still whatever the hour, for windows whose light the game painted on the floor.
    An opening is a way out without a door or glass: a window the sky is seen through as it is. What the game draws
    from "beyond" units behind it on (0) is the sky; what is nearer lies outside, in the sky's light. "posts": how
    wide it is between its posts, round the same middle, for what the wind brings in (nothing said: as wide as its
    "size", which is the light's).
    A lamp hangs at "at" and lights what is within "reach" units of there on the floor (at the height "floor", 0), in
    its "colour" ("#ffc27a"). "drawn" [x, y, z, radius]: where the game draws the light itself, which then shines
    (nothing said: the lamp is out of the picture). "at" may be ["middle", y]: halfway between the room's openings. "shades": how far from it people
    throw shadows (true: a little further than its reach; false: never). A room looks best with one that does:
    with more, people side by side have shadows that point different ways, and short ones.
    A screen is a rectangle in the picture that shines, in the colours the game draws on it: "at" its lower
    corner with the least x and z, "size" [along the wall, up], "faces" a side; it throws "colour" as far as "reach".
    "fill": of that colour, how much is on the screen itself, 0..1 (0), for one the game draws switched off.
    "hours": how bright a lamp or a screen is by the part of the day, 0..1: {"evening": 0.5, "night": 1}, the
    parts not named: 0. Nothing said: night and late_night.
    "inside": the room between its walls, from its north-west to its south-east corner: no light beyond it,
    where the game leaves the near wall out (nothing said: everywhere). "air": the free floor in it, in the same order, where what
    the wind brings in may fly.
    World units: 16 a tile, x east, y up, z south.

    "maps" are the ROM's map files (one entry lights every room built from it), and `at` counts from the
    file's own north-west corner, wherever the zone's matrix puts it. Our own rooms' map files get their
    numbers at each build, so those are named by "zones", and `at` counts from the matrix's corner; a zone's
    own entry takes the place of its map files'.
*/
#ifndef ROOMLIGHTS_H
#define ROOMLIGHTS_H

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <QJsonObject>

#include "WorldLooks.h"

class RoomLights
{
public:
    static constexpr int Most = 8;              // lights a room (melonDS::WorldLook::MaxLights)
    static constexpr int MostLamps = 16;        // ... and lamps and screens (MaxLamps)
    static constexpr int GameMaps = 1065;       // the game's own map files; ours come after them
    static constexpr float Far = 1e5f;          // (further than any map)

    using Vec = std::array<float, 3>;
    struct Light
    {
        Vec at {};                              // the window's lower corner
        Vec into {}, along {};                  // a unit long: the way in, and along the wall
        float wide = 0, high = 0;
        int across = 1, up = 1;                 // panes
        float glass = 1, strength = 1, floor = 0;
        std::optional<float> beyond;            // an opening: where the sky begins, units behind it
        float posts = 0;                        // ... and how wide it is between its posts
        std::optional<std::array<float, 2>> way;    // its own slant and south, whatever the look's
        std::array<float, 4> inside = {-Far, -Far, Far, Far};   // the room: west, north, east, south
        std::array<float, 4> air = {-Far, -Far, Far, Far};      // ... and the free floor in it
        Vec middle() const { return {at[0] + along[0] * wide / 2, at[1], at[2] + along[2] * wide / 2}; }    // of its foot
    };
    struct Lamp
    {
        bool screen = false;
        Vec at {};                              // a lamp: where it hangs; a screen: its middle
        float reach = 0;
        Vec colour {1, 1, 1};
        float strength = 1;
        WorldLooks::PartWeights hours {};       // how bright in each part of the day, 0..1
        std::array<float, 4> drawn {};          // a lamp: where the game draws it, and its radius (0: nowhere)
        float floor = 0;
        bool middle = false;                    // it hangs between the openings (`at` is then worked out)
        float shades = 0;                       // how far from it people throw shadows (0: nowhere)
        Vec faces {};                           // a screen
        float wide = 0, high = 0, fill = 0;
    };
    struct Room
    {
        std::vector<Light> lights;              // daylight: windows, openings
        std::vector<Lamp> lamps;                // lamps, screens
    };
    // One map file of a zone, and where its north-west corner is.
    struct Block { int map; float x, z; };

    // The file's text. "" = fine; else what is wrong with it (nothing is changed then).
    std::string load(const std::string& json);
    // A zone's lights, where they are in its world: the first `Most` and `MostLamps` (none: no entry).
    Room of(int zone, const std::vector<Block>& blocks) const;

    // A light as the shader has it (`duo_lights`, six vec4s): a place (x, y, z, 1) times the first three
    // is where the light through it came in, in panes along the window and up it, and how far it has come (0
    // at the window, 1 where the last of it meets the floor); then the panes across and up, the clear share,
    // the strength; then the room (`inside`); then whether it is an opening (1), and its `beyond`. In general it goes
    // `slant` into the room and `south` towards the camera, a unit down (unless it has its own way).
    using Numbers = std::array<std::array<float, 4>, 6>;
    static Numbers NumbersOf(const Light& light, float slant, float south);
    // A lamp or a screen as the shader has it (`duo_lamps`, four vec4s), in a mix of the day's parts: where it is and
    // its reach; its colour times how bright it is now, and how bright (0..1); then where a lamp is drawn and that
    // radius, or the way a screen faces (east, south) and half its size; then 0, 0 and the lamp's floor, or 1 and the screen's fill.
    using LampNumbers = std::array<std::array<float, 4>, 4>;
    static LampNumbers NumbersOf(const Lamp& lamp, const WorldLooks::PartWeights& parts);

private:
    struct Way { float in, side; };             // a unit down: into the room, and along the wall
    static Way WayOf(const Light& light, float slant, float south);
    static bool HangInTheMiddle(Room& room);
    static std::string readLight(const QJsonObject& from, const std::string& where, Light& out);
    static std::string readLamp(const QJsonObject& from, const std::string& where, Lamp& out);

    std::vector<Room> rooms;
    std::map<int, int> ofMap, ofZone;           // -> rooms' index
};

#endif
