/*
    Duotone: the new game's "Nate or Rosa" picker (GPL-3.0, same as melonDS).

    Playwright's decision of 2026-12-10 (review L5; docs/EMULATOR_OPENING.md "Without a pick: the
    picker"): when no prologue picks the character (IRON_OPENING=0, no timeline, a load or GL
    failure, a prologue stopped before its choice) and no test character is set, NewGameSetup
    shows this before Juniper. Its pick goes into IRONNEWG's `gender`, so it is never lost.

    The look: the page's landscape canvas (NewGamePage), "Who are you?", Nate's and Rosa's cards
    (DuoCard, the choice in DuoHighlight) and Start (GameButton). Left / Right or a tap picks; the
    DS's A / Start or the Start button confirms. The keyboard only moves: Return / Enter / Space
    reach the game as the DS buttons they are mapped to, which are edge-detected here, so a Return
    held over from the page can't confirm unseen (re-review L1).

    Threads: as NewGameSetup's (every call with the battle panel's mutex held).
*/
#ifndef CHARACTERPICKER_H
#define CHARACTERPICKER_H

#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>

#include "types.h"

class CharacterPicker
{
public:
    void open();   // fresh: Nate chosen, nothing confirmed
    bool done() const { return confirmed; }
    melonDS::u32 choice() const { return pick; }   // NewGameGender: GenderBoy / GenderGirl
    melonDS::u32 version() const { return ver; }   // changes whenever what shows changes

    // the DS buttons newly pressed (bits: A 0, Start 3, Right 4, Left 5)
    void pad(melonDS::u32 edge);
    void press(int x, int y);
    void lift(int x, int y);
    bool typeKey(int qtKey);   // Left / Right move; false for the rest (they reach the game)
    QString testPick(const QJsonObject& args);   // {"character": "boy|girl"}: picked and confirmed
    // keepRects false: a picture of another size (a screenshot, the recorder)
    void paint(QPainter& p, int winW, int winH, bool keepRects);
    QJsonObject state() const;

private:
    enum { HitNone = -1, HitNate = 0, HitRosa = 1, HitStart = 2 };
    void move(int dx);   // Left = Nate, Right = Rosa
    void confirm();
    int hit(int x, int y) const;
    void paintScreen(QPainter& p, int winW, int winH);   // CharacterPickerPaint.cpp

    melonDS::u32 pick = 0;
    bool confirmed = false;
    melonDS::u32 ver = 0;
    int pressTarget = HitNone;
    QRectF cards[2], startRect;   // window pixels (set by paint)
};

#endif
