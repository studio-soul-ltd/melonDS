/*
    Duotone: the run's toast: what a dungeon run has just brought, on the left of the map for a few seconds
    (GPL-3.0, same as melonDS). RunCard adds the lines and draws them; this has only the lines and their time.
    Nothing here knows the game or a window: tests/RunEventsTests.cpp.
*/
#ifndef RUNTOAST_H
#define RUNTOAST_H

#include <algorithm>

#include <QStringList>
#include <QtGlobal>

class RunToast
{
public:
    static constexpr qint64 FadeInMs = 180, FadeOutMs = 400;
    static constexpr qint64 StayMs = 3000, LineMs = 500;   // up for so long, and so much more for each line
    static constexpr int MostLines = 8;

    // `now`: the overlay clock's. Lines that come while others are up join them (the oldest go when there are too
    // many) and the time starts again.
    void add(const QStringList& said, qint64 now)
    {
        if (said.isEmpty()) return;
        if (!up(now)) { shown.clear(); cameAt = now; }
        shown << said;
        while (shown.size() > MostLines) shown.removeFirst();
        goesAt = now + StayMs + LineMs * shown.size();
    }
    bool up(qint64 now) const { return !shown.isEmpty() && now < goesAt + FadeOutMs; }
    // How much of it is to be seen, 0 to 1
    qreal alpha(qint64 now) const
    {
        if (!up(now)) return 0;
        return std::clamp<qreal>(std::min(qreal(now - cameAt) / FadeInMs, 1 - qreal(now - goesAt) / FadeOutMs), 0, 1);
    }
    const QStringList& lines() const { return shown; }

private:
    QStringList shown;
    qint64 cameAt = 0, goesAt = 0;
};

#endif
