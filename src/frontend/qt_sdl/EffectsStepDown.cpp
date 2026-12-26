/*
    Duotone: the world effects go off by themselves on a slow computer (EffectsStepDown.h).
*/
#include "EffectsStepDown.h"

#include <cstdio>

using namespace WorldLooks;
using Phase = EffectsWatch::Phase;

namespace
{
constexpr const char* Setting = "Duotone.WorldEffects";
constexpr const char* TooSlow = "Duotone.WorldEffectsTooSlow";
constexpr const char* PieceSettings[Pieces] = {nullptr, "Duotone.WorldEffectsWindowLight", "Duotone.WorldEffectsPeopleShadows", "Duotone.WorldEffectsRoomDarkness"};

constexpr int LookEvery = 60;   // frames

const char* Name(Phase p)
{
    if (p == Phase::Watching) return "watching";
    if (p == Phase::Trial) return "trial";
    return p == Phase::Kept ? "kept" : "too_much";
}
}

Strength EffectsStepDown::Now(Config::Table& cfg)
{
    return OfSetting(cfg.GetInt(Setting), cfg.GetBool(TooSlow) ? Off : DeviceDefault);
}

int EffectsStepDown::Choice(Config::Table& cfg, Piece piece) { return cfg.GetInt(PieceSettings[piece]); }

void EffectsStepDown::ChoosePiece(Config::Table& cfg, Piece piece, int choice) { cfg.SetInt(PieceSettings[piece], choice); }

Strengths EffectsStepDown::AllNow(Config::Table& cfg)
{
    Choices chosen {};
    for (int p = WindowLight; p < Pieces; p++) chosen[p] = Choice(cfg, Piece(p));
    return StrengthsOf(Now(cfg), chosen);
}

bool EffectsStepDown::Matters(Config::Table& cfg, Piece piece)
{
    const Strengths now = AllNow(cfg);
    return now[Whole] != Off && (piece != PeopleShadows || now[WindowLight] != Off);
}

void EffectsStepDown::choose(Config::Table& cfg, Strength s)
{
    cfg.SetInt(Setting, s);
    chosen = true;
}

void EffectsStepDown::begin(Config::Table& cfg)
{
    watch.reset();
    acted = Phase::Watching;
    chosen = false;     // (before the config is read: a choice made just now is in it)
    if (cfg.GetInt(Setting) == NotChosen && Now(cfg) != Off) watch.emplace();
}

void EffectsStepDown::frame(double now, EffectsWatch::Reading r)
{
    if (!watch) return;
    r.took = lastEnd < 0 ? 0 : now - lastEnd;
    lastEnd = now;
    r.front = isInFront;
    r.refresh = hz;
    if (pretending)
    {
        r.took = held() ? pretendOffFrame : pretendFrame;
        r.graphicsMs = pretendEffectsMs;
        r.front = pretendFront;
    }
    watch->frame(EffectsWatch::Of(r));
}

bool EffectsStepDown::act(Config::Table& cfg)
{
    if (chosen.exchange(false)) watch.reset();
    if (!watch) return false;
    if (--lookIn < 0)
    {
        // (another window of the app was first: with a choice, or with what this one would find out)
        lookIn = LookEvery;
        if (cfg.GetInt(Setting) != NotChosen) { watch.reset(); return false; }
        if (cfg.GetBool(TooSlow)) { watch->giveUp(); acted = Phase::TooMuch; }
    }
    if (watch->phase() == acted) return false;
    acted = watch->phase();
    const EffectsWatch::Usual with = watch->with(), without = watch->without();
    if (acted == Phase::Watching) std::fprintf(stderr, "Duotone: world effects: the trial was broken off, on again\n");
    if (acted == Phase::Trial) std::fprintf(stderr, "Duotone: world effects: %.1f ms a frame, %.1f of it theirs: off for a trial\n", with.took * 1000, with.effects * 1000);
    if (acted == Phase::Kept) std::fprintf(stderr, "Duotone: world effects: %.1f ms a frame with them, %.1f without: they stay (0: not tried to the end)\n", with.took * 1000, without.took * 1000);
    if (acted != Phase::TooMuch) return false;
    // (the other window, in the last second)
    if (cfg.GetInt(Setting) != NotChosen) { watch.reset(); return false; }
    if (cfg.GetBool(TooSlow)) return false;
    cfg.SetBool(TooSlow, true);
    std::fprintf(stderr, "Duotone: world effects: %.1f ms a frame with them, %.1f without: too much for this computer, off\n", with.took * 1000, without.took * 1000);
    return true;
}

// DRAFT wording, both
QString EffectsStepDown::NoteTitle() { return "WORLD EFFECTS OFF"; }
QString EffectsStepDown::NoteLine() { return "They were slowing your game down, so they're off now. Want them back? Go to Options, then Video."; }

QJsonObject EffectsStepDown::state() const
{
    return {{"watching", watching()}, {"phase", watch ? Name(watch->phase()) : ""}, {"slow_s", watch ? watch->slowSince() : 0},
            {"front", isInFront.load()}, {"display_hz", hz.load()}};
}

void EffectsStepDown::pretend(const QJsonObject& readings)
{
    pretending = !readings.isEmpty();
    pretendFrame = readings["frame_ms"].toDouble() / 1000;
    pretendOffFrame = readings["off_frame_ms"].toDouble(pretendFrame * 1000) / 1000;
    pretendEffectsMs = readings["effects_ms"].toDouble();
    pretendFront = readings["front"].toBool(true);
}
