/*
    Duotone: the world effects off by themselves, the unit tests (EffectsStepDown.h; Duotone
    docs/WORLD_EFFECTS.md "On a slow computer"): what the config comes to and what is stored in it, when,
    and the setting clicked on another thread while the emulator's runs (also built with ThreadSanitizer).
    EffectsWatchTests.cpp has the decision.

        cmake --build <build> --target duotone-effectsstepdown-tests && <build>/duotone-effectsstepdown-tests
        (Duotone: make emulator-worldlooks-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed.

    GPL-3.0, like melonDS.
*/
#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#include "EffectsStepDown.h"

// The config, of the test's own: Config.cpp's files and defaults aren't wanted here.
namespace
{
std::mutex g_lock;
std::map<std::string, int> g_ints;
std::map<std::string, bool> g_bools;
}
namespace Config
{
Table::Table(toml::value& data, const std::string& path) : Data(data), PathPrefix(path) {}
int Table::GetInt(const std::string& path) { std::lock_guard<std::mutex> g(g_lock); return g_ints[path]; }
bool Table::GetBool(const std::string& path) { std::lock_guard<std::mutex> g(g_lock); return g_bools[path]; }
void Table::SetInt(const std::string& path, int val) { std::lock_guard<std::mutex> g(g_lock); g_ints[path] = val; }
void Table::SetBool(const std::string& path, bool val) { std::lock_guard<std::mutex> g(g_lock); g_bools[path] = val; }
}

namespace
{
using namespace WorldLooks;

int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what.c_str());
}

toml::value g_data;
Config::Table g_cfg(g_data, "");

void player(int setting, bool tooSlow = false)
{
    g_cfg.SetInt("Duotone.WorldEffects", setting);
    g_cfg.SetBool("Duotone.WorldEffectsTooSlow", tooSlow);
}
bool stored() { return g_cfg.GetBool("Duotone.WorldEffectsTooSlow"); }

struct App
{
    EffectsStepDown down;
    double clock = 0;
    int notes = 0;

    App() { down.begin(g_cfg); }
    // `seconds` of 25 ms frames with 8 ms of effects, `without` ms ones while they are off
    void play(double seconds, double without, bool free = true, int vsync = 0)
    {
        for (const double end = clock + seconds; clock < end;)
        {
            clock += (down.held() ? without : 25) / 1000;
            EffectsWatch::Reading r;
            r.graphicsMs = 8;
            r.free = free;
            r.vsync = vsync;
            r.drawn = !down.held();
            down.frame(clock, r);
            notes += down.act(g_cfg);
        }
    }
};

void outcomes()
{
    player(NotChosen);
    App a;
    check(a.down.watching() && !a.down.held(), "never chose: watched over");
    a.play(42, 17);
    check(a.down.held() && !a.down.watching(), "a trial: off");
    check(!stored() && a.notes == 0 && EffectsStepDown::Now(g_cfg) == Subtle, "... nothing stored, nothing said (the app may quit now)");
    a.play(10, 17);
    check(a.down.held() && stored() && a.notes == 1, "quicker without: stored, said");
    a.play(200, 17);
    check(a.notes == 1, "... once");
    check(EffectsStepDown::Now(g_cfg) == Off && !App().down.watching(), "the next start: off, nothing to watch");

    player(NotChosen);
    App b;
    b.play(200, 24.6);
    check(!b.down.held() && !stored() && b.notes == 0, "no quicker without: back on, nothing stored or said");

    player(NotChosen);
    App c;
    c.play(42, 17);
    c.play(0.1, 17, false);
    check(!c.down.held() && !stored() && c.notes == 0, "a menu during the trial: back on, nothing stored or said");
}

void choices()
{
    player(Strong);
    check(!App().down.watching(), "a chosen Strong is never watched");
    player(Subtle, true);
    check(EffectsStepDown::Now(g_cfg) == Subtle, "a choice wins over too slow");

    player(NotChosen);
    App a;
    a.play(42, 17);
    a.down.choose(g_cfg, Strong);
    a.play(100, 17);
    check(!a.down.held() && !a.down.watching() && !stored() && a.notes == 0, "chosen during the trial: the choice at once, nothing stored or said");

    player(NotChosen);
    App b;
    b.play(60, 17);
    b.down.choose(g_cfg, Subtle);
    b.play(0.1, 17);
    check(!b.down.held() && EffectsStepDown::Now(g_cfg) == Subtle, "chosen after they went off: on again");
}

