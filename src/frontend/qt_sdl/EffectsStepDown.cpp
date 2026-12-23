/*
    Duotone: the world effects go off by themselves on a slow computer (EffectsStepDown.h).
*/
#include "EffectsStepDown.h"

#include <algorithm>
#include <cstdio>

using namespace WorldLooks;

namespace
{
constexpr const char* Setting = "Duotone.WorldEffects";
constexpr const char* TooSlow = "Duotone.WorldEffectsTooSlow";
}

Strength EffectsStepDown::Now(Config::Table& cfg)
{
    return OfSetting(cfg.GetInt(Setting), cfg.GetBool(TooSlow) ? Off : DeviceDefault);
}

void EffectsStepDown::choose(Config::Table& cfg, Strength s)
{
    cfg.SetInt(Setting, s);
    watch.reset();
}

void EffectsStepDown::begin(Config::Table& cfg)
{
    watch.reset();
    if (cfg.GetInt(Setting) == NotChosen && Now(cfg) != Off) watch.emplace();
}

void EffectsStepDown::frame(double now, double wanted, bool gameSpeed, const melonDS::WorldStatus& did)
{
    if (!watch) return;
    EffectsWatch::Frame f;
    f.took = lastEnd < 0 ? 0 : now - lastEnd;
    lastEnd = now;
    // (a display slower than the game holds it back, with vsync: not the effects' doing)
    const double refresh = hz;
    f.wanted = refresh > 0 ? std::max(wanted, 1 / refresh) : wanted;
    // The graphics card and the processor work side by side, so the effects hold a frame up by the
    // longer of their two times, not by both. No timer on the card: not known.
    if (did.GpuMs >= 0) f.effects = std::max(did.GpuMs, did.SunCpuMs) / 1000;
    bool front = isInFront;
    if (pretending) { f.took = pretendFrame; f.effects = pretendEffects; front = pretendFront; }
    f.counts = gameSpeed && front && did.Drawn;
    watch->frame(f);
}

bool EffectsStepDown::stepDown(Config::Table& cfg, bool free)
{
    if (!watch || !watch->due() || !free) return false;
    watch.reset();
    if (cfg.GetInt(Setting) != NotChosen || cfg.GetBool(TooSlow)) return false;     // (another window of the app was first)
    cfg.SetBool(TooSlow, true);
    std::fprintf(stderr, "Duotone: world effects: too much for this computer, off\n");
    return true;
}

// DRAFT wording, both
QString EffectsStepDown::NoteTitle() { return "WORLD EFFECTS OFF"; }
QString EffectsStepDown::NoteLine() { return "They were slowing your game down, so they're off now. Want them back? Go to Options, then Video."; }

QJsonObject EffectsStepDown::state() const
{
    return {{"watching", watching()}, {"slow_s", watch ? watch->slowSince() : 0}, {"due", watch && watch->due()}, {"front", isInFront.load()}, {"display_hz", hz.load()}};
}

void EffectsStepDown::pretend(const QJsonObject& readings)
{
    pretending = !readings.isEmpty();
    pretendFrame = readings["frame_ms"].toDouble() / 1000;
    pretendEffects = readings["effects_ms"].toDouble() / 1000;
    pretendFront = readings["front"].toBool(true);
}
