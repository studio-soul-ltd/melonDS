/*
    Duotone: the world effects' looks' unit tests (WorldLooks.h; Duotone docs/WORLD_EFFECTS.md):
      - a place nothing names is the DS's own picture (Neutral), and so is every place with the
        setting off;
      - the layers go over each other in their order (a kind's all, part of the day, weather, then
        the area's), and [subtle, strong] is read by the setting;
      - the part of the day goes over into the next round its change, whole the rest of the time;
      - a file with a mistake is refused by name and leaves the looks as they were;
      - every number has its own place in the shader's values;
      - a day's clouds: the same for the same date, in their season's ranges, none on a clear day,
        under the weather, and one day goes over into the next without a jump;
      - the file given on the command line (Duotone's shaders/world_look.json) loads.

        cmake --build <build> --target duotone-worldlooks-tests && <build>/duotone-worldlooks-tests [world_look.json]
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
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

PartWeights WholeDay(Part p) { PartWeights w {}; w[p] = 1; return w; }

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
    check(l.at(Outdoors, 1, WholeDay(Day), Clear, All(Strong)) == Neutral(), "no file: the DS's picture");
    check(l.load(File).empty(), "the file loads: " + l.load(File));
    check(l.at(Outdoors, 1, WholeDay(Day), Clear, All(Off)) == Neutral(), "off: the DS's picture");
    check(l.at(Indoors, 1, WholeDay(Night), Rain, All(Strong)) == Neutral(), "a kind with no layers: the DS's picture");
    check(l.at(Cave, 1, WholeDay(Night), Rain, All(Strong)) == Neutral(), "a cave with no layers: the DS's picture");

    Values v = l.at(Outdoors, 1, WholeDay(Day), Clear, All(Subtle));
    check(Near(Get(v, "grade", "exposure"), 1.1f), "subtle = the first of two");
    check(Near(Get(v, "grade", "contrast"), 1.5f), "one number is both strengths'");
    check(Near(Get(v, "grade", "saturation"), 1), "what nothing names stays neutral");
    v = l.at(Outdoors, 1, WholeDay(Day), Clear, All(Strong));
    check(Near(Get(v, "grade", "exposure"), 1.2f), "strong = the second");

    v = l.at(Outdoors, 1, WholeDay(Night), Rain, All(Strong));
    check(Near(Get(v, "grade", "exposure"), 0.5f), "the part of the day goes over all");
    check(Near(Get(v, "grade", "light", 1), 128 / 255.0f) && Near(Get(v, "grade", "light", 2), 0), "a colour by its name");
    check(Near(Get(v, "grade", "saturation"), 0.6f), "the weather's layer");

    v = l.at(Outdoors, 221, WholeDay(Night), Clear, All(Strong));
    check(Near(Get(v, "grade", "contrast"), 2) && Near(Get(v, "grade", "exposure"), 0.5f), "the area goes over its kind, the rest is the kind's");
    check(Near(Get(v, "grade", "shade", 2), 0.6f), "two tints: strong");
    check(Near(Get(l.at(Outdoors, 221, WholeDay(Night), Clear, All(Subtle)), "grade", "shade", 0), 0.1f), "two tints: subtle");
    check(l.areaName(220) == "A wood" && l.areaName(1).empty(), "the area's name");

    PartWeights half {};
    half[Day] = half[Night] = 0.5f;
    check(Near(Get(l.at(Outdoors, 1, half, Clear, All(Strong)), "grade", "exposure"), 0.85f), "half way between two parts of the day");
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

// (one season without a clear day, one without any other)
const char* Skies = R"("skies": {
    "spring": {"clear": 0.2, "size": [6, 12], "cover": [0.3, 0.5], "soft": [0.08, 0.12], "wind": [1, 1.5]},
    "summer": {"clear": 0.5, "size": [4, 7], "cover": [0.2, 0.3], "soft": [0.06, 0.1], "wind": [0.5, 0.8]},
    "autumn": {"clear": 0, "size": [5, 16], "cover": [0.3, 0.6], "soft": [0.08, 0.16], "wind": [1.3, 2]},
    "winter": {"clear": 1, "size": [11, 18], "cover": [0.5, 0.65], "soft": [0.14, 0.2], "wind": [0.6, 0.9]}})";
const std::string SkyFile = std::string(R"({"kinds": {"outdoors": {
    "all": {"clouds": {"size": 9, "wind": [2, 1]}, "sun": {"dark": 0.3}}, "day": {"clouds": {"dark": 0.2, "sunny": 0.05}},
    "rain": {"clouds": {"dark": 0, "sunny": 0}}}, "cave": {"all": {"clouds": {"size": 9}}}}, )") + Skies + "}";
constexpr long long SomeDay = 2461000;      // (November 2025; any will do)

float Clouds(const Values& v, const char* key, int at = 0) { return Get(v, "clouds", key, at); }

void clouds()
{
    Looks l;
    check(!l.cloudsOf(Spring, SomeDay), "no skies in the file: no day's clouds");
    const std::string why = l.load(SkyFile);
    check(why.empty(), "the file with skies loads: " + why);

    Looks again;
    again.load(SkyFile);
    const auto on = [&](Season s, long long day) { return *l.cloudsOf(s, day); };
    for (int s = 0; s < Seasons; s++)
    {
        const DayClouds a = on(Season(s), SomeDay), b = *again.cloudsOf(Season(s), SomeDay);
        check(a.clear == b.clear && a.size == b.size && a.cover == b.cover && a.soft == b.soft && a.wind == b.wind, "the same date has the same sky");
    }
    const DayClouds spring = on(Spring, SomeDay);
    check(Near(spring.size, 11.919204f), "... on every machine (" + std::to_string(spring.size) + ")");

    check(!l.at(Outdoors, 1, WholeDay(Day), Clear, All(Subtle), on(Winter, SomeDay))[Of("clouds", "dark").slot][Of("clouds", "dark").at], "a clear day draws no cloud");
    check(Near(Clouds(l.at(Outdoors, 1, WholeDay(Day), Clear, All(Subtle), on(Winter, SomeDay)), "sunny"), 0.05f), "... and is sunny all over");
    const DayClouds autumn = on(Autumn, SomeDay);
    Values v = l.at(Outdoors, 1, WholeDay(Day), Clear, All(Subtle), autumn);
    check(Near(Clouds(v, "dark"), 0.2f) && Near(Clouds(v, "size"), autumn.size) && Near(Clouds(v, "cover"), autumn.cover)
          && Near(Clouds(v, "soft"), autumn.soft), "the day's clouds go over the place's");
    check(Near(Clouds(v, "wind"), 2 * autumn.wind) && Near(Clouds(v, "wind", 1), autumn.wind), "the wind is times the place's, both ways");
    check(Clouds(l.at(Outdoors, 1, WholeDay(Day), Rain, All(Subtle), autumn), "dark") == 0, "the weather goes over the day's clouds");
    check(Near(Clouds(l.at(Cave, 1, WholeDay(Day), Clear, All(Subtle), autumn), "size"), 9), "no sky in a cave");
    check(l.at(Outdoors, 1, WholeDay(Day), Clear, All(Off), autumn) == Neutral(), "off: none");
}

// Every season's days stay in its ranges and use the whole of them, as many are clear as it says, and
// no two in a row have clouds alike. `seasons`: what the file says. A year's days in each.
void aYearOfSkies(const Looks& l, const std::array<std::array<float, 9>, Seasons>& says)
{
    for (int s = 0; s < Seasons; s++)
    {
        const std::string name = Name(Season(s));
        int clear = 0, alike = 0;
        std::array<float, 4> least, most;
        least.fill(1e9f); most.fill(-1e9f);
        std::optional<DayClouds> before;
        for (int d = 0; d < 365; d++)
        {
            const DayClouds c = *l.cloudsOf(Season(s), SomeDay + d);
            const std::array<float, 4> n {c.size, c.cover, c.soft, c.wind};
            for (int i = 0; i < 4; i++) { least[i] = std::min(least[i], n[i]); most[i] = std::max(most[i], n[i]); }
            clear += c.clear;
            alike += before && std::abs(before->size - c.size) < 0.2f * (says[s][2] - says[s][1]);
            before = c;
        }
        check(std::abs(clear / 365.0f - says[s][0]) < 0.06f, name + ": " + std::to_string(clear) + " clear days in a year");
        check(alike == 0, name + ": " + std::to_string(alike) + " days with clouds the size of the day before's");
        for (int i = 0; i < 4; i++)
        {
            const float lo = says[s][1 + 2 * i], hi = says[s][2 + 2 * i], span = hi - lo;
            check(least[i] >= lo && most[i] <= hi, name + ": inside its range, number " + std::to_string(i));
            check(least[i] < lo + 0.05f * span + 1e-6f && most[i] > hi - 0.05f * span - 1e-6f, name + ": uses all of its range, number " + std::to_string(i));
        }
    }
}

void aYear()
{
    Looks l;
    l.load(SkyFile);
    aYearOfSkies(l, {{{0.2f, 6, 12, 0.3f, 0.5f, 0.08f, 0.12f, 1, 1.5f}, {0.5f, 4, 7, 0.2f, 0.3f, 0.06f, 0.1f, 0.5f, 0.8f},
                      {0, 5, 16, 0.3f, 0.6f, 0.08f, 0.16f, 1.3f, 2}, {1, 11, 18, 0.5f, 0.65f, 0.14f, 0.2f, 0.6f, 0.9f}}});
}

// From one day's clouds to the next's: no jump in what is seen, and never another size while there
// are clouds to see.
void easing()
{
    Looks l;
    l.load(SkyFile);
    const auto day = [&](Season s) { return l.at(Outdoors, 1, WholeDay(Day), Clear, All(Subtle), l.cloudsOf(s, SomeDay)); };
    const auto over = [&](Values shown, const Values& to, const std::string& what) {
        int frames = 0;
        for (; frames < 1000 && shown != to; frames++)
        {
            const Values before = shown;
            Ease(shown, to, 0.05f);
            if (std::abs(Clouds(shown, "dark") - Clouds(before, "dark")) > 0.02f || std::abs(Clouds(shown, "sunny") - Clouds(before, "sunny")) > 0.01f)
                { check(false, what + ": jumps at frame " + std::to_string(frames)); return; }
            if (Clouds(shown, "size") != Clouds(before, "size") && Clouds(before, "dark") > 0)
                { check(false, what + ": another size in sight, frame " + std::to_string(frames)); return; }
        }
        check(shown == to && frames < 400, what + ": there after " + std::to_string(frames) + " frames");
    };
    over(day(Spring), day(Autumn), "clouds to clouds");
    over(day(Spring), day(Winter), "clouds to a clear day");
    over(day(Winter), day(Summer), "a clear day to clouds");
    over(day(Autumn), l.at(Outdoors, 1, WholeDay(Day), Rain, All(Subtle), l.cloudsOf(Autumn, SomeDay)), "a day's clouds to rain");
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
    const Values before = l.at(Outdoors, 221, WholeDay(Night), Rain, All(Strong));
    const struct { const char* json; const char* says; } wrong[] = {
        {"{", "not JSON"},
        {R"({"kinds": {"sea": {}}})", "kinds.sea"},
        {R"({"kinds": {"cave": {"noon": {}}}})", "kinds.cave.noon"},
        {R"({"kinds": {"cave": {"all": {"grade": {"exposur": 1}}}}})", "exposur"},
        {R"({"kinds": {"cave": {"all": {"grade": {"exposure": "bright"}}}}})", "grade.exposure"},
        {R"({"kinds": {"cave": {"all": {"grade": {"exposure": [1, 2, 3]}}}}})", "grade.exposure"},
        {R"({"kinds": {"cave": {"all": {"grade": {"light": [1, 2]}}}}})", "grade.light"},
        {R"({"kinds": {"cave": {"all": {"grade": {"light": "orange"}}}}})", "grade.light"},
        {R"({"skies": {"monsoon": {}}})", "skies.monsoon"},
        {R"({"skies": {"spring": {"clear": 2}}})", "skies.spring.clear"},
        {R"({"skies": {"spring": {"clear": 0.5, "size": [9, 4]}}})", "skies.spring.size"},
        {R"({"skies": {"spring": {"clear": 0.5, "size": [4, 9], "cover": [35, 50]}}})", "skies.spring.cover"},
        {R"({"skies": {"spring": {"clear": 0.5, "size": [4, 9], "cover": [0.3, 0.5], "soft": [0.1, 0.6]}}})", "skies.spring.soft"},
        {R"({"skies": []})", "skies: not a set"},
        {R"({"skies": {}})", "skies.spring"},
        {R"({"areas": [{"name": "x"}]})", "areas.x"},
        {R"({"areas": [{"name": "x", "zones": [1]}, {"name": "y", "zones": [1]}]})", "two areas"},
    };
    for (const auto& w : wrong)
    {
        const std::string why = l.load(w.json);
        check(why.find(w.says) != std::string::npos, std::string("refused with \"") + w.says + "\": " + w.json + " -> \"" + why + "\"");
    }
    check(l.at(Outdoors, 221, WholeDay(Night), Rain, All(Strong)) == before, "a refused file changes nothing");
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
    for (const char* key : {"pool", "beam", "dust", "glass", "bloom", "spill", "lamps", "screens"})
    {
        Values lit = Neutral();
        lit[Of("room", key).slot][Of("room", key).at] = 0.1f;
        check(Lit(lit) && !Lit(Neutral()), std::string("a look with a room's ") + key + " wants its lights, the neutral one not");
    }
    Values sky = Neutral();
    sky[Of("sky", "there").slot][Of("sky", "there").at] = 0.1f;
    check(Lit(sky), "... and so does one with a sky behind its ways out");
    int rates = 0;
    for (const Param& p : Params()) rates += p.rate;
    check(rates == 7 && Of("clouds", "wind").rate && Of("haze", "drift").rate && Of("motes", "speed").rate
          && Of("water", "speed").rate && Of("water", "flow").rate && Of("room", "drift").rate && Of("sky", "twinkle").rate, "the speeds, and only they, are summed");
    for (const char* key : {"net", "swell", "glints", "tint"})
    {
        Values wet = Neutral();
        wet[Of("water", key).slot][Of("water", key).at] = 0.5f;
        check(Moves(wet), std::string("a look with water.") + key + " has moving water");
    }
    check(!Moves(Neutral()), "the neutral one has none");
    check(ParamNamed("water.net") >= 0 && ParamNamed("water") < 0 && ParamNamed("net") < 0, "a number is found by its whole name");
    check(OfField(2) == Rain && OfField(7) == Rain && OfField(5) == Snow && OfField(12) == Sand && OfField(9) == Mist, "the field's weathers");
    check(OfField(0) == Clear && OfField(0xFFFF) == Clear && OfField(-1) == Clear, "no weather, none known: clear");
}

// The pieces of a look with a setting of their own.
void pieces()
{
    const auto of = [](Strength whole, int light, int shadows, int mood) { return StrengthsOf(whole, {Same, light, shadows, mood}); };
    check(of(Subtle, Same, Same, Same) == All(Subtle) && of(Strong, Same, Same, Same) == All(Strong), "nothing chosen: all as strong as the whole");
    check(of(Off, Strong, Strong, Strong) == All(Off), "the whole off: all of it");
    check(of(Subtle, Strong, Off, Strong) == Strengths {Subtle, Strong, Off, Strong}, "each piece at its own");
    check(of(Strong, Off, Same, Same) == Strengths {Strong, Off, Strong, Strong}, "the shadows stay without the windows' light");
    check(of(Strong, 7, -5, Off) == Strengths {Strong, Strong, Strong, Off}, "a number that is no strength: as the whole");

    Looks l;
    const std::string wrong = l.load(R"({"kinds": {
        "indoors": {"all": {"grade": {"exposure": [0.8, 0.6], "light": [[1.1, 1, 1], [1.2, 1, 1]]}, "glow": {"amount": [0.1, 0.2]},
                            "room": {"pool": [0.3, 0.6], "day": [0.3, 0.6], "shadow": [0.5, 1], "slant": 2}}, "evening": {"grade": {"vignette": [0.1, 0.2]}}},
        "outdoors": {"all": {"grade": {"exposure": [0.8, 0.6]}}}, "cave": {"all": {"grade": {"exposure": [0.8, 0.6]}}}},
        "areas": [{"name": "Hall", "zones": [5], "all": {"grade": {"exposure": [0.7, 0.5]}}}]})");
    check(wrong.empty(), "the pieces' file loads: " + wrong);
    const auto look = [&](Kind kind, int zone, Strengths s) { return l.at(kind, zone, WholeDay(Evening), Clear, s); };
    Values v = look(Indoors, 1, {Strong, Subtle, Subtle, Off});
    check(Near(Get(v, "glow", "amount"), 0.2f) && Near(Get(v, "room", "pool"), 0.3f) && Near(Get(v, "room", "shadow"), 0.5f), "each number at its piece's strength");
    check(Get(v, "grade", "exposure") == 1 && Get(v, "grade", "light") == 1 && Get(v, "grade", "vignette") == 0, "a room's mood off: the game's brightness and colours");
    check(Get(look(Indoors, 5, {Strong, Strong, Strong, Off}), "grade", "exposure") == 1, "... in an area of its own too");
    v = look(Indoors, 5, {Subtle, Off, Off, Strong});
    check(!Lit(v) && Get(v, "room", "shadow") == 0 && Near(Get(v, "room", "slant"), 1) && Near(Get(v, "grade", "exposure"), 0.5f), "the windows' light off: all of it, the mood as chosen");
    v = look(Indoors, 1, {Strong, Off, Strong, Strong});
    check(Get(v, "room", "pool") == 0 && Near(Get(v, "room", "day"), 0.6f), "... but it is day for people's shadows all the same");
    for (const Kind kind : {Outdoors, Cave})
        check(look(kind, 1, {Subtle, Strong, Strong, Off}) == look(kind, 1, All(Subtle)), std::string("the pieces change nothing in a place of kind ") + Name(kind));
    check(look(Indoors, 1, All(Off)) == Neutral(), "all off: the DS's picture");
    const auto shadows = [](const std::string& key) { return key == "shadow" || key == "holds" || key == "tall" || key == "lean" || key == "fades" || key == "side" || key == "day"; };
    const std::set<std::string> rooms {"room", "sky", "outside", "wind"};      // (the groups only a room has)
    for (const Param& p : Params())
        check(PieceOf(p, Indoors) == (std::string(p.group) == "grade" ? RoomMood : !rooms.count(p.group) ? Whole : shadows(p.key) ? PeopleShadows : WindowLight),
              std::string(p.group) + "." + p.key + " is of its piece");
}

void shipped(const char* path)
{
    std::ifstream f(path);
    std::stringstream s;
    s << f.rdbuf();
    Looks l;
    const std::string why = f ? l.load(s.str()) : "can't read it";
    check(why.empty(), std::string(path) + ": " + why);
    if (!why.empty()) return;
    // (`day` is people's shadows' own copy of `pool`: "Window light" can be off without them)
    int apart = 0;
    for (int zone = 0; zone < 615; zone++)
        for (int part = 0; part < Parts; part++)
            for (const Strength s : {Subtle, Strong})
            {
                PartWeights parts {};
                parts[part] = 1;
                const Values v = l.at(Indoors, zone, parts, Clear, All(s));
                apart += !Near(Get(v, "room", "day"), Get(v, "room", "pool"));
            }
    check(apart == 0, std::string(path) + ": room.day is room.pool everywhere");
    for (int season = 0; season < Seasons; season++)
    {
        int clear = 0, inARow = 0, longest = 0;
        for (int d = 0; d < 365; d++)
        {
            const std::optional<DayClouds> c = l.cloudsOf(Season(season), SomeDay + d);
            if (!c) { check(false, std::string(path) + ": no skies"); return; }
            clear += c->clear;
            longest = std::max(longest, inARow = c->clear ? inARow + 1 : 0);
        }
        std::printf("  %s: %d of 365 days clear, %d in a row at most\n", Name(Season(season)), clear, longest);
    }
}
}

int main(int argc, char** argv)
{
    layers();
    parts();
    sky();
    clouds();
    aYear();
    easing();
    setting();
    refused();
    places();
    pieces();
    if (argc > 1) shipped(argv[1]);
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
