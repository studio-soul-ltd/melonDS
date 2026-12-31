/*
    Duotone: a real place round a battle, in 3D (BattlePlace.h).
*/
#include "BattlePlace.h"

#include "BattlePass.h"
#include "CartLease.h"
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
    void Paint(const GPU3D::Scene& scene, int width, int height) override
    {
        const DuoBattlePlaceCamera camera = CameraOf(scene);
        if (duo_battle_place_draw(place, &camera, seconds, width, height) != 0) fail(DuoLastError());
    }
    void Free() override
    {
        duo_battle_place_gl_free(place);
        onCard = false;
    }

    QString state() const { return !why.isEmpty() ? why : onCard ? "ready" : "loading"; }
    float seconds = 0;

private:
    void fail(const QString& reason)
    {
        why = reason.isEmpty() ? "failed" : reason;
        Platform::Log(Platform::LogLevel::Error, "Battle place: %s\n", why.toUtf8().constData());
    }

    DuoBattlePlace* place;
    GlFunctions gl;
    QString why;            // it failed: the game's own surroundings stay
    bool onCard = false;    // uploaded
};

QString BattlePlace::state() const { return painter ? painter->state() : QString(); }

bool BattlePlace::frame(NDS* nds, BattlePass& pass, const std::string& shaderDir, CartLease* cart, const Moment& moment)
{
    if (!wanted() || !cart || !gl.find)
    {
        painter.reset();
        return false;
    }
    if (!painter || shown != name || then != moment)
    {
        shown = name;
        then = moment;
        const DuoBattlePlaceMoment when {moment.season, moment.hour, moment.weather};
        DuoRomLease* rom = cart->share(nds);
        painter = std::make_shared<Painter>(duo_battle_place_load(rom, name.toUtf8().constData(), &when, shaderDir.c_str()), gl);
        duo_rom_lease_drop(rom);    // (the place keeps its own share while it reads)
    }
    if (!pass.open(nds, shaderDir, "battle_place.glsl")) return false;
    painter->seconds = float(nds->NumFrames / 60.0);
    WorldLook look;
    look.On = pass.readable();
    look.Painter = painter;
    nds->GPU.GetRenderer3D().SetWorldLook(look);
    return true;
}
