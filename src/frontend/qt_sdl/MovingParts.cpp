#include "MovingParts.h"

#include <atomic>

#include <QDateTime>

namespace
{
constexpr qint64 Lately = 250;      // ms
std::atomic<qint64> g_noted{0};     // when one was drawn last, any window's

struct Record { const QPaintDevice* target = nullptr; QRect rect; bool unknown = false; };
thread_local Record t_record;       // (no target: not recording)
}

void MovingParts::Note(QPainter& p, const QRectF& r)
{
    g_noted = QDateTime::currentMSecsSinceEpoch();
    if (!t_record.target) return;
    if (p.device() != t_record.target) t_record.unknown = true;   // (a layer put on later: its place isn't known here)
    else t_record.rect |= p.worldTransform().mapRect(r).toAlignedRect().adjusted(-2, -2, 2, 2);   // (2: antialiasing)
}

bool MovingParts::Any() { return QDateTime::currentMSecsSinceEpoch() - g_noted < Lately; }

void MovingParts::RecordBegin(const QPaintDevice* target) { t_record = Record{target, QRect(), false}; }

QRect MovingParts::RecordEnd()
{
    const QRect r = t_record.unknown ? QRect() : t_record.rect;
    t_record = Record();
    return r;
}
