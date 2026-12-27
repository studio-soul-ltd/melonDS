/*
    Duotone: the account pages, ACCOUNT SYNC (GPL-3.0, same as melonDS). Duotone docs/ACCOUNT_CLIENT.md, docs/UI_LOOK_BUILD.md;
    the approved pictures: the mock-ups' groupC/account-*.

    The paint alone, and the pages' words. AccountFlow says which page it is and what is on it. What can be tapped goes to
    the page: "account.<name>" of each button and row, "account.place.0" and ".1" (the age's two places), "account.up" and
    "account.down" (the picked one's arrows), "account.privacy" and "account.terms" (in the bar at the top, where
    no hints stand: with them it is Y), "account.cross", "account.arrow".
*/
#ifndef ACCOUNTPAGELOOK_H
#define ACCOUNTPAGELOOK_H

#include <array>
#include <vector>

#include <QImage>
#include <QString>
#include <QStringList>

#include "UiPage.h"
#include "UiPrompts.h"

namespace AccountLook
{
enum class Page
{
    Checking,    // the service or the key store is being asked
    Age, Young, Offer, Browser,
    Share,       // 18 and over, once
    ShareOn,     // the switch is turned on: the same facts, never the candies
    Connected, Choices, Gift, Thanks, Leaving, Failed
};

struct Button { QString name, words; };
struct Row
{
    QString name, words;
    bool toggle = false, on = false;
    QString note;                     // not a toggle: what is behind it
};

struct View
{
    Page page = Page::Checking;
    std::vector<Button> buttons;
    std::vector<Row> rows;            // Connected, Choices
    QString lit;                      // the button, row or place the cursor or the finger is on
    std::array<int, 2> age{-1, -1};   // Age: its two places; -1: nothing there yet
    int place = 0;                    // ... the picked one
    QStringList promises;             // Offer
    QString code;                     // Browser: the four letters
    QString name, trainer;            // who is connected; the save's player (none: not said)
    QString help;                     // under the rows
    bool candies = false;             // Share: they are promised
    bool balls = false;               // Thanks: with the three Master Balls
};

// The pictures of the player's own game
struct Pictures
{
    QImage smallCandy, masterBall, eevee;
    std::array<QImage, 6> candies;
};

// On a phone a page has at least so many rows (UiPage's `low`): what the window and its small print need
constexpr int PhoneRows = 868;
void Paint(UiPage& page, const View& v, const Pictures& pictures, const UiPrompts& tips);
}

#endif
