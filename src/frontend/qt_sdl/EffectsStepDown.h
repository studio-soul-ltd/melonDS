/*
    Duotone: the world effects go off by themselves on a computer they are too much for (GPL-3.0, same
    as melonDS; Playwright, 2026-12-23). Duotone docs/WORLD_EFFECTS.md "On a slow computer".

    The one place that knows what the setting comes to (Duotone.WorldEffects, and
    Duotone.WorldEffectsTooSlow: this computer was found too slow): Strength Now(). Only for a player
    who never chose: a chosen strength is never changed, and a choice made afterwards wins for good.

    While such a player has the effects on, each frame's time and the effects' own (WorldStatus) go to
    EffectsWatch. Once it is due, at the first moment the player walks freely, all at once: the effects
    go off, the config remembers, a note says so. So the note comes once on a computer.

    Threads: the emulator's, but inFront() (the GUI's).
*/
#ifndef EFFECTSSTEPDOWN_H
#define EFFECTSSTEPDOWN_H

#include <atomic>
#include <optional>

#include <QJsonObject>
#include <QString>

#include "Config.h"
#include "EffectsWatch.h"
#include "GPU3D.h"
#include "WorldLooks.h"

class EffectsStepDown
{
public:
    // The strength the config comes to: the player's, else this computer's.
    static WorldLooks::Strength Now(Config::Table& cfg);
    // The player's choice, for good.
    void choose(Config::Table& cfg, WorldLooks::Strength s);
    // The config was read (the game is loaded): whether there is anything to watch.
    void begin(Config::Table& cfg);

    bool watching() const { return watch.has_value(); }     // the effects' time is needed

    // The end of a frame, after the wait for the next one's time. `did`: the last picture's;
    // `gameSpeed`: the game's own speed is what is asked for; `wanted`: s a frame then.
    void frame(double now, double wanted, bool gameSpeed, const melonDS::WorldStatus& did);
    // Whether to step down now (then it is done and remembered): due, and the player walks freely.
    bool stepDown(Config::Table& cfg, bool free);

    // The app came to the front or left it; its display's refreshes a second (0: not known).
    void inFront(bool front, double refresh) { isInFront = front; hz = refresh; }

    static QString NoteTitle();
    static QString NoteLine();

    // Control state.world.step_down (slow_s: EffectsWatch::slowSince); tests: {"frame_ms", "effects_ms", "front"} in place of what is
    // measured, {} the real ones again.
    QJsonObject state() const;
    void pretend(const QJsonObject& readings);

private:
    std::optional<EffectsWatch> watch;      // (none: chosen, off, or found too slow)
    double lastEnd = -1;                    // when the frame before ended, s
    std::atomic<bool> isInFront {true};
    std::atomic<double> hz {0};

    bool pretending = false, pretendFront = true;
    double pretendFrame = 0, pretendEffects = 0;    // s
};

#endif
