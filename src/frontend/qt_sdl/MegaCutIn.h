/*
    Duotone: the trainer's cut-in as a Pokemon Mega Evolves (GPL-3.0, same as melonDS). Duotone
    docs/MEGA_SCENE.md; the game's side is Duotone's src/code/mega/scene.cpp.

    A slanted band tears open over the battle: the trainer's eyes close up, then the whole of them with
    the Key Stone in their hand lighting up; the band shuts and the game's own scene goes on. The game
    asks through its IRONMEGA mailbox (Duotone's src/mailboxes/IRONMEGA.json; a build without the scene
    has none, and then nothing here does anything) and waits as many of its frames as this answers with.
    The time of every picture is the game's own frame count, so fast forward, a pause and a save state
    need nothing.

    The trainer's picture is the game's from before a battle with a leader (the VS pictures, a/2/6/7), read
    from the running game as PokeSprite reads the battle sprites; nothing of it is in this repository.

    The ribbons, the stone and the sign after the cut-in are the game's own 3D; the glow round them
    (IronFx::SetMegaScene, shaders/mega_glow.glsl) runs on the same frame count.

    An App screen (AppScreen.h), draw only, in front of the battle panel. Threads: frame() on the
    emulator thread, paint() / state() on the GUI thread, all with the shell's mutex held.
*/
#ifndef MEGACUTIN_H
#define MEGACUTIN_H

#include <QImage>

#include "AppScreen.h"
#include "DsRam.h"
#include "MegaCutInPaint.h"

class MegaCutIn : public AppScreen
{
public:
    explicit MegaCutIn(AppShellHost& host) : host(host) {}
    const char* name() const override { return "mega_cut_in"; }
    void frame(const AppFrame& f) override;
    bool visible() const override { return shown || scene; }
    bool covers() const override { return scene; }   // the Pokemon alone on the screen: no HP boxes, message or buttons
    bool hidesControls(const AppView&) const override { return visible(); }
    void paint(QPainter& p, const AppView& v) override;
    // control port state.mega_cut_in: known (this battle has the scene), shown, scene, frame, scenes (how many were drawn), glow
    QJsonObject state() const override;

    // A trainer with a VS picture: its tiles and its palette in that archive, and how it is shown
    struct Trainer { int tiles, palette; MegaCutInPaint::Trainer look; };

private:
    void endGlow();
    AppShellHost& host;
    MailboxWatch watch;
    const Trainer* trainer = nullptr;
    QImage picture;
    bool shown = false;   // the band is drawn
    bool scene = false;   // the battle's boxes are away: from when the band has covered them until the camera is back
    int now = 0, scenes = 0;
    double glow = -1;     // where the glow's clock stands (seconds); negative: none
};

#endif
