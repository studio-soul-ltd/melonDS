/*
    Duotone: the Moves screen's parts, together (GPL-3.0, same as melonDS). Duotone's
    docs/MOVES_SCREEN.md "The app"; GLOSSARY.md "Moves screen", "Move offer".

    The Moves screen is four parts (split from one class: review M4 of work/moves-screen,
    Playwright 2026-12-10):
      - MovesRom.h: the running ROM's files and a party record as a MovesMon (shared);
      - MoveOfferLink.h: the IRONMOVE mailbox: an offer of the game's, attached and answered;
      - MoveOfferScreen.h: what an offer looks like (the battle's side panel or a card) and the
        player's answer, the first Skip's hint;
      - MovesPage.h: changing moves at any time (our party screen's "Moves", the summary card's
        "Change moves").
    This owns them and runs them in order each frame; an open offer closes the page. Its state()
    and act() are the control port's `moves_screen` and `moves {"act": ...}`: one object for all
    the parts, as before the split (tools/debug/moves_screen.py, move_offer.py read it).

    Off: IRON_NO_MOVES_SCREEN=1, control `moves {"act": "enable", "on": false}` (offers are declined:
    the game's own screens run; the page still opens). Tests: `moves {"act": "listen", "on": false}`
    leaves the mailbox to a test script (MoveOfferLink::setListening).

    Threads: step() on the emulator thread; state() / act() with the shell's lock held.
*/
#ifndef MOVES_H
#define MOVES_H

#include <QJsonObject>
#include <QString>
#include <functional>

#include "MoveOfferLink.h"
#include "MoveOfferScreen.h"
#include "MovesPage.h"
#include "MovesRom.h"

class Moves
{
public:
    // battleShows: the battle panel shows the battle's offer itself (BattlePanel::showsSide)
    Moves(AppShellHost& host, std::function<bool()> battleShows);

    // Emulator thread, every frame (AppShell::frame)
    void step(melonDS::NDS* nds, const PartyInPlay& inPlay);

    void cartGoes();   // the ROM's file is about to go (AppShell::cartGoes)

    QJsonObject state() const;
    QString act(const QJsonObject& a);

    MovesRom rom;
    MoveOfferLink link{rom};
    MoveOfferScreen offer;      // an App screen (AppShell's list, 26b) and the battle's side panel (BattleSide.h)
    MovesPage page;             // an App screen (AppShell's list, 26c)
};

#endif
