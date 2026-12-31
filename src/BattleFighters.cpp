/*
    Duotone: who fights, in a picture of a battle (BattleFighters.h).
*/
#include "BattleFighters.h"

#include <algorithm>
#include <cmath>

namespace melonDS
{

namespace
{
constexpr u32 FirstAt = 0x24000;            // the first picture, bytes into the texture memory
constexpr u32 FirstPalette = 0x100, PaletteStep = 2, ShadowPalette = 0x110;
constexpr u32 PictureBytes = BattleFighters::PictureW * BattleFighters::PictureH / 2;
constexpr u32 CastsFrom = 16;               // the alpha (0..31) a fading one still throws its shadow at

int SlotOf(u32 texParam)
{
    const DsPicture p(texParam);
    if (p.Format != I4 || p.Width != BattleFighters::PictureW || p.Height != BattleFighters::PictureH || !p.FirstClear) return -1;
    if (p.At < FirstAt || (p.At - FirstAt) % PictureBytes) return -1;
    const u32 n = (p.At - FirstAt) / PictureBytes;
    return n < BattleFighters::Most ? int(n) : -1;
}

// A quad of a fighter's picture, as it lies on the DS's: where each texel of it is (-1..1, right and up).
struct Laid
{
    float X, Y, XPerS, XPerT, YPerS, YPerT;     // of texel (0, 0), and how that moves with a texel
    int S0, S1, T0, T1;                         // the texels it shows
    bool Any = false;

