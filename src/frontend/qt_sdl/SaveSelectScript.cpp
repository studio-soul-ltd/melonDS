#include "SaveSelectScript.h"

#ifdef IRON_RELEASE
void SaveSelectScript::Start(SaveSelect*) {}
#else
#include <cstdio>

#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QPainter>

#include "SaveSelect.h"
#include "SaveSelectLook.h"
#include "TextAudit.h"
#include "TouchControls.h"
#include "UiLook.h"

namespace
{
QJsonArray Json(const QRectF& r) { return {r.x(), r.y(), r.width(), r.height()}; }
}

void SaveSelectScript::Start(SaveSelect* screen)
{
    QFile file(qEnvironmentVariable("IRON_SAVE_SELECT_ACTS"));
    if (file.fileName().isEmpty()) return;
    if (!file.open(QIODevice::ReadOnly)) { fprintf(stderr, "Duotone save acts: can't read %s\n", qPrintable(file.fileName())); return; }
    screen->script = new SaveSelectScript(screen, QString::fromUtf8(file.readAll()).split('\n', Qt::SkipEmptyParts));
}

SaveSelectScript::SaveSelectScript(SaveSelect* screen, const QStringList& lines) : QObject(screen), s(screen), lines(lines)
{
    connect(&timer, &QTimer::timeout, this, [this]() { step(); });
    connect(s, &SaveSelect::chosen, this, [this](int slot) {
        timer.stop();
        fprintf(stderr, "Duotone save acts: plays %d\n", slot);
    });
    timer.start(16);
}

// One line, then two paints (the first may have begun before it) with nothing fading
void SaveSelectScript::step()
{
    pad = 0;
    s->update();
    const bool fades = s->uiAlpha != (s->uiHidden ? 0.f : 1.f);
    if (s->paints < waitedFor || fades) return;
    if (next > 0) fprintf(stderr, "Duotone save acts: %d %s\n", next, QJsonDocument(state()).toJson(QJsonDocument::Compact).constData());
    if (next == lines.size())
    {
        timer.stop();
        fprintf(stderr, "Duotone save acts: done\n");
        return;
    }
    waitedFor = s->paints + 2;
    pictured = {};
    perform(lines[next++].split(' ', Qt::SkipEmptyParts));
}

void SaveSelectScript::perform(const QStringList& w)
{
    const QString what = w[0], name = w.value(1);
    if (what == "tap")
    {
        const QRectF r = rectOf(name);
        const bool part = w.value(2) == "at";
        const QPointF at = part ? QPointF(r.left() + r.width() * w.value(3).toDouble() / 100, r.center().y()) : r.center();
        if (r.isEmpty()) fprintf(stderr, "Duotone save acts: nothing is called %s\n", qPrintable(name));
        mouse(QEvent::MouseButtonPress, at);
        mouse(QEvent::MouseButtonRelease, w.size() == 4 && !part ? QPointF(w[2].toDouble(), w[3].toDouble()) : at);
    }
    else if (what == "key")
        for (QEvent::Type type : {QEvent::KeyPress, QEvent::KeyRelease})
        {
            QKeyEvent e(type, QKeySequence(name)[0].key(), Qt::NoModifier);
            QCoreApplication::sendEvent(s, &e);
        }
    else if (what == "pad")
    {
        const QStringList Buttons = {"A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y"};
        pad = 1u << std::max(0, int(Buttons.indexOf(name)));   // (held until the next step: the screen reads its buttons as often)
        s->gamepad();
        pad = 0;
        s->gamepad();
    }
    else if (what == "look")
        UiLook::Switch(name == "new" ? QStringList(TouchControls::PhoneLayout() ? "saves:phone" : "saves") : QStringList());
    else if (what == "size")
    {
        QWidget* top = s->window();
        const QSize want(w.value(1).toInt(), w.value(2).toInt());
        top->resize(top->size() + want - s->size());
    }
    else if (what == "picture")
        picture(name, QSize(w.value(2).toInt(), w.value(3).toInt()), w.value(4, "1").toDouble());
    else fprintf(stderr, "Duotone save acts: what is \"%s\"?\n", qPrintable(what));
}

void SaveSelectScript::picture(const QString& file, QSize size, qreal density)
{
    if (!s->art) return;   // (today's only paints at the window's size)
    QImage img((QSizeF(size) * density).toSize(), QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(density);
    img.fill(Qt::black);
    QJsonArray texts, targets;
    {
        TextAudit audit(texts, targets);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        s->paintLook(p, size, 1, false);
    }
    pictured = {{"saved", img.save(file)}, {"texts", texts}, {"targets", targets}};
}

void SaveSelectScript::mouse(int type, QPointF at)
{
    const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    // (today's volume box is a widget of its own)
    QWidget* on = !s->art && s->volume->geometry().contains(at.toPoint()) ? s->volume : static_cast<QWidget*>(s);
    QMouseEvent e(QEvent::Type(type), on == s ? at : at - on->pos(), s->mapToGlobal(at), Qt::LeftButton, held, Qt::NoModifier);
    QCoreApplication::sendEvent(on, &e);
}

QRectF SaveSelectScript::rectOf(const QString& name) const
{
    if (s->art) return s->targets.rect(name);
    if (name == SaveNames::Play) return s->playRect;
    if (name == SaveNames::Keep) return s->keepRect;
    if (name == SaveNames::Delete || name == SaveNames::DeleteYes) return s->deleteRect;
    for (int i = 0; i < SaveSelect::Slots; i++) if (name == SaveNames::Slot(i)) return s->rowRect[i];
    return QRectF();
}

QJsonObject SaveSelectScript::state() const
{
    QJsonArray saves;
    for (const SaveInfo& save : s->saves) saves << (save.valid ? QString(save.name) : save.exists ? QString("file") : QString("empty"));
    QJsonObject places;
    for (const char* name : {SaveNames::Play, SaveNames::Delete, SaveNames::Keep, SaveNames::DeleteYes, SaveNames::Mute, SaveNames::Volume, SaveNames::Hide})
        if (const QRectF r = rectOf(name); !r.isEmpty()) places[name] = Json(r);
    for (int i = 0; i < SaveSelect::Slots; i++)
        if (const QRectF r = rectOf(SaveNames::Slot(i)); !r.isEmpty()) places[SaveNames::Slot(i)] = Json(r);
    QJsonObject o{{"picked", s->sel + 1}, {"asks", s->confirming}, {"on_delete", s->confirmDelete}, {"hidden", s->uiHidden}, {"plays", s->picked},
                  {"volume", s->masterVolume()}, {"notice", s->notice}, {"saves", saves}, {"places", places}, {"crowded", QJsonArray::fromStringList(s->targets.crowded())},
                  {"look", !s->art ? "today" : s->art->ours() ? "ours" : "game"}, {"volume_box", s->volume->isVisible()}};
    if (s->art) o["mistakes"] = s->art->report()["mistakes"];
    if (!pictured.isEmpty()) o["picture"] = pictured;
    return o;
}
#endif
