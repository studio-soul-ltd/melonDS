/*
    Duotone: the Trainer Card in the new look: its front, its back, the badges, the signature (GPL-3.0, same as
    melonDS). Duotone docs/UI_LOOK_BUILD.md "The Trainer Card"; the approved pictures: the mock-ups' groupA/card.html.

    The paint alone. MenuCard.cpp keeps the data, the input and the state and says here what to show. What can be
    tapped goes to the page, by the names MenuCardPage.h lists.

    The card is the game's own, grown wide: its colours, its rim and its title come from the ROM's card of the
    player's rank (seven of them), its shine and the Poké Ball on it are drawn in those colours.
*/
#ifndef MENUCARDLOOK_H
#define MENUCARDLOOK_H

#include <utility>
#include <vector>

#include <QImage>
#include <QString>
#include <QStringList>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UiScroll.h"

struct CardView
{
    enum class Side { Front, Back, Badges, Sign } side = Side::Front;
    int rank = 0;                         // 0 to 6: the card's colour, and its stars

    // the front
    QString name, kind, nature, dex, badges, cap, money, time;
    bool changes = false;                 // the kind and the nature can be changed: they are marked gold
    int picked = -1;                      // the row the D-pad stands on: 0 the kind, 1 the nature, 2 the level cap
    QStringList greeting;                 // or what the picked row means
    QImage player;

    // the back: its rows, the first one shown (between two while the list moves), the signature
    std::vector<std::pair<QString, QString>> facts;
    double at = 0;
    QImage signature;                     // CardLook::Signature
    int columns = 192;                    // so many of its columns show (it is written again)

    // the badges
    int earned = 0, badge = 0;            // a bit for each; the picked one
    QString gym, leader;                  // "Virbank City Gym Leader", "Roxie"
    QStringList motto;
    QString badgeName, received, badgeCap, obey;
    QImage figure;                        // the leader's; none: the badge isn't the player's yet

    // the signature being drawn (it is `signature`)
    bool eraser = false, undo = false;
    bool cursor = false, down = false;    // the controller's pen shows; it draws
    QPoint pen;
    int button = -1;                      // the button the controller stands on, by CardLook::Buttons

    QString said;                         // on the bar, in the prompts' place
};

namespace CardLook
{
constexpr int SignWide = 192, SignHigh = 64;    // the signature, the game's pixels
constexpr const char* Buttons[] = {"card.undo", "card.clear", "card.save", "card.play", "card.pen", "card.eraser"};   // on the signature's page

// On 1080 rows as approved. On a phone's low page (UiPage::high) the letters and pictures keep their size and the
// rows stand closer, the greeting is one line, the back shows fewer rows. `dot`s: the game's pixels from the window's inside on
struct Places
{
    explicit Places(int high);
    bool low;
    QRect window;
    int top;                              // where the window's inside begins, grid pixels
    int bar;                              // where the command bar begins, dots
    int rows;                             // the back shows so many
    QRect list() const;                   // ... in here; grid pixels
    QRect pad() const;                    // the signature being drawn
};
// The signature in its ink: SignWide x SignHigh bits, a byte each
QImage Signature(const unsigned char* bits);
void Paint(UiPage& page, const RomArt& art, const CardView& v, const UiPrompts& tips);
}

#endif