    explicit Laid(const GPU3D::SentPolygon& p)
    {
        const auto place = [&](int corner, int axis) { return float(p.Position[corner][axis]) / float(p.Position[corner][3]); };
        const auto texel = [&](int corner, int axis) { return p.TexCoords[corner][axis] / 16.0f; };
        const float s1 = texel(1, 0) - texel(0, 0), t1 = texel(1, 1) - texel(0, 1);
        const float s3 = texel(3, 0) - texel(0, 0), t3 = texel(3, 1) - texel(0, 1);
        const float area = s1 * t3 - t1 * s3;
        if (p.NumVertices != 4 || area == 0) return;
        const auto slopes = [&](int axis, float& perS, float& perT)
        {
            const float to1 = place(1, axis) - place(0, axis), to3 = place(3, axis) - place(0, axis);
            perS = (to1 * t3 - to3 * t1) / area;
            perT = (to3 * s1 - to1 * s3) / area;
            return place(0, axis) - perS * texel(0, 0) - perT * texel(0, 1);
        };
        X = slopes(0, XPerS, XPerT);
        Y = slopes(1, YPerS, YPerT);
        const auto [sLow, sHigh] = std::minmax({texel(0, 0), texel(1, 0), texel(2, 0), texel(3, 0)});
        const auto [tLow, tHigh] = std::minmax({texel(0, 1), texel(1, 1), texel(2, 1), texel(3, 1)});
        S0 = std::max(0, int(sLow)); S1 = std::min(BattleFighters::PictureW, int(std::ceil(sHigh)));
        T0 = std::max(0, int(tLow)); T1 = std::min(BattleFighters::PictureH, int(std::ceil(tHigh)));
        Any = true;
    }
    float TexelW() const { return std::abs(XPerS) + std::abs(XPerT); }
    float TexelH() const { return std::abs(YPerS) + std::abs(YPerT); }
};

// How far off along the ground (the way the camera looks) a spot of the game's shadow meets the ground
// behind it: the game lays it a little above that.
float GroundBehind(const ScenePlaces& view, const WorldVec& ahead, const s32 clip[4])
{
    const WorldVec from = view.Of(clip) - view.Eye;
    return from.y < 0 ? Dot(from, ahead) * view.Eye.y / -from.y : INFINITY;
}
}

int BattleFighters::Of(u32 texParam, u32 texPalette)
{
    const int n = SlotOf(texParam);
    return n >= 0 && texPalette == FirstPalette + PaletteStep * n ? n : -1;
}

bool BattleFighters::IsShadow(u32 texParam, u32 texPalette)
{
    return texPalette == ShadowPalette && SlotOf(texParam) >= 0;
}

// What is solid in picture `n`, if its texels are others than the last time.
void BattleFighters::Read(const TextureMemory& textures, int n)
{
    Fresh.resize(PictureBytes);
    textures.Read(FirstAt + n * PictureBytes, Fresh.data(), PictureBytes);
    if (Fresh == Texels[n]) return;
    Texels[n] = Fresh;
    Solid.resize(MaskW * MaskH);
    u8* to = &Solid[n * PictureW * PictureH];
    for (const u8 two : Fresh)
    {
        *to++ = two & 15 ? 255 : 0;
        *to++ = two >> 4 ? 255 : 0;
    }
    Number++;
}

int BattleFighters::Standing() const
{
    return int(std::count_if(std::begin(Sprites), std::end(Sprites), [](const Sprite& s) { return s.Grounded; }));
}

bool BattleFighters::SolidAt(int n, int s, int t) const
{
    return Solid[(n * PictureH + t) * PictureW + s];
}

void BattleFighters::Gather(const TextureMemory& textures, const GPU3D::Scene& scene,
                            const std::vector<GPU3D::SentPolygon>& flat, const std::vector<GPU3D::SentPolygon>& deep)
{
    const ScenePlaces view(scene);
    for (Sprite& s : Sprites) s = Sprite();
    Casting.clear();

    struct Reach { float Left = INFINITY, Right = -INFINITY, Low = INFINITY, High = -INFINITY; };
    Reach reach[Most];
    for (const GPU3D::SentPolygon& p : flat)
    {
        const int n = Of(p.TexParam, p.TexPalette);
        if (n < 0) continue;
        const Laid laid(p);
        if (!laid.Any) continue;
        Sprite& s = Sprites[n];
        if (!s.There)
        {
            s.There = true;
            s.TexelW = laid.TexelW();
            s.TexelH = laid.TexelH();
            Read(textures, n);
        }
        s.Shown = std::max(s.Shown, (p.Attr >> 16 & 31) / 31.0f);
        Reach& r = reach[n];
        const float halfW = laid.TexelW() / 2, halfH = laid.TexelH() / 2;
        for (int t = laid.T0; t < laid.T1; t++)
            for (int at = laid.S0; at < laid.S1; at++)
            {
                if (!SolidAt(n, at, t)) continue;
                const float x = laid.X + laid.XPerS * (at + 0.5f) + laid.XPerT * (t + 0.5f);
                const float y = laid.Y + laid.YPerS * (at + 0.5f) + laid.YPerT * (t + 0.5f);
                r.Left = std::min(r.Left, x - halfW);
                r.Right = std::max(r.Right, x + halfW);
                r.Low = std::min(r.Low, y - halfH);
                r.High = std::max(r.High, y + halfH);
            }
    }

    const WorldVec ahead = Unit({-view.Back.x, 0, -view.Back.z});
    float shadowAt[Most];       // how far off along the ground each one's shadow begins
    std::fill(std::begin(shadowAt), std::end(shadowAt), INFINITY);
    for (const GPU3D::SentPolygon& p : deep)
    {
        if (!IsShadow(p.TexParam, p.TexPalette)) continue;
        float& at = shadowAt[SlotOf(p.TexParam)];
        for (u32 i = 0; i < p.NumVertices; i++)
            if (p.Position[i][3] > 0) at = std::min(at, GroundBehind(view, ahead, p.Position[i]));
    }

    // One stands where its lowest texel meets the ground, but no farther than its shadow: what is left then
    // is how high it is in the air over that.
    float distance[Most] {};    // along the camera's view
    for (int n = 0; n < Most; n++)
    {
        Sprite& s = Sprites[n];
        const Reach& r = reach[n];
        if (!s.There || r.Low > r.High) { s.There = false; continue; }
        s.Top = r.High;
        s.Bottom = r.Low;
        if (std::isinf(shadowAt[n])) continue;
        const WorldVec down = view.Ray((r.Left + r.Right) / 2, r.Low);
        distance[n] = shadowAt[n] / Dot(down, ahead);
        if (down.y < 0) distance[n] = std::min(distance[n], view.Eye.y / -down.y);
        s.Grounded = true;
        s.Feet = view.Eye + down * distance[n];
        s.Half = Dot(view.Ray(r.Right, r.Low) - view.Ray(r.Left, r.Low), view.Right) * distance[n] / 2;
    }
    for (const GPU3D::SentPolygon& p : flat)
    {
        const int n = Of(p.TexParam, p.TexPalette);
        if (n < 0 || !Sprites[n].Grounded || p.NumVertices != 4 || (p.Attr >> 16 & 31) < CastsFrom) continue;
        const WorldVec toFeet = Sprites[n].Feet - view.Eye;
        Card card;
        for (int i = 0; i < 4; i++)
        {
            const float w = float(p.Position[i][3]);
            const WorldVec from = view.Ray(p.Position[i][0] / w, p.Position[i][1] / w) * distance[n] - toFeet;
            card.Corners[i] = {Sprites[n].Feet + view.Right * Dot(from, view.Right) + WorldVec {0, Dot(from, view.Up), 0},
                               p.TexCoords[i][0] / 16.0f / MaskW, (p.TexCoords[i][1] / 16.0f + n * PictureH) / MaskH};
        }
        Casting.push_back(card);
    }
}

}
