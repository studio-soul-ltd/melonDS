#include "TextAudit.h"

#include <cmath>

#include <QJsonObject>
#include <QTransform>

thread_local TextAudit* TextAudit::Now = nullptr;

namespace
{
QJsonArray Rect(const QRectF& r) { return {r.x(), r.y(), r.width(), r.height()}; }
}

void TextAudit::Wrote(const QPainter& p, const QString& text, const QRectF& r, qreal px)
{
    if (!Now || text.trimmed().isEmpty() || p.opacity() <= 0.02) return;
    const QRectF seen = p.hasClipping() ? r.intersected(p.clipBoundingRect()) : r;
    if (seen.isEmpty()) return;
    const QTransform t = p.worldTransform();
    Now->texts->append(QJsonObject{{"t", text.left(60)}, {"r", Rect(t.mapRect(seen))}, {"px", px * std::sqrt(std::fabs(t.determinant()))}});
}

void TextAudit::Target(const QPainter& p, const QString& name, const QRectF& r, bool crowded)
{
    if (Now) Now->targets->append(QJsonObject{{"name", name}, {"r", Rect(p.worldTransform().mapRect(r))}, {"crowded", crowded}});
}
