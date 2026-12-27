/*
    Duotone: the Town Map in the new look, and choosing where to fly (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md "The Town Map"; the approved pictures: the mock-ups' groupA/townmap2.html, its kind B.

    The paint alone. MenuTownMap.cpp keeps the data, the input and the state and says here what to show. What can
    be tapped goes to the page, by the names MenuTownMapPage.h lists: "townmap.window" and in it "townmap.map" (which
    place, the page works out), "townmap.list", "townmap.wild" or "townmap.fly", "townmap.zoom", "townmap.close" and
    "townmap.back".
*/
#ifndef MENUTOWNMAPLOOK_H
#define MENUTOWNMAPLOOK_H

#include <vector>

#include <QImage>
#include <QString>
#include <QStringList>

#include "UiPage.h"
#include "UiPrompts.h"
#include "UnovaMapLook.h"

struct TownMapView
{
    struct Kind { bool seen = false, caught = false; QImage picture; };   // picture: null until it is read
    bool flying = false, closeUp = false;
    bool can = false;                     // the button does something at this place
    GameMapView map;
    bool rift = false;                    // today's Rift is on the map: the legend says what it looks like
    QString name, words;                  // the picked place's; no name: nothing is picked
    bool canFly = false;                  // ... and it can be flown to
    QStringList there;                    // what is there, a line each
    QString shaking;                      // how to see its shaking grass' Pokemon; empty: nothing hidden
    bool list = false;                    // the card shows these two instead of the wild Pokemon
    enum class Wild { None, Some, NotYet } wild = Wild::None;   // NotYet: the player hasn't been there
    std::vector<Kind> kinds;              // the first TownMapLook::Kinds of `all`
    int caught = 0, all = 0;
    QString youAre, been;                 // "You're on Route 19", "Been to 7 places"
    QString said;                         // on the bar: what is asked, or why something wasn't done
    bool lists() const { return !there.isEmpty() || !shaking.isEmpty(); }
};

namespace TownMapLook
{
constexpr int Kinds = 6;
// Where the page's parts stand. On 1080 rows the legend is under the map; on a phone's low page (UiPage::high) on a
// dark strip in the map's own frame. `map` is what can be seen of it, the strip left out
struct Places
{
    explicit Places(int high);
    bool low;
    QRect window, map, legend, card;
    int foot;                             // where the bar begins
    QSize seen(bool closeUp) const;       // how many of the map's pixels are in view
};
// Which of the map's pixels stands at the view's corner: the close-up's own rule (UnovaMap::closeUpAt), then moved as
// little as it takes until the picked place shows with all that stands on it. So near Unova's edge the view goes
// past it a little
QPoint ViewAt(const Places& at, bool closeUp, QPoint focus, QPoint picked, const QRectF& area);
void Paint(UiPage& page, const RomArt& art, const TownMapView& v, const UiPrompts& tips);
}

#endif
