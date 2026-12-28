/*
    Duotone: the trainer's cut-in as a Pokemon Mega Evolves (GPL-3.0, same as melonDS). Duotone
    docs/MEGA_SCENE.md; the game's side is Duotone's src/code/mega/scene.cpp.

    A slanted band tears open over the battle: the trainer's eyes close up, then the whole of them with
    the Key Stone in their hand lighting up (a foe's: the stone alone); the band shuts and the game's own scene goes on. The game
    asks through its IRONMEGA mailbox (Duotone's src/mailboxes/IRONMEGA.json; a build without the scene
    has none, and then nothing here does anything) and waits as many of its frames as this answers with.
    The time of every picture is the game's own frame count, so fast forward, a pause and a save state
    need nothing.

    The trainer's picture is the game's from before a battle with a leader (the VS pictures, a/2/6/7), read
    from the running game as PokeSprite reads the battle sprites; nothing of it is in this repository.

    The ribbons, the stone and the sign after the cut-in are the game's own 3D; the glow round them
    (IronFx::SetMegaScene, shaders/mega_glow.glsl) runs on the same frame count.

    The player may skip the scene: B, or a small Skip button in the window's corner. The button shows as the
    scene begins and goes after a moment; a tap anywhere or the mouse brings it back. Only the button skips, as
    a player taps through the messages before the scene. Its way back can't be skipped. Options, Battle has a
    switch for the whole scene ("Duotone.MegaScene"); both only write their byte into the mailbox.

    An App screen (AppScreen.h) in front of the battle panel. Threads: frame() / buttons() on the emulator
    thread, the rest on the GUI thread, all with the shell's mutex held.
*/
#ifndef MEGACUTIN_H
#define MEGACUTIN_H

#include <QImage>
#include <QRect>

#include "AppScreen.h"
#include "DsRam.h"
#include "MegaCutInPaint.h"

class MegaCutIn : public AppScreen
{
public:
    explicit MegaCutIn(AppShellHost& host) : host(host) {}
    const char* name() const override { return "mega_cut_in"; }
    void frame(const AppFrame& f) override;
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

    // A trainer: the tiles and the palette of the VS picture in that archive, and how it is shown
    struct Trainer { int tiles, palette; MegaCutInPaint::Trainer look; };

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
    const Trainer* trainer = nullptr;
    QImage picture;
    bool shown = false;   // the band is drawn
    bool scene = false;   // the battle's boxes are away: from when the band has covered them until the camera is back
    int now = 0, scenes = 0;
    const void* cart = nullptr;   // the game `built` is about
    melonDS::u32 lastFrame = 0;   // the console's frame count then: a lower one is a reset or another game
    bool built = false;
    int part = 0;                 // the game's MegaPart
    bool canSkip = false, skipping = false;
    int lasted = 0, buttonUntil = 0;   // frames since the scene covers the battle; the button shows until then
    QRect skipRect, savedRect;    // the button as last painted (empty: none)
    double glow = -1;     // where the glow's clock stands (seconds); negative: none
};

#endif
