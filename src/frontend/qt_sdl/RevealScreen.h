/*
    Duotone: a boss revealed in the mist (GPL-3.0, same as melonDS). Duotone's src/events/zz_areas.py
    boss_reveal; docs/EMULATOR_OVERLAYS.md "Boss reveal"; card rrzf4n77 (Playwright, 2026-12-14).

    The game's side: an area's boss with a `reveal` (Floccesy Woods' Dialga) has a scene tile; its
    script writes the species into story variable 0x4081 and then steps story variable 0x4082
    through the phases below, waiting a set number of field frames in each (zz_areas.py
    REVEAL_FRAMES; the roar lasts as long as the cry). It plays the rumble, the camera shake and
    the cry itself, then sets both variables back to 0. The script owns the timing: this screen
    only draws the phase it reads, counted from the moment it saw the phase begin.

    This side: each frame on the map, frame() reads the two variables; while the phase isn't 0 the
    screen is up over the whole window (the game still drawn under it, not a cover):
      1 Mist     the mist rolls in; the boss's battle sprite (its front, from the player's ROM:
                 PokeSprite) fades in as a dark shape inside it
      2 Rush     the view rushes in on it, holds, and pulls back
      3 Roar     a pale flash, the picture shakes (the game's camera shakes under it), the shape
                 takes its colours, the mist thins a little
      4 Clear    the mist and the boss fade away to the map, where it stands
    Phase 0 (or leaving the map: a battle, a map change) takes it down at once.

    Colours are the Duotone look's (PanelStyle.h Duo): the mist Dim with Pastel wisps, the shape
    Edge, the flash Pastel. Times are on the overlay clock (OverlayClock.h: the game's while it
    records), so a video matches the game.

    Threads: frame() on the emulator thread, paint on the GUI thread, both with the shell's mutex
    held (AppScreen.h).
*/
#ifndef REVEALSCREEN_H
#define REVEALSCREEN_H

#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <string>

#include "AppScreen.h"
#include "PokeSprite.h"
#include "types.h"

class RouteDex;
class UnownFlock;

class RevealScreen : public AppScreen
{
public:
    // the phases the game's script steps through (story variable 0x4082; zz_areas.py REVEAL_*)
    enum Phase { None = 0, Mist = 1, Rush = 2, Roar = 3, Clear = 4 };
    // each drawn phase's length (ms): the script's REVEAL_FRAMES at 30 field frames a second (the
    // roar's is its own animation's; the script waits for the cry, which is longer)
    static constexpr int MistMs = 1600, RushMs = 1200, RoarMs = 1100, ClearMs = 1000;

    RevealScreen(AppShellHost& host, RouteDex& routeDex, UnownFlock& flock) : host(host), routeDex(routeDex), flock(flock) {}

    // what plays now (the boss swarm sways with it: FieldSwarm.h)
    int phaseNow() const { return phase; }
    qint64 phaseMs() const { return phase == None ? 0 : host.clock().nowMs() - phaseAt; }

    // --- AppScreen ---
    const char* name() const override { return "reveal"; }
    void load(const std::string& romDir) override;
    void frame(const AppFrame& f) override;
    bool visible() const override { return phase != None; }
    // (the player can't move meanwhile: the script holds the field; taps would only open menus)
    bool takesEveryTap() const override { return visible(); }
    bool hidesControls(const AppView& v) const override { (void)v; return visible(); }
    AppArea area() const override { return AppArea::Window; }
    melonDS::u32 version() const override { return ver; }
    bool animating() override { return visible(); }
    void paint(QPainter& p, const AppView& v) override;
    QJsonObject state() const override;   // control state.reveal: species, phase, ms, sprite, drawn

private:
    // where the drawing is `ms` into the current phase (all 0-1 unless said)
    struct Look
    {
        double mist = 0;       // the mist's strength
        double shape = 0;      // the boss's opacity
        double dark = 1;       // 1 = a dark silhouette, 0 = its colours
        double zoom = 1;       // the rush (about the sprite's middle)
        double flash = 0;      // the roar's pale flash
        double shake = 0;      // the roar's shake, in fractions of the window's height (signed, x)
        double shakeY = 0;
        double vortex = 0;     // the Unown round it: how many show (0-1)
        double spread = 1;     // ... and how wide they fly
    };
    Look look(qint64 ms) const;
    void paintMist(QPainter& p, const QRectF& r, double strength, qint64 nowMs) const;
    // the vortex of Unown round the boss's sprite `at` (window pixels): its far half (front =
    // false, drawn before the boss) or its near half (after), `strength` 0-1, `spread` its size
    void paintVortex(QPainter& p, const QRectF& at, bool front, double strength, double spread, qint64 nowMs) const;

    AppShellHost& host;
    RouteDex& routeDex;
    UnownFlock& flock;                // the Unown streaming round the boss in the mist (UnownFlock.h)
    bool loaded = false;
    PokeSprite sprites;
    PokeSprite::Anim front, back;   // (back unused: render() makes both)
    int species = 0;                // story variable 0x4081 as last read
    int spriteOf = 0;               // the species `front` is of (0 none)
    int phase = None;               // story variable 0x4082 as last read (out of range = None)
    qint64 phaseAt = 0;             // overlay clock ms the phase was first seen
    qint64 shownAt = 0;             // ... the reveal began (its sprite's loop runs from here)
    QRectF drawn;                   // the sprite as last painted (window pixels; state)
    melonDS::u32 ver = 1;
};

#endif
