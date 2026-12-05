/*
    Duotone: Bianca's Poke Ball lesson on Route 19 (GPL-3.0, same as melonDS). docs/BATTLE_ENGINE.md
    "Bianca's lesson"; the lead's pick of direction B "Tier deck" (2026-12-03, mock-ups
    build/mockups/bianca/).

    The lesson's three parts, in the emulator:
      1. her question "Watch Bianca" / "I know how" (the game's Yes / No, src/events/bianca_lesson.py):
         two tall cards drawn by FieldPopups (paintAsk)
      2. her demo catch's Purrloin is a Champion (this file: ChampionDemo): only a show, since the
         catching demo (BtlSetup type 4) always runs on the game's own battle code (the relay leaves
         it to the game: src/code/engine/relay.cpp TypeCaptureDemo) and the Pokemon is hers, never
         the player's. When "A wild Purrloin appeared!" shows: the battle darkens round it (a
         spotlight on its sprite), the Champion burst (IronFx, the rarity flash, + its chime) and
         our own shine (rays, twinkles) play on it, the pink CHAMPION ribbon sweeps across, the
         tier word goes into the message ("A wild Champion Purrloin appeared!": BattlePanel's
         applyAffixes) and Bianca gushes in a speech card. Then it fades and the demo goes on.
      3. after she leaves, the tier deck (MenuTierDeck.cpp, a local menu screen; BattlePanel::biancaDeck)
    The new-game setting "Affixes off": no Champion, no ribbon, no deck. Settings, Video "Battle
    effects" off: no IronFx burst / chime (the rest is ours and stays).

    Threads: frame() on the emulator thread; paint* / state on the GUI thread; all under the
    battle panel's mutex.
*/
#ifndef BIANCALESSON_H
#define BIANCALESSON_H

#include <vector>

#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <QTransform>

#include "types.h"

namespace melonDS { class NDS; }

class ChampionDemo
{
public:
    // Emulator thread, every frame. loaded = the battle's code is loaded; on = the Champion may
    // show (affixes on, the deck's env switch); message = the battle message as the panel reads it
    // (with the tier word in); sprites = the battle sprites drawn this frame (DS pixels).
    void frame(melonDS::NDS* nds, bool loaded, bool on, bool showMessage, const QString& message,
               const std::vector<QRectF>& sprites);
    // the demo's Purrloin counts as a Champion now (the tier word in its messages)
    bool champion() const { return isDemo && on; }
    int species() const { return foeSpecies; }
    // the IronFx burst is due: where (DS pixels); once
    bool takeBurst(float& x, float& y);
    // GUI thread: under the battle UI (the dim + spotlight, the rays / twinkles) and over it (the
    // ribbon, Bianca's card). top = DS top-screen pixels -> window
    bool showing() const { return running; }
    void paintBack(QPainter& p, const QTransform& top, int winW, int winH) const;
    void paintFront(QPainter& p, const QTransform& top, int winW, int winH, bool phone) const;
    QJsonObject state() const;
    // tests (control bianca {"champion_any": true}): any wild battle counts as the demo
    void setAnyBattle(bool v) { anyBattle = v; }

private:
    bool isDemo = false, on = false, running = false, burstDue = false, done = false, anyBattle = false;
    melonDS::u32 setup = 0;
    int scan = 0, foeSpecies = 0, frames = 0, starts = 0;
    QRectF spot;          // the foe's sprite (DS pixels), followed while it plays
    float burstX = 0, burstY = 0;
    melonDS::u32 findDemoSetup(melonDS::NDS* nds) const;
    qreal t() const { return frames / 60.0; }   // seconds since it began (emulated frames)
};

#endif
