/*
    Duotone: a Pokemon's outfit drawn onto its battle sprite (GPL-3.0, same as melonDS). OutfitDraw.h.
*/
#include "OutfitDraw.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>

using namespace melonDS;

namespace
{
// duo/outfits.bin (Duotone's tools/dressup/pack.py)
const char* const OutfitsPath = "duo/outfits.bin";
const u32 HeadBytes = 12, SpriteBytes = 12;
const int FileVersion = 1;
enum PointName { EarRight, EarLeft, Head, Eye, Face, Body, Waist, HandRight, HandLeft };

// a/0/4/4, the game's prop table (Duotone's tools/data/musical.py)
const char* const PropArchive = "a/0/4/4";
const int PropTableFile = 101;
const u32 PropBytes = 12, GripX = 4, GripY = 5, Flags = 6;
const double DegreesPerTilt = 15;
enum PropFlag { FitsEar = 0x01, FitsHead = 0x02, FitsEye = 0x04, FitsFace = 0x08, FitsBody = 0x10, FitsWaist = 0x20,
                FitsHand = 0x40, GoesBehind = 0x80, Mirrored = 0x200 };

// where the sprites' lines start: after the props' numbers, at a whole word
u32 SpritesAt(u32 props) { return (HeadBytes + props + 3) & ~3u; }

u16 Le16(const u8* p) { return u16(p[0] | p[1] << 8); }
u32 Le32(const u8* p) { return p[0] | p[1] << 8 | p[2] << 16 | u32(p[3]) << 24; }

// The point a prop goes on in a slot; none when it doesn't fit there. The face slot is for what goes
// over the eyes and for what goes on the face.
std::optional<PointName> PointFor(int slot, int flags)
{
    if (slot == DUO_OUTFIT_FACE && (flags & FitsEye)) return Eye;
    struct Slot { PointName point; int flag; };
    static const Slot places[DUO_OUTFIT_SLOTS] = {
        {EarRight, FitsEar}, {EarLeft, FitsEar}, {Head, FitsHead}, {Face, FitsFace},
        {Body, FitsBody}, {Waist, FitsWaist}, {HandRight, FitsHand}, {HandLeft, FitsHand}};
    if (slot < 0 || slot >= DUO_OUTFIT_SLOTS || !(flags & places[slot].flag)) return std::nullopt;
    return places[slot].point;
}

// Seen from behind, what is on the chest or in a hand is behind the Pokemon, and what hangs on its
// back is in front. (The Musical has no backs: that half is ours.)
OutfitDraw::Layer LayerOf(int flags, PointName point, bool back)
{
    if (flags & GoesBehind) return back ? OutfitDraw::Over : OutfitDraw::Behind;
    if (point == HandRight || point == HandLeft) return back ? OutfitDraw::Behind : OutfitDraw::Held;
    return back && point == Body ? OutfitDraw::Behind : OutfitDraw::Over;
}

QRect BoundsOf(const OutfitDraw::Placed& p) { return p.at.mapRect(QRectF(p.picture.rect())).toAlignedRect(); }

// A prop onto a canvas whose corner is `origin` from the feet: the nearest pixel, as the DS draws it
// (PokeSprite's cells and Duotone's renderer sample the same way; QPainter picks others at the edges).
void Lay(QImage& canvas, const QPoint& origin, const OutfitDraw::Placed& p)
{
    bool turnsBack = false;
    const QTransform toPicture = p.at.inverted(&turnsBack);
    if (!turnsBack) return;
    const QRect area = BoundsOf(p).translated(-origin) & canvas.rect();
    for (int y = area.top(); y <= area.bottom(); y++)
    {
        QRgb* row = (QRgb*)canvas.scanLine(y);
        for (int x = area.left(); x <= area.right(); x++)
        {
            const QPointF at = toPicture.map(QPointF(x + origin.x() + 0.5, y + origin.y() + 0.5));
            const int px = int(std::floor(at.x())), py = int(std::floor(at.y()));
            if (!p.picture.valid(px, py)) continue;
            const QRgb colour = p.picture.pixel(px, py);
            if (qAlpha(colour)) row[x] = colour;
        }
    }
}
}  // namespace

