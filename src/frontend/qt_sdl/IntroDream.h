/*
    Duotone: Professor Juniper's talk as a dream (GPL-3.0, same as melonDS). Duotone docs
    EMULATOR_OVERLAYS.md "Juniper's dream"; Playwright's mockups of 2026-12-10 (card ub0etf90:
    "the look is perfect").

    The new game's intro after the prologue: Aspertia, the town the prologue just flew over, out
    of focus behind the professor, so the dream is of home. TextUI paints it on Juniper's own talk,
    on "I'd like to know your name" (the player alone) and behind the player's name card; Hugh's
    screens keep their red.

      the backdrop: the prologue's picture of the town (OpeningScreen::townPicture; without one, a
        dusk stand-in), cut to the window (zoomed 1.08), blurred at 180 rows, graded (less colour,
        less contrast, a blue-to-pink soft light, a violet screen), then live: bokeh discs on the
        picture's brightest lights (the street lamps) and eleven faint ones drifting, pixel dust
        motes rising, a pastel haze from the top and a soft dark vignette;
      Juniper: her own picture from the game's intro (PokeSprite::introProfessor), whole device
        pixels per DS pixel (~56 % of the height), feet at DS row 133, a pastel light behind her
        and a soft shadow; she slides up and fades in over 0.45 s while her wave plays once, then
        her idle loop;
      the way in: a pastel bloom that clears in 0.8 s (over the opening's last picture fading out,
        it reads as the focus pulling out); the way out: TextUI's scene fade whitens it.

    Everything is drawn on the painting thread with TextUI's mutex held (TextUI owns one).
    Rebuilt only when the window, its pixel ratio or the town picture changes: per paint two
    window-sized images and a few small ones are drawn (a phone paints in software).
*/
#ifndef INTRODREAM_H
#define INTRODREAM_H

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QRectF>
#include <vector>

#include "PokeSprite.h"

class IntroDream
{
public:
    // The town picture (null: none yet, the stand-in). The same picture again changes nothing.
    void setTown(const QImage& picture);
    bool hasTown() const { return !town.isNull(); }
    // Juniper's wave (played once on entry) and her idle loop (PokeSprite::introProfessor 2 / 0)
    void setProfessor(const PokeSprite::Anim& wave, const PokeSprite::Anim& idle);

    // The backdrop over the whole window; shownMs = how long the dream has been up (the bloom)
    void paintBackdrop(QPainter& p, int winW, int winH, long long shownMs, long long nowMs);
    // Juniper, shownMs into her entrance. Her rectangle as drawn (window pixels; empty: no
    // picture) and the device pixels per DS pixel in `scale`.
    QRectF paintProfessor(QPainter& p, int winW, int winH, long long shownMs, int& scale);

    // the dream's pastel (Duo::Pastel): the way out whitens to it
    static QColor Wash();

private:
    struct Disc { QPointF at; qreal r = 0; QColor colour; qreal alpha = 0; bool lamp = false; double period = 0, phase = 0; QImage sprite; };
    struct Mote { QPointF at; qreal size = 0; int alpha = 0; double speed = 0, phase = 0; };
    void rebuild(QSize device, qreal dpr, int winW, int winH);
    QImage gradeTown(int qW, int qH) const;                  // the blurred, graded town at qW x qH
    std::vector<QPointF> lights(const QImage& small) const;  // the brightest lights (fractions of the picture)

    QImage town;                  // the prologue's picture (implicitly shared)
    qint64 townKey = 0;           // its cacheKey (0: none)
    PokeSprite::Anim wave, idle;
    // built for `builtFor` (device pixels) and `builtTown`
    QSize builtFor;
    qreal builtDpr = 0;
    qint64 builtTown = -1;
    QImage base, overlay;         // the graded town; the haze + vignette over the bokeh
    std::vector<Disc> discs;
    std::vector<Mote> motes;
};

#endif
