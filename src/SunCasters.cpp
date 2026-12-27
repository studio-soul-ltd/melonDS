/*
    Duotone: what the sun's shadows are made from (SunCasters.h).
*/
#include "SunCasters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace melonDS
{

namespace
{
// A painted shadow: how solid it is at most and at least (of 1), how bright its picture on
// average (of 1), how far it faces up (its normal's y; the steepest stairs are 0.7).
constexpr float MaxAlpha = 0.75f, MinAlpha = 0.06f, MaxBright = 0.3f, UpLeast = 0.5f;
// A picture that faces the camera: how closely (the cosine).
constexpr float CameraLeast = 0.9999f;
// ... and how closely each edge of a person's runs across or up the picture (the cosine). A thing with many sides turns
// one of them to the camera now and then (the globe in a Pokemon Center, 2026-12-27): that one narrows, or has three corners.
constexpr float EdgeLeast = 0.999f;
// ... its feet are drawn this far up it (units), and that much further from the camera than its lower
// edge: the shadow of the feet lies at the feet.
constexpr float FeetUp = 3;
// ... wider than this, corner to corner, it is no person or Pokemon (units; the widest glow of a street lamp
// is 70). An upright one is a wall seen by a level camera (Castelia's alley); one that leans casts nothing
// (its waterfront has some 200 to 870 wide, high over the street). Upright: its normal's y at most.
constexpr float PersonWide = 128, WallLeans = 0.05f;
// The disc painted under a person: how wide at most, each side, how far over the height they walk at, and how
// closely its middle lies under their feet, each way (units; all of them 16 wide, 1 over it, 0 off).
// (a till's screen on a counter faces the camera too, and is smaller than any of them)
constexpr float PersonLeast = 13;
constexpr float DiscWide = 17, DiscOver = 1, DiscOff = 1;
// ... and no one else's disc is this near (a follower's picture stands 2 behind its own)
constexpr float DiscOwn = 4;
// The ground drawn lower than people walk on it: how far at most (units; 1 to 4 in many towns, up to 10 in
// Castelia's streets, 11 and 15 on its waterfront). A storey's step is 16.
constexpr float DrawnLower = 15.5f;
// Less than this is glass, water, a glow: the light goes through.
constexpr u32 SolidAlpha = 16;

// A card, a sheet on the ground: how much of its picture is cut out or see-through at least (of 1; a
// house wall's windows are 0.15 at most, a cliff's or a lawn's edge 0.1).
constexpr float HoledLeast = 0.25f;
// ... what lies this far over its foot is in its shade yet (units): ground that isn't quite level.
constexpr float OverFoot = 8;
// A sheet on the ground: how far over it at most (units, as measured in 60 places of the game in all four
// seasons: snow, tracks and leaves lie 1 to 7 over it, a lip of rock at the sea 6 to 8; the next is a thing
// of its own at 9, a fence's top rail is at 10 or more), and how closely the two face the same way (the cosine).
constexpr float LiesOver = 8.5f, LiesAlong = 0.95f;
// A board over a roof: how far over it at most (units: a school's sign hangs 9 over its roof; a bridge or
// a sign on posts stands higher, and light falls under it), its lower edge is level to this (units), and
// what is under it slopes at least this much (its normal's y at most: 14 degrees; under a gate is flat ground).
constexpr float HangsOver = 12;
constexpr float LevelEdge = 1, RoofSlopes = 0.97f;
constexpr float Tile = 16;

u32 Alpha(u32 attr) { return attr >> 16 & 0x1F; }

u64 TileOf(float x, float z)
{
    return u64(u32(s32(std::floor(x / Tile)))) << 32 | u32(s32(std::floor(z / Tile)));
}

float Apart(WorldVec a, WorldVec b) { return std::sqrt(Dot(a - b, a - b)); }
WorldVec Normal(const WorldVec* at) { return Unit(Cross(at[1] - at[0], at[2] - at[0])); }

float Bright(u16 c) { return ((c & 31) * 0.30f + (c >> 5 & 31) * 0.59f + (c >> 10 & 31) * 0.11f) / 31.0f; }
}

void SunCasters::Load(const DsPicture& picture)
{
    Texels.resize(picture.Bytes());
    From->Read(picture.At, Texels.data(), u32(Texels.size()));
}

void SunCasters::Begin(const TextureMemory& textures, const GPU3D::Scene& scene)
{
    From = &textures;
    View = ScenePlaces(scene);
    DarkPictures.clear();
    HoledPictures.clear();
    Gathered = Peopled = false;
}

// Whether enough of a picture isn't solid, by every second texel each way.
bool SunCasters::Holes(const DsPicture& picture)
{
    if (!picture.SeeThrough() && !(picture.PlainIndices() && picture.FirstClear)) return false;
    Load(picture);
    // (a texel's alpha stands over its index; a cut-out picture's one hole is index 0)
    const u32 solid = picture.SeeThrough() ? ((1u << picture.Bits()) - (1u << picture.IndexBits())) : 1;
    u32 holes = 0;
    for (u32 y = 0; y < picture.Height; y += 2)
        for (u32 x = 0; x < picture.Width; x += 2)
            holes += picture.Texel(Texels, y * picture.Width + x) < solid;
    return holes * 4 >= picture.Width * picture.Height * HoledLeast;
}

bool SunCasters::Holed(u32 texParam)
{
    auto known = HoledPictures.find(texParam);
    if (known == HoledPictures.end()) known = HoledPictures.emplace(texParam, Holes(DsPicture(texParam))).first;
    return known->second;
}

WorldVec SunCasters::Shape::Middle() const
{
    WorldVec sum = At[0];
    for (u32 i = 1; i < Count(); i++) sum = sum + At[i];
    return sum * (1.0f / Count());
}

float SunCasters::Shape::Lowest() const
{
    float low = At[0].y;
    for (u32 i = 1; i < Count(); i++) low = std::min(low, At[i].y);
    return low;
}

void SunCasters::FindShapes(const std::vector<GPU3D::SentPolygon>& sent)
{
    Shapes.clear();
    for (const GPU3D::SentPolygon& p : sent)
    {
        Shape s {&p};
        for (u32 i = 0; i < p.NumVertices; i++) s.At[i] = View.Of(p.Position[i]);
        s.Normal = Normal(s.At);
        const u32 alpha = Alpha(p.Attr);
        s.Shut = alpha == 0 || alpha >= SolidAlpha;     // (0 = drawn as lines, not see-through)
        s.FacesUp = std::abs(s.Normal.y) > UpLeast;
        s.FacesCamera = std::abs(Dot(s.Normal, View.Back)) > CameraLeast;
        s.Holed = Holed(p.TexParam);
        s.Card = s.Holed && DsPicture(p.TexParam).PlainIndices();
        Shapes.push_back(s);
    }
}

// Where the upright cards stand. One on the line between two tiles stands in both.
void SunCasters::FindFeet()
{
    constexpr float Edge = 0.2f;
    Feet.clear();
    for (const Shape& s : Shapes)
    {
        if (!s.Card || s.FacesUp) continue;
        WorldVec low = s.At[0], high = s.At[0];
        for (u32 i = 1; i < s.Count(); i++)
        {
            low = {std::min(low.x, s.At[i].x), std::min(low.y, s.At[i].y), std::min(low.z, s.At[i].z)};
            high = {std::max(high.x, s.At[i].x), high.y, std::max(high.z, s.At[i].z)};
        }
        if (high.x - low.x > 64 * Tile || high.z - low.z > 64 * Tile) continue;    // (nothing that wide is a card)
        for (float x = std::floor((low.x - Edge) / Tile) * Tile; x <= high.x + Edge; x += Tile)
            for (float z = std::floor((low.z - Edge) / Tile) * Tile; z <= high.z + Edge; z += Tile)
            {
                const auto foot = Feet.emplace(TileOf(x + Tile / 2, z + Tile / 2), low.y).first;
                foot->second = std::min(foot->second, low.y);
            }
    }
}

// The shadows the game painted under people.
void SunCasters::FindDiscs()
{
    Discs.clear();
    for (const Shape& s : Shapes)
    {
        if (!s.FacesUp || s.FacesCamera || s.Count() != 4) continue;
        if (Apart(s.At[0], s.At[1]) > DiscWide || Apart(s.At[1], s.At[2]) > DiscWide) continue;    // (it turns with the camera)
        const s32* const three[3] = {s.Sent->Position[0], s.Sent->Position[1], s.Sent->Position[2]};
        if (Painted(s.Sent->Attr, s.Sent->TexParam, s.Sent->TexPalette, three) == Paint::Shadow) Discs.push_back(s.Middle());
    }
}

// A card's foot: an upright one's lower edge; a flat one's (a layer of a tree's crown) is that of the
// upright cards round it, or its own height with none there (a tuft on the ground).
float SunCasters::FootOf(const Shape& card) const
{
    const float low = card.Lowest();
    if (!card.FacesUp) return low;
    const WorldVec middle = card.Middle();
    const auto foot = Feet.find(TileOf(middle.x, middle.z));
    return foot == Feet.end() ? low : std::min(low, foot->second);
}

// The solid surfaces that face up. Water counts, whatever its picture: foam lies on it.
void SunCasters::FindFloors(SurfaceKinds& kinds)
{
    Floors.Clear();
    for (const Shape& s : Shapes)
        if (s.Shut && s.FacesUp && !s.FacesCamera && (!s.Holed || kinds.Of(s.Sent->TexParam, s.Sent->TexPalette)))
            Floors.Add(s.At, s.Count());
}

bool SunCasters::LiesOnFloor(const Shape& s) const
{
    if (!s.Holed || !s.FacesUp) return false;
    const WorldVec middle = s.Middle();
    const auto floor = Floors.Under(middle);
    return floor && middle.y - floor->Height <= LiesOver && std::abs(Dot(s.Normal, floor->Normal)) >= LiesAlong;
}

// A board's lower edge comes down to the roof under it, if there is one from end to end.
void SunCasters::ReachRoof(Shape& board) const
{
    if (board.Holed || board.FacesUp || board.Count() != 4) return;
    std::array<int, 4> low {0, 1, 2, 3};
    std::sort(low.begin(), low.end(), [&](int a, int b) { return board.At[a].y < board.At[b].y; });
    WorldVec &one = board.At[low[0]], &other = board.At[low[1]];
    if (other.y - one.y > LevelEdge) return;
    const WorldVec middle = (one + other) * 0.5f;
    float gap = 0;
    for (const WorldVec& at : {one, other, middle})     // (the middle last: its gap is the one that is closed)
    {
        const auto roof = Floors.Under(at);
        if (!roof || roof->Normal.y > RoofSlopes) return;
        gap = at.y - roof->Height;
        if (gap > HangsOver) return;
    }
    if (gap <= 0 || gap >= board.At[low[3]].y - middle.y) return;
    one.y -= gap;
    other.y -= gap;
}

// Where a picture that faces the camera stands: the middle of its lower edge.
WorldVec SunCasters::Shape::Foot() const
{
    constexpr float Level = 0.1f;
    const float low = Lowest();
    WorldVec sum;
    u32 corners = 0;
    for (u32 i = 0; i < Count(); i++)
        if (At[i].y - low < Level) { sum = sum + At[i]; corners++; }
    return sum * (1.0f / corners);
}

// The middle of the disc the game painted under a person, no more than `off` from their feet each way, also while they hop off a ledge (none: null).
const WorldVec* SunCasters::DiscUnder(const Shape& person, WorldVec feet, float off) const
{
    const float body = person.Middle().y;
    const WorldVec* under = nullptr;
    for (const WorldVec& disc : Discs)
        if (std::abs(disc.x - feet.x) <= off && std::abs(disc.z - feet.z) <= off && disc.y <= body
            && (!under || disc.y > under->y)) under = &disc;
    return under;
}

// How far the ground is drawn under the height a person walks at. Their painted disc has that height; one
// without a disc has only their feet. (Asked under the feet, not where they come down: on a slope the two
// differ by a unit or two.)
float SunCasters::OverGround(const Shape& person, WorldVec feet) const
{
    const WorldVec* under = DiscUnder(person, feet, DiscOff);
    const float walks = under ? under->y - DiscOver : feet.y;
    const auto ground = Floors.Under({feet.x, under ? under->y : person.Middle().y, feet.z});
    const float over = ground ? walks - ground->Height : 0;
    return over > 0 && over <= DrawnLower ? over : 0;
}

// Where the lower edge of a person's picture is once they stand upright. Over ground drawn lower they go down to it
// along the player's look, so that the shadow starts where the feet are seen.
WorldVec SunCasters::StandAt(const Shape& person, WorldVec feet) const
{
    const WorldVec look = feet - View.Eye;
    const WorldVec away = Cross({0, 1, 0}, View.Right);     // (from the camera, along the ground)
    WorldVec stand = feet + away * FeetUp - WorldVec {0, FeetUp, 0};
    if (look.y < 0) stand = stand + look * (OverGround(person, feet) / -look.y);
    return stand;
}

void SunCasters::StandUp(Shape& person) const
{
    const WorldVec feet = person.Foot(), stand = StandAt(person, feet);
    for (u32 i = 0; i < person.Count(); i++)
    {
        const WorldVec from = person.At[i] - feet;
        person.At[i] = stand + View.Right * Dot(from, View.Right) + WorldVec {0, Dot(from, View.Up), 0};
    }
}

// Near black wherever the picture is see-through, on average, and see-through for the most part.
SunCasters::Paint SunCasters::Dark(const DsPicture& picture, u32 texPalette, u32 alpha)
{
    if (!picture.Readable()) return Paint::None;
    Load(picture);
    const u32 indexBits = picture.IndexBits();
    const u32 palette = picture.PaletteAt(texPalette);
    std::array<float, 256> brightness;
    for (u32 i = 0; i < 1u << indexBits; i++) brightness[i] = Bright(From->Colour(palette + i * 2));

    const float whole = float((1u << (8 - indexBits)) - 1);     // (a see-through format's highest alpha)
    float shown = 0, bright = 0, most = 0;
    u32 through = 0, solid = 0;
    for (u32 n = 0; n < picture.Width * picture.Height; n++)
    {
        const u32 texel = picture.Texel(Texels, n), index = texel & ((1u << indexBits) - 1);
        float a = alpha / 31.0f;
        if (picture.SeeThrough()) a *= (texel >> indexBits) / whole;
        else if (!index && picture.FirstClear) a = 0;
        if (a > MaxAlpha) { solid++; continue; }
        through += a > 0;
        shown += a;
        bright += a * brightness[index];
        most = std::max(most, a);
    }
    if (most < MinAlpha || bright > shown * MaxBright || through < solid * 2) return Paint::None;
    if (solid && alpha < 31) return Paint::None;    // (the renderer draws no part of such a polygon as solid)
    return solid ? Paint::ShadowAndSolid : Paint::Shadow;
}

SunCasters::Paint SunCasters::Painted(u32 attr, u32 texParam, u32 texPalette, const s32* const corners[3])
{
    const DsPicture picture(texParam);
    const u32 alpha = Alpha(attr);
    if (!picture.SeeThrough() && (alpha == 0 || alpha == 31)) return Paint::None;
    const WorldVec at[3] = {View.Of(corners[0]), View.Of(corners[1]), View.Of(corners[2])};
    const WorldVec normal = Normal(at);
    // (a camera that looks down 30 degrees or more sees the pictures that face it from above: smoke, a person)
    if (std::abs(normal.y) <= UpLeast || std::abs(Dot(normal, View.Back)) > CameraLeast) return Paint::None;

    const u64 key = u64(texParam) << 32 | (texPalette & 0xFFFF) << 8 | alpha;
    auto known = DarkPictures.find(key);
    if (known == DarkPictures.end()) known = DarkPictures.emplace(key, Dark(picture, texPalette, alpha)).first;
    return known->second;
}

SunCasters::Paint SunCasters::Painted(const Polygon& p)
{
    if (p.NumVertices < 3) return Paint::None;
    const s32* const corners[3] = {p.Vertices[0]->Position, p.Vertices[1]->Position, p.Vertices[2]->Position};
    return Painted(p.Attr, p.TexParam, p.TexPalette, corners);
}

// Whether it is a picture as people's are: a rectangle that faces the camera, upright on the screen.
bool SunCasters::FlatToCamera(const WorldVec* at, u32 count) const
{
    if (count != 4 || std::abs(Dot(Normal(at), View.Back)) <= CameraLeast) return false;
    for (u32 i = 0; i < count; i++)
    {
        const WorldVec edge = at[(i + 1) % count] - at[i];
        if (std::max(std::abs(Dot(edge, View.Right)), std::abs(Dot(edge, View.Up))) < std::sqrt(Dot(edge, edge)) * EdgeLeast) return false;
    }
    return true;
}

bool SunCasters::Stands(const Polygon& p) const
{
    WorldVec at[4];
    for (u32 i = 0; i < p.NumWhole; i++) at[i] = View.Of(p.Whole[i]);
    return FlatToCamera(at, p.NumWhole) && Apart(at[0], at[2]) <= PersonWide;
}

// Whether light stops at it: not at glass, water (its top layer would darken the ones below) or a painted shadow.
bool SunCasters::Casts(const Shape& s, SurfaceKinds& kinds)
{
    const GPU3D::SentPolygon& p = *s.Sent;
    const s32* const three[3] = {p.Position[0], p.Position[1], p.Position[2]};
    return s.Shut && !kinds.Of(p.TexParam, p.TexPalette) && Painted(p.Attr, p.TexParam, p.TexPalette, three) == Paint::None;
}

const std::vector<SunCasters::Corner>& SunCasters::Gather(const std::vector<GPU3D::SentPolygon>& sent, SurfaceKinds& kinds)
{
    if (Gathered) return Corners;
    Gathered = true;
    Corners.clear();
    FindShapes(sent);
    FindFeet();
    FindDiscs();
    FindFloors(kinds);
    for (Shape& s : Shapes)
    {
        const GPU3D::SentPolygon& p = *s.Sent;
        if (!Casts(s, kinds)) continue;

        float shades = std::numeric_limits<float>::max();
        const bool wide = Apart(s.At[0], s.At[2]) > PersonWide;
        if (s.FacesCamera && wide && std::abs(s.Normal.y) > WallLeans) continue;
        if (s.FacesCamera && !wide) StandUp(s);
        else if (LiesOnFloor(s)) continue;
        else if (s.Card) shades = FootOf(s) + OverFoot;
        else ReachRoof(s);
        const auto corner = [&](int i) {
            return Corner {s.At[i], std::min(s.At[i].y, shades), p.TexCoords[i][0], p.TexCoords[i][1], p.TexParam, p.TexPalette};
        };
        for (int second = 1; second + 1 < int(s.Count()); second++)
        {
            Corners.push_back(corner(0));
            Corners.push_back(corner(second));
            Corners.push_back(corner(second + 1));
        }
    }
    return Corners;
}

const std::vector<SunCasters::Person>& SunCasters::People(const std::vector<GPU3D::SentPolygon>& sent, SurfaceKinds& kinds)
{
    if (Peopled) return Persons;
    Peopled = true;
    Persons.clear();
    PersonDiscs.clear();
    FindShapes(sent);
    FindDiscs();
    FindFloors(kinds);
    for (const Shape& s : Shapes)
    {
        if (!FlatToCamera(s.At, s.Count()) || Apart(s.At[0], s.At[2]) > PersonWide || !Casts(s, kinds)) continue;
        if (std::min(Apart(s.At[0], s.At[1]), Apart(s.At[1], s.At[2])) < PersonLeast) continue;
        const GPU3D::SentPolygon& p = *s.Sent;
        const WorldVec feet = s.Foot();
        Person person {StandAt(s, feet) + WorldVec {0, FeetUp, 0}, {}, s.Count(), p.TexParam, p.TexPalette};
        for (u32 i = 0; i < s.Count(); i++)
        {
            const WorldVec from = s.At[i] - feet;
            person.Corners[i] = {Dot(from, View.Right), Dot(from, View.Up) - FeetUp, p.TexCoords[i][0], p.TexCoords[i][1]};
        }
        Persons.push_back(person);
        if (const WorldVec* disc = DiscUnder(s, feet, DiscOwn)) PersonDiscs.push_back(*disc);
    }
    return Persons;
}

bool SunCasters::UnderPerson(const Polygon& p, const std::vector<GPU3D::SentPolygon>& sent, SurfaceKinds& kinds)
{
    if (Painted(p) != Paint::Shadow) return false;
    People(sent, kinds);
    for (const WorldVec& disc : PersonDiscs)
    {
        bool all = true;
        for (u32 i = 0; i < p.NumVertices && all; i++)
        {
            const WorldVec from = View.Of(p.Vertices[i]->Position) - disc;
            all = std::sqrt(from.x * from.x + from.z * from.z) <= DiscWide * 0.75f && std::abs(from.y) <= DiscOver;
        }
        if (all) return true;
    }
    return false;
}

}
