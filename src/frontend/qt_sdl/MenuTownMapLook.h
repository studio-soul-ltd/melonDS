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
#include <QPointF>
#include <QRectF>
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
    int foot;                             // where the bar begins
    QRect window, card, map, legend;
    QSize seen(bool closeUp) const;       // how many of the map's pixels are in view
};
// The map under a finger or the mouse: where they pulled it to. It moves both ways and stays where it is let go, so it
// is no list's (MenuScroll, PageScroll). Windows' units for the finger, the map's pixels for the view
class MapPull
{
public:
    void reset() { *this = MapPull(); }                          // the view follows the picked place again
    // box: where the map is drawn; shown: what of it. A map that is all in view can't be pulled
    void press(QPointF at, const QRectF& box, const QRect& shown);
    bool drag(QPointF at);                                       // true: it is pulled, so this is no tap
    bool lift(QPointF at) { const bool was = drag(at); letGo(); return was; }
    void letGo() { held = moved = false; }
    // A finger that ends this far from where it went down swiped: no tap, also where the map couldn't follow it
    static bool swiped(QPointF from, QPointF to, const QRectF& box);
    void tapped() { free = false; }                              // a place was picked by a tap: that one has to be in view
    bool holds(QSize seen) const { return pulled && shown.size() == seen; }   // (another size of the view: it was pulled in this one)
    bool anywhere() const { return free; }                       // the picked place may be out of view
    QPoint corner() const { return shown.topLeft(); }

private:
    static constexpr int Slop = 14;                              // the page's pixels, as PageScroll
    bool held = false, moved = false, pulled = false, free = false;
    QPointF from;
    qreal scale = 1, slop = 0;                                   // window units a pixel of the map; what a tap may move
    QRect start, shown;
};

// Which of the map's pixels stands at the view's corner: where it was pulled to, else the close-up's own rule
// (UnovaMap::closeUpAt); then moved as little as it takes until the picked place shows with all that stands on it. So
// near Unova's edge the view goes past it a little. Only while it is being looked round may that place be out of view
QPoint ViewAt(const Places& at, bool closeUp, QPoint focus, QPoint picked, const QRectF& area, const MapPull& pull = {});
void Paint(UiPage& page, const RomArt& art, const TownMapView& v, const UiPrompts& tips);
}

#endif
