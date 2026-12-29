/*
    Duotone: a screen in the new look, piece by piece (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md has a worked example.

    A screen is laid out once, in the approved picture's 1920 x 1080 pixels. The window's grid may be wider
    or higher than that (PixelCanvas.h); a piece keeps to the place its screen says (UiPlace), so no screen
    works anything out for a window's shape.

    On a phone a page may be larger, on fewer rows (`low`): it asks high() how many it has and lays itself out
    on those. What it can't do without never gets smaller for it; a list shows fewer rows.

        UiPage page(p, room, art, rosa, targets, keep);
        page.back(UiColours::Shade);
        page.piece(List, PictureKey("bag.list") << first << names, [&](UiPainter& ui) { ... });
        page.piece(Row(picked), PictureKey("bag.row") << name, [&](UiPainter& ui) { ... });
        page.touch("bag.row.3", Row(3));

    A piece is drawn once and copied until its key changes (PixelCanvas::paint has the rule: the key
    holds everything the drawing depends on; the player and the parts are in it already). Pieces drawn
    later lie over earlier ones.
*/
#ifndef UIPAGE_H
#define UIPAGE_H

#include <functional>
#include <vector>

#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QString>

#include "PixelCanvas.h"
#include "RomArt.h"
#include "UiPainter.h"
#include "UiRoom.h"

// What can be tapped or clicked on a screen, as it was last painted; window units. The screen keeps
// it, under the lock its paint and its input share
class UiTargets
{
public:
    // A finger needs 44 pixels of a 576 high window: a smaller target is felt that far around it
    static constexpr int Least = 84;   // grid pixels, on a page 1080 high (UiPage::finger: on this one)

    // What is under a finger at `at`: the target it is in, else the nearest it is near enough to; one that
    // lies in another (a list's button) goes before that, for as far as it is felt. Empty: none
    QString at(QPointF at) const;
    QRectF rect(const QString& name) const;   // where it is drawn; empty: it isn't there
    // Those a finger can't be sure of, because another one is too near or lies partly over it. For touch, so
    // with a phone's layout a screen's test wants none; a mouse is sure of any size, and the approved
    // pictures of a computer have some
    QStringList crowded() const;

    // A touch, the same for every screen: the screen passes on what it is told (Menu's press, drag, lift and
    // lost). A tap = lifted on the target it went down on; slid off it, it waits for the finger to come back.
    // A list that starts to follow the finger (MenuScroll) calls lost(): then it is no tap
    void press(QPointF at);
    void drag(QPointF at);
    QString lift(QPointF at);                 // what was tapped; empty: nothing
    void lost() { touched = false; down.clear(); under.clear(); }   // the touch was taken away: nothing is pressed, nothing stays held
    const QString& pressed() const { return under; }   // to draw it pressed: the one the finger would tap now
    bool slides = false;                      // a finger that slides takes what it is over then (a keyboard)

private:
    friend class UiPage;
    bool touched = false;
    QString down, under;   // where the finger went down; what it would tap now
    struct Target { QString name; QRectF drawn; };
    std::vector<Target> all;
    qreal least = 0;   // Least in window units
};

// Where a piece stays when the window is wider or higher than the design. On a page of fewer rows a piece at the
// Foot keeps its distance to the foot; the others count from the top, on high() rows
struct UiPlace
{
    enum Across { Left, Middle, Right } across = Middle;
    enum Down { Top, Centre, Foot } down = Centre;
};

class UiPage
{
public:
    static constexpr UiPlace Left{UiPlace::Left, UiPlace::Centre}, Middle{UiPlace::Middle, UiPlace::Centre}, Right{UiPlace::Right, UiPlace::Centre},
                             Top{UiPlace::Middle, UiPlace::Top}, Foot{UiPlace::Middle, UiPlace::Foot};   // (a corner: {UiPlace::Right, UiPlace::Foot})

    // room: where the screen may draw, and on how few rows (UiRoom.h; a menu page: c.room(UiPage::Low)); it asks high() then.
    // targets, keep: emptied and filled by touch() when this paint is the window's own. A screen is painted for
    // videos, screenshots and tests too, at other sizes: `keep` is what the screen's paint() was told
    // (MenuScreen's keep, AppView::keeps()), and without it the targets stay the window's (the page has its own then,
    // for ui_audit).
    UiPage(QPainter& p, const UiRoom& room, const RomArt& art, bool rosa, UiTargets& targets, bool keep) : UiPage(p, room, art, rosa, keep ? &targets : nullptr, true) {}
    // A picture nobody taps
    UiPage(QPainter& p, const UiRoom& room, const RomArt& art, bool rosa) : UiPage(p, room, art, rosa, nullptr, false) {}
    ~UiPage();   // (the tests' ui_audit hears of the targets)
    UiPage(const UiPage&) = delete;
    UiPage& operator=(const UiPage&) = delete;

    static constexpr int Low = 840;   // a room's `low`, for a page that fills the width: the widest phones' rows
    // The rows to lay the page out on: the design's 1080, on a phone from `low` up
    int high() const;
    bool onPhone() const { return room.phone; }
    // What a finger needs on this page, in its pixels: the same on the glass, so fewer where all is larger
    int finger() const;

    // The whole grid in the design's coordinates: it starts left of 0 on a wide window
    QRect all() const;
    // What shows of `window` round the grid too, in steps of `dot` (the game's pixels), whole ones: a band from edge to edge
    QRect seen(const QRectF& window, int dot) const;
    // A colour over the whole window, beyond `room` too (the map dimmed behind the page)
    void back(QRgb colour);
    // A colour from the window's left edge to its right, `high` from y on: what a page's bar goes on with past the design
    void band(int y, int high, QRgb colour, UiPlace place = Middle, QPointF shift = {});
    // shift: moved by so many grid pixels (a page sliding in); at rest it is 0, and only then sharp for sure
    void piece(const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw, UiPlace place = Middle, QPointF shift = {});
    void touch(const QString& name, const QRect& r, UiPlace place = Middle, QPointF shift = {});
    // Something in `r` moves by itself: only that is painted again meanwhile (MovingParts.h). It is drawn as a piece, with a shift
    void moves(const QRect& r, UiPlace place = Middle);
    QRectF toWindow(const QRect& r, UiPlace place = Middle) const;
    qreal unit() const;             // window units per grid pixel

private:
    UiPage(QPainter& p, const UiRoom& room, const RomArt& art, bool rosa, UiTargets* targets, bool tapped);
    QPoint move(UiPlace place) const;   // from the design's coordinates to the grid's
    QPainter& p;
    const UiRoom room;
    const RomArt& art;
    const bool rosa, tapped;
    UiTargets own;         // this paint's, when they aren't the window's
    UiTargets& targets;
    PixelCanvas canvas;
};

#endif
