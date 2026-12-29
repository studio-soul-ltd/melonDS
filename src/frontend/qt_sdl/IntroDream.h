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
        pixels per DS pixel (at most 55 % of the height: place), feet at DS row 133, a pastel
        light behind her and a soft shadow; she settles down from a little above and fades in over 0.45 s on her
        idle loop (she tosses her Poke Ball): down, where Hugh and the player rise (Playwright
        approved her motion in the video, 2026-12-10; to be confirmed with them);
      her Pokemon, as the game's intro sends it out (Playwright 2026-12-10: "She doesn't release a
        Pokemon when she sends her pokeball out"): she steps aside, throws (her sequence 2: the
        ball lands by her feet, on the window's left), the ball opens in a pastel
        burst with a faint flash of the whole dream, and the Pokemon (its battle front from the
        ROM, the same scale, its own light and shadow) grows out of it as a pastel silhouette,
        takes its colours and plays its loop; she holds her empty-handed pose (sequence 1) until
        it goes back into the ball (the reverse, shorter), then tosses her ball again and steps
        back to the middle. When: follow() reads it from the intro's own commands (Talk);
      the way in: a pastel bloom that clears in 0.8 s (over the opening's last picture fading out,
        it reads as the focus pulling out); the way out: TextUI's scene fade whitens it.

    Everything is drawn on the painting thread with TextUI's mutex held (TextUI owns one).
    Rebuilt only when the window, its pixel ratio or the town picture changes. Held while built:
    two window-sized images (the graded town, the haze + vignette) and the disc sprites, drawn
    each paint with a few small ones (a phone paints in software); release() drops them when the
    intro is over (TextUI: no intro or name screen and no fade), and the next paint rebuilds them.
*/
#ifndef INTRODREAM_H
#define INTRODREAM_H

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QRectF>
#include <optional>
#include <vector>

#include "PokeSprite.h"

class IntroDream
{
public:
    // The town picture (null: none yet, the stand-in). The same picture again changes nothing.
    void setTown(const QImage& picture);
    bool hasTown() const { return !town.isNull(); }
    // Juniper's throw, her empty-handed pose and her idle loop (PokeSprite::introProfessor 2 / 1 / 0)
    void setProfessor(const PokeSprite::Anim& throwing, const PokeSprite::Anim& pose, const PokeSprite::Anim& idle);
    // the Pokemon she sends out: its battle front's loop
    void setPokemon(const PokeSprite::Anim& loop) { pokemon = loop; }

    // the species she sends out: the game's intro makes its model 1 of it (overlay 294, command
    // 62 `23 [1, 573, x, y]`; Duotone tests/test_intro_edit.py pins the two together)
    static const int Pokemon = 573;

    // the address of the intro script's command n (overlay 294: 24-byte commands from 0x21A3FB4)
    static constexpr quint32 Command(int n) { return 0x21A3FB4 + 24 * n; }

    // Where her talk is: milliseconds since each moment began, -1 = not now
    struct Talk
    {
        long long shownMs = 0;   // her talk on screen (her entrance; the caller's)
        double aside = 0;        // 0 in the middle .. 1 stepped aside (for the Pokemon)
        long long throwMs = -1;  // her throw
        long long outMs = -1;    // the ball opened: the Pokemon out
        long long awayMs = -1;   // the Pokemon going back into the ball (out and posed long since)
    };
    // Where her talk is at `now` (ms), from the intro script's current command (overlay 294's
    // address; 0 = none): the moments' timers start as the game reaches them. Painting thread.
    Talk follow(quint32 cmd, long long now);

