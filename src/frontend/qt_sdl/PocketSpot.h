/*
    Duotone: where a stored Pokemon stands on the Pocket Dimension's island (GPL-3.0, same as
    melonDS). Piece 4b-4, Duotone ADR 0004 and docs/POCKET_DIMENSION.md "Plan: piece 4b-4": one
    type for the island's view (IslandView.h) and the PC page's store (MenuPCStore.h), as the store
    says a spot (engine/pocket's Spot: 1/16 tiles from the Place's north-west corner).
*/

#ifndef POCKETSPOT_H
#define POCKETSPOT_H

#include <QJsonArray>
#include <QtGlobal>
#include <cstdlib>

// A point of a Place's ground: its Place and the point; place -1: none
struct PlaceSpot
{
    int place = -1;
    int x = 0, z = 0;
    bool on() const { return place >= 0; }
    bool operator==(const PlaceSpot& o) const { return place == o.place && x == o.x && z == o.z; }
    // as the store's changes and the island's JSON say the point: [x, z]
    QJsonArray json() const { return QJsonArray{x, z}; }
    // the same Place, each way within `within` (1/16 tiles)
    bool near(const PlaceSpot& o, int within) const
    {
        return on() && o.on() && place == o.place && std::abs(x - o.x) <= within && std::abs(z - o.z) <= within;
    }
};

// A stored Pokemon (its member id) and where it stands (the island's automatic spots, remembered)
struct SpotOf
{
    quint32 id = 0;
    PlaceSpot spot;
};

#endif
