/*
    Duotone: the Town Map in the new look, and choosing where to fly (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md "The Town Map"; the approved pictures: the mock-ups' groupA/townmap.html.

    The paint alone. MenuTownMap.cpp keeps the data, the input and the state and says here what to show. What can
    be tapped goes to the page, by the names MenuTownMapPage.h lists: "townmap.window" and in it "townmap.map" (which
    place, the page works out), "townmap.wild" or "townmap.fly", "townmap.zoom", "townmap.close" and "townmap.back".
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
    bool flying = false, closeUp = false;
    bool can = false;                     // the button does something at this place
    GameMapView map;
    bool dungeons = false, rift = false;  // today's Rift is on the map: the legend says what it looks like
    QString name, words;                  // the picked place's; no name: nothing is picked
    QStringList there;                    // what is there, short lines (more than fit: "+2" says so)
    QString shaking;                      // how to see its shaking grass' Pokemon; empty: nothing hidden
    enum class Wild { None, Some, NotYet } wild = Wild::None;   // NotYet: the player hasn't been there
    struct Kind { QImage picture; };      // null: not seen yet
    std::vector<Kind> kinds;              // the first TownMapLook::Kinds of them; `all` says there are more, as in the approved pictures
    int caught = 0, all = 0;
    QString youAre, been;                 // "You're on Route 19", "Been to 7 places"
    QString said;                         // on the bar: what is asked, or why something wasn't done
};

namespace TownMapLook
{
constexpr int Kinds = 6;
// On 1080 rows as approved. On a phone's low page (UiPage::high) all of the map still shows, a pixel of it 3 of ours, and
// the legend stands beside it; the lens is as high as there is room
struct Places
{
    explicit Places(int high);
    bool low;
    int up, down;                         // the head stands so much higher, what is at the foot too
    QRect window, map, lens;
};
void Paint(UiPage& page, const RomArt& art, const TownMapView& v, const UiPrompts& tips);
}

#endif
