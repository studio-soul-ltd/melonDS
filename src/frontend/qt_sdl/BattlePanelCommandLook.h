/*
    Duotone: what is pressed in a battle, in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved pictures: 01 (moves and targets), 02 A (Mega), 06 (Shift), 16 (greyed, "Give up?", the host's note).

    FIGHT! and what else stands in its shape, the POKÉMON and BAG strips, the pointed signs at its corners (Run, Back,
    Shift, fast forward), the moves and the answers. Pictures only: BattlePanelLook.cpp fills them, places them and takes
    the taps. A button that can't be used is greyed; the one the controller is on has the brackets.
*/
#ifndef BATTLEPANELCOMMANDLOOK_H
#define BATTLEPANELCOMMANDLOOK_H

#include <QImage>

#include "BattleLook.h"
#include "UiPage.h"

namespace BattleCommandLook
{
enum class Use { Ready, Held, Picked, Greyed, GreyedPicked };   // (held by a finger: lit, without the cursor's brackets; a controller can stand on one that can't be used: it says why)
inline Use UseOf(bool can, bool picked) { return can ? (picked ? Use::Picked : Use::Ready) : picked ? Use::GreyedPicked : Use::Greyed; }

// The page these are drawn on, and how far they stand from their place on a computer's (a phone's lie in its clear corner)
struct Desk { QPainter& p; UiPage& page; const RomArt& art; bool rosa; QPoint by; UiPlace place; };

// The large octagon
struct Big
{
    enum Kind { Fight, Who, What, Mega, GiveUp } kind = Fight;
    QString name;          // Who, Mega: the Pokemon; What: the move
    QImage picture;        // Who: its icon; What: the move's type; Mega: its stone
    bool on = false;       // Mega
};
QRect BigPlace(const Desk& desk);
QRect PaintBig(const Desk& desk, const Big& big, Use use);
QPolygonF BigShape(const QRectF& r);   // its outline in the rect it gave back, in anyone's units

enum class Strip { Pokemon, Bag };
QRect PaintStrip(const Desk& desk, Strip strip, Use use);

// `speed`: fast forward's, while it runs ("MAX", "x3")
enum class Sign { Run, Back, Shift, Fast };
QRect PaintSign(const Desk& desk, Sign sign, Use use, const QString& speed = QString());

// A move's button, an answer's or a target's (the setting "Targets next to the circle")
struct Choice
{
    QString words;
    int type = 0;
    int pp = 0, most = 0;  // 0: an answer
    QString note;                // a target's that can't be chosen: why, in the PP's place
    BattleLook::Reach reach;     // a target's: what the move does to it, there too
};
struct Row
{
    QPoint at;
    int wide, k;
    UiPlace place;
    static constexpr int High = 36;
    int inside() const { return wide - 2 * 20; }   // between its slanting rims, on the lower line
};
QRect PaintChoice(const Desk& desk, const Row& row, const Choice& choice, Use use);
QRect PaintNoMove(const Desk& desk, const Row& row);   // a place without a move

// A few words beside a sign that can't be used, up to `end` (their right edge)
QRect PaintNote(const Desk& desk, QPoint end, int k, const QString& words, UiPlace place);
}

#endif
