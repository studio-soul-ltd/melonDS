/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): what its painting files share.
    Included by BattlePanelBoxes.cpp, BattlePanelUpright.cpp, BattlePanelWide.cpp,
    BattlePanelSide.cpp and BattlePanelDirect.cpp only, after BattlePanelParts.h: one class's files,
    so the anonymous namespace is on purpose, as there. Helpers other classes draw with too are in
    BattleDraw.h; one that a single file uses stays in that file.
*/
#ifndef BATTLEPANELDRAW_H
#define BATTLEPANELDRAW_H

#include <algorithm>

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QString>

#include "PanelStyle.h"

namespace
{
// The two buttons of a question (BattlePanel::Asks; requestFor: + 0, + 1): the words, the colour, and
// the type whose colour the new look gives them
struct Answer { QString words; QColor colour; int type; };
struct Answers { Answer is[2]; };
Answers AnswersTo(BattlePanel::Mode question)
{
    constexpr int Water = 10, Grass = 11, Psychic = 13;
    if (question == BattlePanel::UseNext)
        return {{{QString::fromUtf8("Use next Pokémon"), PanelStyle::Duo::Green, Grass}, {"Run", PanelStyle::Duo::Blue, Water}}};
    return {{{"Yes", PanelStyle::Duo::Pink, Psychic}, {"No", PanelStyle::Duo::Blue, Water}}};
}
}

using namespace PanelStyle;

namespace
{
// the selection screens' style (TextUI starter / gift screens): dark see-through boxes with a
// coloured outline, white pixel-font text with a soft shadow
void DockBox(QPainter& p, const QRectF& r, const QColor& outline, qreal s, int alpha = 200)
{
    QPainterPath path;
    path.addRoundedRect(r, 7 * s, 7 * s);
    p.fillPath(path, QColor(10, 10, 14, alpha));
    p.setPen(QPen(outline, std::max(1.5, 1.4 * s)));
    p.drawPath(path);
}
void ShadowText(QPainter& p, const QRectF& r, int flags, const QString& t, const QColor& c = QColor(248, 248, 248))
{
    qreal o = std::max(1.0, p.font().pixelSize() / 16.0);
    p.setPen(QColor(0, 0, 0, 160));
    p.drawText(r.translated(o, o), flags, t);
    p.setPen(c);
    p.drawText(r, flags, t);
}
constexpr double Pi = 3.14159265358979323846;
QColor HpColour(float f) { return f > 0.5f ? Duo::Green : f > 0.2f ? Duo::Amber : Duo::Pink; }
// an HP box's height (wide, the mock-ups' 58 + 2 for the thicker bar), and its row's: box, a gap
// of 10, the party balls (16) under it
const int HpBoxTall = 60, HpRowTall = HpBoxTall + 10 + 16;

// what the panels' taps do (sideHits ids)
enum { SideCat = 100, SideItem = 200, SideUse = 300, SideClose = 301, SidePrev = 302, SideNext = 303,
       SideMon = 400, SideSwitch = 500, SideSummary = 501, SideBack = 502, SideOutside = 900 };
}

#endif
