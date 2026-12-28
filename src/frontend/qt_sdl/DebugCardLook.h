/*
    Duotone: the dark card with things to do about a problem, in the new look (GPL-3.0, same as melonDS).
    Duotone docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/bug-* (the X menu's "!") and
    groupC/round2-* (the battle's round menu).

    Its paint alone, at two sizes: `dot` 2 on a computer, 3 on a phone. Where it stands and what a row does
    is its owner's. A row's picture goes with its key: "end", "send", "save", "log", "capture".
*/
#ifndef DEBUGCARDLOOK_H
#define DEBUGCARDLOOK_H

#include <vector>

#include <QRect>
#include <QString>

#include "UiPage.h"

struct DebugCard
{
    struct Row { QString key, label, sub, press; };   // press: the key that does the same; empty: none, or not known
    QString title;
    UiInk ink = UiInks::White;                        // the title's
    std::vector<Row> rows;
    int picked = -1;                                  // one of rows; -1: none
    bool close = false, closePicked = false;          // a CLOSE in its bar
};

namespace DebugCardLook
{
QSize Size(int rows, int dot);
QRect RowAt(QPoint corner, int row, int dot);
QRect CloseAt(QPoint corner, int dot);
QRect CloseTouchAt(QPoint corner, int dot);   // where it is felt: the title bar's end, room enough for a finger over the first row
void Draw(UiPainter& ui, QPoint corner, const DebugCard& card, int dot, bool rosa);
}
PictureKey& operator<<(PictureKey& key, const DebugCard& card);   // all that its drawing depends on

#endif
