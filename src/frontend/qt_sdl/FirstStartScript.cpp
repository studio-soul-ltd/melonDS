#include "FirstStartScript.h"

#ifdef IRON_RELEASE
void FirstStartScript::Start(FirstStart*) {}
QString FirstStartScript::pick() { return QString(); }
#else
#include <algorithm>

#include <QJsonArray>

#include "FirstStart.h"
#include "FirstStartLook.h"

namespace
{
constexpr const char* Pages[] = {"works", "asks", "failed"};   // FirstStartView::Page
QJsonArray Json(const QRectF& r) { return {r.x(), r.y(), r.width(), r.height()}; }
}

void FirstStartScript::Start(FirstStart* page)
{
    if (const auto lines = Lines("IRON_FIRST_START_ACTS")) page->script = new FirstStartScript(page, *lines);
}

FirstStartScript::FirstStartScript(FirstStart* page, const QStringList& lines) : PageScript(page, "firststart", lines), f(page)
{
    connect(f, &FirstStart::ready, this, [this]() { end("made"); });
}

QString FirstStartScript::pick()
{
    asked++;
    return file;
}

// It asks, or it failed, and that is what was painted last: the work's page has nothing to tap, and the work may
// end after its last paint
bool FirstStartScript::still() const
{
    return f->shown().state == -1 && !(rectOf(FirstStartNames::Choose).isEmpty() && rectOf(FirstStartNames::Retry).isEmpty());
}
void FirstStartScript::buttons() { f->gamepad(); }
void FirstStartScript::takeLook() { f->chooseLook(); }

QRectF FirstStartScript::rectOf(const QString& name) const
{
    if (f->newLook) return f->targets.rect(name);
    return name == FirstStartNames::Choose ? f->chooseRect : name == FirstStartNames::Retry ? f->retryRect : QRect();
}

QJsonObject FirstStartScript::state() const
{
    const FirstStart::Shown now = f->shown();
    QJsonObject places;
    for (const char* name : {FirstStartNames::Choose, FirstStartNames::Retry})
        if (const QRectF r = rectOf(name); !r.isEmpty()) places[name] = Json(r);
    return {{"page", now.state != -1 ? "works" : now.ask ? "asks" : "failed"}, {"error", now.error}, {"look", f->newLook ? "new" : "today"}, {"places", places},
            {"on", f->focusBtn == FirstStart::BtnRetry ? FirstStartNames::Retry : FirstStartNames::Choose}, {"asked", asked},
            {"crowded", QJsonArray::fromStringList(f->targets.crowded())}, {"mistakes", RomArt::StandIn().report()["mistakes"]}};
}

bool FirstStartScript::paintNew(QPainter& p, QSize size)
{
    if (!f->newLook) return false;
    FirstStart::Shown now = f->shown();
    if (!shows.isEmpty())
    {
        const int page = int(std::find(std::begin(Pages), std::end(Pages), shows[0]) - std::begin(Pages));
        const QString words = shows.mid(2).join(' ');
        now = {page == 0 ? 0 : -1, page == 1, words, words, shows.value(1).toInt()};
    }
    f->paintLook(p, size, now, false);
    return true;
}

bool FirstStartScript::also(const QStringList& w)
{
    if (w[0] == "pick") file = w.mid(1).join(' ');
    else if (w[0] == "shows") shows = w.mid(1);
    else return false;
    return true;
}
#endif
