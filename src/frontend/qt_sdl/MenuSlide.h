/*
    Duotone: a value that eases from where it is to a new goal (GPL-3.0, same as melonDS): the X menu's list sliding in
    and out, the map moving for a menu (MenuScreens.h). In real time, and any thread may read it: what is drawn and
    what the game's camera is given agree at any emulation speed.
*/
#ifndef MENUSLIDE_H
#define MENUSLIDE_H

#include <algorithm>
#include <cmath>

#include <QDateTime>

class MenuSlide
{
public:
    qreal value() const
    {
        if (since == 0) return goal;
        const bool in = goal > from;
        const qreal t = std::clamp<qreal>((QDateTime::currentMSecsSinceEpoch() - since) / (in ? 320.0 : 260.0), 0, 1);
        const qreal eased = in ? 1 - std::pow(1 - t, 3) : (t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2);
        return from + (goal - from) * eased;
    }
    float to() const { return goal; }
    bool moving() const { return std::abs(value() - goal) > 0.001; }
    // true: it wasn't on its way there already
    bool go(float where)
    {
        if (where == goal) return false;
        from = float(value());
        goal = where;
        since = QDateTime::currentMSecsSinceEpoch();
        return true;
    }
    void rest() { *this = MenuSlide(); }   // at 0, at once

private:
    qint64 since = 0;
    float from = 0, goal = 0;
};

#endif
