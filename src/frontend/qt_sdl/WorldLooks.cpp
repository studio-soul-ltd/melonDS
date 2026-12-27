/*
    Duotone: the world effects' looks (WorldLooks.h).
*/
#include "WorldLooks.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>
#include <QJsonDocument>
#include <QStringList>

namespace WorldLooks
{
namespace
{
const char* const KindNames[Kinds] = {"outdoors", "cave", "indoors"};
const char* const PartNames[Parts] = {"morning", "day", "evening", "night", "late_night"};
const char* const WeatherNames[Weathers] = {"clear", "rain", "snow", "sand", "mist"};
constexpr float RiseMinutes = 20;   // the sun's (the moon's) light comes and goes this long at the horizon
constexpr int BlendMinutes = 15;    // a change of the day's part is spread this far either side

// one value of `size` numbers: a number, [r, g, b] or "#rrggbb"
bool ReadValue(const QJsonValue& v, int size, std::array<float, 3>& out)
{
    if (size == 1)
    {
        out[0] = float(v.toDouble());
        return v.isDouble();
    }
    if (v.isString() && size == 3)
    {
        const QString c = v.toString();
        bool hex = false;
        const unsigned rgb = c.mid(1).toUInt(&hex, 16);
        if (c.size() != 7 || c[0] != '#' || !hex) return false;
        for (int i = 0; i < 3; i++) out[i] = (rgb >> (16 - 8 * i) & 255) / 255.0f;
        return true;
    }
    const QJsonArray a = v.toArray();
    if (a.size() != size) return false;
    for (int i = 0; i < size; i++)
    {
        if (!a[i].isDouble()) return false;
        out[i] = float(a[i].toDouble());
    }
    return true;
}

// ... or two of them, [subtle, strong]
bool ReadPair(const QJsonValue& v, int size, std::array<std::array<float, 3>, 2>& out)
{
    if (ReadValue(v, size, out[0])) { out[1] = out[0]; return true; }
    const QJsonArray a = v.toArray();
    return a.size() == 2 && ReadValue(a[0], size, out[0]) && ReadValue(a[1], size, out[1]);
}

template <int N> int Find(const char* const (&names)[N], const QString& name)
{
    for (int i = 0; i < N; i++) if (name == QLatin1String(names[i])) return i;
    return -1;
}
}

const char* Name(Kind k) { return KindNames[k]; }
const char* Name(Part p) { return PartNames[p]; }
const char* Name(Weather w) { return WeatherNames[w]; }

Weather OfField(int w)
{
    static const Weather of[15] = {Clear, Snow, Rain, Sand, Snow, Snow, Rain, Rain, Snow, Mist, Mist, Mist, Sand, Mist, Mist};
    return w >= 0 && w < 15 ? of[w] : Clear;
}

Strengths StrengthsOf(Strength whole, const Choices& chosen)
{
    if (whole == Off) return All(Off);
    Strengths s = All(whole);
    for (int p = WindowLight; p < Pieces; p++) if (chosen[p] >= Off && chosen[p] <= Strong) s[p] = Strength(chosen[p]);
    return s;
}

Piece PieceOf(const Param& p, Kind kind) { return p.piece == RoomMood && kind != Indoors ? Whole : p.piece; }

const std::vector<Param>& Params()
{
    static const std::vector<Param> params = {
        {"grade", "exposure",   0, 0, 1, {1}, false, RoomMood},          // brightness, times
        {"grade", "contrast",   0, 1, 1, {1}, false, RoomMood},          // away from the middle grey, times
        {"grade", "saturation", 0, 2, 1, {1}, false, RoomMood},          // 0 grey, 1 as it is
        {"grade", "vignette",   0, 3, 1, {0}, false, RoomMood},          // the corners darker, 0..1
        {"grade", "light",      1, 0, 3, {1, 1, 1}, false, RoomMood},    // the bright parts' tint, times
        {"grade", "shade",      2, 0, 3, {1, 1, 1}, false, RoomMood},    // the dark parts' tint, times
        {"clouds", "dark",      3, 0, 1, {0}},          // how dark a cloud's shadow is, 0..1
        {"clouds", "cover",     3, 1, 1, {0.5f}},       // how much of the ground they shade, 0..1
        {"clouds", "soft",      3, 2, 1, {0.15f}},      // the width of a shadow's edge, 0..1
        {"clouds", "sunny",     3, 3, 1, {0}},          // the ground between them brighter, 0..1
        {"clouds", "wind",      4, 0, 2, {0.4f, 0.15f}, true},   // tiles a second, east and south
        {"clouds", "size",      4, 2, 1, {12}},         // tiles across one
        {"clouds", "shade",     14, 0, 3, {0.86f, 0.95f, 1.12f}},    // their shadows' tint, times (lit by the sky: bluer)
        {"haze", "colour",      5, 0, 3, {1, 1, 1}},
        {"haze", "amount",      5, 3, 1, {0}},          // of the colour where it is thickest, 0..1
        {"haze", "from",        6, 0, 1, {4}},          // where it starts: tiles further than the player
        {"haze", "to",          6, 1, 1, {16}},         // ... and is thickest
        {"haze", "patchy",      6, 2, 1, {0}},          // 0 even, 1 in drifting banks
        {"haze", "drift",       6, 3, 1, {0.3f}, true}, // the banks' speed, tiles a second
        {"glow", "amount",      7, 0, 1, {0}},          // the light spilling from bright parts, times
        {"glow", "from",        7, 1, 1, {0.8f}},       // how bright a part must be to glow, 0..1
        {"glow", "warm",        7, 2, 1, {0}},          // how much brighter yellow and orange parts count (lamps, windows)
        {"glow", "wide",        7, 3, 1, {0.5f}},       // 0 a tight glow, 1 a wide one
        {"glow", "colour",      8, 0, 3, {1, 1, 1}},
        {"glow", "black",       21, 3, 1, {1}},         // how much of it spills over the black round a room, where nothing is drawn, 0..1
        {"motes", "amount",     9, 0, 1, {0}},          // the specks in the air: how bright, 0..1
        {"motes", "many",       9, 1, 1, {0.4f}},       // of the places for one, how many have it, 0..1
        {"motes", "size",       9, 2, 1, {0.06f}},      // tiles across
        {"motes", "blink",      9, 3, 1, {0}},          // 1 they light up and go out (fireflies)
        {"motes", "colour",     10, 0, 3, {1, 1, 1}},
        {"motes", "speed",      10, 3, 1, {0.5f}, true},// how fast they wander
        {"sun", "dark",         11, 0, 1, {0}},         // how dark the shadows of the sun are, 0..1 (0: the game's painted ones stay)
        {"sun", "away",         11, 1, 1, {0.5f}},      // of that, how much on a side turned away from it, 0..1
        {"sun", "soft",         11, 2, 1, {0.06f}},     // half the width of a shadow's edge, tiles
        {"sun", "long",         12, 0, 1, {1}},         // a shadow's length to the side when the sun is lowest, times the height
        {"sun", "south",        12, 1, 1, {0.5f}},      // ... and towards the camera, all day
        {"sun", "shade",        13, 0, 3, {1, 1, 1}},   // the shadows' tint, times
        {"water", "net",        15, 0, 1, {0}},         // the net of light on it: how bright, 0..1
        {"water", "swell",      15, 1, 1, {0}},         // the wide bands lighter and darker, 0..1
        {"water", "glints",     15, 2, 1, {0}},         // the stars of light that open and close, 0..1
        {"water", "many",       15, 3, 1, {0.2f}},      // of the places for one, how many have it, 0..1
        {"water", "light",      16, 0, 3, {1, 1, 1}},   // the colour of net and glints
        {"water", "speed",      16, 3, 1, {1}, true},   // how fast they change
        {"water", "tint",       17, 0, 3, {1, 1, 1}},   // the water itself, times, away from its edge
        {"water", "size",       17, 3, 1, {1.6f}},      // tiles across a mesh of the net
        {"water", "flow",       18, 0, 2, {0.12f, 0.05f}, true},     // the way it drifts: tiles a second, east and south
        {"water", "texels",     18, 2, 1, {16}},        // drawn in squares, this many a tile (0: smooth)
        {"water", "shadow",     18, 3, 1, {1}},         // how much of the sun's shadows lies on it, 0..1
        {"room", "pool",        19, 0, 1, {0}, false, WindowLight},         // daylight through a room's windows (RoomLights.h): how much brighter where it falls
        {"room", "beam",        19, 1, 1, {0}, false, WindowLight},         // ... how much of it shows in the air at most, 0..1
        {"room", "dust",        19, 2, 1, {0}, false, WindowLight},         // ... the specks in it (the motes' own many, size, speed), 0..1
        {"room", "glass",       19, 3, 1, {0}, false, WindowLight},         // ... and how much the panes shine, 0..1
        {"room", "colour",      20, 0, 3, {1, 1, 1}, false, WindowLight},
        {"room", "slant",       20, 3, 1, {1}, false, WindowLight},         // how far into the room it goes, a unit down
        {"room", "south",       21, 0, 1, {0}, false, WindowLight},         // ... and towards the camera
        {"room", "streaks",     21, 1, 1, {0}, false, WindowLight},         // the threads in a beam, brighter and darker by so much, 0..1
        {"room", "shadow",      22, 0, 1, {0}, false, PeopleShadows},       // people's shadows, away from the windows (melonDS::PeopleShadows.h): how much darker the floor is beside one, 0..1
        {"room", "holds",       11, 3, 1, {0.5f}, false, PeopleShadows},    // ... and how much of the light on it they keep back, 0..1
        {"room", "tall",        13, 3, 1, {1}, false, PeopleShadows},       // ... how long it is, times the person's height
        {"room", "lean",        12, 2, 1, {0.5f}, false, PeopleShadows},    // ... how far it leans towards the camera, for each unit away from the window
        {"room", "fades",       8, 3, 1, {0.5f}, false, PeopleShadows},     // ... how dark it is yet deep in the room, of what it is beside the window
        {"room", "bloom",       22, 1, 1, {0}, false, WindowLight},         // the glow round its panes, times glow.amount
        {"room", "spill",       22, 2, 1, {0}, false, WindowLight},         // the daylight round where it falls: how much brighter
        {"room", "reach",       22, 3, 1, {4}, false, WindowLight},         // ... to how many tiles away
        {"room", "shaft",       14, 3, 1, {4}, false, WindowLight},         // how wide a shaft of a beam is, tiles
        {"room", "lamps",       23, 0, 1, {0}, false, WindowLight},         // the light of its lamps (RoomLights.h): how bright, times each one's own
        {"room", "people",      23, 1, 1, {0}, false, WindowLight},         // how much of their own colours people keep away from the lamps, 0..1
        {"room", "screens",     23, 2, 1, {0}, false, WindowLight},         // ... and what its screens throw round them
        {"room", "shine",       23, 3, 1, {0}, false, WindowLight},         // how strongly lamps and screens glow, times glow.amount
        {"sky", "there",        24, 0, 1, {0}, false, WindowLight},         // the sky in the panes and in the open ways out, in place of what the game draws there, 0..1
        {"sky", "stars",        24, 1, 1, {0}, false, WindowLight},         // ... how bright its stars are, 0..1
        {"sky", "twinkle",      24, 2, 1, {1}, true, WindowLight},          // ... how fast they come and go (by the overlay clock: IronWorld)
        {"sky", "low",          25, 0, 3, {1, 1, 1}, false, WindowLight},   // ... its colour low down
        {"sky", "high",         26, 0, 3, {1, 1, 1}, false, WindowLight},   // ... and high up
        {"outside", "light",    27, 0, 3, {1, 1, 1}, false, WindowLight},   // the place behind an open way out (Outlook.h): its light, times what it has at midday
        {"outside", "haze",     27, 3, 1, {0}, false, WindowLight},         // ... and how much of the sky's low colour lies over it at a distance of 8 tiles, 0..1
        {"outside", "lamps",    28, 1, 1, {0}, false, WindowLight},         // ... and the light of its lamps, 0..1
        {"room", "side",        26, 3, 1, {0.5f}, false, PeopleShadows},    // how dark people's one shadow is where a room is open to the east or west, of a window's, 0..1
        {"room", "day",         28, 2, 1, {0}, false, PeopleShadows},       // how bright the daylight is for people's shadows, against the sun and the lamps: as `pool`, but there with the windows' light off too
        {"wind", "many",        24, 3, 1, {0}, false, WindowLight},         // what the wind carries in at the open ways out (Drift.h): how much, times
        {"wind", "gusts",       25, 3, 1, {1}, false, WindowLight},         // ... and how strong its gusts are, times
        {"wind", "lines",       28, 0, 1, {0}, false, WindowLight},         // ... and the lines of the wind itself: how many and how clear, 0..1
        {"room", "drift",       21, 2, 1, {0.05f}, true, WindowLight},   // how fast those change
    };
    return params;
}

int ParamNamed(const std::string& name)
{
    for (size_t i = 0; i < Params().size(); i++)
        if (name == std::string(Params()[i].group) + "." + Params()[i].key) return int(i);
    return -1;
}

namespace
{
const Param* ParamOf(const std::string& group, const std::string& key)
{
    for (const Param& p : Params()) if (group == p.group && key == p.key) return &p;
    return nullptr;
}

// A day's clouds over the look's own.
void Lay(const DayClouds& day, Values& to)
{
    const auto number = [&](const char* key) -> float& { const Param& p = *ParamOf("clouds", key); return to[p.slot][p.at]; };
    if (day.clear) number("dark") = 0;
    number("size") = day.size;
    number("cover") = day.cover;
    number("soft") = day.soft;
    const Param& wind = *ParamOf("clouds", "wind");
    for (int i = 0; i < wind.size; i++) to[wind.slot][wind.at + i] *= day.wind;
}

// What the clouds themselves are like: not how dark, nor how sunny it is between them.
void CopyClouds(const Values& from, Values& to)
{
    for (const char* key : {"size", "cover", "soft", "wind", "shade"})
    {
        const Param& p = *ParamOf("clouds", key);
        for (int i = p.at; i < p.at + p.size; i++) to[p.slot][i] = from[p.slot][i];
    }
}
}

Values Neutral()
{
    Values v {};
    for (const Param& p : Params())
        for (int i = 0; i < p.size; i++) v[p.slot][p.at + i] = p.neutral[i];
    return v;
}

float Get(const Values& v, const char* group, const char* key, int at)
{
    const Param* p = ParamOf(group, key);
    if (!p) return 0;
    return v[p->slot][p->at + at];
}

void Ease(Values& shown, const Values& wanted, float by)
{
    static const Param& size = *ParamOf("clouds", "size");
    static const Param& dark = *ParamOf("clouds", "dark");
    Values to = wanted;
    const float shownDark = shown[dark.slot][dark.at];
    if (shown[size.slot][size.at] != wanted[size.slot][size.at])
    {
        if (shownDark > 0)      // the old clouds go, as they are
        {
            CopyClouds(shown, to);
            to[dark.slot][dark.at] = 0;
        }
        else CopyClouds(wanted, shown);     // none to see: the new ones can take their place
    }
    for (int s = 0; s < Slots; s++)
        for (int c = 0; c < 4; c++)
        {
            const float left = to[s][c] - shown[s][c];
            shown[s][c] = std::abs(left) < 1e-3f * std::max(1.0f, std::abs(to[s][c])) ? to[s][c] : shown[s][c] + left * by;
        }
}

bool Glows(const Values& v) { return Get(v, "glow", "amount") > 0; }
bool Lit(const Values& v)
{
    for (const char* key : {"pool", "beam", "dust", "glass", "bloom", "spill", "lamps", "screens"}) if (Get(v, "room", key) > 0) return true;
    return Get(v, "sky", "there") > 0;
}
bool Moves(const Values& v)
{
    for (const char* key : {"net", "swell", "glints"}) if (Get(v, "water", key) > 0) return true;
    for (int i = 0; i < 3; i++) if (Get(v, "water", "tint", i) != 1) return true;
    return false;
}

std::string Defines()
{
    std::string s;
    for (const Param& p : Params())
        s += std::string("#define duo_") + p.group + "_" + p.key + " duo_values[" + std::to_string(p.slot) + "]."
           + std::string("xyzw").substr(p.at, p.size) + "\n";
    return s;
}

PartWeights PartsAt(const std::array<int, 24>& hours, int minute)
{
    PartWeights w {};
    const int day = 24 * 60;
    for (int m = -BlendMinutes; m < BlendMinutes; m++)
    {
        const int part = hours[((minute + m) % day + day) % day / 60];
        if (part >= 0 && part < Parts) w[part] += 1.0f / (2 * BlendMinutes);
    }
    return w;
}

Sky SkyAt(const std::array<int, 24>& hours, int minute)
{
    const auto isDay = [&](int hour) { const int part = hours[(hour % 24 + 24) % 24]; return part == Morning || part == Day || part == Evening; };
    const int hour = minute / 60;
    const bool sun = isDay(hour);
    int from = hour, to = hour + 1;     // the hours this day (or night) runs from and to
    while (hour - from < 23 && isDay(from - 1) == sun) from--;
    while (to - from < 24 && isDay(to) == sun) to++;
    const float since = float(minute - from * 60), left = float(to * 60 - minute);
    Sky sky;
    sky.side = since / (since + left) * 2 - 1;
    sky.up = std::clamp(std::min(since, left) / RiseMinutes, 0.0f, 1.0f);
    return sky;
}

std::string Looks::readLayer(const QJsonObject& from, const std::string& where, Layer& out)
{
    for (auto g = from.begin(); g != from.end(); ++g)
    {
        if (g.key().startsWith('_')) continue;   // (a note)
        if (!g.value().isObject()) return where + "." + g.key().toStdString() + ": not a group of numbers";
        const QJsonObject group = g.value().toObject();
        for (auto k = group.begin(); k != group.end(); ++k)
        {
            if (k.key().startsWith('_')) continue;
            const std::string name = where + "." + g.key().toStdString() + "." + k.key().toStdString();
            const int found = ParamNamed((g.key() + "." + k.key()).toStdString());
            if (found < 0) return name + ": no such number";
            Setting s {found, {}};
            if (!ReadPair(k.value(), Params()[found].size, s.value)) return name + ": not a value it can take";
            out.push_back(s);
        }
    }
    return "";
}

std::string Looks::readLayers(const QJsonObject& from, const std::string& where, Layers& out)
{
    for (auto it = from.begin(); it != from.end(); ++it)
    {
        const QString key = it.key();
        if (key.startsWith('_') || key == "name" || key == "zones") continue;
        const int part = Find(PartNames, key), weather = Find(WeatherNames, key);
        Layer* layer = key == "all" ? &out.all : part >= 0 ? &out.part[part] : weather >= 0 ? &out.weather[weather] : nullptr;
        const std::string name = where + "." + key.toStdString();
        if (!layer) return name + ": not \"all\", a part of the day or a weather";
        if (!it.value().isObject()) return name + ": not a set of numbers";
        const std::string wrong = readLayer(it.value().toObject(), name, *layer);
        if (!wrong.empty()) return wrong;
    }
    return "";
}

std::string Looks::load(const std::string& json)
{
    QJsonParseError parse;
    const QJsonObject file = QJsonDocument::fromJson(QByteArray::fromStdString(json), &parse).object();
    if (parse.error != QJsonParseError::NoError)
        return "not JSON (" + parse.errorString().toStdString() + " at " + std::to_string(parse.offset) + ")";

    Looks next;
    const QJsonObject ks = file["kinds"].toObject();
    for (auto it = ks.begin(); it != ks.end(); ++it)
    {
        const int kind = Find(KindNames, it.key());
        const std::string name = "kinds." + it.key().toStdString();
        if (kind < 0) return name + ": not outdoors, cave or indoors";
        const std::string wrong = readLayers(it.value().toObject(), name, next.kinds[kind]);
        if (!wrong.empty()) return wrong;
    }
    for (const QJsonValue& v : file["areas"].toArray())
    {
        const QJsonObject a = v.toObject();
        Area area;
        area.name = a["name"].toString().toStdString();
        const std::string name = "areas." + area.name;
        const QJsonArray zones = a["zones"].toArray();
        if (area.name.empty() || zones.isEmpty()) return name + ": an area needs a name and its zones";
        const std::string wrong = readLayers(a, name, area.layers);
        if (!wrong.empty()) return wrong;
        for (const QJsonValue& z : zones)
        {
            if (!z.isDouble()) return name + ": zones are numbers";
            if (!next.areaOf.emplace(z.toInt(), int(next.areas.size())).second)
                return name + ": zone " + std::to_string(z.toInt()) + " is in two areas";
        }
        next.areas.push_back(std::move(area));
    }
    if (const std::string wrong = next.days.load(file["skies"]); !wrong.empty()) return wrong;
    *this = std::move(next);
    return "";
}

void Looks::apply(const Layer& layer, Kind kind, const Strengths& strengths, Values& to)
{
    for (const Setting& s : layer)
    {
        const Param& p = Params()[s.param];
        const Strength strength = strengths[PieceOf(p, kind)];
        if (strength == Off) continue;
        for (int i = 0; i < p.size; i++) to[p.slot][p.at + i] = s.value[strength == Strong][i];
    }
}

Values Looks::at(Kind kind, int zone, const PartWeights& parts, Weather weather, const Strengths& strengths,
                 const std::optional<DayClouds>& clouds) const
{
    if (strengths[Whole] == Off) return Neutral();
    const auto area = areaOf.find(zone);
    Values out {};
    float total = 0;
    for (int part = 0; part < Parts; part++)
    {
        if (parts[part] <= 0) continue;
        Values v = Neutral();
        const Layers* both[2] = {&kinds[kind], area == areaOf.end() ? nullptr : &areas[area->second].layers};
        for (const Layers* l : both)
        {
            if (!l) continue;
            apply(l->all, kind, strengths, v);
            apply(l->part[part], kind, strengths, v);
            if (l == both[0] && kind == Outdoors && clouds) Lay(*clouds, v);
            apply(l->weather[weather], kind, strengths, v);
        }
        total += parts[part];
        for (int i = 0; i < Slots; i++)
            for (int c = 0; c < 4; c++) out[i][c] += v[i][c] * parts[part];
    }
    if (total <= 0) return Neutral();
    for (auto& slot : out) for (float& c : slot) c = std::round(c / total * 1e5f) / 1e5f;   // (equal parts add up to exactly the value)
    return out;
}

std::string Looks::areaName(int zone) const
{
    const auto area = areaOf.find(zone);
    return area == areaOf.end() ? "" : areas[area->second].name;
}
}
