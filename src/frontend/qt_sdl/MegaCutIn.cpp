/*
    Duotone: the trainer's cut-in as a Pokemon Mega Evolves (MegaCutIn.h).
*/
#include "MegaCutIn.h"

#include <algorithm>
#include <cmath>

#include "IRONMEGA_reader.h"
#include "IronFx.h"
#include "NDSCart.h"
#include "PokeSprite.h"

using melonDS::u8;
using melonDS::u16;
using melonDS::u32;
namespace Mega = IronMailbox::Mega;

namespace
{
constexpr double FramesPerSecond = 60;
const int Frames = int(std::ceil(MegaCutInPaint::Seconds * FramesPerSecond));
const int BandOpen = int(std::ceil(MegaCutInPaint::OpenSeconds * FramesPerSecond));

// The game's pictures from before a battle with a leader: an archive of tiles and palettes.
const char* const VsPictures = "a/2/6/7";
constexpr int TilesWide = 16, TileBytes = 32;           // 128 x 128 pixels, 4 bits each
constexpr u32 TilesAt = 0x30, ColoursAt = 0x28;         // in an NCGR and an NCLR with one block

const MegaCutIn::Trainer Nate {47, 72, {0xFFDB1A24, {40, 22}, {82, 14}, 10}};
const MegaCutIn::Trainer Rosa {50, 74, {0xFFF24785, {47, 30}, {77, 16}, 8.5}};

constexpr double SignGone = 130;   // frames after the burst: the sign is out (the game's stone.cpp, SignGoes)

// The glow's clock (seconds) by the scene's part and its frames, as the game's stone goes: it runs through the
// charge and stands just before the burst until the Mega's picture is up, however long that took. `last` = where
// it stood a frame ago. Negative: nothing glows.
double GlowClock(int part, int frames, double last)
{
    const double t = frames / FramesPerSecond, beforeBurst = IronFx::StoneBurst - 1 / FramesPerSecond;
    if (part == Mega::MegaCharge) return std::min(t, beforeBurst);
    if (part == Mega::MegaSwap) return beforeBurst;
    if (part == Mega::MegaShow) return IronFx::StoneBurst + t;
    const double on = last + 1 / FramesPerSecond;
    return part == Mega::MegaReturn && last >= 0 && on < IronFx::StoneBurst + SignGone / FramesPerSecond ? on : -1;
}

QImage VsPicture(melonDS::NDS* nds, const MegaCutIn::Trainer& who)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    u32 size = 0;
    const u8* archive = cart ? PokeSprite::RomFile(cart->GetROM(), cart->GetROMLength(), VsPictures, size) : nullptr;
    if (!archive) return {};
    const std::vector<u8> tiles = PokeSprite::NarcMember(archive, size, who.tiles);
    const std::vector<u8> colours = PokeSprite::NarcMember(archive, size, who.palette);
    if (tiles.size() < TilesAt + TilesWide * TilesWide * TileBytes || colours.size() < ColoursAt + 32) return {};
    QRgb palette[16] = {};
    for (int i = 1; i < 16; i++)
    {
        const int c = colours[ColoursAt + i * 2] | colours[ColoursAt + i * 2 + 1] << 8;
        const auto level = [](int five) { return five << 3 | five >> 2; };
        palette[i] = qRgb(level(c & 31), level(c >> 5 & 31), level(c >> 10 & 31));
    }
    QImage out(TilesWide * 8, TilesWide * 8, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < out.height(); y++)
        for (int x = 0; x < out.width(); x++)
        {
            const u8 two = tiles[TilesAt + (y / 8 * TilesWide + x / 8) * TileBytes + (y % 8 * 8 + x % 8) / 2];
            out.setPixel(x, y, palette[x & 1 ? two >> 4 : two & 15]);
        }
    return PokeSprite::Trim(out);
}

}  // namespace

void MegaCutIn::frame(const AppFrame& f)
{
    const bool was = visible();
    shown = scene = false;
    if (!f.game.battleLoaded)   // the game's side comes with each battle
    {
        watch = {};
        endGlow();
        if (was) host.redraw();
        return;
    }
    const auto live = [&](u32 a) { return Rd32(f.nds, a + 4) == Mega::MagicB && Rd32(f.nds, a + Mega::OffVersion) == Mega::Version && Rd32(f.nds, a + Mega::OffSelf) == a; };
    const auto asks = [&](u32 a) { return Rd8(f.nds, a + Mega::OffPart) == Mega::MegaCutIn && Rd16(f.nds, a + Mega::OffCutInFrames) == 0; };
    if (const u32 box = watch.step(f.nds, Mega::MagicA, Mega::Size, live, asks))
    {
        // (a foe's trainer: no picture for most of them yet)
        const bool ours = (Rd8(f.nds, box + Mega::OffPosition) & 1) == 0;
        trainer = f.game.rosa ? &Rosa : &Nate;
        picture = ours ? VsPicture(f.nds, *trainer) : QImage();
        if (!picture.isNull())
        {
            Wr16(f.nds, box + Mega::OffCutInFrames, Frames);
            scenes++;
        }
    }
    const int part = watch.box ? Rd8(f.nds, watch.box + Mega::OffPart) : 0;
    now = watch.box ? int(Rd32(f.nds, watch.box + Mega::OffFrame)) : 0;
    shown = part == Mega::MegaCutIn && !picture.isNull();
    scene = part != 0 && (part != Mega::MegaCutIn || (shown && now >= BandOpen));
    if (part == 0) endGlow();
    else IronFx::SetMegaScene(float(glow = GlowClock(part, now, glow)));
    if (visible() || was) host.redraw();
}

void MegaCutIn::endGlow()
{
    glow = -1;
    IronFx::EndMegaScene();
}

void MegaCutIn::paint(QPainter& p, const AppView& v)
{
    if (shown && v.topScreenShown)
        MegaCutInPaint::Draw(p, v.topScreen.mapRect(QRectF(0, 0, 256, 192)), trainer->look, picture, now / FramesPerSecond);
}

QJsonObject MegaCutIn::state() const
{
    return {{"known", watch.box != 0}, {"shown", shown}, {"scene", scene}, {"frame", now}, {"scenes", scenes}, {"glow", glow}};
}
