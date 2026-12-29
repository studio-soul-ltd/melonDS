#include "PageScript.h"

#ifndef IRON_RELEASE
#include <cstdio>

#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>

#include "TextAudit.h"
#include "TouchControls.h"
#include "UiLook.h"

PageScript::PageScript(QWidget* page, const char* look, const QStringList& lines) : QObject(page), page(page), look(look), lines(lines)
{
    connect(&timer, &QTimer::timeout, this, [this]() { step(); });
    timer.start(16);
}

std::optional<QStringList> PageScript::Lines(const char* variable)
{
    QFile file(qEnvironmentVariable(variable));
    if (file.fileName().isEmpty()) return std::nullopt;
    if (!file.open(QIODevice::ReadOnly))
    {
        fprintf(stderr, "%scan't read %s\n", Said, qPrintable(file.fileName()));
        return std::nullopt;
    }
    return QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts);
}

void PageScript::end(const QString& how)
{
    timer.stop();
    fprintf(stderr, "%s%s\n", Said, qPrintable(how));
}

// One line, then two paints (the first may have begun before it) of the page once it is still
void PageScript::step()
{
    pad = 0;
    page->update();
    if (!still()) waitedFor = paints + 2;
    if (paints < waitedFor) return;
    if (next > 0)
    {
        QJsonObject now = state();
        if (!pictured.isEmpty()) now["picture"] = pictured;
        fprintf(stderr, "%s%d %s\n", Said, next, QJsonDocument(now).toJson(QJsonDocument::Compact).constData());
    }
    if (next == lines.size()) { end("done"); return; }
    waitedFor = paints + 2;
    pictured = {};
    perform(lines[next++].split(' ', Qt::SkipEmptyParts));
}

QRectF PageScript::found(const QString& name) const
{
    const QRectF r = rectOf(name);
    if (r.isEmpty()) fprintf(stderr, "%snothing is called %s\n", Said, qPrintable(name));
    return r;
}

QPointF PageScript::place(const QString& name, double percent) const
{
    const QRectF r = found(name);
    return {r.left() + r.width() * percent / 100, r.center().y()};
}

void PageScript::perform(const QStringList& w)
{
    const QString what = w[0], name = w.value(1);
    const bool part = w.value(2) == "at";
    if (what == "tap")
    {
        const QPointF at = place(name, part ? w.value(3).toDouble() : 50);
        mouse(QEvent::MouseButtonPress, at);
        mouse(QEvent::MouseButtonRelease, w.size() == 4 && !part ? QPointF(w[2].toDouble(), w[3].toDouble()) : at);
    }
    else if (what == "twice")
    {
        const QPointF at = place(name, part ? w.value(3).toDouble() : 50);
        tap(at);
        page->repaint();
        tap(at);
    }
    else if (what == "down") mouse(QEvent::MouseButtonPress, finger = found(name).center());
    else if (what == "up") mouse(QEvent::MouseButtonRelease, w.size() == 3 ? QPointF(w[1].toDouble(), w[2].toDouble()) : finger);
    else if (what == "drag")
    {
        const QRectF r = found(name);
        const QPointF from = r.center(), by(w.value(2).toDouble(), w.value(3).toDouble());
        constexpr int Steps = 6;
        mouse(QEvent::MouseButtonPress, from);
        for (int i = 1; i <= Steps; i++) mouse(QEvent::MouseMove, from + by * i / Steps);
        mouse(QEvent::MouseButtonRelease, from + by);
    }
    else if (what == "key")
        for (QEvent::Type type : {QEvent::KeyPress, QEvent::KeyRelease})
        {
            QKeyEvent e(type, QKeySequence(name)[0].key(), Qt::NoModifier);
            QCoreApplication::sendEvent(page, &e);
        }
    else if (what == "type")
        for (QChar c : w.mid(1).join(' '))
            for (QEvent::Type type : {QEvent::KeyPress, QEvent::KeyRelease})
            {
                QKeyEvent e(type, c.toUpper().unicode(), c.isUpper() ? Qt::ShiftModifier : Qt::NoModifier, QString(c));
                QCoreApplication::sendEvent(page, &e);
            }
    else if (what == "hold")
    {
        auto send = [&](QEvent::Type type, bool again) {
            QKeyEvent e(type, QKeySequence(name)[0].key(), Qt::NoModifier, QString(), again);
            QCoreApplication::sendEvent(page, &e);
        };
        send(QEvent::KeyPress, false);
        page->repaint();
        for (int i = 0; i < 3; i++) send(QEvent::KeyPress, true);
        send(QEvent::KeyRelease, false);
    }
    else if (what == "pad")
    {
        const QStringList Buttons = {"A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y"};
        const int button = int(Buttons.indexOf(name));
        if (button < 0) { fprintf(stderr, "%sno button is called \"%s\"\n", Said, qPrintable(name)); return; }
        pad = 1u << button;   // (held until the next step: the page reads its buttons as often)
        buttons();
        pad = 0;
        buttons();
    }
    else if (what == "look")
    {
        UiLook::Switch(name == "new" ? QStringList(TouchControls::PhoneLayout() ? look + ":phone" : look) : QStringList());
        takeLook();   // (by itself it asks once in a while, perhaps after the two paints)
    }
    else if (what == "size")
    {
        QWidget* top = page->window();
        const QSize want(w.value(1).toInt(), w.value(2).toInt());
        top->resize(top->size() + want - page->size());
    }
    else if (what == "picture")
        picture(name, QSize(w.value(2).toInt(), w.value(3).toInt()), w.value(4, "1").toDouble());
    else if (!also(w)) fprintf(stderr, "%swhat is \"%s\"?\n", Said, qPrintable(what));
}

void PageScript::tap(QPointF at)
{
    mouse(QEvent::MouseButtonPress, at);
    mouse(QEvent::MouseButtonRelease, at);
}

void PageScript::picture(const QString& file, QSize size, qreal density)
{
    QImage img((QSizeF(size) * density).toSize(), QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(density);
    img.fill(Qt::black);
    QJsonArray texts, targets;
    {
        TextAudit audit(texts, targets);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        if (!paintNew(p, size)) return;   // (today's only paints at the window's size)
    }
    pictured = {{"saved", img.save(file)}, {"texts", texts}, {"targets", targets}};
}

void PageScript::mouse(QEvent::Type type, QPointF at)
{
    const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QWidget* on = under(at);
    QMouseEvent e(type, on == page ? at : at - on->pos(), page->mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
    QCoreApplication::sendEvent(on, &e);
}
#endif
