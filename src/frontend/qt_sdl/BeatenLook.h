/*
    Duotone: "You've beaten Duotone" in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md;
    the approved picture: 13b-beaten-rays (the mock-ups' groupB/ask13-beaten), with 0.3.0's words and Iris in the
    badge's place.

    The paint alone: MenuBeaten.cpp has the words and the input.
*/
#ifndef BEATENLOOK_H
#define BEATENLOOK_H

#include <vector>

#include <QImage>
#include <QString>

#include "UiPage.h"

namespace BeatenLook
{
struct Mon { QImage icon; QString level; };
struct View
{
    QImage logo;
    QString head, title;              // "You've beaten Duotone", "Champion of Unova!"
    QString line, next, explore, button;
    QString time, caught, badges;
    QString team;                     // "Nate's team"
    std::vector<Mon> party;           // up to six
    QImage champion;                  // null: not to be had
    int tick = 0;                     // the confetti's fall
};

constexpr const char *Card = "beaten.card", *Button = "beaten.button", *Champion = "beaten.champion";

void Paint(UiPage& page, const View& v, bool rosa);
}

#endif
