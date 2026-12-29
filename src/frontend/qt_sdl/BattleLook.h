/*
    Duotone: what the battle's parts in the new look share (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md;
    the approved pictures: the mock-ups' groupB.

    A label on its colour ("PAR", "ATK▲2", "×2"), the brackets round what is picked, and where the page's edges are.
    The HP boxes are in BattlePanelBoxesLook.h, the words in BattlePanelTextLook.h, the controls in
    BattlePanelCommandLook.h; BattlePanelLook.cpp puts them on the page.
*/
#ifndef BATTLELOOK_H
#define BATTLELOOK_H

#include <QPoint>
#include <QRect>
#include <QString>

#include "UiPainter.h"

namespace BattleColours
{
constexpr UiInk White{0xFFF8F8F8, 0xFF303030}, OnTag{0xFFF8F8F8, 0xFF181818}, Grey{0xFFC8C8D0, 0xFF101018}, Yellow{0xFFF8C838, 0xFF302000}, Blue{0xFF58A8F8, 0xFF102030};
constexpr UiInk Male{0xFF58A8F8, 0xFF102030}, Female{0xFFF87898, 0xFF301018};
constexpr QRgb Nate = 0xFF3A8CFF, Rosa = 0xFFFF4A6E;
}

namespace BattleLook
{
using BattleColours::White, BattleColours::OnTag, BattleColours::Grey, BattleColours::Yellow, BattleColours::Blue;

// A word on its colour, its ends straight, in the battle's plain letters
struct Tag
{
    enum Kind { Paralysed, Asleep, Frozen, Burned, Poisoned, Fainted, Raised, Lowered, Times4, Times2, Half, Quarter, None, Kinds } kind;
    QString words;   // ▲ and ▼ are drawn as the battle's own arrows
    static constexpr int High = 16;   // the game's pixels
};
QRgb ColourOf(Tag::Kind kind);
Tag StatusTag(int status);   // the battle's number for it, 1 to 5: "PAR", "SLP", "FRZ", "BRN", "PSN"
// The arrow in a tag, and in a line of the details: the game's pixels
constexpr int ArrowWide = 11;
void Arrow(UiPainter& ui, QPoint at, int k, bool up, UiInk ink);
int TagWidth(const UiPainter& ui, const Tag& tag, int k);         // grid pixels, k to one of the game's
int DrawTag(UiPainter& ui, QPoint at, const Tag& tag, int k);     // gives back its width

// How much a type counts against another, in quarters (16: ×4, 1: ×0.25; the game's letters have no ½); not known: nothing
QString TimesWord(int times4);

// What a move does to one it reaches, on one line: "ally", "×2", "38–46%"
struct Reach
{
    QString words;       // "38–46%", "KO", "40–48% of sub"
    int times4 = -1;     // 4 times its effectiveness; -1: not said
    bool ally = false;
    bool any() const { return ally || !words.isEmpty() || !TimesWord(times4).isEmpty(); }
};
// Tags: the times stand on their colour; Plain: all in white
enum class ReachStyle { Tags, Plain };
constexpr int ReachGap = 6, AfterTag = 4;   // the game's pixels between them: a digit's width, so that "×1 97%" isn't read as "×197%"
int ReachWidth(const UiPainter& ui, const Reach& reach, ReachStyle style, int k);
// As much of it as `wide` holds: first "ally" goes, then the "of" in "of sub", last the times
Reach FitReach(const UiPainter& ui, Reach reach, int wide, ReachStyle style, int k);
void DrawReach(UiPainter& ui, const QRect& in, const Reach& reach, ReachStyle style, int k);   // from its left edge

// The player's own colour in a battle, and the four corners in it round what the controller (or a finger that asked) is on
constexpr QRgb You(bool rosa) { return rosa ? BattleColours::Rosa : BattleColours::Nate; }
void Brackets(UiPainter& ui, const QRect& round, int k, bool rosa);
constexpr int BracketsOver(int k) { return 4 * k; }               // how far they reach out of it
}

#endif
