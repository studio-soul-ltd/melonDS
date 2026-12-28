/*
    Duotone: the trainer's cut-in as a Pokemon Mega Evolves (MegaCutIn.h).
*/
#include "MegaCutIn.h"

#include <algorithm>
#include <cmath>

#include <QFontMetricsF>
#include <QJsonArray>

#include "IRONMEGA_reader.h"
#include "Config.h"
#include "IronFx.h"
#include "MenuScreens.h"
#include "NDSCart.h"
#include "PanelStyle.h"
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
const MegaCutIn::Trainer Foe {-1, -1, {PanelStyle::Duo::Violet.rgb(), {}, {}, 0}};   // no picture (most of them have none): the stone alone

// The effect scripts that aren't moves': 115 of the game's, then the scene's (Duotone's src/battle_effects.json)
const char* const EffectScripts = "a/0/6/6";
constexpr int SceneScript = 115;

constexpr int SkipAction = 1;   // B, as KeyBindings counts the DS's buttons

// The glow's clock (seconds) by the scene's part and its frames, as the game's stone goes: it runs through the
// charge and stands just before the burst until the Mega's picture is up, however long that took. `last` = where
// it stood a frame ago. Negative: nothing glows.
double GlowClock(int part, int frames, double last)
{
    const double t = frames / FramesPerSecond, beforeBurst = IronFx::MegaScene::StoneBurst - 1 / FramesPerSecond;
    if (part == Mega::MegaCharge) return std::min(t, beforeBurst);
    if (part == Mega::MegaSwap) return beforeBurst;
    if (part == Mega::MegaShow) return IronFx::MegaScene::StoneBurst + t;
    const double on = last + 1 / FramesPerSecond;
    return part == Mega::MegaReturn && last >= 0 && on < IronFx::MegaScene::StoneBurst + IronFx::MegaScene::SignOut ? on : -1;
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

// Whether this game was built with the scene: once a game, from its files (the mailbox is there in a battle only).
// The next game's cart may lie where the last one's did, so a frame count that went back asks again too.
void MegaCutIn::lookInRom(const AppFrame& f)
{
    auto* now = f.nds->NDSCartSlot.GetCart();
    const bool same = now == cart && f.nds->NumFrames >= lastFrame;
    lastFrame = f.nds->NumFrames;
    if (same) return;
    cart = now;
    u32 size = 0, script = 0;
    const u8* archive = now ? PokeSprite::RomFile(now->GetROM(), now->GetROMLength(), EffectScripts, size) : nullptr;
    built = archive && PokeSprite::NarcMemberAt(archive, size, SceneScript, script);
}

// The trainer of the Pokemon in the cut-in, and their picture. Looked at in each of its frames: a save state may
// be from the middle of the other side's.
void MegaCutIn::findTrainer(const AppFrame& f)
{
    const bool ours = (Rd8(f.nds, watch.box + Mega::OffPosition) & 1) == 0;
    const Trainer* now = !ours ? &Foe : f.game.rosa ? &Rosa : &Nate;
    if (now == trainer) return;
    trainer = now;
    picture = ours ? VsPicture(f.nds, *trainer) : QImage();
}

void MegaCutIn::frame(const AppFrame& f)
{
    lookInRom(f);
    const bool was = visible();
    shown = scene = false;
    if (!built || !f.game.battleLoaded)   // the game's side comes with each battle
    {
        watch = {};
        part = 0;
        trainer = nullptr;
        endGlow();
        if (was) host.redraw();
        return;
    }
    const auto live = [&](u32 a) { return Rd32(f.nds, a + 4) == Mega::MagicB && Rd32(f.nds, a + Mega::OffVersion) == Mega::Version && Rd32(f.nds, a + Mega::OffSelf) == a; };
    const auto asks = [&](u32 a) { return Rd8(f.nds, a + Mega::OffPart) == Mega::MegaCutIn && Rd16(f.nds, a + Mega::OffCutInFrames) == 0; };
    const u32 asking = watch.step(f.nds, Mega::MagicA, Mega::Size, live, asks);
    part = watch.box ? Rd8(f.nds, watch.box + Mega::OffPart) : 0;
    if (part == Mega::MegaCutIn) findTrainer(f);
    if (asking)
    {
        Wr16(f.nds, asking + Mega::OffCutInFrames, Frames);
        scenes++;
    }
    if (watch.box) Wr8(f.nds, watch.box + Mega::OffOff, !Config::GetGlobalTable().GetBool("Duotone.MegaScene"));
    now = watch.box ? int(Rd32(f.nds, watch.box + Mega::OffFrame)) : 0;
    shown = part == Mega::MegaCutIn;
    scene = part != 0 && (!shown || now >= BandOpen);
    canSkip = scene && part < Mega::MegaReturn;
    skipping = scene && (skipping || part == Mega::MegaSkip);
    if (!scene) lasted = buttonUntil = 0;
    else if (lasted++ == 0) showButton();
    if (part == 0) endGlow();
    else IronFx::SetMegaScene(float(glow = GlowClock(part, now, glow)));
    if (visible() || was) host.redraw();
}

void MegaCutIn::endGlow()
{
    glow = -1;
    IronFx::EndMegaScene();
}

bool MegaCutIn::buttons(const AppFrame& f, u32& mask, const AppButtons& b)
{
    if (!skippable())
    {
        if (skipping && watch.box) Wr8(f.nds, watch.box + Mega::OffSkip, 1);   // (the button's tap, on the GUI thread)
        return false;
    }
    mask |= DsButton::B;
    if (!(b.pressed & DsButton::B)) return false;
    skipping = true;
    Wr8(f.nds, watch.box + Mega::OffSkip, 1);
    return true;
}

bool MegaCutIn::press(QPoint at)
{
    if (!skippable() || !skipRect.contains(at)) return false;
    skipping = true;   // (buttons() tells the game)
    host.redraw();
    return true;
}

bool MegaCutIn::hover(QPoint)
{
    if (skippable()) showButton();
    return false;
}

bool MegaCutIn::tapAnywhere()
{
    if (!skippable()) return false;
    showButton();
    return true;
}

qreal MegaCutIn::buttonShows() const
{
    return skippable() ? std::clamp(qreal(buttonUntil - lasted) / ButtonFades, 0.0, 1.0) : 0;
}

// "Skip", with the button or key that does it before it, in the window's bottom right corner
void MegaCutIn::paintSkip(QPainter& p, const AppView& v)
{
    namespace Duo = PanelStyle::Duo;
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(v.winW, v.winH, v.phone);
    const KeyBindings::Hint hint = host.controlHint(SkipAction);
    const QString word = "Skip";
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(buttonShows());
    MenuStyle::Font(p, c, 17);
    const QFontMetricsF fm(p.font());
    const qreal h = c.u(40), pad = c.u(16), gap = c.u(8), line = c.u(26);
    const qreal picture = hint.pictures.empty() ? 0 : host.padPictures().width(line, hint.style, hint.pictures);
    const QString name = picture > 0 || (v.phone && hint.device == KeyBindings::Keyboard) ? QString() : hint.name;   // (a phone has no keys)
    const qreal before = picture > 0 ? picture + gap : name.isEmpty() ? 0 : fm.horizontalAdvance(name) + gap;
    const qreal w = pad + before + fm.horizontalAdvance(word) + pad;
    const QPointF corner = v.phone ? c.safe.bottomRight() : c.window.bottomRight();
    const QRectF r(corner.x() - c.u(20) - w, corner.y() - c.u(20) - h, w, h);
    PanelStyle::GameButton(p, r.toRect(), Duo::Violet, c.u(10));
    const QRectF inside = r.adjusted(pad, 0, -pad, 0);
    if (picture > 0) host.padPictures().paint(p, QRectF(inside.left(), r.center().y() - line / 2, picture, line), hint.style, hint.pictures);
    else MenuStyle::Text(p, inside, Qt::AlignLeft | Qt::AlignVCenter, name, Duo::Dim);
    MenuStyle::Text(p, inside, Qt::AlignRight | Qt::AlignVCenter, word, Duo::Text);
    p.restore();
    if (v.keeps()) skipRect = r.toRect();
}

void MegaCutIn::paint(QPainter& p, const AppView& v)
{
    if (shown && v.topScreenShown)
        MegaCutInPaint::Draw(p, v.topScreen.mapRect(QRectF(0, 0, 256, 192)), trainer->look, picture, now / FramesPerSecond);
    if (!v.forViewers() && buttonShows() > 0) paintSkip(p, v);
}

QJsonObject MegaCutIn::state() const
{
    return {{"known", watch.box != 0}, {"shown", shown}, {"scene", scene}, {"frame", now}, {"scenes", scenes}, {"glow", glow},
            {"part", part}, {"in_game", built}, {"skippable", skippable()}, {"skipping", skipping},
            {"trainer", !trainer ? QJsonValue() : QJsonValue(trainer == &Foe ? "foe" : "ours")},
            {"skip_button", skipRect.isEmpty() ? QJsonValue() : QJsonValue(QJsonArray{skipRect.x(), skipRect.y(), skipRect.width(), skipRect.height()})}};
}
