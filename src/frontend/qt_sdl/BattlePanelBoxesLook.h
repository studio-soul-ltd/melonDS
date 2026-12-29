/*
    Duotone: a battle's HP boxes, party balls and field line in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupB/hp4, 01, 06.

    Black 2's own HP bar on a dark plate that leans as its strip does: the name over the strip, the gauge in it, the
    status and the stages under it, and for ours the HP in figures and the EXP. The paint alone, from what it is told
    (BattlePanelLook.cpp tells it). Measures are the game's pixels, `k` grid pixels each.
*/
#ifndef BATTLEPANELBOXESLOOK_H
#define BATTLEPANELBOXESLOOK_H

#include <vector>

#include <QString>

#include "BattleLook.h"
#include "UiPage.h"

namespace BattleBoxesLook
{
struct Box
{
    enum class Role
    {
        Waits,
        Commanded,   // is being given its command: its edge flashes, its top is lit
        Target,      // the move can go to it
        Aimed,       // ... and does, if the button is pressed now
        User, Far    // choosing a target: the one who attacks; one the move can't reach
    };
    bool ours = false;
    QString name;
    int gender = 2, rarity = 0, level = 0;    // gender: 0 male, 1 female, 2 none
    bool synced = false;                      // fights at another level than its own
    int hp = 0, most = 1, exp = 0;            // exp: percent of the way to the next level
    std::vector<BattleLook::Tag> tags;        // its status, its stages
    Role role = Role::Waits;
    bool open = false;                        // its details are open
    bool lit = false;                         // Commanded: the flash's other half
    // What the move that is looked at does to it
    struct Hit
    {
        QString words;                        // "38-46%", "KO", "breaks sub"
        int times4 = -1;                      // 4 times its effectiveness; -1: not said
        qreal most = 0;                       // the HP it may take, of all it has
    } hit;
    bool caught = false;                      // a wild one whose species is in the player's Pokedex as caught: the game's own mark

    bool choosing() const { return role != Role::Waits && role != Role::Commanded; }
};

// The mark of a caught species, before the name: its place (the game's pixels in the box) is the same whatever the
// box holds, between the plate's edge and the first letter
constexpr QRect CaughtAt(-3, 4, 7, 7);
// How large the boxes are: wide, the game's pixels to a grid pixel, and what a narrow one leaves out
struct Size
{
    int wide, k;
    bool genders = true;
    bool shapeBelow = false;     // the rarity's shape starts the second row: the name needs the first
    static constexpr int High = 49;
    int gridWide() const { return wide * k; }
    int gridHigh() const { return High * k; }
};
constexpr int FoeWide = 190, OurWide = 178;
// Its second row: from where, and how wide (the game's pixels)
constexpr int RowFrom(bool ours) { return ours ? 20 : 6; }
constexpr int RowWide(const Size& size, bool ours) { return size.wide - RowFrom(ours) - 6; }
// The place a tap on it is felt in, its top left corner at `at`
inline QRect Place(QPoint at, const Size& size) { return QRect(at, QSize(size.gridWide(), size.gridHigh())); }
void PaintBox(QPainter& p, UiPage& page, QPoint at, const Size& size, const Box& box, bool rosa, UiPlace place);
inline QRect CaughtPlace(QPoint at, const Size& size) { return QRect(at + CaughtAt.topLeft() * size.k, CaughtAt.size() * size.k); }
// Where its level's figures stand (blue for a synced one: that is its mark)
QRect LevelPlace(const RomArt& art, QPoint at, const Size& size, const Box& box);

// A party, a ball each. Theirs stand at the right, the first one farthest left all the same
enum class Ball : unsigned char { Empty, Able, Status, Fainted };
constexpr int BallsWide(int k) { return (6 * 15 + 5 * 3) * k; }
void PaintBalls(UiPage& page, QPoint at, int k, const std::vector<Ball>& balls, UiPlace place);

// What is on the field: our side's, everyone's, theirs. Gives back the rect it takes; nothing on the field: an empty one
struct Field { QString ours, all, theirs; bool any() const { return !(ours + all + theirs).isEmpty(); } };
QRect PaintField(UiPage& page, const RomArt& art, QPoint at, int k, const Field& field, UiPlace place);
}

#endif
