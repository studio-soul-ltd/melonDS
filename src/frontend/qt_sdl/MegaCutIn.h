/*
    Duotone: the trainer's cut-in as a Pokemon Mega Evolves (GPL-3.0, same as melonDS). Duotone
    docs/MEGA_SCENE.md; the game's side is Duotone's src/code/mega/scene.cpp.

    A slanted band tears open over the battle: the trainer's eyes close up, then the whole of them with
    the Key Stone in their hand (a foe's: the stone alone), which fills with energy and goes off in every colour
    until all is white (KeyStoneBurst.h). The white opens on the game's own scene. The game asks through
    its IRONMEGA mailbox (Duotone's src/mailboxes/IRONMEGA.json; a build without the scene
    has none, and then nothing here does anything) and waits as many of its frames as this answers with.
    The time of every picture is the game's own frame count, so fast forward, a pause and a save state
    need nothing.

    Whose card it is and its pictures: MegaTrainers.h.

    The ribbons, the stone and the sign after the cut-in are the game's own 3D; the glow round them
    (IronFx::SetMegaScene, shaders/mega_glow.glsl) runs on the same frame count.

    The player may skip the scene: B, or a small Skip button in the window's corner. The button shows as the
    scene begins and goes after a moment; a tap anywhere or the mouse brings it back. Only the button skips, as
    a player taps through the messages before the scene. Its way back can't be skipped. Options, Battle has a
    row for the whole scene (MegaSceneLevel.h); both only write their byte into the mailbox.

    An App screen (AppScreen.h) in front of the battle panel. Threads: frame() / buttons() on the emulator
    thread, the rest on the GUI thread, all with the shell's mutex held.
*/
#ifndef MEGACUTIN_H
#define MEGACUTIN_H

#include <QRect>

#include "MegaWorld.h"
#include "AppScreen.h"
#include "DsRam.h"
#include "IronFx.h"
#include "MegaCutInPaint.h"
#include "MegaTrainers.h"

class MegaCutIn : public AppScreen
{
public:
    explicit MegaCutIn(AppShellHost& host) : host(host) {}
    const char* name() const override { return "mega_cut_in"; }
    MegaWorld::Moment moment() const { return {part, now, float(glow), level, watch.box}; }
    void frame(const AppFrame& f) override;
    void forgetGame();      // another game is in memory (AppShell::forgetGame), or no battle
    bool inGame() const { return built; }   // the running game has the scene
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    bool visible() const override { return shown || scene; }
    bool covers() const override { return scene; }   // the Pokemon alone on the screen: no HP boxes, message or buttons
    bool hidesControls(const AppView&) const override { return visible(); }
    void beginPaint(const AppView&) override { skipRect = {}; }
    void saveHits() override { savedRect = skipRect; }
    void restoreHits() override { skipRect = savedRect; }
    void paint(QPainter& p, const AppView& v) override;
    bool wantsPoint(QPoint at) const override { return skipRect.contains(at); }
    bool press(QPoint at) override;
    bool hover(QPoint at) override;
    bool tapAnywhere() override;
    // control port state.mega_cut_in: known (this battle has the scene), shown, scene, frame, scenes (how many were drawn), glow,
    // part (the game's), in_game, skippable, skipping, trainer (of the last cut-in: "ours", "foe" or null),
    // skip_button (window pixels, or null)
    QJsonObject state() const override;

private:
    void endGlow();
    void lookInRom(const AppFrame& f);
    void findTrainer(const AppFrame& f);
    bool skippable() const { return scene && !skipping && canSkip; }
    qreal buttonShows() const;   // 0..1
    void showButton() { buttonUntil = lasted + ButtonFrames; }
    void paintSkip(QPainter& p, const AppView& v);
    static constexpr int ButtonFrames = 150, ButtonFades = 20;   // how long it shows, the last of them fading
    AppShellHost& host;
    MailboxWatch watch;
    MegaTrainers::Who trainer = MegaTrainers::Who::Nobody;   // of the last cut-in
    MegaCutInPaint::Card card;                               // theirs
    bool shown = false;     // the band is drawn
    bool opening = false;   // the burst's white is opening on the scene
    bool scene = false;   // the battle's boxes are away: from when the band has covered them until the camera is back
    int now = 0, scenes = 0;
    const void* cart = nullptr;   // the game `built` is about
    melonDS::u32 lastFrame = 0;   // the console's frame count then: a lower one is a reset or another game
    bool built = false;
    int part = 0;                 // the game's MegaPart
    MegaSceneLevel::Level level = MegaSceneLevel::Off;   // the player's choice, read every frame of a battle
    bool canSkip = false, skipping = false;
    int lasted = 0, buttonUntil = 0;   // frames since the scene covers the battle; the button shows until then
    QRect skipRect, savedRect;    // the button as last painted (empty: none)
    double glow = IronFx::MegaScene::NoGlow;   // where the glow's clock stands (seconds)
};

#endif
