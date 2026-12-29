#pragma once

// A side panel that comes from outside the battle panel (BattlePanel.h, the wide battle's right-hand
// panel, the Bag's and the Pokemon panel's place): the Moves screen's battle offer (MoveOfferScreen.h);
// later the Pocket Dimension, co-op. The battle panel draws its frame, slide and dim and asks it for
// the rest; it knows no content by name (review of work/moves-screen, M3).
//
// Its rules, the same for every outside panel:
// - It opens when it wants to and the wide battle shows (BattlePanel::runGame asks wantsSide() every
//   frame, in the order AppShell gives them; the first that wants it wins) and closes when it no
//   longer wants to.
// - It must be answered: a tap outside it and a new question of the battle don't close it.
// - Its tap ids are its own (MoveOfferScreen::PartBase on: keep them clear of BattlePanel's Side* ids,
//   100-502 and 900).
// Every method is called with the shell's lock held (paint, taps and buttons on the GUI thread;
// wantsSide from runGame on the emulator thread): an implementer takes no lock of its own here.

#include <QColor>
#include <QPainter>
#include <QRectF>
#include <utility>
#include <vector>

#include "types.h"

class BattleSide
{
public:
    virtual ~BattleSide() = default;
    virtual bool wantsSide() const = 0;   // it has something to show in the battle now
    // what can be tapped, in reading order (the controller walks it), in window pixels of the panel
    // `panel` at scale k (the panel's canvas is 420 wide)
    virtual std::vector<std::pair<QRectF, int>> sideParts(const QRectF& panel, qreal k) const = 0;
    // its content (the frame is drawn); accent / light = the player's colours, rosa = the player is Rosa
    virtual void paintSide(QPainter& p, const QRectF& panel, qreal k, const QColor& accent, const QColor& light, bool rosa) = 0;
    // it draws a card of its own, so the battle panel leaves its frame away (the new look: UiLook.h)
    virtual bool drawsFrame() const { return false; }
    virtual void sideAction(int id) = 0;               // a tap on one of its parts (or A on the highlight)
    virtual void sidePad(melonDS::u32 pressed) = 0;    // the DS buttons just pressed (active high): its own walk
};
