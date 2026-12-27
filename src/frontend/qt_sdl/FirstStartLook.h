/*
    Duotone: the player's first start in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md;
    the approved pictures: the mock-ups' groupC/brand-pick, brand-pick-wrong, brand-working, brand-error.

    There is no game yet, so nothing on this page is from one: our font (RomArt::StandIn), and the ground, the box
    and the rows drawn in code. The paint alone; FirstStart.h does the work and takes the taps, by these names.
*/
#ifndef FIRSTSTARTLOOK_H
#define FIRSTSTARTLOOK_H

#include <QImage>
#include <QPainter>
#include <QRectF>
#include <QString>

#include "UiPage.h"
#include "UiPrompts.h"

namespace FirstStartNames
{
inline constexpr const char *Choose = "first.choose", *Retry = "first.retry";   // Retry: LOOK AGAIN, and TRY AGAIN
}

struct FirstStartView
{
    enum class Page { Works, Asks, Failed };
    Page page = Page::Works;
    QString step;            // Works: what it does now
    int progress = 0;        // ... 0 to 100
    QString error;           // Asks: what was wrong with the file they picked (empty: none yet); Failed: why
    QString folder;          // Asks: where the game can be copied to
    bool onRetry = false;    // Asks: the row that is picked
    QImage logo;             // null: its name in letters
};

namespace FirstStartLook
{
void Paint(QPainter& p, const QRectF& window, const FirstStartView& v, const UiPrompts& tips, UiTargets& targets, bool keep);
}

#endif
