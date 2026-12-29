/*
    Duotone: the bar where a phone's camera is, in the new look (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md; the approved picture: the mock-ups' groupB/ask20-camerabar.html, version B.

    The paint alone. A phone held sideways has a band at one end that nothing may be read or tapped in: its
    camera is there. The bar fills it, with what the player's device says. CameraBar.h has the facts.
*/
#ifndef CAMERABARLOOK_H
#define CAMERABARLOOK_H

#include <optional>

#include <QSizeF>
#include <QString>

#include "UiPage.h"

struct CameraBarView
{
    QString clock;
    int battery = -1;         // percent; -1: the device doesn't say, so none is shown
    bool charging = false;
    bool coop = false;        // in a co-op room now
    QString with;             // ... with whom
    QString speed;            // fast forward is on: how fast ("4x", "MAX"). Empty: it is off

    bool low() const { return battery >= 0 && battery <= 20 && !charging; }
    bool operator==(const CameraBarView& o) const
    { return clock == o.clock && battery == o.battery && charging == o.charging && coop == o.coop && with == o.with && speed == o.speed; }
};

namespace CameraBarLook
{
struct Place { bool right = false; qreal wide = 0; };   // at which end of the window, how wide (window units)
// Where the bar goes in such a window whose camera needs so much at its ends, or nowhere: held upright, no
// camera at an end, or a band too narrow for the words
std::optional<Place> PlaceOf(QSizeF window, qreal left, qreal right);
// page: the whole window's, not only its clear area. Gives back the bar's place (window units)
QRectF Paint(UiPage& page, const CameraBarView& v, const Place& at);
}

#endif
