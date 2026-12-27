/*
    Duotone: the world effects go off by themselves on a computer they are too much for (GPL-3.0, same
    as melonDS; Playwright, 2026-12-23). Duotone docs/WORLD_EFFECTS.md "On a slow computer".

    The one place that knows what the settings come to (Duotone.WorldEffects, and
    Duotone.WorldEffectsTooSlow: this computer was found too slow): Strength Now(); with its pieces' own
    (Duotone.WorldEffectsWindowLight, ...PeopleShadows, ...RoomDarkness): AllNow(). Only for a player
    who never chose: a chosen strength is never changed, and a choice made afterwards wins for good.

    While such a player has the effects on, each frame's readings go to EffectsWatch, which decides.
    act() does what it says: the effects off for its trial (held()), and once it is sure, the config
    remembers and a note is due. So the note comes once on a computer, and never without a trial.

    Threads: the emulator's; choose() and inFront() from any (the GUI's), which leave word in atomics.
*/
#ifndef EFFECTSSTEPDOWN_H
#define EFFECTSSTEPDOWN_H

#include <atomic>
#include <optional>

#include <QJsonObject>
#include <QString>

#include "Config.h"
#include "EffectsWatch.h"
#include "WorldLooks.h"

class EffectsStepDown
{
public:
    // The strength the config comes to: the player's, else this computer's.
    static WorldLooks::Strength Now(Config::Table& cfg);
    // ... and each piece's, whose own settings (WorldLooks::Piece) are only kept while the whole is off.
    static WorldLooks::Strengths AllNow(Config::Table& cfg);
    // A piece's setting: WorldLooks::Same or a strength; and whether it can do anything now (not without OpenGL, nor
    // with World effects off).
    static int Choice(Config::Table& cfg, WorldLooks::Piece piece);
    static bool Matters(Config::Table& cfg);
    static void ChoosePiece(Config::Table& cfg, WorldLooks::Piece piece, int choice);
    // The player's choice, for good. Any thread.
    void choose(Config::Table& cfg, WorldLooks::Strength s);
    // The config was read (the game is loaded): whether there is anything to watch.
    void begin(Config::Table& cfg);

    // The effects' time is needed.
    bool watching() const { return watch && watch->phase() == EffectsWatch::Phase::Watching; }
    // The effects are kept off, whatever the strength is.
    bool held() const { return watch && watch->effectsOff(); }

    // The end of a frame, after the wait for the next one's time (`now`, s). This fills in `r.took` and
    // `r.front`, `r.refresh`.
    void frame(double now, EffectsWatch::Reading r);
    // Once a frame, what was decided since, and about once a second what another window of the app wrote
    // to the config. True: they are off for good, now remembered, and the note is due.
    bool act(Config::Table& cfg);

    // The app came to the front or left it; its display's refreshes a second (0: not known). Any thread.
    void inFront(bool front, double refresh) { isInFront = front; hz = refresh; }

    static QString NoteTitle();
    static QString NoteLine();

    // Control state.world.step_down (slow_s: EffectsWatch::slowSince); tests: {"frame_ms", "off_frame_ms"
    // (with the effects off; frame_ms when left out), "effects_ms", "front"} in place of what is measured,
    // {} the real ones again.
    QJsonObject state() const;
    void pretend(const QJsonObject& readings);

private:
    std::optional<EffectsWatch> watch;      // (none: chosen, or off when the game was loaded)
    int lookIn = 0;                         // frames until act() reads the config again
    EffectsWatch::Phase acted = EffectsWatch::Phase::Watching;  // the last phase act() saw
    double lastEnd = -1;                    // when the frame before ended, s
    std::atomic<bool> chosen {false};       // choose() was called: act() lets the watch go
    std::atomic<bool> isInFront {true};
    std::atomic<double> hz {0};

    bool pretending = false, pretendFront = true;
    double pretendFrame = 0, pretendOffFrame = 0, pretendEffectsMs = 0;     // s, s, ms
};

#endif
