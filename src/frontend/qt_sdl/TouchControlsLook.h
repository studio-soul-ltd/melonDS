/*
    Duotone: the on-screen DS buttons in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/touch2-*.png.

    The paint alone. TouchControls says where each stands and what is held, and takes the fingers: the same
    in both looks. Everything is see-through, or solid (IronStick::Settings::touchSolid); what is held is in
    the player's colour. A piece each, so a held button draws nothing but itself anew.
*/
#ifndef TOUCHCONTROLSLOOK_H
#define TOUCHCONTROLSLOOK_H

#include <array>
#include <optional>
#include <vector>

#include <QPainter>
#include <QPointF>
#include <QRectF>

#include "IronStick.h"
#include "RomArt.h"

// Window units throughout
struct TouchControlsView
{
    enum class Key { L, R, FastForward, TouchScreen, Select, Start, X, A, B, Y };
    struct Button { Key key; QRectF at; bool held = false; };
    // by IronStick::Dir: up, down, left, right
    struct Pad { QRectF at; std::array<bool, 4> held{}; };
    struct Stick
    {
        QRectF home;                 // the base at its resting place
        bool held = false;
        bool ghost = false;          // at rest and it comes to the thumb: only where it is waits
        QPointF moved, knob;         // held: the base from its home, the knob from the base's middle
        int toward = IronStick::None;   // the direction the game gets
        bool run = false;
        double runAt = 1;            // where running starts, of the way from the middle to the rim
    };

    bool rosa = false, solid = false;
    bool fastForward = false;        // it is on: its button is lit
    bool menuX = false;              // X opens Duotone's menu: in Duotone's two colours
    std::vector<Button> buttons;
    std::optional<Pad> pad;
    std::optional<Stick> stick;
};

namespace TouchControlsLook
{
// The approved picture's size of a button, in parts of the window's height
struct Size { double wide, high; };
inline constexpr Size TouchScreen = {200.0 / 540, 42.0 / 540}, FastForward = {92.0 / 540, 42.0 / 540}, Small = {104.0 / 540, 42.0 / 540};   // Small: SELECT, START
inline constexpr double RadiusB = 47.0 / 540;

void Paint(QPainter& p, const QRectF& window, const RomArt& art, const TouchControlsView& v);
}

#endif
