/*
    Duotone: the lights of the game's rooms (RoomLights.h).
*/
#include "RoomLights.h"

#include <algorithm>

#include <QJsonArray>
#include <QJsonDocument>

namespace
{
constexpr float LeastSlant = 0.2f;      // light that hardly comes in would be a sheet on the wall
constexpr float LeastPosts = 24;        // the wind keeps away from both (Drift.cpp)
constexpr float LeastFall = 1;          // a window at the floor
constexpr float MostReach = 512;        // a lamp's: more than a room
constexpr float ShadesBeyond = 1.3f;    // a lamp's shadows reach a little further than the eye sees its light

struct Side { const char* name; RoomLights::Vec into, along; };
constexpr Side Sides[] = {
    {"north", {0, 0, -1}, {1, 0, 0}},
    {"south", {0, 0, 1}, {1, 0, 0}},
    {"east", {1, 0, 0}, {0, 0, 1}},
    {"west", {-1, 0, 0}, {0, 0, 1}},
};

float Dot(const RoomLights::Vec& a, const RoomLights::Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// `size` numbers in a list
template <size_t N> bool ReadList(const QJsonValue& v, std::array<float, N>& out)
{
    const QJsonArray a = v.toArray();
    if (a.size() != qsizetype(N)) return false;
    for (size_t i = 0; i < N; i++)
    {
        if (!a[qsizetype(i)].isDouble()) return false;
        out[i] = float(a[qsizetype(i)].toDouble());
    }
    return true;
}

// a side by its name (nullptr: none)
const Side* SideNamed(const QJsonValue& v)
{
    const QString name = v.toString();
    const auto* side = std::find_if(std::begin(Sides), std::end(Sides), [&](const Side& s) { return name == QLatin1String(s.name); });
    return side == std::end(Sides) ? nullptr : side;
}

// a number from `least` to `most`, or `otherwise` when it isn't there (false: something else is)
bool ReadNumber(const QJsonObject& in, const char* key, float least, float most, float otherwise, float& out)
{
    out = otherwise;
    if (!in.contains(QLatin1String(key))) return true;
    const double v = in[QLatin1String(key)].toDouble(double(least) - 1);
    out = float(v);
    return v >= least && v <= most;
}

// "#rrggbb"
bool ReadColour(const QJsonValue& v, RoomLights::Vec& out)
{
    const QString c = v.toString();
    bool hex = false;
    const unsigned rgb = c.mid(1).toUInt(&hex, 16);
    if (c.size() != 7 || c[0] != '#' || !hex) return false;
    for (int i = 0; i < 3; i++) out[i] = float(rgb >> (16 - 8 * i) & 255) / 255.0f;
    return true;
}

// how bright a lamp is by the part of the day (nothing said: at night)
bool ReadHours(const QJsonValue& v, WorldLooks::PartWeights& out)
{
    out = {};
    if (v.isUndefined()) { out[WorldLooks::Night] = out[WorldLooks::LateNight] = 1; return true; }
    const QJsonObject given = v.toObject();
    if (given.isEmpty()) return false;
    for (auto it = given.begin(); it != given.end(); ++it)
    {
        int part = 0;
        while (part < WorldLooks::Parts && it.key() != QLatin1String(WorldLooks::Name(WorldLooks::Part(part)))) part++;
        const double bright = it.value().toDouble(-1);
        if (part == WorldLooks::Parts || bright < 0 || bright > 1) return false;
        out[part] = float(bright);
    }
    return true;
}

// a key a light or a window doesn't have ("" none): a slip of the pen would else change nothing, unsaid
std::string Unknown(const QJsonObject& in, std::initializer_list<const char*> known)
{
    for (const QString& key : in.keys())
        if (!key.startsWith('_') && std::none_of(known.begin(), known.end(), [&](const char* k) { return key == QLatin1String(k); }))
            return key.toStdString();
    return "";
}
}

// The lamps in the middle of their room, put there: halfway between its ways out (false: it has none).
bool RoomLights::HangInTheMiddle(Room& room)
{
    float x = 0, z = 0;
    int open = 0;
    for (const Light& l : room.lights)
    {
        if (!l.beyond) continue;
        x += l.middle()[0];
        z += l.middle()[2];
        open++;
    }
    for (Lamp& lamp : room.lamps)
    {
        if (!lamp.middle) continue;
        if (!open) return false;
        lamp.at[0] = x / float(open);
        lamp.at[2] = z / float(open);
    }
    return true;
}

std::string RoomLights::readLight(const QJsonObject& from, const std::string& where, Light& out)
{
    const bool open = from["opening"].isObject();
    const char* const what = open ? "opening" : "window";
    const std::string its = where + "." + what;
    if (const std::string key = Unknown(from, {what, "strength", "floor", "way"}); !key.empty()) return where + "." + key + ": a light has no such thing";
    if (!from[what].isObject()) return where + ": a light is a window, an opening, a lamp or a screen";
    const QJsonObject window = from[what].toObject();
    if (const std::string key = open ? Unknown(window, {"into", "at", "size", "beyond", "posts"}) : Unknown(window, {"into", "at", "size", "panes", "glass"}); !key.empty())
        return its + "." + key + ": no such thing";
    if (open && !ReadNumber(window, "beyond", 0, Far, 0, out.beyond.emplace())) return its + ".beyond: units behind it";

    const Side* const side = SideNamed(window["into"]);
    if (!side) return its + ".into: north, south, east or west";
    out.into = side->into;
    out.along = side->along;
    if (!ReadList(window["at"], out.at)) return its + ".at: [x, y, z]";
    std::array<float, 2> size {}, panes {1, 1};
    if (!ReadList(window["size"], size) || size[0] <= 0 || size[1] <= 0) return its + ".size: [along the wall, up], above 0";
    out.wide = size[0];
    out.high = size[1];
    if (open && (!ReadNumber(window, "posts", 0, Far, out.wide, out.posts) || out.posts < LeastPosts)) return its + ".posts: how wide it is between them, at least " + std::to_string(int(LeastPosts));
    if (window.contains("panes") && !ReadList(window["panes"], panes)) return its + ".panes: [across, up]";
    out.across = int(panes[0]);
    out.up = int(panes[1]);
    if (out.across < 1 || out.up < 1 || float(out.across) != panes[0] || float(out.up) != panes[1]) return its + ".panes: whole numbers from 1 up";
    out.glass = float(window["glass"].toDouble(window.contains("glass") ? -1 : 1));
    if (!(out.glass > 0 && out.glass <= 1)) return its + ".glass: a share, above 0 and at most 1";
    out.strength = float(from["strength"].toDouble(from.contains("strength") ? -1 : 1));
    if (!(out.strength > 0 && out.strength <= 4)) return where + ".strength: above 0 and at most 4";
    if (from.contains("floor") && !from["floor"].isDouble()) return where + ".floor: a height";
    out.floor = float(from["floor"].toDouble(0));
    if (out.floor > out.at[1]) return where + ".floor: above the window";
    if (from.contains("way") && (!ReadList(from["way"], out.way.emplace()) || (*out.way)[0] <= 0)) return where + ".way: [into the room, towards the camera], a unit down";
    return "";
}

std::string RoomLights::readLamp(const QJsonObject& from, const std::string& where, Lamp& out)
{
    out.screen = from["screen"].isObject();
    const char* const what = out.screen ? "screen" : "lamp";
    const QJsonObject lamp = from[what].toObject();
    const std::string its = where + "." + what;
    if (const std::string key = Unknown(from, {what, "strength", "hours"}); !key.empty()) return where + "." + key + ": a " + what + " has no such thing";
    if (const std::string key = out.screen ? Unknown(lamp, {"faces", "at", "size", "reach", "colour", "fill"}) : Unknown(lamp, {"at", "reach", "colour", "drawn", "floor", "shades"}); !key.empty())
        return its + "." + key + ": no such thing";
    const QJsonArray at = lamp["at"].toArray();
    out.middle = !out.screen && at.size() == 2 && at[0].toString() == QLatin1String("middle") && at[1].isDouble();
    if (out.middle) out.at[1] = float(at[1].toDouble());
    else if (!ReadList(lamp["at"], out.at)) return its + ".at: [x, y, z]" + (out.screen ? "" : ", or [\"middle\", y]");
    if (!ReadNumber(lamp, "reach", 1, MostReach, 0, out.reach) || out.reach <= 0) return its + ".reach: units, from 1 up";
    if (!ReadColour(lamp["colour"], out.colour)) return its + ".colour: \"#rrggbb\"";
    if (!ReadNumber(from, "strength", 0.01f, 4, 1, out.strength)) return where + ".strength: above 0 and at most 4";
    if (!ReadHours(from["hours"], out.hours)) return where + ".hours: parts of the day, each 0 to 1";
    if (!out.screen)
    {
        if (lamp.contains("drawn") && (!ReadList(lamp["drawn"], out.drawn) || out.drawn[3] <= 0)) return its + ".drawn: [x, y, z, radius]";
        if (!ReadNumber(lamp, "floor", -Far, out.at[1] - 1, 0, out.floor)) return its + ".floor: a height under it";
        const QJsonValue shades = lamp["shades"];
        if (shades.isUndefined() || shades.isBool()) out.shades = shades.toBool(true) ? out.reach * ShadesBeyond : 0;
        else if (!ReadNumber(lamp, "shades", 1, MostReach, 0, out.shades)) return its + ".shades: true, false or units, from 1 up";
        return "";
    }
    const Side* const side = SideNamed(lamp["faces"]);
    if (!side) return its + ".faces: north, south, east or west";
    std::array<float, 2> size {};
    if (!ReadList(lamp["size"], size) || size[0] <= 0 || size[1] <= 0) return its + ".size: [along the wall, up], above 0";
    if (!ReadNumber(lamp, "fill", 0, 1, 0, out.fill)) return its + ".fill: 0 to 1";
    out.faces = side->into;
    out.wide = size[0];
    out.high = size[1];
    for (int i = 0; i < 3; i++) out.at[i] += side->along[i] * out.wide / 2;     // (its middle from here on)
    out.at[1] += out.high / 2;
    return "";
}

std::string RoomLights::load(const std::string& json)
{
    QJsonParseError parse;
    const QJsonObject file = QJsonDocument::fromJson(QByteArray::fromStdString(json), &parse).object();
    if (parse.error != QJsonParseError::NoError)
        return "not JSON (" + parse.errorString().toStdString() + " at " + std::to_string(parse.offset) + ")";
    if (!file["rooms"].isArray()) return "no list of rooms";

    RoomLights next;
    for (const QJsonValue& v : file["rooms"].toArray())
    {
        const QJsonObject room = v.toObject();
        const std::string name = "rooms." + room["name"].toString().toStdString();
        if (room["name"].toString().isEmpty()) return "rooms: a room needs a name";
        if (const std::string key = Unknown(room, {"name", "maps", "zones", "inside", "air", "lights"}); !key.empty()) return name + "." + key + ": a room has no such thing";
        const QJsonArray maps = room["maps"].toArray(), zones = room["zones"].toArray(), given = room["lights"].toArray();
        if (maps.isEmpty() && zones.isEmpty()) return name + ": needs its maps or its zones";
        for (const auto& [list, to, what] : {std::tuple {&maps, &next.ofMap, "map"}, std::tuple {&zones, &next.ofZone, "zone"}})
            for (const QJsonValue& number : *list)
            {
                const int n = number.toInt(-1);
                if (n < 0) return name + "." + what + "s: numbers";
                if (to == &next.ofMap && n >= GameMaps)
                    return name + ": map " + std::to_string(n) + " is one of ours, whose number changes with the build: name its zone";
                if (!to->emplace(n, int(next.rooms.size())).second) return name + ": " + what + " " + std::to_string(n) + " is in two rooms";
            }
        if (given.isEmpty()) return name + ".lights: none";
        Light plain;
        if (room.contains("inside") && (!ReadList(room["inside"], plain.inside) || plain.inside[0] >= plain.inside[2] || plain.inside[1] >= plain.inside[3]))
            return name + ".inside: [west, north, east, south]";
        if (room.contains("air") && (!ReadList(room["air"], plain.air) || plain.air[0] >= plain.air[2] || plain.air[1] >= plain.air[3]))
            return name + ".air: [west, north, east, south]";
        Room& lit = next.rooms.emplace_back();
        for (qsizetype i = 0; i < given.size(); i++)
        {
            const std::string where = name + ".lights[" + std::to_string(i) + "]";
            const QJsonObject light = given[i].toObject();
            const std::string wrong = light.contains("lamp") || light.contains("screen") ? readLamp(light, where, lit.lamps.emplace_back())
                                                                                         : readLight(light, where, lit.lights.emplace_back(plain));
            if (!wrong.empty()) return wrong;
        }
        if (!HangInTheMiddle(lit)) return name + ": a lamp in the middle, but no openings to be between";
        if (lit.lights.size() > size_t(Most) || lit.lamps.size() > size_t(MostLamps))
            return name + ".lights: at most " + std::to_string(Most) + " windows and openings, and " + std::to_string(MostLamps) + " lamps and screens";
    }
    *this = std::move(next);
    return "";
}

RoomLights::Room RoomLights::of(int zone, const std::vector<Block>& blocks) const
{
    if (const auto own = ofZone.find(zone); own != ofZone.end()) return rooms[own->second];
    Room out;
    for (const Block& block : blocks)
    {
        const auto room = ofMap.find(block.map);
        if (room == ofMap.end()) continue;
        for (Lamp lamp : rooms[room->second].lamps)
        {
            if (out.lamps.size() == size_t(MostLamps)) break;
            lamp.at[0] += block.x;
            lamp.at[2] += block.z;
            lamp.drawn[0] += block.x;
            lamp.drawn[2] += block.z;
            out.lamps.push_back(lamp);
        }
        for (Light light : rooms[room->second].lights)
        {
            if (out.lights.size() == size_t(Most)) break;
            light.at[0] += block.x;
            light.at[2] += block.z;
            for (int i = 0; i < 4; i++)
            {
                light.inside[i] += i % 2 ? block.z : block.x;
                light.air[i] += i % 2 ? block.z : block.x;
            }
            out.lights.push_back(light);
        }
    }
    return out;
}

RoomLights::Way RoomLights::WayOf(const Light& light, float slant, float south)
{
    if (light.way) { slant = (*light.way)[0]; south = (*light.way)[1]; }
    return {std::max(slant + south * light.into[2], LeastSlant), south * light.along[2]};
}

// With q a place counted from the corner, it has fallen f = q.into / in since it came in there, where
// `in` is how far a unit's fall takes it in; so it came in at q.along - f * side along the wall, q.y + f up it.
RoomLights::Numbers RoomLights::NumbersOf(const Light& light, float slant, float south)
{
    const auto [in, side] = WayOf(light, slant, south);
    const float fall = std::max(light.at[1] + light.high - light.floor, LeastFall);
    const float pane = light.wide / float(light.across), row = light.high / float(light.up);
    Numbers n {};
    for (int i = 0; i < 3; i++)
    {
        n[0][i] = (light.along[i] - light.into[i] * side / in) / pane;
        n[1][i] = ((i == 1 ? 1.0f : 0.0f) + light.into[i] / in) / row;
        n[2][i] = light.into[i] / (in * fall);
    }
    for (int r = 0; r < 3; r++) n[r][3] = -Dot({n[r][0], n[r][1], n[r][2]}, light.at);
    n[3] = {float(light.across), float(light.up), light.glass, light.strength};
    n[4] = light.inside;
    n[5] = {light.beyond ? 1.0f : 0.0f, light.beyond.value_or(0), 0, 0};
    return n;
}

RoomLights::LampNumbers RoomLights::NumbersOf(const Lamp& lamp, const WorldLooks::PartWeights& parts)
{
    float bright = 0, all = 0;
    for (int p = 0; p < WorldLooks::Parts; p++) { bright += parts[p] * lamp.hours[p]; all += parts[p]; }
    if (all > 0) bright /= all;
    LampNumbers n {};
    n[0] = {lamp.at[0], lamp.at[1], lamp.at[2], lamp.reach};
    n[1] = {lamp.colour[0] * lamp.strength * bright, lamp.colour[1] * lamp.strength * bright, lamp.colour[2] * lamp.strength * bright, bright};
    if (lamp.screen) n[2] = {lamp.faces[0], lamp.faces[2], lamp.wide / 2, lamp.high / 2};
    else n[2] = lamp.drawn;
    n[3] = {lamp.screen ? 1.0f : 0.0f, lamp.fill, lamp.floor, 0};
    return n;
}
