/*
    Duotone: the room lights' unit tests (RoomLights.h; Duotone docs/WORLD_EFFECTS.md "Light in rooms"):
      - a map file's lights are where the zone's matrix puts the file, for every zone that uses it; a zone's own
        entry takes their place; a zone with neither has none; never more than the shader has room for;
      - the shader's numbers undo the light's way: a place in the light comes back to the pane it came
        through, for each wall, the window's plane is 0 and the floor's furthest is 1;
      - lights going one way share a sheet of the shadow map, those of other walls have their own, up to the
        most there are; a sheet holds all of its windows' light, at the height of the floor and above it;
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
    const auto hall = lights.of(435, {{827, 0, 0}});
    check(hall.size() == 2, "a map file's lights");
    check(hall[0].across == 8 && hall[0].up == 2 && Near(hall[0].glass, 0.75f) && Near(hall[0].strength, 0.5f) && Near(hall[0].floor, 4), "a window's own numbers");
    check(hall[1].across == 1 && hall[1].up == 1 && hall[1].glass == 1 && hall[1].strength == 1 && hall[1].floor == 0, "... and those it has when nothing is said");
    const auto both = lights.of(8, {{5, 0, 0}, {827, 512, 0}, {900, 0, 512}});
    check(both.size() == 3 && Near(both[0].at[0], 524) && Near(both[0].at[2], 16) && Near(both[2].at[0], 40) && Near(both[2].at[2], 812), "each block's lights where the block is");
    check(both[0].inside == std::array<float, 4> {524, -4, 740, 304} && both[2].inside[0] < -1e4f, "... and so is the room between its walls, if it says");
    check(lights.of(9, {{5, 0, 0}}).empty() && lights.of(9, {}).empty(), "a room nobody wrote has none");
    const auto ours = lights.of(221, {{827, 0, 0}});
    check(ours.size() == 1 && Near(ours[0].at[0], 100), "a zone's own entry takes the place of its map files'");
    check(lights.of(8, std::vector<RoomLights::Block>(6, {827, 0, 0})).size() == size_t(RoomLights::Most), "never more than the shader takes");
}

void numbers()
{
    RoomLights lights;
    lights.load(File);
    auto all = lights.of(8, {{827, 0, 0}, {900, 0, 0}});
    all.push_back(lights.of(221, {})[0]);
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
    check(Near(RoomLights::NumbersOf(all[0], slant, south, 2)[5][0], 2) && RoomLights::NumbersOf(all[0], slant, south)[5][0] < 0, "a light's sheet goes along, none unless it is said");
    // a low sun against the way in (a window in the south wall): it still comes in
    const RoomLights::Numbers low = RoomLights::NumbersOf(all[2], 0.1f, 0.5f);
    check(std::isfinite(low[2][2]) && low[2][2] < 0, "light always goes into the room");
}

void sheets()
{
    RoomLights lights;
    lights.load(File);
    const float slant = 1.4f, south = 0.3f;
    std::vector<RoomLights::Light> all = lights.of(8, {{827, 0, 0}, {900, 0, 0}});       // east, south, north
    all.push_back(lights.of(221, {})[0]);                                               // west
    all.push_back(all[0]);
    all.back().at[2] += 400;
    const RoomLights::Sheets s = RoomLights::SheetsOf(all, slant, south);
    check(s.all.size() == 4 && s.of == std::vector<int> {0, 1, 2, 3, 0}, "a sheet for each way, shared by the windows of one wall");
    const RoomLights::Fall ways[] = {{slant, south}, {0, slant + south}, {0, south - slant}, {-slant, south}};
    int n = 0;
    for (const RoomLights::Fall& way : ways)
    {
        const RoomLights::Fall& got = s.all[n].fall;
        check(Near(got[0], way[0]) && Near(got[1], way[1]), "the way of sheet " + std::to_string(n++));
    }
    for (size_t i = 0; i < all.size(); i++)
    {
        const RoomLights::Sheet& sheet = s.all[s.of[i]];
        for (const float u : {0.0f, float(all[i].across)})
            for (const float v : {0.0f, float(all[i].up)})
                for (const float f : {0.0f, 7.0f, 30.0f})
                {
                    const RoomLights::Vec p = Fallen(all[i], u, v, f, slant + (i == 1 ? south : i == 2 ? -south : 0), i == 1 || i == 2 ? 0 : south);
                    const float x = p[0] + p[1] * sheet.fall[0] - sheet.x, z = p[2] + p[1] * sheet.fall[1] - sheet.z;
                    check(x > 3 && z > 3 && x < sheet.size - 3 && z < sheet.size - 3, "all of light " + std::to_string(i) + " is on its sheet");
                }
    }
    check(s.all[1].size < 60 && s.all[0].size > 700, "a sheet is no larger than its light");
    all[1].way = {1, 0.1f};
    all[2].way = {1, 0.2f};
    all[4].way = {1, 0.4f};
    const RoomLights::Sheets many = RoomLights::SheetsOf(all, slant, south);
    check(many.all.size() == size_t(RoomLights::MostSheets) && many.of == std::vector<int> {0, 1, 2, 3, -1}, "one way too many: nothing shades that light");
    check(RoomLights::SheetsOf({}, slant, south).all.empty(), "no lights, no sheets");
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
        {R"({"rooms": [{"name": "A", "maps": [1], "lights": []}]})", "rooms.A.lights: from 1 to 8"},
        {R"({"rooms": [{"name": "A", "maps": ["x"], "lights": []}]})", "rooms.A.maps: numbers"},
        {R"({"rooms": [{"name": "A", "maps": [1, 1], "lights": []}]})", "map 1 is in two rooms"},
        {R"({"rooms": [{"name": "A", "maps": [1065], "lights": []}]})", "name its zone"},
        {R"({"rooms": [{"name": "A", "map": [1], "lights": []}]})", "rooms.A.map: a room has no such thing"},
        {R"({"rooms": [{"name": "A", "maps": [1], "inside": [5, 0, 5, 9], "lights": [{}]}]})", "rooms.A.inside"},
        {head + "{}" + tail, "rooms.A.lights[0]: a light needs its window"},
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
    };
    RoomLights lights;
    lights.load(File);
    for (const auto& [text, says] : wrongs)
    {
        const std::string wrong = lights.load(text);
        check(wrong.find(says) != std::string::npos, "says \"" + std::string(says) + "\" (" + wrong + ")");
    }
    check(lights.of(435, {{827, 0, 0}}).size() == 2, "... and the lights stay as they were");
}

void file(const char* path)
{
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    RoomLights lights;
    const std::string wrong = lights.load(text.str());
    check(in.good() && wrong.empty(), std::string(path) + ": " + wrong);
    check(!lights.of(435, {{827, 0, 0}}).empty(), std::string(path) + ": the Pokemon Centers have lights");
}
}

int main(int argc, char** argv)
{
    places();
    numbers();
    sheets();
    mistakes();
    if (argc > 1) file(argv[1]);
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
