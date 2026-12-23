/*
    Duotone: the world effects' looks' unit tests (WorldLooks.h; Duotone docs/WORLD_EFFECTS.md):
      - a place nothing names is the DS's own picture (Neutral), and so is every place with the
        setting off;
      - the layers go over each other in their order (a kind's all, part of the day, weather, then
        the area's), and [subtle, strong] is read by the setting;
      - the part of the day goes over into the next round its change, whole the rest of the time;
      - a file with a mistake is refused by name and leaves the looks as they were;
      - every number has its own place in the shader's values;
      - the file given on the command line (Duotone's shaders/world_look.json) loads.

        cmake --build <build> --target duotone-worldlooks-tests && <build>/duotone-worldlooks-tests [world_look.json]
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "WorldLooks.h"

using namespace WorldLooks;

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

const Param& Of(const std::string& group, const std::string& key)
{
    for (const Param& p : Params()) if (group == p.group && key == p.key) return p;
    std::printf("no param %s.%s\n", group.c_str(), key.c_str());
    std::exit(2);
}
bool Near(float a, float b) { return std::abs(a - b) < 1e-4f; }

PartWeights Whole(Part p) { PartWeights w {}; w[p] = 1; return w; }

const char* File = R"({
  "_note": "ignored",
  "kinds": {
    "outdoors": {
      "all": {"grade": {"exposure": [1.1, 1.2], "contrast": 1.5}},
      "night": {"grade": {"exposure": 0.5, "light": "#ff8000"}},
      "rain": {"grade": {"saturation": 0.6}}
    }
  },
  "areas": [
    {"name": "A wood", "zones": [220, 221], "all": {"grade": {"contrast": 2}}, "night": {"grade": {"shade": [[0.1, 0.2, 0.3], [0.4, 0.5, 0.6]]}}}
  ]
})";

void layers()
{
    Looks l;
    check(l.at(Outdoors, 1, Whole(Day), Clear, Strong) == Neutral(), "no file: the DS's picture");
    check(l.load(File).empty(), "the file loads: " + l.load(File));
    check(l.at(Outdoors, 1, Whole(Day), Clear, Off) == Neutral(), "off: the DS's picture");
    check(l.at(Indoors, 1, Whole(Night), Rain, Strong) == Neutral(), "a kind with no layers: the DS's picture");
    check(l.at(Cave, 1, Whole(Night), Rain, Strong) == Neutral(), "a cave with no layers: the DS's picture");

    Values v = l.at(Outdoors, 1, Whole(Day), Clear, Subtle);
    check(Near(Get(v, "grade", "exposure"), 1.1f), "subtle = the first of two");
    check(Near(Get(v, "grade", "contrast"), 1.5f), "one number is both strengths'");
    check(Near(Get(v, "grade", "saturation"), 1), "what nothing names stays neutral");
    v = l.at(Outdoors, 1, Whole(Day), Clear, Strong);
    check(Near(Get(v, "grade", "exposure"), 1.2f), "strong = the second");

    v = l.at(Outdoors, 1, Whole(Night), Rain, Strong);
    check(Near(Get(v, "grade", "exposure"), 0.5f), "the part of the day goes over all");
    check(Near(Get(v, "grade", "light", 1), 128 / 255.0f) && Near(Get(v, "grade", "light", 2), 0), "a colour by its name");
    check(Near(Get(v, "grade", "saturation"), 0.6f), "the weather's layer");

    v = l.at(Outdoors, 221, Whole(Night), Clear, Strong);
    check(Near(Get(v, "grade", "contrast"), 2) && Near(Get(v, "grade", "exposure"), 0.5f), "the area goes over its kind, the rest is the kind's");
    check(Near(Get(v, "grade", "shade", 2), 0.6f), "two tints: strong");
    check(Near(Get(l.at(Outdoors, 221, Whole(Night), Clear, Subtle), "grade", "shade", 0), 0.1f), "two tints: subtle");
    check(l.areaName(220) == "A wood" && l.areaName(1).empty(), "the area's name");

    PartWeights half {};
    half[Day] = half[Night] = 0.5f;
    check(Near(Get(l.at(Outdoors, 1, half, Clear, Strong), "grade", "exposure"), 0.85f), "half way between two parts of the day");
}

void parts()
{
    std::array<int, 24> hours;
    for (int h = 0; h < 24; h++) hours[h] = h < 5 ? LateNight : h < 10 ? Morning : h < 17 ? Day : h < 20 ? Evening : Night;
    for (int m = 0; m < 24 * 60; m++)
    {
        const PartWeights w = PartsAt(hours, m);
        float sum = 0;
        for (float x : w) sum += x;
        if (!Near(sum, 1)) { check(false, "the parts of minute " + std::to_string(m) + " add up to " + std::to_string(sum)); return; }
    }
    check(Near(PartsAt(hours, 12 * 60)[Day], 1), "noon is day, whole");
    check(Near(PartsAt(hours, 17 * 60)[Day], 0.5f) && Near(PartsAt(hours, 17 * 60)[Evening], 0.5f), "half and half as it changes");
    check(Near(PartsAt(hours, 17 * 60 - 20)[Day], 1) && Near(PartsAt(hours, 17 * 60 + 20)[Evening], 1), "whole again 20 minutes away");
    check(Near(PartsAt(hours, 0)[Night], 0.5f) && Near(PartsAt(hours, 0)[LateNight], 0.5f), "over midnight");
}

void sky()
{
    std::array<int, 24> hours;      // (spring's: the sun is up from 5 to 20)
    for (int h = 0; h < 24; h++) hours[h] = h < 5 ? LateNight : h < 10 ? Morning : h < 17 ? Day : h < 20 ? Evening : Night;
    check(Near(SkyAt(hours, 5 * 60).side, -1) && Near(SkyAt(hours, 5 * 60).up, 0), "the sun rises in the east: shadows to the west");
    check(Near(SkyAt(hours, 12 * 60 + 30).side, 0) && Near(SkyAt(hours, 12 * 60 + 30).up, 1), "half way it is at its highest");
    check(SkyAt(hours, 19 * 60).side > 0.8f && SkyAt(hours, 19 * 60 + 59).up < 0.1f, "it sets in the west");
    check(Near(SkyAt(hours, 20 * 60).side, -1) && Near(SkyAt(hours, 20 * 60).up, 0), "then the moon rises");
    check(Near(SkyAt(hours, 30).side, 0) && Near(SkyAt(hours, 30).up, 1), "the moon is highest half way through the night, over midnight");
    for (int m = 1; m < 24 * 60; m++)
    {
        const Sky a = SkyAt(hours, m - 1), b = SkyAt(hours, m);
        if (std::abs(a.up - b.up) > 0.06f || (std::abs(a.side - b.side) > 0.01f && b.up > 0.06f))
            { check(false, "the light jumps at minute " + std::to_string(m)); return; }
    }
    hours.fill(Night);
    check(SkyAt(hours, 0).up >= 0 && SkyAt(hours, 23 * 60 + 59).up <= 1, "a table without a day");
}

void setting()
{
    check(OfSetting(NotChosen) == DeviceDefault, "no choice: the device's default");
    for (Strength s : {Off, Subtle, Strong}) check(OfSetting(s) == s, "a player's choice stays");
}

void refused()
{
    Looks l;
    l.load(File);
    const Values before = l.at(Outdoors, 221, Whole(Night), Rain, Strong);
    const struct { const char* json; const char* says; } wrong[] = {
        {"{", "not JSON"},
        {R"({"kinds": {"sea": {}}})", "kinds.sea"},
        {R"({"kinds": {"cave": {"noon": {}}}})", "kinds.cave.noon"},
        {R"({"kinds": {"cave": {"all": {"grade": {"exposur": 1}}}}})", "exposur"},
        {R"({"kinds": {"cave": {"all": {"grade": {"exposure": "bright"}}}}})", "grade.exposure"},
        {R"({"kinds": {"cave": {"all": {"grade": {"exposure": [1, 2, 3]}}}}})", "grade.exposure"},
        {R"({"kinds": {"cave": {"all": {"grade": {"light": [1, 2]}}}}})", "grade.light"},
        {R"({"kinds": {"cave": {"all": {"grade": {"light": "orange"}}}}})", "grade.light"},
        {R"({"areas": [{"name": "x"}]})", "areas.x"},
        {R"({"areas": [{"name": "x", "zones": [1]}, {"name": "y", "zones": [1]}]})", "two areas"},
    };
    for (const auto& w : wrong)
    {
        const std::string why = l.load(w.json);
        check(why.find(w.says) != std::string::npos, std::string("refused with \"") + w.says + "\": " + w.json + " -> \"" + why + "\"");
    }
    check(l.at(Outdoors, 221, Whole(Night), Rain, Strong) == before, "a refused file changes nothing");
}

void places()
{
    std::set<std::pair<int, int>> used;
    for (const Param& p : Params())
    {
        check(p.slot >= 0 && p.slot < Slots - 1 && p.at + p.size <= 4, std::string(p.group) + "." + p.key + " fits its slot (the last is the tests')");
        for (int i = 0; i < p.size; i++)
            check(used.emplace(p.slot, p.at + i).second, std::string(p.group) + "." + p.key + " shares its place");
        check(Defines().find(std::string("#define duo_") + p.group + "_" + p.key + " ") != std::string::npos, "the shader has its name");
    }
    Values glowing = Neutral();
    glowing[Of("glow", "amount").slot][Of("glow", "amount").at] = 0.1f;
    check(Glows(glowing) && !Glows(Neutral()), "a look with a glow says so, the neutral one not");
    int rates = 0;
    for (const Param& p : Params()) rates += p.rate;
    check(rates == 3 && Of("clouds", "wind").rate && Of("haze", "drift").rate && Of("motes", "speed").rate, "the speeds, and only they, are summed");
    check(OfField(2) == Rain && OfField(7) == Rain && OfField(5) == Snow && OfField(12) == Sand && OfField(9) == Mist, "the field's weathers");
    check(OfField(0) == Clear && OfField(0xFFFF) == Clear && OfField(-1) == Clear, "no weather, none known: clear");
}

void shipped(const char* path)
{
    std::ifstream f(path);
    std::stringstream s;
    s << f.rdbuf();
    Looks l;
    const std::string why = f ? l.load(s.str()) : "can't read it";
    check(why.empty(), std::string(path) + ": " + why);
}
}

int main(int argc, char** argv)
{
    layers();
    parts();
    sky();
    setting();
    refused();
    places();
    if (argc > 1) shipped(argv[1]);
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