void OutfitDraw::setRom(const u8* r, u32 len)
{
    if (r == rom && len == romLen) return;
    rom = r;
    romLen = len;
    kept.clear();
    flags.clear();
    propCount = spriteCount = 0;
    file = PokeSprite::RomFile(rom, romLen, OutfitsPath, fileLen);
    if (!file || fileLen < HeadBytes || std::memcmp(file, "DUOF", 4) || Le16(file + 4) != FileVersion) return;
    const u32 props = Le16(file + 6), sprites = Le16(file + 8);
    if (SpritesAt(props) + SpriteBytes * sprites > fileLen) return;
    propCount = int(props);
    spriteCount = int(sprites);

    u32 archiveLen = 0, tableLen = 0;
    const u8* narc = PokeSprite::RomFile(rom, romLen, PropArchive, archiveLen);
    const u8* table = PokeSprite::NarcMemberAt(narc, archiveLen, PropTableFile, tableLen);
    for (u32 id = 0; id < props; id++)
    {
        const u32 record = PropBytes * file[HeadBytes + id];
        flags.push_back(table && record + PropBytes <= tableLen ? Le16(table + record + Flags) : 0);
    }
}

int OutfitDraw::gameNumber(int id) const { return id >= 0 && id < propCount ? file[HeadBytes + id] : -1; }

const OutfitDraw::Prop* OutfitDraw::prop(int id)
{
    const int number = gameNumber(id);
    if (number < 0) return nullptr;
    if (const auto known = kept.find(id); known != kept.end()) return &known->second;
    u32 len = 0, tableLen = 0;
    const u8* narc = PokeSprite::RomFile(rom, romLen, PropArchive, len);
    const std::vector<u8> btx = PokeSprite::NarcMember(narc, len, number);
    const u8* table = PokeSprite::NarcMemberAt(narc, len, PropTableFile, tableLen);
    if (!table || PropBytes * u32(number + 1) > tableLen) return nullptr;
    const QImage whole = PokeSprite::BtxTexture(btx.data(), u32(btx.size()));
    if (whole.isNull()) return nullptr;
    const u8* record = table + PropBytes * number;
    const int gripX = s8(record[GripX]), gripY = s8(record[GripY]);

    // the grip is counted from the picture's middle
    auto view = [&](const QImage& picture, int grip) {
        const QRect drawn = PokeSprite::DrawnRect(picture);
        return View{picture.copy(drawn), drawn.left() - picture.width() / 2.0 - grip, drawn.top() - picture.height() / 2.0 - gripY};
    };
    Prop p;
    p.front = view(whole, gripX);
    p.back = flags[size_t(id)] & Mirrored ? view(whole.transformed(QTransform::fromScale(-1, 1)), -gripX) : p.front;
    return &kept.emplace(id, std::move(p)).first->second;
}

QImage OutfitDraw::picture(int id)
{
    const Prop* p = prop(id);
    return p ? p->front.picture : QImage();
}

bool OutfitDraw::fits(int id, int slot) const
{
    return id >= 0 && id < propCount && PointFor(slot, flags[size_t(id)]);
}

std::vector<u8> OutfitDraw::fitsOn(int species, int form) const
{
    u32 there = 0;   // the points the sprite has, a bit each
    for (const bool back : {false, true})
        for (const Point& p : points({species, form, back})) there |= 1u << p.name;
    std::vector<u8> out(size_t(propCount), 0);
    for (size_t id = 0; id < out.size(); id++)
        for (int slot = 0; slot < DUO_OUTFIT_SLOTS; slot++)
            if (const auto point = PointFor(slot, flags[id]); point && there >> *point & 1) out[id] |= u8(1 << slot);
    return out;
}

QPointF OutfitDraw::alongAxes(const Placed& p, const QPointF& drag)
{
    const QTransform back = p.axes.inverted();
    return back.map(drag) - back.map(QPointF(0, 0));
}

const u8* OutfitDraw::entry(int species, int form) const
{
    if (!spriteCount) return nullptr;
    const u8* line = file + SpritesAt(u32(propCount));
    for (int i = 0; i < spriteCount; i++, line += SpriteBytes)
        if (Le16(line) == species && Le16(line + 2) == form) return line;
    return nullptr;
}

