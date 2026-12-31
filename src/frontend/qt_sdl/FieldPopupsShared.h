/*
    Duotone: the field popups (GPL-3.0, same as melonDS). What FieldPopups.cpp and
    FieldPopupsPaint.cpp share, their times and fades; no one else includes it.
*/

#pragma once

#include <algorithm>
#include <chrono>

#include <QString>

namespace FieldPopupsShared
{
inline const int FadeInMs = 180, FadeOutMs = 220;
inline const int NoteMs = 5000, AppNoteMs = 9000;   // the Pocket Dimension's note, the app's own: this long once drawn, then it fades
inline const int NoteLineMs = 700;                   // ... and this much longer for each line it has more than one (a battle's finds)
inline int NoteTime(bool app, const QString& words) { return (app ? AppNoteMs : NoteMs) + NoteLineMs * int(words.count('\n')); }

// real time, for the tests' menu_ms only (the popups' animations run on the overlay clock: clock.nowMs())
inline qint64 RealMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline qreal Ease(qreal t) { t = std::clamp<qreal>(t, 0, 1); return 1 - (1 - t) * (1 - t) * (1 - t); }

// opacity for something that came at `start` and went at `end` (0 = still up)
inline qreal FadeAlpha(qint64 now, qint64 start, qint64 end)
{
    qreal a = Ease(qreal(now - start) / FadeInMs);
    if (end) a = std::min(a, 1 - qreal(now - end) / FadeOutMs);
    return std::clamp<qreal>(a, 0, 1);
}
}
