/*
    Duotone: which affix effect shows when (AffixStage.h), told frame by frame what a battle would show:
    make emulator-affixfx-test. No game, no window. Ends with the number of checks that failed.

    GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "AffixStage.h"
#include "AffixLooks.h"

namespace
{
int failed = 0;
void Check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

const int Dialga = 1, Palkia = 2, Jirachi = 14, Hooh = 15;

// A double battle: ours (IDs 0, 1) on the places 2 and 4, the foes (6, 7) on 5 and 3.
struct Battle
{
    AffixStage stage;
    AffixStage::Frame f;

    Battle()
    {
        f.battle = true;
        f.places = {{2, 0, true}, {4, 1, true}, {5, 6, false}, {3, 7, false}};
        f.mons = {{0, {4, {Hooh, Dialga}, "Haxorus"}}, {6, {2, {Palkia, Dialga}, "Garchomp"}}};
        f.now = 100;
        step();
    }
    void step(double seconds = 1.0 / 60)
    {
        f.now += seconds;
        stage.frame(f);
        f.acts.clear();
    }
    void sprites(int white) { f.sprites = {{2, white}, {4, white}, {5, white}, {3, white}}; }
    // out of their balls: white all over, then not
    void comeOut()
    {
        sprites(16);
        step();
        sprites(9);
        step();
    }
    void act(int mon, int affix, bool ours) { f.acts.push_back({mon, affix, ours}); step(); }
    std::optional<AffixStage::Banner> banner() const { return stage.banner(f.now); }
};

// Dialga says how many foes it slowed, of those that are there.
void Counted()
{
    auto says = [](int changed, std::vector<AffixStage::Place> foes) {      // (so many of them)
        Battle b;
        b.f.places = {{2, 0, true}};
        b.f.places.insert(b.f.places.end(), foes.begin(), foes.end());
        b.f.acts.push_back({0, Dialga, true, ((1u << changed) - 1) << 6});
        b.step();
        return b.banner() ? b.banner()->says : QString("no banner");
    };
    const AffixStage::Place one{5, 6, false}, two{3, 7, false}, three{7, 8, false};
    Check(says(1, {one}) == "The foe slows down!", "one foe there");
    Check(says(1, {one, two}) == "A foe slows down!", "one of two");
    Check(says(2, {one, two}) == "Both foes slow down!", "two of two");
    Check(says(2, {one, two, three}) == "Two foes slow down!", "two of three");
    Check(says(3, {one, two, three}) == "All foes slow down!", "all three");
    Check(says(0, {one, two}).isEmpty(), "none changed: no words");
    Check(QString(AffixLook::Of(Hooh)->says(1, 3)) == "Its partner is healed!" && QString(AffixLook::Of(Hooh)->says(2, 3)) == "Its partners are healed!", "Ho-Oh's partners");
}

void Entrances()
{
    Battle b;
    Check(b.stage.at(2).entered < 0 && b.stage.at(2).tier == 0 && !b.stage.takeEntrance(), "no sprite yet: nothing");
    b.sprites(16);
    b.step();
    Check(b.stage.at(2).tier == 0, "white all over, in the ball's light: not yet");
    b.sprites(9);
    b.step();
    Check(b.stage.at(2).tier == 4 && b.stage.at(2).entered == 0 && b.stage.at(5).tier == 2, "out of the ball: each tier's entrance");
    Check(b.stage.at(4).tier == 0 && b.stage.at(4).affix == 0, "a plain one: nothing");
    Check(b.stage.takeEntrance() == 4 && b.stage.takeEntrance() == 0, "the highest tier's sound, once");
    b.step(0.1);
    b.step(AffixGlow::EntranceTime(4) + 1);
    Check(b.stage.at(2).affix == 0 && b.stage.at(2).strength == 0, "then nothing: ours is hidden too until its affix acts");

    b.f.places[0].mon = 1;
    b.step();
    b.f.places[0].mon = 0;
    b.step();
    b.comeOut();
    Check(b.stage.at(2).tier == 4 && b.stage.at(2).entered == 0, "sent out again: its entrance again");
}

void Wild()
{
    Battle b;
    b.f.places = {{1, 6, false}};
    b.f.sprites = {{1, 0}};
    b.step();
    Check(b.stage.at(1).tier == 0, "a wild one on the field: not before it is named");
    b.f.named = true;
    b.step();
    Check(b.stage.at(1).tier == 2 && b.stage.at(1).entered == 0, "named: its entrance");

    Battle slow;
    slow.sprites(0);
    slow.step();
    slow.step(30);
    Check(slow.stage.at(2).strength == 0, "an opening read slowly: nothing shows before it comes out");
    slow.comeOut();
    Check(slow.stage.at(2).tier == 4 && slow.stage.takeEntrance() == 4, "... and then its entrance, however long that took");

    Battle loaded;
    loaded.sprites(0);
    loaded.f.asked = true;
    loaded.step();
    loaded.step(1);
    Check(loaded.stage.at(2).tier == 0 && !loaded.stage.takeEntrance(), "the player is asked what to do (a loaded state): no entrance");
}

void Banners()
{
    Battle b;
    b.comeOut();
    b.stage.takeEntrance();
    b.step(5);
    Check(!b.banner() && b.stage.at(5).affix == 0, "nothing acted: no banner, and the foe's aura isn't told");

    b.act(6, Dialga, false);
    Check(b.banner() && b.banner()->first && !b.banner()->ours && b.banner()->affix == Dialga && b.banner()->who == "Garchomp", "the first time: the cut-in, with its name");
    Check(b.stage.takeCry() == 0, "the cry waits a moment");
    b.step(AffixStage::CryAt);
    Check(b.stage.takeCry() == Dialga && b.stage.takeCry() == 0, "... then once");
    Check(b.stage.at(5).affix == 0, "its aura waits behind the cut-in");
    b.step(AffixStage::CutInAway);
    b.step(0.7);
    Check(b.stage.at(5).affix == Dialga && b.stage.at(5).strength == 1, "then the affix that acted shows, not its strongest: that isn't known yet");
    b.step(1);
    Check(!b.banner(), "the banner has gone");

    b.act(6, Dialga, false);
    Check(b.banner() && !b.banner()->first, "again: the small tab");
    b.step(1);
    Check(b.stage.takeCry() == 0, "... without a cry");
    b.step(1);

    b.act(0, Dialga, true);
    Check(b.banner() && b.banner()->first && b.banner()->ours, "the same on our side: its own first time");
    b.step(AffixStage::CutInAway);
    b.step();
    Check(b.stage.at(2).affix == Dialga && b.stage.at(2).woke >= 0 && b.stage.at(2).woke < 0.1, "... and its aura comes on with a burst as the cut-in leaves");
    b.step(2);
    b.act(0, Dialga, true);
    Check(b.stage.at(2).woke > 2 && b.stage.at(2).acted == 0 && b.stage.at(2).strength == 1, "acting again: a flare, no burst");
    b.step(2);

    b.act(6, Palkia, false);
    b.step(3);
    Check(b.stage.at(5).affix == Palkia, "the foe's stronger one has acted: its aura from now on");
}

// Taken back and sent out again: what is known fades in after the entrance; what never acted stays hidden.
void Switched()
{
    for (const int at : {0, 2})     // ours and a foe's alike
    {
        Battle b;
        const AffixStage::Place place = b.f.places[size_t(at)];
        b.comeOut();
        b.step(3);
        b.act(place.mon, Dialga, place.ours);
        b.step(4);
        Check(b.stage.at(place.position).affix == Dialga, "its aura is on");
        const auto again = [&] {
            b.f.places[size_t(at)].mon = 9;
            b.step();
            b.f.places[size_t(at)].mon = place.mon;
            b.step();
            b.comeOut();
        };
        again();
        Check(b.stage.at(place.position).strength == 0, "back: its entrance first");
        b.step(AffixGlow::EntranceTime(4) + 0.3);
        const auto m = b.stage.at(place.position);
        Check(m.affix == Dialga && m.woke < 0 && m.strength > 0, "... then its aura fades in, without a burst");
        b.step(1);
        Check(b.stage.at(place.position).strength == 1, "... all of it");
    }
}

// Jirachi's works once: on for the rest of the turn, then gone for good, and the next one shows.
void UsedUp()
{
    Battle b;
    b.f.mons[0].auras = {Jirachi, Dialga};
    b.comeOut();
    b.step(3);
    b.act(0, Dialga, true);
    b.step(4);
    b.f.acts.push_back({0, Jirachi, true, 0, true});
    b.step();
    b.step(AffixStage::CutInAway);
    b.step(5);
    Check(b.stage.at(2).affix == Jirachi && b.stage.at(2).strength == 1, "used up: on for the rest of the turn");
    b.f.asked = true;
    b.step();
    b.step(0.3);
    Check(b.stage.at(2).affix == Jirachi && b.stage.at(2).strength > 0 && b.stage.at(2).strength < 1, "the next question: it fades out");
    b.step(1);
    b.step();
    b.step(1);
    Check(b.stage.at(2).affix == Dialga && b.stage.at(2).woke < 0 && b.stage.at(2).strength == 1, "... for good; the other one it has fades in");

    Battle quick;
    quick.f.mons[0].auras = {Jirachi};
    quick.comeOut();
    quick.step(3);
    quick.f.asked = true;
    quick.f.acts.push_back({0, Jirachi, true, 0, true});
    quick.step();
    quick.step(AffixStage::CutInAway);
    quick.step();
    quick.step(1);
    Check(quick.stage.at(2).affix == Jirachi && quick.stage.at(2).strength == 1, "asked during its cut-in: its burst is still seen");
}

// Ho-Oh's Pokemon has fainted; the partner it healed has the rainbow for a moment, a plain one too.
void Healed()
{
    Battle b;
    b.comeOut();
    b.step(3);
    b.f.places.erase(b.f.places.begin());
    b.f.acts.push_back({0, Hooh, true, 1u << 1});
    b.step();
    Check(b.banner() && b.banner()->affix == Hooh && b.banner()->who == "Haxorus" && b.banner()->says == "Its partner is healed!", "the cut-in names who fell");
    b.step(AffixStage::CutInAway);
    b.step();
    Check(b.stage.at(4).affix == Hooh && b.stage.at(4).woke >= 0 && b.stage.at(5).affix == 0, "the partner has its aura, nobody else");
    b.step(AffixStage::LentTime - 0.2);
    Check(b.stage.at(4).strength == 1, "... for a moment");
    b.step(1);
    b.step();
    Check(b.stage.at(4).affix == 0, "... then it is gone");
}

void OneAtATime()
{
    Battle b;
    b.comeOut();
    b.f.acts = {{0, Hooh, true}, {0, Dialga, true}, {0, Hooh, true}};
    b.step();
    Check(b.banner()->affix == Hooh, "three at once: the first one's");
    b.step(AffixStage::BannerTime);
    Check(b.banner() && b.banner()->affix == Dialga && b.banner()->first, "... then the second's");
    b.step(AffixStage::BannerTime);
    Check(!b.banner(), "a small tab that waited too long is let go of");
}

// Fast forward: every frame is 1/60 s of the battle, and 1/60/speed s of the player's time.
struct Fast : Battle
{
    double speed;
    explicit Fast(double times) : speed(times)
    {
        comeOut();
        stage.takeEntrance();
        f.fast = true;
        frames(120);        // (it sees how fast it goes)
    }
    void frame() { step(1.0 / 60 / speed); }
    void frames(int n) { while (n--) frame(); }
    // how many frames of the battle until the banner has gone
    int untilGone()
    {
        int n = 0;
        while (banner() && n < 2000) { frame(); n++; }
        return n;
    }
    void acts(int mon, int affix, bool ours) { f.acts.push_back({mon, affix, ours}); frame(); }
};

void FastForward()
{
    for (const double speed : {1.0, 1.3, 2.0})
    {
        Fast b(speed);
        b.acts(6, Dialga, false);
        Check(b.banner() && b.banner()->first, "up to 2x: the cut-in");
        const int frames = b.untilGone();
        Check(std::abs(frames - AffixStage::BannerTime * 60) <= 2, "... over as early in the battle as at normal speed");
        Check(b.stage.takeCry() == 0, "... a cry nobody took is not left for later");
    }
    for (const double speed : {3.0, 4.0, 8.0, 16.0})
    {
        Fast b(speed);
        b.acts(6, Dialga, false);
        Check(b.banner() && !b.banner()->first && b.banner()->affix == Dialga, "3x and faster: the small tab the first time too");
        const double seconds = b.untilGone() / 60.0 / speed;
        Check(seconds > 0.8 && seconds < 0.9, "... long enough to read");
        Check(b.stage.takeCry() == 0, "... without a cry");
        Check(b.stage.at(5).affix == Dialga, "... and the foe's aura is told");
        b.f.fast = false;
        b.step();
        b.act(6, Dialga, false);
        Check(b.banner() && b.banner()->first, "back at normal speed: the cut-in it still has");

        Fast many(speed);
        many.f.acts = {{0, Hooh, true}, {0, Dialga, true}, {6, Palkia, false}, {6, Dialga, false}, {0, Hooh, true}, {6, Palkia, false}};
        many.frame();
        double all = 0, shortest = 9;
        int shown = 0;
        while (many.banner())
        {
            const auto at = *many.banner();
            double t = 0;
            while (many.banner() && many.banner()->affix == at.affix && many.banner()->ours == at.ours && t < 9) { many.frame(); t += 1.0 / 60 / speed; }
            all += t;
            shortest = std::min(shortest, t);
            shown++;
        }
        Check(shown >= 1 && all < 2 && shortest > 0.4, "six at once: each one shown can be read, and no pile is left");
        Check(many.stage.state()["waiting"].toInt() == 0, "... nothing waits");

        Fast menu(speed);
        menu.acts(6, Dialga, false);
        menu.f.asked = true;
        const double over = menu.untilGone() / 60.0 / speed;
        Check(over > 0.4 && over < 0.65, "the player is asked what to do: the tab leaves as soon as it was read");
    }
}

void SwitchedOnTheWay()
{
    Battle b;
    b.comeOut();
    b.stage.takeEntrance();
    b.act(6, Dialga, false);
    b.step(0.1);
    b.f.fast = true;
    int frames = 0, cries = 0;
    while (b.banner() && frames < 2000) { b.step(1.0 / 60 / 8); frames++; cries += b.stage.takeCry() != 0; }
    Check(std::abs(frames - (AffixStage::BannerTime - 0.1) * 60) <= 2, "fast forward on in the middle of a cut-in: it goes with the battle");
    Check(cries <= 1, "... at most its one cry");

    Fast back(4);
    back.f.acts = {{6, Dialga, false}, {0, Hooh, true}};
    back.frames(12);
    Check(back.banner() && !back.banner()->first, "a tab at 4x");
    back.f.fast = false;
    double last = back.banner()->since;
    bool forward = true;
    for (int i = 0; i < 200 && back.banner() && back.banner()->affix == Dialga; i++)
    {
        back.step();
        if (!back.banner() || back.banner()->affix != Dialga) break;
        forward = forward && back.banner()->since >= last;
        last = back.banner()->since;
    }
    Check(forward, "... fast forward off: it goes on from there, never back");
    Check(back.banner() && back.banner()->affix == Hooh && back.banner()->first, "... and the next one, not old yet, is a cut-in again");
}

// Ally Switch, a triple's shift: both only change places.
void ChangedPlaces()
{
    Battle b;
    b.comeOut();
    b.step(3);
    b.act(0, Dialga, true);
    b.step(5);
    b.stage.takeEntrance();
    std::swap(b.f.places[0].mon, b.f.places[1].mon);
    b.step();
    Check(b.stage.at(4).affix == Dialga && b.stage.at(4).strength > 0.9 && b.stage.at(2).affix == 0, "changed places: its aura is with it, at once");
    Check(b.stage.at(4).entered > 1 && !b.stage.takeEntrance(), "... without an entrance");
}

// Another scene has the picture for a while (Mega Evolution's).
void Scene()
{
    Battle b;
    b.comeOut();
    b.step(3);
    b.act(0, Dialga, true);
    b.step(0.5);
    const double since = b.banner()->since;
    b.f.scene = true;
    b.act(6, Palkia, false);
    b.step(0.8);
    Check(!b.banner() && !b.stage.takeCry() && b.stage.at(2).tier == 0 && b.stage.at(2).affix == 0, "another scene: no banner, no cry, no aura, no entrance");
    for (int k = 0; k < 5 * 60; k++) b.step();
    b.f.scene = false;
    b.step();
    Check(b.banner() && b.banner()->affix == Dialga && std::fabs(b.banner()->since - since) < 0.05, "... over: the banner goes on where it was");
    b.step(2);
    b.step();
    Check(b.banner() && b.banner()->affix == Palkia && b.banner()->first, "... then the one that acted meanwhile, its cut-in still");
    Check(b.stage.at(2).affix == Dialga, "... and the aura is there");
}

void Off()
{
    Battle b;
    b.f.on = false;
    b.comeOut();
    b.act(0, Hooh, true);
    b.step(5);
    Check(!b.banner() && !b.stage.takeEntrance() && !b.stage.takeCry() && b.stage.at(2).affix == 0 && b.stage.at(2).tier == 0, "Battle effects off: nothing at all");

    Battle over;
    over.comeOut();
    over.act(0, Hooh, true);
    over.f.battle = false;
    over.step();
    Check(!over.banner() && over.stage.at(2).affix == 0, "the battle over: gone at once");
    over.f.battle = true;
    over.step();
    over.act(0, Hooh, true);
    Check(over.banner() && over.banner()->first, "the next battle: a first time again");
}
}

int main()
{
    Counted();
    Entrances();
    Wild();
    Banners();
    Switched();
    UsedUp();
    Healed();
    OneAtATime();
    FastForward();
    SwitchedOnTheWay();
    ChangedPlaces();
    Scene();
    Off();
    std::printf("%d failed\n", failed);
    return failed;
}
