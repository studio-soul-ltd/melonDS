/*
    Duotone: the lights of the game's rooms (GPL-3.0, same as melonDS): where daylight comes in, from
    Duotone's hand-written shaders/room_lights.json (docs/WORLD_EFFECTS.md "Light in rooms" says how to
    write one). The world shader draws them (duo_room_lit); how bright and what colour is the look's
    ("room", WorldLooks.h). Pure: a file's text and a zone's map files in, the shader's numbers out;
    which zone and which files is IronWorld's to read.

    The file: {"rooms": [{"name", "maps": [827, ...] and / or "zones": [435, ...], "inside": [x, z, x, z],
                          "lights": [{"window": {"into", "at", "size", "panes", "glass"}, "strength", "floor", "way"}, ...]}]}
    A window is a rectangle in a wall: "into" is the way its light goes ("north", "south", "east", "west"),
    "at" [x, y, z] its lower corner with the least x and z, "size" [along the wall, up]; "panes" [across, up]
    (1, 1) and "glass", the clear share of each pane's width (1). "strength" is times the look's (1); the
    light falls as far as the height "floor" (0). "way" [into the room, towards the camera], a unit down: a
    light that keeps still whatever the hour, for windows whose light the game painted on the floor.
    "inside": the room between its walls, from its north-west to its south-east corner: no light beyond it,
    where the game leaves the near wall out (nothing said: everywhere).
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

class RoomLights
{
public:
    static constexpr int Most = 8;              // lights a room (melonDS::WorldLook::MaxLights)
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
        std::optional<std::array<float, 2>> way;    // its own slant and south, whatever the look's
        std::array<float, 4> inside = {-Far, -Far, Far, Far};   // the room: west, north, east, south
    };
    // One map file of a zone, and where its north-west corner is.
    struct Block { int map; float x, z; };

    // The file's text. "" = fine; else what is wrong with it (nothing is changed then).
    std::string load(const std::string& json);
    // A zone's lights, where they are in its world: the first `Most` (none: no entry).
    std::vector<Light> of(int zone, const std::vector<Block>& blocks) const;

    // The way a light goes: so far east and south, a unit down.
    // In general it goes `slant` into the room and `south` towards the camera (unless it has its own way).
    using Fall = std::array<float, 2>;
    static Fall FallOf(const Light& light, float slant, float south);

    // What shades the lights (people): a sheet of the shadow map (melonDS::WorldLook::ShadowSheet) for each way
    // they go, which holds the light of all the windows going that way. A sheet is a square of the ground, where a
    // ray of the light is the spot it would meet the height 0 at.
    static constexpr int MostSheets = 4;        // (melonDS::WorldLook::MaxSheets)
    struct Sheet { Fall fall; float x, z, size; };      // its north-west corner, its side
    struct Sheets
    {
        std::vector<Sheet> all;
        std::vector<int> of;                    // each light's place in them (-1: one way too many, nothing shades it)
    };
    static Sheets SheetsOf(const std::vector<Light>& lights, float slant, float south);

    // A light as the shader has it (`duo_lights`, six vec4s): a place (x, y, z, 1) times the first three
    // is where the light through it came in, in panes along the window and up it, and how far it has come (0
    // at the window, 1 where the last of it meets the floor); then the panes across and up, the clear share,
    // the strength; then the room (`inside`); then its sheet (-1 none).
    using Numbers = std::array<std::array<float, 4>, 6>;
    static Numbers NumbersOf(const Light& light, float slant, float south, int sheet = -1);

private:
    struct Way { float in, side; };             // a unit down: into the room, and along the wall
    static Way WayOf(const Light& light, float slant, float south);
    static std::string readLight(const QJsonObject& from, const std::string& where, Light& out);

    std::vector<std::vector<Light>> rooms;
    std::map<int, int> ofMap, ofZone;           // -> rooms' index
};

#endif
