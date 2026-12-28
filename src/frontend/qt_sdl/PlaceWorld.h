/*
    Duotone: the player's world effects on a place the engine library drew (GPL-3.0, same as melonDS). Duotone's
    docs/EMULATOR_BATTLE_UI.md "The place behind the team preview".

    The same shader as on the game's own map (shaders/world_look.glsl, through GPU3D_OpenGL_WorldText.h), fed from the
    library's picture, depth and camera (duo_place_view) instead of the DS's. What it draws with is IronWorld's to say
    (IronWorld::lookAt); without that nothing here runs, and the picture stays as it was drawn. Of the game's pass it
    has the colours, the glow, the haze and a room's lights and lamps; not the shadows, the views outside or the wind.
*/
#ifndef PLACEWORLD_H
#define PLACEWORLD_H

#include <array>
#include <string>
#include <vector>

#include <QSize>
#include <QString>

#include "GPU3D.h"

class QOpenGLContext;
class QOpenGLExtraFunctions;
struct DuoPlaceView;

// What a place is drawn with, worked out once, when it opens
struct PlaceLook
{
    std::string source;                 // the shader's part of ours, as the game's pass has it
    melonDS::WorldLook look;
    // The numbers that run on (WorldLooks' Param::rate): look.Values[slot][at], so much a second
    struct Run { int slot, at; float speed; };
    std::vector<Run> runs;
};

class PlaceWorld
{
public:
    struct Moment
    {
        float seconds = 0;                  // since the place appeared
        std::array<float, 3> about {};      // whom the camera is on: their feet, world units
    };
    // Over the picture in the framebuffer bound now, which stays bound. The context is current. False: it couldn't be
    // (error()), the picture is as it was, and it isn't tried again
    bool draw(QOpenGLContext* ctx, const PlaceLook& look, const DuoPlaceView& seen, const Moment& moment, QSize pixels);
    void free(QOpenGLContext* ctx);         // the context is current
    void lose();                            // the context is gone, with all that was on it
    const QString& error() const { return wrong; }

private:
    enum { UnitScene, UnitDepth, UnitAttr, UnitGlow, UnitSun = UnitGlow + 3, UnitPeople, UnitViews, Units };
    static constexpr int GlowW = 256, GlowH = 192, GlowSizes = 3;

    struct Gpu
    {
        unsigned world = 0, glow = 0, blur = 0;                     // programs
        unsigned array = 0, corners = 0;                            // two triangles over the picture
        unsigned zeros = 0;                                         // a uniform block of nothing
        unsigned scene = 0, depth = 0, copy = 0;                    // the picture, its depth, a framebuffer on both
        unsigned blank = 0, blankDepth = 0;                         // 1 x 1, for what this pass hasn't got
        unsigned glows[GlowSizes][2] {}, glowTo[GlowSizes][2] {};   // each size, and its half-way picture
        QSize size;                                                 // of `scene` and `depth`
    };
    bool make(QOpenGLExtraFunctions* f, const PlaceLook& look);
    unsigned program(QOpenGLExtraFunctions* f, const char* name, const std::string& second);
    void copyPicture(QOpenGLExtraFunctions* f, unsigned from, const DuoPlaceView& seen, QSize pixels);
    void setNumbers(QOpenGLExtraFunctions* f, unsigned program, const PlaceLook& look, const DuoPlaceView& seen, const Moment& moment, QSize pixels, float aspect) const;
    void drawGlow(QOpenGLExtraFunctions* f, float aspect) const;

    Gpu gpu;
    bool made = false;
    QString wrong;
};

#endif
