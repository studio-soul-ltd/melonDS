/*
    Duotone: a picture's places in the world (GPL-3.0, same as melonDS): the camera the game drew
    its map with (GPU3D::Scene) as numbers to work with, and the way back from a vertex the game sent
    to where it stands. For the world pass (GPU3D_OpenGL_World.h) and the sun's shadows.

    World units are the game's: 16 a tile, x east, y up, z south.
*/
#pragma once

#include <cmath>

#include "GPU3D.h"

namespace melonDS
{

struct WorldVec
{
    float x = 0, y = 0, z = 0;

    WorldVec operator+(WorldVec b) const { return {x + b.x, y + b.y, z + b.z}; }
    WorldVec operator-(WorldVec b) const { return {x - b.x, y - b.y, z - b.z}; }
    WorldVec operator*(float n) const { return {x * n, y * n, z * n}; }
};
inline float Dot(WorldVec a, WorldVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline WorldVec Cross(WorldVec a, WorldVec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline WorldVec Unit(WorldVec v)
{
    const float n = std::sqrt(Dot(v, v));
    return n > 0 ? v * (1 / n) : WorldVec {};
}

struct ScenePlaces
{
    WorldVec Eye, Target;
    WorldVec Right, Up, Back;       // the camera's axes
    float ScaleX, ScaleY;           // the projection's (cot of half the field of view)
    float DepthScale, DepthShift;   // clip z = -distance * DepthScale + DepthShift
    float PanX, PanY;               // its shifts a unit of distance (the X menu's pan, portrait)
    float WScale;                   // clip w a unit of distance

    explicit ScenePlaces(const GPU3D::Scene& scene)
    {
        const auto vec = [](const s32 v[3]) { return WorldVec {Fx(v[0]), Fx(v[1]), Fx(v[2])}; };
        const s32* m = scene.Projection;
        Eye = vec(scene.Camera.Eye);
        Target = vec(scene.Camera.Target);
        Back = Unit(Eye - Target);
        Right = Unit(Cross(vec(scene.Camera.Up), Back));
        Up = Cross(Back, Right);
        ScaleX = Fx(m[0]); ScaleY = Fx(m[5]);
        DepthScale = Fx(m[10]); DepthShift = Fx(m[14]);
        PanX = Fx(m[8]); PanY = Fx(m[9]);
        WScale = Fx(-m[11]);
    }

    // The width of the picture as the player sees it, over its height.
    float Aspect() const { return ScaleX > 0 ? ScaleY / ScaleX : 4.0f / 3.0f; }

    // Where a vertex stands, from its clip coordinates. Its z isn't asked: the game draws people with
    // a projection of their own that only moves z (so that the ground never cuts their feet).
    WorldVec Of(const s32 clip[4]) const { return At(Fx(clip[0]), Fx(clip[1]), Fx(clip[3]) / WScale); }

    // The way a point of the picture looks, a unit of distance long (x, y: -1..1, up and right).
    WorldVec Ray(float x, float y) const { return At(x * WScale, y * WScale, 1) - Eye; }

private:
    static float Fx(s32 v) { return float(v) / 4096.0f; }
    WorldVec At(float x, float y, float distance) const
    {
        return Eye + Right * ((x + distance * PanX) / ScaleX) + Up * ((y + distance * PanY) / ScaleY) - Back * distance;
    }
};

}
