/*
    Duotone: what is written over the opening's 3D picture in the new look (GPL-3.0, same as melonDS): the title
    cards, the choice of a character and what skips it. Duotone docs/UI_LOOK_BUILD.md; the approved pictures: the
    mock-ups' groupC/opening-*.

    The paint alone; OpeningScreen.h keeps what shows and takes the taps, by these names. The light on the chosen
    one is the screen's too, and the ring at their feet lies in the 3D picture itself (OpeningView.h, Ask::ring).
*/
#ifndef OPENINGLOOK_H
#define OPENINGLOOK_H

#include <vector>

#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QString>

#include "OpeningView.h"
#include "UiPage.h"
#include "UiPrompts.h"

namespace OpeningNames
{
inline constexpr const char *Skip = "opening.skip", *Yes = "opening.yes", *No = "opening.no", *Boy = "opening.boy", *Girl = "opening.girl";
}

struct OpeningShown
{
    std::vector<Opening::Card> cards;
    QImage logo;                                    // the logo card's; null: its words instead
    // The choice. The two as they stand in the picture, in the painter's units: what is tapped
    struct Figure { Opening::Role who; QRectF at; };
    std::vector<Figure> figures;
    Opening::Role chosen = Opening::Role::None;     // the light is on them; once picked, the one who was
    QString name;                                   // ... what they are called
    enum class Says { Nothing, Pick, Ask } says = Says::Nothing;   // "Pick your character." / "Play as <name>?"
    bool yes = true;                                // Ask: the answer that is picked
    bool skip = false;                              // a phone's SKIP (it has no Start there)
};

namespace OpeningLook
{
void Paint(QPainter& p, const QRectF& room, const RomArt& art, const OpeningShown& v, const UiPrompts& tips, UiTargets& targets, bool keep);
}

#endif