    // The backdrop over the whole window; shownMs = how long the dream has been up (the bloom)
    void paintBackdrop(QPainter& p, int winW, int winH, long long shownMs, long long nowMs);
    // A figure standing whole, one rule for Juniper, the player alone and Hugh (TextUI::paintRival;
    // re-review 2 S2): whole device pixels per DS pixel, the most that fit 55 % of the window's
    // height for a figure `figureH` DS pixels high; its feet on DS row 133 (above the message
    // box), or where standAbove puts them; its entrance over 0.45 s from shownMs, fading in as it
    // slides 0.06 of the height into place, from below (Slide::Up: Hugh, the player) or from above (Slide::Down: Juniper, see
    // paintProfessor). Each caller draws its own figure, light and shadow from it.
    enum class Slide { Up, Down };
    struct Placement
    {
        int k = 0;            // device pixels per DS pixel (0: no figure)
        qreal dpr = 1;        // the painter's device pixel ratio
        qreal feetY = 0;      // the feet's row (window pixels)
        qreal dy = 0;         // the entrance's offset now (window pixels; + = lower)
        double opacity = 1;   // the entrance's fade
        qreal size(qreal ds) const { return ds * k / dpr; }   // DS pixels -> window pixels
    };
    Placement place(const QPainter& p, int winH, int figureH, long long shownMs, Slide slide) const;
    // A message box whose top is higher than row 133's (the new look's on a phone): the figures stand
    // above it, shadow included. None: on row 133.
    void standAbove(std::optional<qreal> top) { boxTop = top; }
    static constexpr qreal ShadowBelow = 0.07;   // a figure's shadow reaches at most this much of its height below the feet

    // Juniper. Her rectangle as drawn (window pixels; empty: no picture) and the device pixels
    // per DS pixel in `scale`.
    QRectF paintProfessor(QPainter& p, int winW, int winH, const Talk& talk, int& scale);
    // A trainer's battle sprite frame standing whole in the middle as Hugh's does (the player
    // alone, 2026-12-10): place's rule, rising into place (Slide::Up) from shownMs, on the same
    // light and shadow as Juniper.
    // originX: its feet's x in the frame (DS pixels). Its rectangle as drawn and its scale.
    QRectF paintFigure(QPainter& p, int winW, int winH, const QImage& frame, int originX, long long shownMs, int& scale);
    // Her Pokemon (after paintProfessor), with the ball's burst and flash. Its rectangle as drawn
    // (empty: not out) and its scale.
    QRectF paintPokemon(QPainter& p, int winW, int winH, const Talk& talk, int& scale);

    // Frees the built images (the town picture and the figures stay): the dream is over
    void release();

    // the dream's pastel (Duo::Pastel): the way out whitens to it
    static QColor Wash();

private:
    struct Disc { QPointF at; qreal r = 0; QColor colour; qreal alpha = 0; bool lamp = false; double period = 0, phase = 0; QImage sprite; };
    struct Mote { QPointF at; qreal size = 0; int alpha = 0; double speed = 0, phase = 0; };
    void rebuild(QSize device, qreal dpr, int winW, int winH);
    static QImage gradeTown(QImage cut);                     // the town cut (TownCut), blurred and graded
    std::vector<QPointF> lights(const QImage& small) const;  // the brightest lights (fractions of the picture)
    // the two figures' layout: Juniper's placement (place, from her idle figure; her Pokemon at
    // her scale) and where each stands across (feet, window pixels)
    struct Stage { Placement at; qreal juniperX = 0, pokemonX = 0; };
    Stage stage(const QPainter& p, int winW, int winH, const Talk& talk) const;

    std::optional<qreal> boxTop;  // standAbove's, window pixels
    QImage town;                  // the prologue's picture (implicitly shared)
    qint64 townKey = 0;           // its cacheKey (0: none)
    PokeSprite::Anim throwing, pose, idle, pokemon;
    // follow(): since a moment began (now) or -1 while it isn't on
    struct Since
    {
        long long start = -1;
        long long ms(bool on, long long now)
        {
            if (!on) { start = -1; return -1; }
            if (start < 0) start = now;
            return now - start;
        }
    };
    Since asideSince, backSince, throwSince, outSince, awaySince;
    bool released = false;   // her Pokemon came out (its way back in is drawn only then)
    // built for `builtFor` (device pixels) and `builtTown`
    QSize builtFor;
    qreal builtDpr = 0;
    qint64 builtTown = -1;
    QImage base, overlay;         // the graded town; the haze + vignette over the bokeh
    // a figure's light and shadow, drawn once for its height (window pixels) and pixel ratio
    struct Ground { QImage img; qreal h = 0, dpr = 0; };
    Ground juniperGround, pokemonGround, figureGround;
    static void drawGround(QPainter& p, Ground& g, QPointF feet, qreal h, qreal dpr, qreal scale = 1);
    std::vector<Disc> discs;
    std::vector<Mote> motes;
};

#endif
