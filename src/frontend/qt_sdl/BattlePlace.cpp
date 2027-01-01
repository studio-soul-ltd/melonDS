/*
    Duotone: a real place round a battle, in 3D (BattlePlace.h).
*/
#include "BattlePlace.h"

#include "BattlePass.h"
#include "BattleFighters.h"
#include "CartLease.h"
#include "DsRam.h"
#include "DuoStrings.h"
#include "GPU.h"
#include "NDS.h"
#include "Platform.h"
#include "ScenePlaces.h"
#include "duo_engine.h"

using namespace melonDS;

namespace
{
constexpr float Near = 0.5f, Far = 4000;    // battle units: nearer than any Pokemon, further than the sky

DuoBattlePlaceCamera CameraOf(const GPU3D::Scene& scene)
{
    const ScenePlaces at(scene);
    DuoBattlePlaceCamera camera {};
    const WorldVec axes[3] = {at.Right, at.Up, at.Back};
    for (int row = 0; row < 3; row++)
    {
        camera.view[row] = axes[row].x;
        camera.view[4 + row] = axes[row].y;
        camera.view[8 + row] = axes[row].z;
        camera.view[12 + row] = -Dot(axes[row], at.Eye);
    }
    camera.view[15] = 1;
    // (the game's, but for the depth: its own ends before our mountains)
    camera.proj[0] = at.ScaleX / at.WScale;
    camera.proj[5] = at.ScaleY / at.WScale;
    camera.proj[8] = at.PanX / at.WScale;
    camera.proj[9] = at.PanY / at.WScale;
    camera.proj[10] = (Far + Near) / (Near - Far);
    camera.proj[11] = -1;
    camera.proj[14] = 2 * Far * Near / (Near - Far);
    camera.eye[0] = at.Eye.x;
    camera.eye[1] = at.Eye.y;
    camera.eye[2] = at.Eye.z;
    camera.near_plane = Near;
    camera.far_plane = Far;
    return camera;
}
}

class BattlePlace::Painter : public PlacePainter
{
public:
    Painter(DuoBattlePlace* p, const GlFunctions& functions) : place(p), gl(functions)
    {
        if (!place) fail(DuoLastError());
    }
    // (its share of the card is gone by now: the pass calls Free() before it lets go)
    ~Painter() override { duo_battle_place_free(place); }

    bool Ready() override
    {
        if (!why.isEmpty()) return false;
        if (onCard) return true;
        const int status = duo_battle_place_status(place);
        if (status < 0) fail(QString::fromUtf8(DuoTake(duo_battle_place_error(place))));
        if (status <= 0) return false;
        if (duo_battle_place_gl_init(place, gl.find, gl.user) != 0)
        {
            fail(DuoLastError());
            Free();
        }
        else onCard = true;
        return onCard;
    }
    SpriteLight Light() const override
    {
        DuoBattlePlaceLight on {{1, 1, 1}, {0, 0, 0}, {0, 0, 0}, {0, 1, 0}};
        duo_battle_place_light(place, &on);
        SpriteLight light;
        std::copy(std::begin(on.tint), std::end(on.tint), light.Tint);
        std::copy(std::begin(on.rim), std::end(on.rim), light.Rim);
        std::copy(std::begin(on.beams), std::end(on.beams), light.Beams);
        std::copy(std::begin(on.from), std::end(on.from), light.From);
        return light;
    }
    bool Paint(const GPU3D::Scene& scene, const BattleFighters& sprites, int width, int height) override
    {
        const DuoBattlePlaceCamera camera = CameraOf(scene);
        const bool painted = tellFighters(sprites) && duo_battle_place_draw(place, &camera, seconds, width, height) == 0;
        if (!painted) fail(DuoLastError());
        return painted;
    }
    void Free() override
    {
        duo_battle_place_gl_free(place);
        onCard = false;
        maskNumber = 0;
    }

