#include "SaveSelectScript.h"

#ifdef IRON_RELEASE
void SaveSelectScript::Start(SaveSelect*) {}
#else
#include <cstdio>
#include <cstdlib>

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QWheelEvent>

#include "SaveSelect.h"
#include "SaveSelectLook.h"

void SaveSelectScript::Start(SaveSelect* screen)
{
    if (const auto lines = Lines("IRON_SAVE_SELECT_ACTS")) screen->script = new SaveSelectScript(screen, *lines);
}

SaveSelectScript::SaveSelectScript(SaveSelect* screen, const QStringList& lines) : PageScript(screen, "saves", lines), s(screen)
{
    connect(s, &SaveSelect::chosen, this, [this](int slot) { end(QString("plays %1").arg(slot)); });
    connect(&held, &QTimer::timeout, this, [this]() { letGo(); });
}

// (a question just asked or answered takes no tap yet: the next line waits until the page does)
bool SaveSelectScript::still() const
{
    return s->uiAlpha == (s->uiHidden ? 0.f : 1.f) && push == 0 && !(s->art && (s->list.moving() || s->keys.moves())) && !s->justTurned();
}
void SaveSelectScript::buttons() { s->gamepad(); }
void SaveSelectScript::takeLook() { s->chooseLook(); }

bool SaveSelectScript::also(const QStringList& w)
{
    const int by = w.value(1).toInt();
    if (w[0] == "stick")
    {
        push = float(by);
        held.start(16);
        return true;
    }
    if (w[0] == "copy")
    {
        const QString from = QString::fromStdString(s->saves[by - 1].path), to = QString::fromStdString(s->saves[w.value(2).toInt() - 1].path);
        if (!QFile::remove(to) || !QFile::copy(from, to)) fprintf(stderr, "%scan't copy %s\n", Said, qPrintable(from));
        return true;
    }
    if (w[0] != "wheel") return false;
    for (int i = 0; i < std::abs(by); i++)
    {
        const QPointF at = rectOf(SaveNames::Slot(s->sel)).center();
        QWheelEvent e(at, s->mapToGlobal(at), QPoint(), QPoint(0, by > 0 ? -120 : 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(s, &e);
    }
    return true;
}

void SaveSelectScript::letGo()
{
    if (push > 0 ? s->list.at() < s->list.maxTop() : s->list.at() > 0) return;
    push = 0;
    held.stop();
}

bool SaveSelectScript::paintNew(QPainter& p, QSize size)
{
    if (s->art) s->paintLook(p, size, 1, false);
    return s->art;
}

// (today's volume box is a widget of its own)
QWidget* SaveSelectScript::under(QPointF at) const
{
    if (!s->art && s->volume->geometry().contains(at.toPoint())) return s->volume;
    return s;
}

QRectF SaveSelectScript::rectOf(const QString& name) const
{
    if (name == "saves.above") return QRectF(0, 0, s->width(), 10);
    if (s->art && s->keys.isOpen())   // (nothing behind it can be tapped)
        return s->keys.rect(name == SaveNames::Keep ? "KEEP IT" : name == SaveNames::DeleteYes ? "DELETE" : name.startsWith("keys.") ? name.mid(5) : QString());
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
    if (!s->art) return o;
    o["mistakes"] = s->art->report()["mistakes"];
    o["word"] = s->word.word;
    o["typed"] = s->word.typed;
    o["written"] = s->word.written();
    o["keys"] = s->keys.isOpen();
    o["key"] = s->keys.state()["picked"];
    o["list"] = s->list.json();
    o["sign"] = s->more.state();
    return o;
}
#endif
