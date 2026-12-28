/*
    Duotone: Pick four's team preview in the new look (GPL-3.0, same as melonDS). Duotone's
    docs/EMULATOR_BATTLE_UI.md "The team preview in the new look".

    A framed window along the bottom, over the Leader in their Gym (LeaderStage.h): their name and badge on a band,
    their six in a row, ours under it, the Leader's portrait standing on the band. On a phone the buttons stand
    beside the cards, on a computer under them. Only how it looks: what is picked is TeamPreview's.
*/
#ifndef TEAMPREVIEWLOOK_H
#define TEAMPREVIEWLOOK_H

#include <array>
#include <vector>

#include <QImage>
#include <QString>

#include "LeaderStage.h"
#include "UiPage.h"

namespace TeamPreviewLook
{
struct Mon
{
    int species = 0, level = 0, gender = 2;   // 0 ♂, 1 ♀, else neither
    QString name;
    bool nicknamed = false;                   // the player's word, not ours
    QImage icon;                              // two frames, one over the other
    std::array<QImage, 2> types;              // the second empty: one type
    bool egg = false;                         // only `name` and `icon` are told
    // ours only
    QString item;                             // "No item" without one
    bool held = false;
    int hp = 0, most = 0;
    int order = 0;                            // 1-4 as picked, 0 not
    bool lead = false, faded = false;
};

enum class Button { Counting, Battle, Sent };

struct View
{
    const LeaderStage::Look* look = nullptr;
    QString title, headline;
    bool theirTitle = false;                  // the other player's name
    std::vector<Mon> theirs, ours;
    Button button = Button::Counting;
    QString buttonText;
    bool rosa = false;                        // the player: their picks and the cursor
    int cursor = -1;                          // a place in Layout::controls; -1 none shows
    int types = -1;                           // which of theirs shows its types
    qreal away = 0;                           // LeaderStage::away
};

// Pick four's question, or a step of its tutorial, over the page (PickLesson has the words and the input)
struct Lesson
{
    int step = 0, steps = 0;                  // 0: the question
    QString title, body, left, right;         // left, right: its two buttons
    QString small;                            // the question's: under the buttons
    int picked = -1;                          // 0 the left button, 1 the right; -1 none shows
};
struct LessonButtons { QRectF left, right; };   // in the window

// Where everything is, on the page's grid (at its foot, in the middle)
struct Layout
{
    QRect window, portrait, theirHeading, ourHeading;
    std::array<QRect, 6> theirs, ours;
    QRect autoPick, battle;
    int badgeMiddle = 0;
    bool side = false;                        // the buttons beside the cards
    QRect control(int n) const { return n < 6 ? theirs[n] : n < 12 ? ours[n - 6] : n == 12 ? autoPick : battle; }
};
constexpr int Ours = 6, AutoPick = 12, Battle = 13;   // Layout::control's places
// The rows it is laid out on, on a phone: there a dot of the game's is three of its pixels on most
constexpr int Rows = 972;
Layout LayoutOf(const UiPage& page);

// The drawn ground, where the Gym can't be shown (yet)
void Ground(UiPage& page, const View& v);
void Paint(UiPage& page, const RomArt& art, const View& v);
// Over what Paint drew: all of it dimmed but the cards the step is about. The question stands in the middle, a step
// over the page's window: the same place for all four, and never on a card
LessonButtons PaintLesson(UiPage& page, const RomArt& art, const View& v, const Lesson& lesson);
}

#endif
