/*
    Duotone: the "Nate or Rosa" picker's painting (GPL-3.0, same as melonDS).
    CharacterPicker.h. The places it fills (cards, startRect) are what CharacterPicker.cpp taps.
*/
#include "CharacterPicker.h"

#include <algorithm>

#include "IRONNEWG_reader.h"
#include "NewGameSetup.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace IronMailbox::Newg;
using NewGamePage::Text;

// The page's 1024 x 576 canvas, fitted (landscape only): the question, Nate's and Rosa's cards side
// by side (the choice highlighted), Start
void CharacterPicker::paintScreen(QPainter& p, int winW, int winH)
{
    p.save();
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    const NewGamePage::Canvas cv = NewGamePage::Fit(winW, winH, NewGamePage::LandW, NewGamePage::LandH);
    const qreal s = cv.s;
    p.setRenderHint(QPainter::Antialiasing);
    Text(p, cv.r(112, 70, 800, 44), Qt::AlignCenter, "Who are you?", 30, s, Duo::Text);
    Text(p, cv.r(112, 116, 800, 26), Qt::AlignCenter, "Professor Juniper is about to meet you.", 15, s, Duo::Dim);
    const char* const names[2] = {"Nate", "Rosa"};
    for (int i = 0; i < 2; i++)
    {
        cards[i] = cv.r(i == 0 ? 222 : 542, 170, 260, 200);
        const bool sel = pick == (i == 0 ? GenderBoy : GenderGirl);
        DuoCard(p, cards[i], 14 * s, 250);
        Text(p, cards[i], Qt::AlignCenter, names[i], 30, s, sel ? Duo::Text : Duo::Dim);
        if (sel) DuoHighlight(p, cards[i].adjusted(-5 * s, -5 * s, 5 * s, 5 * s), 16 * s, std::max<qreal>(3, 3 * s));
    }
    startRect = cv.r(427, 410, 170, 46);
    GameButton(p, startRect.toRect(), Duo::Green, 10 * s, !confirmed);
    Text(p, startRect, Qt::AlignCenter, confirmed ? "Starting…" : "Start", 20, s, confirmed ? Duo::Dim : Duo::Text);
    Text(p, cv.r(112, 490, 800, 24), Qt::AlignCenter, "You can't change this after you start.", 14, s, Duo::Dim);
    p.restore();
}
