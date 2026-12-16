/*
    Duotone: Unown streaming round a boss and its ruin (GPL-3.0, same as melonDS). Duotone's
    src/areas/*.json `swarm`, tools/data/area_swarms.py swarms; docs/EMULATOR_OVERLAYS.md "Boss
    swarm"; card rrzf4n77 (Playwright, 2026-12-14).

    The game's side: nothing. The build writes duo/swarms.json into the ROM: per zone, the flag that
    ends the swarm (the boss caught or beaten), the a/0/4/8 files of the Unown letters, and rings:
    `count` Unown circling `radius` tiles round a centre (x, z: tiles, a tile's middle n + 0.5;
    h: its ground, tiles), `lift` tiles up.

    This side: each frame on the map, frame() reads the zone and the player's place (the player
    state), the flag and the view the game's 3D was given; in a swarm's zone before its flag is set
    the screen is up and paints every Unown over the map where its spot shows on the top screen
    (FieldPlace.h: the camera follows the player), nearer ones (south of their centre) bigger, brighter and in front, farther
    ones dim shadows behind. Drawn over the map, never in the way: the game knows nothing of them.
    (A boss's reveal is a cutscene over the game: its timeline draws its own Unown, FieldCutscene.h.)
    To be replaced by Unown the game draws in the map itself (Duotone's
    docs/handover/2026-12-16-in-game-effects.md).

    The motion of each Unown is fixed by its number (a 64-bit LCG, the same on every device: worked
    out once per ROM, readFile) and the swarm's own clock (the overlay clock, the game's while it
    records, at most 100 ms a step: a pause doesn't throw them round).

    Threads: frame() on the emulator thread, paint on the GUI thread, both with the shell's mutex
    held (AppScreen.h).
*/
#ifndef FIELDSWARM_H
#define FIELDSWARM_H

#include <QJsonObject>
#include <QPainter>
#include <map>
#include <string>
#include <vector>

#include "AppScreen.h"
#include "FieldPlace.h"
#include "UnownFlock.h"
#include "types.h"

class RouteDex;

class FieldSwarm : public AppScreen
{
public:
    FieldSwarm(AppShellHost& host, RouteDex& routeDex) : host(host), routeDex(routeDex) {}

    // --- AppScreen ---
    const char* name() const override { return "swarm"; }
    void frame(const AppFrame& f) override;
    bool visible() const override { return active; }
    melonDS::u32 version() const override { return ver; }
    bool animating() override { return active; }
    void paint(QPainter& p, const AppView& v) override;
    QJsonObject state() const override;   // control state.swarm: zone, rings, unown, drawn, letters

private:
    // one Unown of a ring, fixed by its ring and number (FlyerOf)
    struct Flyer { double angle0, speed, radius, lift, tilt, tiltPhase, bobAmp, bobHz, bobPhase; int letter, beat; };
    struct Ring { float x = 0, z = 0, h = 0, radius = 1, lift = 1; bool boss = false; std::vector<Flyer> flyers; };
    static Flyer FlyerOf(int ring, int i, int streams);
    struct Zone { melonDS::u32 goneFlag = 0; std::vector<int> files; std::vector<Ring> rings; };
    void readFile(melonDS::NDS* nds);   // duo/swarms.json from the ROM (again only for another ROM)

    AppShellHost& host;
    RouteDex& routeDex;
    UnownFlock flock;                     // the Unown letters' pictures (UnownFlock.h)
    const melonDS::u8* readRom = nullptr;
    std::map<int, Zone> zones;            // by zone
    bool active = false;
    int zone = -1;
    float px = 0, pz = 0, ph = 0;         // the player's place (tiles) this frame
    FieldPlace::View view;                // what the game's 3D was given this frame
    int drawnCount = 0;                   // Unown in the last paint (state)
    // the swarm's own clock (ms; a step is at most 100 ms, so a pause doesn't throw them round)
    qint64 lastMs = 0;
    double swarmMs = 0;
    melonDS::u32 ver = 1;
};

#endif
