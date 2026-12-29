/*
    Duotone: a place's name, a dungeon's title, the season card and the partner's message in the new look
    (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_CARDS.md; the approved pictures: the mock-ups'
    groupB/ask10-places and ask18-season.

    The paint alone: PlaceBanner.cpp says what there is to tell, how far it has faded in and what of it can be tapped.
    On a computer a place stands low and a dungeon high, both on a dark band across the window; on a phone
    both stand high, under the L, R and TOUCH buttons and over the player's head.
*/
#ifndef PLACELOOK_H
#define PLACELOOK_H

#include <functional>

#include <QPainter>
#include <QRectF>
#include <QString>
#include <QStringList>

#include "KeyBindings.h"
#include "UiPage.h"

namespace PlaceLook
{
using Hint = std::function<KeyBindings::Hint(int action)>;   // what to press for an action; a phone: nothing

enum class Tone { Land, Town, Sea };

// What stands at a place's right end: the season, or the weather there that hides it
struct Sky
{
    int season = 0;    // 0 spring .. 3 winter
    QString weather;   // "Sandstorm"; empty: the season
};

struct Place
{
    QString name, kind;   // "Route 20", "Route" (empty: no chip)
    Tone tone = Tone::Land;
    Sky sky;
    int fresh = 0;        // Pokemon not seen anywhere before
    QStringList stats;    // "Seen 7 of 12", "Caught 3"
};

struct Dungeon
{
    QString name;
    bool pink = false;    // the Rift Grotto; else the woods' green
    Sky sky;
    QStringList levels;   // "Wild Lv 15-18", "Strong Lv 25"
    int fresh = 0;
    QString partner;      // "Rosa is here"
};

struct Season
{
    int season = 0;
    qreal seconds = 0;    // since the card came: how far the leaves have fallen
    QRectF window;        // all of it, past a phone's clear area too
};

// Where things were drawn, window units
struct Drawn
{
    QRectF band, sky, dex;   // dex: what opens the Route Pokedex (a finger's size on a phone); empty: nothing to tell
    int bits = 0;            // leaves, petals, flakes, fireflies
};

// art: the page's own, to know how long the last line is without drawing it
Drawn PaintPlace(UiPage& page, const RomArt& art, const Place& v, const Hint& hint, bool rosa, QPointF shift = {});
Drawn PaintDungeon(UiPage& page, const Dungeon& v, bool rosa, QPointF shift = {});
// `p`: the page's painter. The bits aren't kept pictures: each moves on its own. opacity: the card's fade;
// shift moves the card alone
Drawn PaintSeason(QPainter& p, UiPage& page, const Season& v, const Hint& hint, QPointF shift = {});
// "Rosa -> Virbank City"; under: a phone's place or dungeon is up, so it stands below that
void PaintPartner(UiPage& page, const QString& name, const QString& place, bool rosa, bool under, QPointF shift = {});
}

#endif
