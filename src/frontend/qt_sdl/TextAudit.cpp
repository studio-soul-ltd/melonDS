#include "TextAudit.h"

#include <cmath>

#include <QJsonObject>
#include <QTransform>

thread_local QJsonArray* TextAudit::Now = nullptr;

void TextAudit::Wrote(const QPainter& p, const QString& text, const QRectF& r, qreal px)
{
    if (!Now || text.trimmed().isEmpty() || p.opacity() <= 0.02) return;
    const QRectF seen = p.hasClipping() ? r.intersected(p.clipBoundingRect()) : r;
    if (seen.isEmpty()) return;
    const QTransform t = p.worldTransform();
    const QRectF at = t.mapRect(seen);
    Now->append(QJsonObject{{"t", text.left(60)}, {"r", QJsonArray{at.x(), at.y(), at.width(), at.height()}},
                            {"px", px * std::sqrt(std::fabs(t.determinant()))}});
}