    QString state() const { return !why.isEmpty() ? why : onCard ? "ready" : "loading"; }
    float seconds = 0;

private:
    static_assert(sizeof(BattleFighters::Card) == 4 * sizeof(DuoBattlePlaceCorner));
    static_assert(BattleFighters::Most <= DUO_BATTLE_PLACE_FEET);

    bool tellFighters(const BattleFighters& sprites)
    {
        float feet[BattleFighters::Most][4];
        int standing = 0;
        for (int n = 0; n < BattleFighters::Most; n++)
        {
            const BattleFighters::Sprite& s = sprites[n];
            if (!s.Grounded) continue;
            const float height = std::max(0.0f, s.Feet.y);      // (one in the air has a fainter one)
            const float to[4] = {s.Feet.x, s.Feet.z, s.Half, s.Shown / (1 + height)};
            std::copy(std::begin(to), std::end(to), feet[standing++]);
        }
        const bool sameMask = maskNumber == sprites.MaskNumber();
        maskNumber = sprites.MaskNumber();
        const DuoBattlePlaceFighters fighters {
            reinterpret_cast<const DuoBattlePlaceCorner*>(sprites.Cards().data()), int(sprites.Cards().size()),
            feet, standing, sameMask ? nullptr : sprites.Mask().data(), BattleFighters::MaskW, BattleFighters::MaskH};
        return duo_battle_place_fighters(place, &fighters) == 0;
    }
    void fail(const QString& reason)
    {
        why = reason.isEmpty() ? "failed" : reason;
        Platform::Log(Platform::LogLevel::Error, "Battle place: %s\n", why.toUtf8().constData());
    }

    DuoBattlePlace* place;
    GlFunctions gl;
    QString why;            // it failed: the game's own surroundings stay
    bool onCard = false;    // uploaded
    u32 maskNumber = 0;     // of the fighters' mask it has (BattleFighters)
};

QString BattlePlace::state() const { return painter ? painter->state() : QString(); }

std::shared_ptr<PlacePainter> BattlePlace::held() const { return wanted() ? painter : nullptr; }

void BattlePlace::lookRound(NDS* nds, u32 playerState)
{
    if (!inBattle) here.reset();
    float x, z, height;
    if (!inBattle || here || !PlayerPlace(nds, playerState, x, z, height)) return;
    here = QString::fromUtf8(DuoTake(duo_battle_place_at(Rd16(nds, playerState), int(x), int(z))));
}

bool BattlePlace::frame(NDS* nds, BattlePass& pass, const std::string& shaderDir, CartLease* cart, const std::optional<Moment>& moment)
{
    if (!wanted() || !moment || !cart || !gl.find || !nds->GPU.GetRenderer3D().HasWorldPass())
    {
        painter.reset();
        return false;
    }
    if (!painter || shown != name() || then != *moment)
    {
        shown = name();
        then = *moment;
        const DuoBattlePlaceMoment when {then.season, then.hour, then.weather, {then.trainers[0], then.trainers[1], then.trainers[2]}};
        DuoRomLease* rom = cart->share(nds);
        painter = std::make_shared<Painter>(duo_battle_place_load(rom, shown.toUtf8().constData(), &when, shaderDir.c_str()), gl);
        duo_rom_lease_drop(rom);    // (the place keeps its own share while it reads)
    }
    if (!pass.open(nds, shaderDir, "battle_place.glsl")) return false;
    painter->seconds = float(nds->NumFrames / 60.0);
    WorldLook look;
    look.On = pass.readable();
    look.Painter = painter;
    const SpriteLight light = painter->Light();
    look.NumValues = 2;         // as battle_place.glsl names them
    std::copy(std::begin(light.Beams), std::end(light.Beams), look.Values[0]);
    std::copy(std::begin(light.From), std::end(light.From), look.Values[1]);
    nds->GPU.GetRenderer3D().SetWorldLook(look);
    return true;
}