std::vector<OutfitDraw::Point> OutfitDraw::points(const Side& side) const
{
    std::vector<Point> out;
    const u8* line = entry(side.species, side.form);
    if (!line) return out;
    u32 at = Le32(line + (side.back ? 8 : 4));
    if (fileLen < 2 || at > fileLen - 2) return out;
    const int count = Le16(file + at);
    at += 2;
    for (int i = 0; i < count; i++)
    {
        if (at + 3 > fileLen) break;
        const u32 pictures = file[at + 2];
        if (at + 3 + 3 * pictures > fileLen) break;
        Point p{file[at], file[at + 1], {}};
        for (const u8* q = file + at + 3; p.places.size() < pictures; q += 3) p.places.push_back(Place{s8(q[0]), s8(q[1]), q[2]});
        if (pictures) out.push_back(std::move(p));
        at += 3 + 3 * pictures;
    }
    return out;
}

std::vector<OutfitDraw::Placed> OutfitDraw::place(const PokeSprite::Pose& pose, const Side& side, const DuoOutfit& outfit)
{
    std::vector<Placed> out;
    const std::vector<Point> all = points(side);
    // the point in this frame: on its topmost part that has it
    struct Axes { QTransform at; int part; };
    auto axes = [&](PointName name) -> std::optional<Axes> {
        for (int part = 0; part < int(pose.parts.size()); part++)
            for (const Point& p : all)
            {
                if (p.name != name || p.cell != pose.parts[part].cell) continue;
                const Place& at = p.places[size_t(pose.flipFrame) < p.places.size() ? pose.flipFrame : 0];
                return Axes{QTransform().rotate(at.turn * 360.0 / 32) * QTransform::fromTranslate(at.x, at.y) * pose.parts[part].at, part};
            }
        return std::nullopt;
    };
    for (int slot = 0; slot < DUO_OUTFIT_SLOTS; slot++)
    {
        const DuoWorn& worn = outfit.worn[slot];
        const DuoOutfitPlace& moved = side.back ? worn.back : worn.front;
        const Prop* p = worn.on && !moved.hidden ? prop(worn.prop) : nullptr;
        if (!p) continue;
        const int fits = flags[size_t(worn.prop)];
        const auto point = PointFor(slot, fits);
        const auto to = point ? axes(*point) : std::nullopt;
        if (!to) continue;
        const View& view = side.back ? p->back : p->front;
        // (moved and tilted in the point's own axes: a hat moved to one side stays there as the head
        // turns. It tilts about its grip, which is at 0, 0 of its picture's own axes)
        const QTransform tilted = QTransform::fromTranslate(view.left, view.top) * QTransform().rotate(moved.tilt * DegreesPerTilt)
                                * QTransform::fromTranslate(moved.x, moved.y);
        out.push_back(Placed{worn.prop, view.picture, tilted * to->at, LayerOf(fits, *point, side.back), to->part, slot, to->at});
    }
    std::stable_sort(out.begin(), out.end(), [](const Placed& a, const Placed& b) { return a.layer < b.layer; });
    return out;
}

PokeSprite::Anim OutfitDraw::dress(const PokeSprite::Anim& bare, const Side& side, const DuoOutfit& outfit)
{
    if (!bare.ok) return bare;
    std::vector<std::vector<Placed>> worn;
    QRect box = bare.box;
    for (const PokeSprite::Pose& pose : bare.poses)
    {
        worn.push_back(place(pose, side, outfit));
        for (const Placed& p : worn.back()) box |= BoundsOf(p);
    }
    PokeSprite::Anim out = bare;
    out.box = box;
    for (size_t i = 0; i < out.frames.size(); i++)
    {
        QImage canvas(box.size(), QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        auto next = worn[i].begin();
        for (; next != worn[i].end() && next->layer == Behind; ++next) Lay(canvas, box.topLeft(), *next);
        Lay(canvas, box.topLeft(), Placed{-1, bare.frames[i], QTransform::fromTranslate(bare.box.x(), bare.box.y()), Over});
        for (; next != worn[i].end(); ++next) Lay(canvas, box.topLeft(), *next);
        out.frames[i] = canvas;
    }
    return out;
}
