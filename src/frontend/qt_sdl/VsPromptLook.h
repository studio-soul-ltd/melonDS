/*
    Duotone: the partner's VS question on the map in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved picture: the mock-ups' groupC/coop-vs.

    The game's own dark window, the map showing through it, and the two answers under its right end. The paint alone:
    VsPrompt.cpp keeps the question and its input. What can be tapped goes to the page: "vs.accept", "vs.decline".
*/
#ifndef VSPROMPTLOOK_H
#define VSPROMPTLOOK_H

#include <QRect>
#include <QString>

#include "UiPage.h"

namespace VsPromptLook
{
struct View
{
    QString name;            // the partner's
    bool level50 = true;     // everyone at Lv. 50, or as they are
    int picked = -1;         // 0 ACCEPT, 1 DECLINE; -1: neither, the buttons aren't the question's now
};

constexpr QRect Window(240, 28, 1440, 228);
constexpr QRect Answer(int n) { return QRect(1248, 268 + 96 * n, 432, 96); }
void Paint(UiPage& page, const RomArt& art, const View& v);
}

#endif
