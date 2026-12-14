/*
    Duotone: Unown streaming round a boss and its ruin (GPL-3.0, same as melonDS). Duotone's
    src/areas/*.json `swarm`, src/events/zz_areas.py swarms; docs/EMULATOR_OVERLAYS.md "Boss
    swarm"; card rrzf4n77 (Playwright, 2026-12-14).

    The game's side: nothing. The build writes duo/swarms.json into the ROM: per zone, the flag that
    ends the swarm (the boss caught or beaten), the a/0/4/8 files of the Unown letters, and rings:
    `count` Unown circling `radius` tiles round a centre (x, z: tiles, a tile's middle n + 0.5;
    h: its ground, tiles), `lift` tiles up.

    This side: each frame on the map, frame() reads the zone and the player's place (the player
    state), and the flag; in a swarm's zone before its flag is set the screen is up and paints
    every Unown over the map where its spot shows on the top screen (FieldPlace.h: the camera
    follows the player), nearer ones (south of their centre) bigger, brighter and in front, farther
    ones dim shadows behind. Drawn over the map, never in the way: the game knows nothing of them.
    While a boss reveal plays (RevealScreen.h) the swarm quickens in the mist, bursts outward at
    the roar and settles as the mist clears.

    The motion of each Unown is fixed by its number (a 64-bit LCG, the same on every device) and
    the overlay clock (the game's while it records).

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
#include "types.h"

class RevealScreen;
class RouteDex;
class UnownFlock;

class FieldSwarm : public AppScreen
{
public:
    FieldSwarm(AppShellHost& host, RouteDex& routeDex, UnownFlock& flock, const RevealScreen& reveal)
        : host(host), routeDex(routeDex), flock(flock), reveal(reveal)
    {
    }

    // --- AppScreen ---
    const char* name() const override { return "swarm"; }
    void frame(const AppFrame& f) override;
    bool visible() const override { return active; }
    melonDS::u32 version() const override { return ver; }
    bool animating() override { return active; }
    void paint(QPainter& p, const AppView& v) override;
    QJsonObject state() const override;   // control state.swarm: zone, rings, unown, drawn, letters

private:
    struct Ring { float x = 0, z = 0, h = 0, radius = 1, lift = 1; int count = 0; bool boss = false; };
    struct Zone { melonDS::u32 goneFlag = 0; std::vector<int> files; std::vector<Ring> rings; };
    void readFile(melonDS::NDS* nds);   // duo/swarms.json from the ROM (again only for another ROM)
    // the reveal's sway on the swarm at `nowMs`: speed and radius multipliers
    void revealSway(qint64 nowMs, double& speed, double& spread) const;

    AppShellHost& host;
    RouteDex& routeDex;
    UnownFlock& flock;
    const RevealScreen& reveal;
    const melonDS::u8* readRom = nullptr;
    std::map<int, Zone> zones;            // by zone
    bool active = false;
    int zone = -1;
    float px = 0, pz = 0, ph = 0;         // the player's place (tiles) this frame
    int drawnCount = 0;                   // Unown in the last paint (state)
    // the swarm's own clock: it runs at `speed` (1 = their own pace; the reveal quickens it) and
    // the rings are `spread` times their radius (both follow the reveal smoothly: revealSway)
    qint64 lastMs = 0;
    double swarmMs = 0, speed = 1, spread = 1;
    melonDS::u32 ver = 1;
};

#endif