void windows()
{
    player(NotChosen);
    App first, second, third;
    first.play(60, 17);
    second.play(60, 17);
    check(first.notes == 1 && second.notes == 0 && second.down.held(), "a second window finds the same: off, not said again");

    player(NotChosen);
    App later;
    later.play(1, 17);
    g_cfg.SetBool("Duotone.WorldEffectsTooSlow", true);
    later.play(2, 17, false);
    check(later.down.held() && later.notes == 0, "... at the latest a second or so after, slow itself or not");
    g_cfg.SetInt("Duotone.WorldEffects", Strong);
    later.play(2, 17, false);
    check(!later.down.held(), "... and lets go when the first one's player chooses");
    third.play(60, 17);
    check(!third.down.held() && !third.down.watching() && third.notes == 0, "a choice made in the first: this one lets go");
}

// What the window tells reaches the watch.
void told()
{
    player(NotChosen);
    App back;
    back.down.inFront(false, 60);
    back.play(60, 17);
    check(back.down.watching() && !stored(), "the app in the back: nothing counts");
    back.down.inFront(true, 60);
    back.play(42, 17);
    check(back.down.held(), "... in front again: it does");

    App slowDisplay, same;
    slowDisplay.down.inFront(true, 40);
    slowDisplay.play(60, 17, true, 1);
    check(slowDisplay.down.watching() && !slowDisplay.down.held(), "a 40 Hz display with vsync: 25 ms is all it can");
    same.down.inFront(true, 60);
    same.play(42, 17, true, 1);
    check(same.down.held(), "... a 60 Hz one: too slow");
}

// The pieces with a setting of their own (WorldLooks::Piece).
void pieces()
{
    for (const Piece p : {WindowLight, PeopleShadows, RoomMood}) EffectsStepDown::ChoosePiece(g_cfg, p, Same);
    player(Strong);
    check(EffectsStepDown::AllNow(g_cfg) == All(Strong), "nothing chosen: as World effects");
    EffectsStepDown::ChoosePiece(g_cfg, WindowLight, Subtle);
    EffectsStepDown::ChoosePiece(g_cfg, PeopleShadows, Strong);
    EffectsStepDown::ChoosePiece(g_cfg, RoomMood, Off);
    check(EffectsStepDown::AllNow(g_cfg) == Strengths {Strong, Subtle, Strong, Off}, "each its own setting");
    EffectsStepDown::ChoosePiece(g_cfg, WindowLight, Off);
    check(!EffectsStepDown::Matters(g_cfg, PeopleShadows) && EffectsStepDown::Matters(g_cfg, WindowLight) && EffectsStepDown::Matters(g_cfg, RoomMood),
          "without the windows' light the shadows can do nothing, the others can");
    EffectsStepDown::ChoosePiece(g_cfg, WindowLight, Subtle);

    player(NotChosen);
    App a;
    a.play(60, 17);
    check(a.notes == 1 && EffectsStepDown::AllNow(g_cfg) == All(Off), "a slow computer: all of it off");
    for (const Piece p : {WindowLight, PeopleShadows, RoomMood}) check(!EffectsStepDown::Matters(g_cfg, p), "... no piece can do anything");
    a.down.choose(g_cfg, Subtle);
    check(EffectsStepDown::AllNow(g_cfg) == Strengths {Subtle, Subtle, Strong, Off}, "... and turned back on: the player's choices were kept");
}

// The setting is clicked (the GUI's thread) while frames end (the emulator's).
void clicked()
{
    bool left = false;
    for (int round = 0; round < 200; round++)
    {
        player(NotChosen);
        App a;
        std::atomic<bool> go {false};
        std::thread gui([&] {
            while (!go) {}
            a.down.inFront(true, 60);
            a.down.choose(g_cfg, Strong);
        });
        a.play(round % 2 ? 41 : 20, 17);
        go = true;
        a.play(20, 17);
        gui.join();
        a.play(0.1, 17);
        left |= a.down.held() || a.down.watching();
    }
    check(!left, "clicked on another thread: the watch is let go every time");
}
}

int main()
{
    outcomes();
    choices();
    windows();
    told();
    pieces();
    clicked();
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
