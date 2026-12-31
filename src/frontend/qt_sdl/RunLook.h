/*
    Duotone: the run card and its badge in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_CARDS.md; the approved pictures: the mock-ups' groupB/ask11-run (the badge, one Roll, the
    payout), ask27-runnames (several Rolls: only the effects' names, the picked one's text in a box under them)
    and ask14-runfull-wait (a payout of which something waits).

    The paint alone: RunCard.cpp has the words and the input. What can be tapped goes to the page: "run.badge",
    "run.effect.0" and on, "run.ok".
*/
#ifndef RUNLOOK_H
#define RUNLOOK_H

#include <QString>
#include <QStringList>
#include <vector>

#include "UiPage.h"
#include "UiPrompts.h"

namespace RunLook
{
struct Effect
{
    QString list;         // "buff", "debuff", "neutral"
    QString name, text;
    int column = 0;       // its Roll's
};
struct Section
{
    QString head;         // empty: none
    QStringList lines;
    bool waits = false;   // of a payout: it isn't the player's yet
};
struct View
{
    QString title, note, more, ok;
    QStringList heads;    // a column of effects each; none: every effect is told in full
    std::vector<Effect> effects;
    std::vector<Section> sections;
    int picked = 0;       // with columns: whose text is shown
};

constexpr const char* BadgeTarget = "run.badge", *OkTarget = "run.ok";
QString EffectTarget(int n);

// The badge's rows on its page, from the top: in battle it stands between the menu button and the red "!" (both ask here)
constexpr int BadgeTop = 150, BadgeHigh = 63;
void PaintBadge(UiPage& page, const RomArt& art, const std::vector<Effect>& effects, const QString& word);
// What the run has just brought, a line each, under the badge's place on the map's page (RunToast.h has its time); returns
// where it is in the window
QRectF PaintToast(UiPage& page, const RomArt& art, const QStringList& lines);
// close: the button that closes it, shown on OK (a phone: nothing); gives back where the card is, window units
QRectF Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& close, bool rosa);

// The effect the cursor goes to from `picked`: up and down in its column, across to the same row of the next one
// that has effects (its last, if it is shorter); at an edge it stays
int Step(const std::vector<Effect>& effects, int picked, int dx, int dy);
// How many lines an effect's text takes on the card
int TextLines(const RomArt& art, const View& v, bool phone, int effect);
}

#endif
