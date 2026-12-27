/*
    Duotone: the room lights' unit tests (RoomLights.h; Duotone docs/WORLD_EFFECTS.md "Light in rooms"):
      - a map file's lights are where the zone's matrix puts the file, for every zone that uses it; a zone's own
        entry takes their place; a zone with neither has none; never more than the shader has room for;
      - the shader's numbers undo the light's way: a place in the light comes back to the pane it came
        through, for each wall, the window's plane is 0 and the floor's furthest is 1;
      - lamps and screens: where they are, how bright by the part of the day, one in the middle of its ways out;
      - a file with a mistake is refused by name and leaves the lights as they were;
      - the file given on the command line (Duotone's shaders/room_lights.json) loads.

        cmake --build <build> --target duotone-roomlights-tests && <build>/duotone-roomlights-tests [room_lights.json]
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "RoomLights.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what.c_str());
}

bool Near(float a, float b) { return std::abs(a - b) < 1e-3f; }

const char* File = R"({
  "_note": "ignored",
  "rooms": [
    {"name": "Hall", "maps": [827], "inside": [12, -4, 228, 304], "lights": [
      {"window": {"into": "east", "at": [12, 20, 16], "size": [288, 16], "panes": [8, 2], "glass": 0.75}, "strength": 0.5, "floor": 4},
      {"_note": "ignored", "window": {"into": "south", "at": [40, 60, 4], "size": [30, 10]}}]},
    {"name": "Ours", "zones": [221], "lights": [{"window": {"into": "west", "at": [100, 25, 50], "size": [22, 13]}}]},
    {"name": "Wing", "maps": [900], "lights": [{"window": {"into": "north", "at": [40, 25, 300], "size": [22, 13]}}]}
  ]
})";

// Where a light that came in `u` panes along and `v` up has come to after falling `f`.
RoomLights::Vec Fallen(const RoomLights::Light& l, float u, float v, float f, float slant, float south)
{
    RoomLights::Vec at = l.at;
    for (int i = 0; i < 3; i++) at[i] += l.along[i] * u * l.wide / float(l.across) + l.into[i] * slant * f;
    at[1] += v * l.high / float(l.up) - f;
    at[2] += south * f;
    return at;
}

void places()
{
    RoomLights lights;
    check(lights.load(File).empty(), "the file loads");
    const auto hall = lights.of(435, {{827, 0, 0}}).lights;
    check(hall.size() == 2, "a map file's lights");
    check(hall[0].across == 8 && hall[0].up == 2 && Near(hall[0].glass, 0.75f) && Near(hall[0].strength, 0.5f) && Near(hall[0].floor, 4), "a window's own numbers");
    check(hall[1].across == 1 && hall[1].up == 1 && hall[1].glass == 1 && hall[1].strength == 1 && hall[1].floor == 0, "... and those it has when nothing is said");
    const auto both = lights.of(8, {{5, 0, 0}, {827, 512, 0}, {900, 0, 512}}).lights;
    check(both.size() == 3 && Near(both[0].at[0], 524) && Near(both[0].at[2], 16) && Near(both[2].at[0], 40) && Near(both[2].at[2], 812), "each block's lights where the block is");
    check(both[0].inside == std::array<float, 4> {524, -4, 740, 304} && both[2].inside[0] < -1e4f, "... and so is the room between its walls, if it says");
    check(lights.of(9, {{5, 0, 0}}).lights.empty() && lights.of(9, {}).lights.empty(), "a room nobody wrote has none");
    const auto ours = lights.of(221, {{827, 0, 0}}).lights;
    check(ours.size() == 1 && Near(ours[0].at[0], 100), "a zone's own entry takes the place of its map files'");
    check(lights.of(8, std::vector<RoomLights::Block>(6, {827, 0, 0})).lights.size() == size_t(RoomLights::Most), "never more than the shader takes");
}

void numbers()
{
    RoomLights lights;
    lights.load(File);
    auto all = lights.of(8, {{827, 0, 0}, {900, 0, 0}}).lights;
    all.push_back(lights.of(221, {}).lights[0]);
    const float slant = 1.4f, south = 0.3f;
    for (const RoomLights::Light& l : all)
    {
        const RoomLights::Numbers n = RoomLights::NumbersOf(l, slant, south);
        const std::string name = "a light going " + std::to_string(int(l.into[0])) + "," + std::to_string(int(l.into[2])) + ": ";
        const auto at = [&](const RoomLights::Vec& p, int row) { return n[row][0] * p[0] + n[row][1] * p[1] + n[row][2] * p[2] + n[row][3]; };
        const float fall = l.at[1] + l.high - l.floor;
        for (const auto& [u, v, f] : {std::array<float, 3> {0, 0, 0}, {0.5f, 0.25f, 3}, {float(l.across), float(l.up), fall}})
        {
            const RoomLights::Vec p = Fallen(l, u, v, f, slant, south);
            check(Near(at(p, 0), u) && Near(at(p, 1), v) && Near(at(p, 2), f / fall), name + "a place comes back to its pane (" + std::to_string(u) + ")");
        }
        check(Near(n[3][0], float(l.across)) && Near(n[3][1], float(l.up)) && Near(n[3][2], l.glass) && Near(n[3][3], l.strength) && n[4] == l.inside, name + "the window's own numbers go along");
    }
    RoomLights::Light still = all[0];
    still.way = {1, 0};
    check(RoomLights::NumbersOf(still, slant, south) == RoomLights::NumbersOf(all[0], 1, 0), "a light with a way of its own keeps to it");
    // a low sun against the way in (a window in the south wall): it still comes in
    const RoomLights::Numbers low = RoomLights::NumbersOf(all[2], 0.1f, 0.5f);
    check(std::isfinite(low[2][2]) && low[2][2] < 0, "light always goes into the room");
}

const char* Gate = R"({"rooms": [
  {"name": "Gate", "maps": [826], "air": [16, 32, 112, 200], "lights": [
    {"opening": {"into": "south", "at": [40, 0, 32], "size": [64, 40], "beyond": 8, "posts": 96}},
    {"opening": {"into": "north", "at": [40, 0, 200], "size": [64, 40]}},
    {"lamp": {"at": ["middle", 60], "reach": 100, "colour": "#ff8000", "drawn": [72, 50, 116, 6]}, "strength": 0.5, "hours": {"evening": 0.5, "night": 1}},
    {"lamp": {"at": [20, 40, 50], "reach": 30, "colour": "#ffffff", "floor": 8, "shades": false}},
    {"screen": {"faces": "east", "at": [16, 20, 64], "size": [32, 16], "reach": 40, "colour": "#0000ff", "fill": 0.25}}]}]})";

void lamps()
{
    RoomLights lights;
    const std::string wrong = lights.load(Gate);
    check(wrong.empty(), "a gate loads: " + wrong);
    const RoomLights::Room gate = lights.of(438, {{826, 512, 0}});
    check(gate.lights.size() == 2 && gate.lamps.size() == 3, "ways out are its daylight, lamps and screens its lamps");
    if (gate.lights.size() != 2 || gate.lamps.size() != 3) return;
    check(gate.lights[0].beyond == 8.0f && gate.lights[1].beyond == 0.0f && gate.lights[0].posts == 96 && gate.lights[1].posts == 64, "a way out: where the sky begins, and its posts (nothing said: as wide as its light)");
    check(gate.lights[0].air == std::array<float, 4> {528, 32, 624, 200}, "the free floor is where the block is");
    check(RoomLights::NumbersOf(gate.lights[0], 1, 0)[5][0] == 1 && Near(RoomLights::NumbersOf(gate.lights[0], 1, 0)[5][1], 8), "the shader hears that it is open");

    const RoomLights::Lamp &middle = gate.lamps[0], &little = gate.lamps[1], &screen = gate.lamps[2];
    check(Near(middle.at[0], 584) && Near(middle.at[1], 60) && Near(middle.at[2], 116), "a lamp in the middle hangs halfway between the ways out");
    check(Near(middle.drawn[0], 584) && middle.shades > middle.reach && little.shades == 0, "it throws shadows a little further than its light, unless it says no");
    check(Near(screen.at[0], 528) && Near(screen.at[1], 28) && Near(screen.at[2], 80) && screen.faces[0] == 1, "a screen is known by its middle");

    WorldLooks::PartWeights day {}, dusk {}, night {};
    day[WorldLooks::Day] = 1;
    night[WorldLooks::Night] = 1;
    dusk[WorldLooks::Evening] = dusk[WorldLooks::Night] = 0.5f;
    check(RoomLights::NumbersOf(middle, day)[1][3] == 0 && RoomLights::NumbersOf(little, day)[1][3] == 0, "by day they are out");
    check(RoomLights::NumbersOf(middle, night)[1][3] == 1 && RoomLights::NumbersOf(little, night)[1][3] == 1, "at night they burn");
    const RoomLights::LampNumbers n = RoomLights::NumbersOf(middle, dusk);
    check(Near(n[1][3], 0.75f) && Near(n[1][0], 0.375f) && Near(n[1][1], 0.375f * 128 / 255) && n[1][2] == 0, "between two parts of the day, between the two; the colour with it, times its strength");
    check(Near(n[0][3], 100) && Near(n[2][3], 6) && n[3][0] == 0, "a lamp's numbers");
    const RoomLights::LampNumbers s = RoomLights::NumbersOf(screen, night);
    check(s[3][0] == 1 && Near(s[3][1], 0.25f) && Near(s[2][0], 1) && Near(s[2][2], 16) && Near(s[2][3], 8), "a screen's numbers");
    check(lights.of(1, std::vector<RoomLights::Block>(8, {826, 0, 0})).lamps.size() == size_t(RoomLights::MostLamps), "never more lamps than the shader takes");
}

void mistakes()
{
    const std::string head = R"({"rooms": [{"name": "A", "maps": [1], "lights": [)", tail = "]}]}";
    const std::string window = R"("window": {"into": "east", "at": [0, 9, 0], "size": [8, 8])";
    const auto wrongs = {
        std::pair<std::string, const char*> {"{", "not JSON"},
        {"{}", "no list of rooms"},
        {R"({"rooms": [{"maps": [1]}]})", "needs a name"},
        {R"({"rooms": [{"name": "A", "lights": []}]})", "its maps or its zones"},
        {R"({"rooms": [{"name": "A", "maps": [1], "lights": []}]})", "rooms.A.lights"},
        {R"({"rooms": [{"name": "A", "maps": ["x"], "lights": []}]})", "rooms.A.maps: numbers"},
        {R"({"rooms": [{"name": "A", "maps": [1, 1], "lights": []}]})", "map 1 is in two rooms"},
        {R"({"rooms": [{"name": "A", "maps": [1065], "lights": []}]})", "name its zone"},
        {R"({"rooms": [{"name": "A", "map": [1], "lights": []}]})", "rooms.A.map: a room has no such thing"},
        {R"({"rooms": [{"name": "A", "maps": [1], "inside": [5, 0, 5, 9], "lights": [{}]}]})", "rooms.A.inside"},
        {head + "{}" + tail, "rooms.A.lights[0]: a light is a window, an opening, a lamp or a screen"},
        {head + "{" + window + "}}, {" + window + R"(}, "strenght": 2})" + tail, "rooms.A.lights[1].strenght"},
        {head + "{" + window + R"(}, "strength": 0})" + tail, ".strength:"},
        {head + "{" + window + R"(}, "strength": "x"})" + tail, ".strength:"},
        {head + "{" + window + R"(}, "floor": 10})" + tail, ".floor: above the window"},
        {head + "{" + window + R"(}, "way": [0, 1]})" + tail, ".way:"},
        {head + "{" + window + R"(}, "way": 1})" + tail, ".way:"},
        {head + "{" + window + R"(, "panes": [0, 1]}})" + tail, ".window.panes"},
        {head + "{" + window + R"(, "panes": [1.5, 1]}})" + tail, ".window.panes"},
        {head + "{" + window + R"(, "glass": 1.2}})" + tail, ".window.glass"},
        {head + "{" + window + R"(, "pane": 2}})" + tail, ".window.pane:"},
        {head + R"({"window": {"into": "up", "at": [0, 9, 0], "size": [8, 8]}})" + tail, ".window.into"},
        {head + R"({"window": {"into": "east", "at": [0, 9], "size": [8, 8]}})" + tail, ".window.at"},
        {head + R"({"window": {"into": "east", "at": [0, 9, 0], "size": [8, 0]}})" + tail, ".window.size"},
        {head + R"({"opening": {"into": "up", "at": [0, 9, 0], "size": [8, 8]}})" + tail, ".opening.into"},
        {head + R"({"opening": {"into": "east", "at": [0, 9, 0], "size": [32, 8], "posts": 12}})" + tail, ".opening.posts"},
        {head + R"({"opening": {"into": "east", "at": [0, 9, 0], "size": [8, 8]}})" + tail, ".opening.posts"},
        {head + R"({"opening": {"into": "east", "at": [0, 9, 0], "size": [8, 8], "panes": [1, 1]}})" + tail, ".opening.panes"},
        {head + R"({"lamp": {"at": ["middle", 9], "reach": 9, "colour": "#ffffff"}})" + tail, "no openings"},
        {head + R"({"lamp": {"at": ["center", 9], "reach": 9, "colour": "#ffffff"}})" + tail, ".lamp.at"},
        {head + R"({"lamp": {"at": [0, 9, 0], "reach": 0, "colour": "#ffffff"}})" + tail, ".lamp.reach"},
        {head + R"({"lamp": {"at": [0, 9, 0], "reach": 9, "colour": "white"}})" + tail, ".lamp.colour"},
        {head + R"({"lamp": {"at": [0, 9, 0], "reach": 9, "colour": "#ffffff", "floor": 9}})" + tail, ".lamp.floor"},
        {head + R"({"lamp": {"at": [0, 9, 0], "reach": 9, "colour": "#ffffff", "drawn": [0, 0, 0]}})" + tail, ".lamp.drawn"},
        {head + R"({"lamp": {"at": [0, 9, 0], "reach": 9, "colour": "#ffffff", "shades": 0}})" + tail, ".lamp.shades"},
        {head + R"({"lamp": {"at": [0, 9, 0], "reach": 9, "colour": "#ffffff"}, "hours": {"noon": 1}})" + tail, ".hours"},
        {head + R"({"lamp": {"at": [0, 9, 0], "reach": 9, "colour": "#ffffff"}, "hours": {"night": 2}})" + tail, ".hours"},
        {head + R"({"screen": {"faces": "in", "at": [0, 9, 0], "size": [8, 8], "reach": 9, "colour": "#ffffff"}})" + tail, ".screen.faces"},
        {head + R"({"screen": {"faces": "east", "at": [0, 9, 0], "size": [8, 8], "reach": 9, "colour": "#ffffff", "fill": 2}})" + tail, ".screen.fill"},
    };
    RoomLights lights;
    lights.load(File);
    for (const auto& [text, says] : wrongs)
    {
        const std::string wrong = lights.load(text);
        check(wrong.find(says) != std::string::npos, "says \"" + std::string(says) + "\" (" + wrong + ")");
    }
    check(lights.of(435, {{827, 0, 0}}).lights.size() == 2, "... and the lights stay as they were");
}

void file(const char* path)
{
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    RoomLights lights;
    const std::string wrong = lights.load(text.str());
    check(in.good() && wrong.empty(), std::string(path) + ": " + wrong);
    check(!lights.of(435, {{827, 0, 0}}).lights.empty(), std::string(path) + ": the Pokemon Centers have lights");
}
}

int main(int argc, char** argv)
{
    places();
    numbers();
    lamps();
    mistakes();
    if (argc > 1) file(argv[1]);
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
