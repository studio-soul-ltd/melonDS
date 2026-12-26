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
constexpr float LeastFall = 1;          // a window at the floor
constexpr float SheetEdge = 4;          // a sheet is this much wider than its light all round: the light's soft edge, units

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

// a key a light or a window doesn't have ("" none): a slip of the pen would else change nothing, unsaid
std::string Unknown(const QJsonObject& in, std::initializer_list<const char*> known)
{
    for (const QString& key : in.keys())
        if (!key.startsWith('_') && std::none_of(known.begin(), known.end(), [&](const char* k) { return key == QLatin1String(k); }))
            return key.toStdString();
    return "";
}
}

std::string RoomLights::readLight(const QJsonObject& from, const std::string& where, Light& out)
{
    if (const std::string key = Unknown(from, {"window", "strength", "floor", "way"}); !key.empty()) return where + "." + key + ": a light has no such thing";
    if (!from["window"].isObject()) return where + ": a light needs its window";
    const QJsonObject window = from["window"].toObject();
    if (const std::string key = Unknown(window, {"into", "at", "size", "panes", "glass"}); !key.empty()) return where + ".window." + key + ": a window has no such thing";

    const QString into = window["into"].toString();
    const auto* side = std::find_if(std::begin(Sides), std::end(Sides), [&](const Side& s) { return into == QLatin1String(s.name); });
    if (side == std::end(Sides)) return where + ".window.into: north, south, east or west";
    out.into = side->into;
    out.along = side->along;
    if (!ReadList(window["at"], out.at)) return where + ".window.at: [x, y, z]";
    std::array<float, 2> size {}, panes {1, 1};
    if (!ReadList(window["size"], size) || size[0] <= 0 || size[1] <= 0) return where + ".window.size: [along the wall, up], above 0";
    out.wide = size[0];
    out.high = size[1];
    if (window.contains("panes") && !ReadList(window["panes"], panes)) return where + ".window.panes: [across, up]";
    out.across = int(panes[0]);
    out.up = int(panes[1]);
    if (out.across < 1 || out.up < 1 || float(out.across) != panes[0] || float(out.up) != panes[1]) return where + ".window.panes: whole numbers from 1 up";
    out.glass = float(window["glass"].toDouble(window.contains("glass") ? -1 : 1));
    if (!(out.glass > 0 && out.glass <= 1)) return where + ".window.glass: a share, above 0 and at most 1";
    out.strength = float(from["strength"].toDouble(from.contains("strength") ? -1 : 1));
    if (!(out.strength > 0 && out.strength <= 4)) return where + ".strength: above 0 and at most 4";
    if (from.contains("floor") && !from["floor"].isDouble()) return where + ".floor: a height";
    out.floor = float(from["floor"].toDouble(0));
    if (out.floor > out.at[1]) return where + ".floor: above the window";
    if (from.contains("way") && (!ReadList(from["way"], out.way.emplace()) || (*out.way)[0] <= 0)) return where + ".way: [into the room, towards the camera], a unit down";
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
        if (const std::string key = Unknown(room, {"name", "maps", "zones", "inside", "lights"}); !key.empty()) return name + "." + key + ": a room has no such thing";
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
        if (given.isEmpty() || given.size() > Most) return name + ".lights: from 1 to " + std::to_string(Most);
        Light plain;
        if (room.contains("inside") && (!ReadList(room["inside"], plain.inside) || plain.inside[0] >= plain.inside[2] || plain.inside[1] >= plain.inside[3]))
            return name + ".inside: [west, north, east, south]";
        std::vector<Light>& lights = next.rooms.emplace_back();
        for (const QJsonValue& light : given)
        {
            const std::string where = name + ".lights[" + std::to_string(lights.size()) + "]";
            if (const std::string wrong = readLight(light.toObject(), where, lights.emplace_back(plain)); !wrong.empty()) return wrong;
        }
    }
    *this = std::move(next);
    return "";
}

std::vector<RoomLights::Light> RoomLights::of(int zone, const std::vector<Block>& blocks) const
{
    if (const auto own = ofZone.find(zone); own != ofZone.end()) return rooms[own->second];
    std::vector<Light> out;
    for (const Block& block : blocks)
    {
        const auto room = ofMap.find(block.map);
        if (room == ofMap.end()) continue;
        for (Light light : rooms[room->second])
        {
            if (out.size() == Most) return out;
            light.at[0] += block.x;
            light.at[2] += block.z;
            for (int i = 0; i < 4; i++) light.inside[i] += i % 2 ? block.z : block.x;
            out.push_back(light);
        }
    }
    return out;
}

RoomLights::Way RoomLights::WayOf(const Light& light, float slant, float south)
{
    if (light.way) { slant = (*light.way)[0]; south = (*light.way)[1]; }
    return {std::max(slant + south * light.into[2], LeastSlant), south * light.along[2]};
}

RoomLights::Fall RoomLights::FallOf(const Light& light, float slant, float south)
{
    const Way way = WayOf(light, slant, south);
    return {light.into[0] * way.in + light.along[0] * way.side, light.into[2] * way.in + light.along[2] * way.side};
}

RoomLights::Sheets RoomLights::SheetsOf(const std::vector<Light>& lights, float slant, float south)
{
    Sheets out;
    std::vector<std::array<float, 4>> grounds;      // each sheet's: west, north, east, south
    for (const Light& light : lights)
    {
        const Fall fall = FallOf(light, slant, south);
        const auto same = std::find_if(out.all.begin(), out.all.end(), [&](const Sheet& s) { return s.fall == fall; });
        const size_t sheet = size_t(same - out.all.begin());
        if (sheet == MostSheets) { out.of.push_back(-1); continue; }
        if (same == out.all.end())
        {
            out.all.push_back({fall, 0, 0, 0});
            grounds.push_back({Far, Far, -Far, -Far});
        }
        out.of.push_back(int(sheet));
        for (const float along : {0.0f, light.wide})
            for (const float y : {light.at[1], light.at[1] + light.high})
            {
                const float x = light.at[0] + light.along[0] * along + y * fall[0], z = light.at[2] + light.along[2] * along + y * fall[1];
                std::array<float, 4>& g = grounds[sheet];
                g = {std::min(g[0], x), std::min(g[1], z), std::max(g[2], x), std::max(g[3], z)};
            }
    }
    for (size_t i = 0; i < out.all.size(); i++)
    {
        const std::array<float, 4>& g = grounds[i];
        Sheet& s = out.all[i];
        s.x = g[0] - SheetEdge;
        s.z = g[1] - SheetEdge;
        s.size = std::max(g[2] - g[0], g[3] - g[1]) + 2 * SheetEdge;
    }
    return out;
}

// With q a place counted from the corner, it has fallen f = q.into / in since it came in there, where
// `in` is how far a unit's fall takes it in; so it came in at q.along - f * side along the wall, q.y + f up it.
RoomLights::Numbers RoomLights::NumbersOf(const Light& light, float slant, float south, int sheet)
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
    n[5] = {float(sheet)};
    return n;
}
