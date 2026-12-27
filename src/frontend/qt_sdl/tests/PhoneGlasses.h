/*
    Duotone: the glasses the look tests paint a page on (GPL-3.0, like melonDS): a computer's windows, and phones from
    the widest, where a page has the fewest rows, to a tablet, where it has the design's 1080.
*/
#ifndef PHONEGLASSES_H
#define PHONEGLASSES_H

#include <string>
#include <vector>

#include <QSize>

#include "UiRoom.h"

struct Glass
{
    std::string name;
    QSize pixels;
    qreal density;
    UiRoom room;   // window units: the pixels by the density
    QRectF window() const { return QRectF(QPointF(), QSizeF(pixels) / density); }
};

// `low`: the page's own fewest rows. The first is the one its pictures are taken on
inline std::vector<Glass> PhoneGlasses(int low)
{
    return {{"a 2340 x 1080 phone", {2340, 1080}, 3, UiRoom::Phone(QRectF(54, 17.2, 702.9, 325.6), low)},   // (its clear area as measured: a cutout, round corners)
            {"a 21:9 phone", {2520, 1080}, 3, UiRoom::Phone(QRectF(0, 0, 840, 360), low)},
            {"a small phone", {1520, 720}, 2, UiRoom::Phone(QRectF(34, 8, 692, 344), low)},
            {"a 16:9 phone", {1920, 1080}, 3, UiRoom::Phone(QRectF(54, 17.2, 562.9, 325.6), low)},
            {"a tablet", {2048, 1536}, 2, UiRoom::Phone(QRectF(6, 6, 1012, 756), low)}};
}

inline Glass WindowGlass(QSize size) { return {std::to_string(size.width()) + " x " + std::to_string(size.height()), size, 1, QRectF(QPointF(), size)}; }

inline std::vector<Glass> AllGlasses(int low)
{
    std::vector<Glass> all = PhoneGlasses(low);
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)}) all.push_back(WindowGlass(size));
    return all;
}

#endif
