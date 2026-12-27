/*
    Duotone: what the pages before the game share in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/setup.html, picker.html.

    The dark window over Black Kyurem, its head (the logo, what the page asks, the prompts), the button
    that begins, and the white line round what the controller is on. The picture and the window are one
    piece (UI_LOOK_BUILD.md "A page over a picture"): a page draws Page() first in its own.
*/
#ifndef BEFOREGAMELOOK_H
#define BEFOREGAMELOOK_H

#include <QImage>
#include <QPainter>
#include <QRectF>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UiShape.h"

namespace BeforeGame
{
// The picture behind the page, over the whole window: a phone's page keeps to its clear area, he doesn't.
// No picture: black
struct Behind
{
    QImage still;    // Kyurem::Still
    QRectF window;   // in the painter's units

    // What of the picture lies at `r` of the window: it covers the window, its middle in the middle
    QRectF at(const QRectF& r) const;
};

// Where things are on a page of so many rows (UiPage::high). Between the head and what stands at the foot: Content to
// Foot, the page's own
inline constexpr int Content = 154;
constexpr int Foot(int high = PixelCanvas::High) { return high - 182; }
constexpr QRect Start(int high = PixelCanvas::High) { return QRect(754, high - 158, 1096, 76); }   // the button that begins
constexpr QRect Note(int high = PixelCanvas::High) { return QRect(78, high - 162, 652, 86); }      // what the player should know before that

// The window beyond the page's room; before the page's pieces
void Around(QPainter& p, const UiPage& page, const Behind& behind);
// In a piece that covers page.all()
void Page(UiPainter& ui, const UiPage& page, const Behind& behind, const QImage& logo, const QString& question);
void AddPage(PictureKey& key, const Behind& behind, const QImage& logo);
// The window alone, see-through: over a picture that moves (the save screen's)
void Frame(UiPainter& ui, int high, const QImage& logo, const QString& question);
// The game's main menu's striped ground with its big ball at the left edge, in Duotone's colours, over `all`; button:
// the ball's middle (left out where no game is known yet: then it is a disc of ours)
void Backdrop(UiPainter& ui, const QRect& all, bool button);
// A piece of its own: what the pad is on changes them
void Prompts(UiPage& page, const UiPrompts& tips);
// One or two lines in the white box
void SayLines(UiPainter& ui, int high, const std::vector<UiLine>& lines);
void Say(UiPainter& ui, int high, const QStringList& lines);
void Begin(UiPainter& ui, int high, bool pressed);   // START, in the player's colour

// Words with an edge all round, to be read on a picture; below: how far it reaches down
struct WordEdge { QRgb colour; int wide, below; };
void Edged(UiPainter& ui, const QRect& r, const QString& words, UiInk ink, UiType type, UiPainter::Align align, WordEdge edge);

// The white line round what the controller is on, as round a toggle: drawn under the control, `Line` further out
inline constexpr int Line = 4;
void PillLine(UiPainter& ui, const QRect& r);
void CardLine(UiPainter& ui, const QRect& r);
}

#endif
