/*
    Duotone: the quick start's loading screen, "Continuing..." (GPL-3.0, same as melonDS).
    LoadingScreen.h.
*/
#include "LoadingScreen.h"

#include <QDateTime>

#include "EmuInstance.h"
#include "IronDebug.h"
#include "NDS.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;

void LoadingScreen::frame(const AppFrame& f)
{
    if (!isUp) return;
    chooseLook();
    readRunner(f);
    frameCount++;
    if (f.game.field) onMapFrames++;   // (field: on the map, its zone known, not in a battle)
    else onMapFrames = 0;
    if (onMapFrames > 20 || frameCount > 5400 || f.game.inBattle)
    {
        lastStep = stepNow();
        isUp = false;
        fadeClock.start();   // fade into the game: the cover fades out (paint), the sound fades in from silence
        if (f.inst) f.inst->ironFadeInStart = QDateTime::currentMSecsSinceEpoch();   // (real time: the sound plays in it)
        host.redraw();
        const char* why = onMapFrames > 20 ? "on the map" : "gave up";
        IronDebug::Event(f.instance, "panel", "quick start: %s after %d frames", why, frameCount);
        printf("Duotone: quick start %s after %d frames\n", why, frameCount);
    }
}

void LoadingScreen::chooseLook() { art = UiLook::ForAny(UiLook::Screen::Loading, TouchControls::PhoneLayout()); }

void LoadingScreen::readRunner(const AppFrame& f)
{
    if (!art || runnerRead || !f.nds) return;
    auto* cart = f.nds->NDSCartSlot.GetCart();
    if (!cart) return;
    runnerRead = true;
    rosa = f.game.rosa;
    PokeSprite rom;
    rom.setRom(cart->GetROM(), cart->GetROMLength());
    runs = PlayerArt::Runs(rom, rosa);
}

// No button at all, the player's own included (card gst1wl17, 2026-12-08). The A presses this used to
// make (every 12 frames until inField) date from the first quick start (2026-11-25), which pressed
// through the logos, the title and the main menu. Minutes later the ROM's boot hook
// (src/code/save/quick_continue.cpp, "Straight into the game") began queueing Continue's proc itself
// whenever quick start can run (SkipTitle on, so L + R is never held at boot), and Continue's proc
// goes on to the map with no input. The app check before it (AppSignal.cpp) is answered through its
// mailbox. So the presses only did harm: inField comes from a zone mailbox found by a RAM scan every
// 120 frames, so the map took input for up to ~2 s before they stopped, and an A there talked to
// whoever the player faced (the dev save's Gym cleaner said his after-battle line by itself).
// Anything that would wait for A under the cover (a save error message, say) is now shown to the
// player when the cover gives up (5400 frames) instead of being pressed through unseen.
// (LoadingScreen::buttons in the header: it takes them all.)

void LoadingScreen::paint(QPainter& p, const AppView& v)
{
    if (isUp) paintCover(p, v.winW, v.winH);
}

void LoadingScreen::paintFade(QPainter& p, int winW, int winH)
{
    if (isUp || !fadeClock.isValid()) return;
    const qreal t = fadeClock.elapsed() / 700.0;   // (0.7 s, eased)
    if (t >= 1) { fadeClock.invalidate(); return; }
    p.save();
    p.setOpacity(1 - t * t * (3 - 2 * t));
    paintCover(p, winW, winH);
    p.restore();
}

QJsonObject LoadingScreen::state() const
{
    QJsonObject o{{"name", "loading"}, {"up", isUp}, {"fading", fadeClock.isValid()}, {"frames", frameCount}, {"on_map", onMapFrames}, {"look", art ? "new" : "today"}};
    if (art)
    {
        o["runner"] = runs.empty() ? "" : rosa ? "Rosa" : "Nate";
        o["step"] = stepNow();
    }
    return o;
}

QString LoadingScreen::act(const QJsonObject& args)
{
    return QString("the loading screen has no act '%1' (it ends on the map)").arg(args["act"].toString());
}
