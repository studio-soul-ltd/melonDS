/*
    Duotone: which of the game's pictures are water (Surfaces.h).
*/
#include "Surfaces.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace melonDS;

namespace
{
constexpr u32 NameLen = 16;

// A file's bytes, read without ever leaving it.
struct Bytes
{
    const u8* At;
    u32 Len;
    bool has(u32 at, u32 bytes) const { return at <= Len && bytes <= Len - at; }
    u32 u16At(u32 at) const { return has(at, 2) ? At[at] | At[at + 1] << 8 : 0; }
    u32 u32At(u32 at) const { return has(at, 4) ? u16At(at) | u16At(at + 2) << 16 : 0; }
};

// One of a TEX0's lists: calls `each(name, where its entry is)`.
template <typename F> void EachNamed(const Bytes& b, u32 list, F each)
{
    if (!b.has(list, 8)) return;
    const u32 count = b.At[list + 1], entries = list + 8 + (count + 1) * 4;
    const u32 size = b.u16At(entries), names = entries + b.u16At(entries + 2);
    for (u32 i = 0; i < count && b.has(names + i * NameLen, NameLen); i++)
    {
        const char* name = reinterpret_cast<const char*>(b.At + names + i * NameLen);
        each(std::string(name, std::find(name, name + NameLen, '\0')), entries + 4 + i * size);
    }
}
}

std::string Surfaces::load(const std::string& json)
{
    QJsonParseError parse;
    const QJsonObject file = QJsonDocument::fromJson(QByteArray::fromStdString(json), &parse).object();
    if (parse.error != QJsonParseError::NoError) return "not JSON (" + parse.errorString().toStdString() + ")";
    Surfaces next;
    for (auto kind = file.begin(); kind != file.end(); ++kind)
    {
        const std::string name = kind.key().toStdString();
        if (name[0] == '_') continue;   // (a note)
        const QJsonArray textures = kind.value().toObject()["textures"].toArray();
        if (textures.isEmpty()) return name + ": a kind needs its textures' names";
        if (next.kinds.size() == SurfaceKinds::Most) return name + ": too many kinds";
        next.kinds.push_back(name);
        for (const QJsonValue& t : textures)
            if (!next.named.emplace(t.toString().toStdString(), u8(next.kinds.size())).second)
                return name + ": " + t.toString().toStdString() + " is there twice";
    }
    // (the shader asks for it by name)
    if (std::find(next.kinds.begin(), next.kinds.end(), "water") == next.kinds.end()) return "water is missing";
    *this = std::move(next);
    return "";
}

std::string Surfaces::defines() const
{
    std::string s;
    for (size_t i = 0; i < kinds.size(); i++)
    {
        std::string upper = kinds[i];
        std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return char(std::toupper(c)); });
        s += "#define DUO_SURFACE_" + upper + " " + std::to_string(i + 1) + "\n";
    }
    return s;
}

// (TEX0's layout: docs/MAP_STUDIO.md "Format facts")
void Surfaces::read(const u8* set, u32 len, SurfaceKinds& to) const
{
    const Bytes b {set, len};
    if (!b.has(0, 0x14) || std::memcmp(set, "BTX0", 4) != 0) return;
    const u32 tex = b.u32At(0x10);
    if (!b.has(tex, 0x3C)) return;
    const u32 texels = tex + b.u32At(tex + 0x14), colours = tex + b.u32At(tex + 0x38);
    std::unordered_map<std::string, u32> palettes;      // by name: where its colours are
    EachNamed(b, tex + b.u32At(tex + 0x34), [&](const std::string& name, u32 entry) { palettes[name] = colours + (b.u16At(entry) << 3); });
    EachNamed(b, tex + b.u16At(tex + 0xE), [&](const std::string& name, u32 entry)
    {
        const auto kind = named.find(name);
        if (kind == named.end()) return;
        const u32 param = b.u32At(entry);
        const DsPicture picture(param);
        const auto palette = palettes.find((name + "_pl").substr(0, NameLen));
        const u32 at = texels + picture.At;
        if (!picture.Readable() || palette == palettes.end() || !b.has(at, picture.Bytes())) return;
        const std::vector<u8> own(set + at, set + at + picture.Bytes());
        const u64 look = SurfaceKinds::LookOf(picture, own, [&](u32 i) { return u16(b.u16At(palette->second + i * 2)); });
        to.Add(param, look, kind->second);
    });
}
