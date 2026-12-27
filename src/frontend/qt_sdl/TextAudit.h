/*
    Duotone: what the tests' ui_audit hears of the new look (GPL-3.0, same as melonDS).
    Duotone docs/UI_LOOK_BUILD.md. ui_audit (IronControl.cpp) lists every text the overlays write; a
    QPainter's own text it sees itself, but the new look's letters are pixels. So whoever draws letters
    as pictures says so here, and a page (UiPage) says what can be tapped on it. Nothing happens unless this
    thread is listening.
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
    // Listens on this thread while it exists: each text goes to `texts` as {"t", "r": [x, y, w, h], "px"}, each
    // target to `targets` as {"name", "r", "crowded"}
    TextAudit(QJsonArray& texts, QJsonArray& targets) { Now = this; this->texts = &texts; this->targets = &targets; }
    ~TextAudit() { Now = nullptr; }
    TextAudit(const TextAudit&) = delete;
    TextAudit& operator=(const TextAudit&) = delete;

    static bool Listening() { return Now; }
    // `text` was drawn in `r` (the painter's coordinates), its font `px` of them high
    static void Wrote(const QPainter& p, const QString& text, const QRectF& r, qreal px);
    // `name` can be tapped in `r`; crowded: a finger can't be sure of it (UiTargets::crowded)
    static void Target(const QPainter& p, const QString& name, const QRectF& r, bool crowded);
    // A page that is to be tapped (UiPage was given targets) listed none: no finding would be a pass that checked nothing
    static void NoTargets() { if (Now) Now->bare = true; }
    bool missedTargets() const { return bare; }

private:
    QJsonArray *texts, *targets;
    bool bare = false;
    static thread_local TextAudit* Now;
};

#endif
