/*
    Duotone: a screen in the new look, piece by piece (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md has a worked example.

    A screen is laid out once, in the approved picture's 1920 x 1080 pixels. The window's grid may be wider
    or higher than that (PixelCanvas.h); a piece keeps to the side its screen says and stays in the
    middle up and down, so no screen works anything out for a window's shape.

        UiPage page(p, room, art, rosa, &targets);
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

// What can be tapped or clicked on a screen, as it was last painted; window units. The screen keeps
// it, under the lock its paint and its input share
class UiTargets
{
public:
    // A finger needs 44 pixels of a 576 high window: a smaller target is felt that far around it
    static constexpr int Least = 84;   // grid pixels (1080 high)

    // What is under a finger at `at`: the target it is in, else the nearest it is near enough to; one that
    // lies in another (a list's button) goes before that, for as far as it is felt. Empty: none
    QString at(QPointF at) const;
    QRectF rect(const QString& name) const;   // where it is drawn; empty: it isn't there
    // Those a finger can't be sure of, because another one is too near (tests: none, on every screen)
    QStringList crowded() const;

private:
    friend class UiPage;
    struct Target { QString name; QRectF drawn; };
    std::vector<Target> all;
    qreal least = 0;   // Least in window units
};

class UiPage
{
public:
    // Left, Middle, Right: across; in the middle up and down. Foot: in the middle, down at the grid's end
    enum Side { Left, Middle, Right, Foot };

    // room: where the screen may draw (the window; a phone's clear area), in the painter's units.
    // targets: emptied, then filled by touch()
    UiPage(QPainter& p, const QRectF& room, const RomArt& art, bool rosa, UiTargets* targets = nullptr);
    ~UiPage();   // (the tests' ui_audit hears of the targets)
    UiPage(const UiPage&) = delete;
    UiPage& operator=(const UiPage&) = delete;

    // The whole grid in the design's coordinates: it starts left of 0 on a wide window
    QRect all() const;
    // A colour over the whole window, beyond `room` too (the map dimmed behind the page)
    void back(QRgb colour);
    // shift: moved by so many grid pixels (a page sliding in); at rest it is 0, and only then sharp for sure
    void piece(const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw, Side side = Middle, QPointF shift = {});
    void touch(const QString& name, const QRect& r, Side side = Middle, QPointF shift = {});
    QRectF toWindow(const QRect& r, Side side = Middle) const;
    qreal unit() const;             // window units per grid pixel

private:
    QPoint move(Side side) const;   // from the design's coordinates to the grid's
    QPainter& p;
    const QRectF room;
    const RomArt& art;
    const bool rosa;
    UiTargets* targets;
    PixelCanvas canvas;
};

#endif
