/*
    Duotone: what the tests' ui_audit hears of text drawn as pictures (GPL-3.0, same as melonDS).
    Duotone docs/UI_LOOK_BUILD.md. ui_audit (IronControl.cpp) lists every text the overlays write; a
    QPainter's own text it sees itself, but the new look's letters are pixels. So whoever draws letters
    as pictures says so here. Nothing happens unless this thread is listening.
*/
#ifndef TEXTAUDIT_H
#define TEXTAUDIT_H

#include <QJsonArray>
#include <QPainter>
#include <QRectF>
#include <QString>

class TextAudit
{
public:
    // Listens on this thread while it exists: each text goes to `texts` as {"t", "r": [x, y, w, h], "px"}
    explicit TextAudit(QJsonArray& texts) { Now = &texts; }
    ~TextAudit() { Now = nullptr; }
    TextAudit(const TextAudit&) = delete;
    TextAudit& operator=(const TextAudit&) = delete;

    static bool Listening() { return Now; }
    // `text` was drawn in `r` (the painter's coordinates), its font `px` of them high
    static void Wrote(const QPainter& p, const QString& text, const QRectF& r, qreal px);

private:
    static thread_local QJsonArray* Now;
};

#endif
