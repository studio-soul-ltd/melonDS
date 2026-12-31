/*
    Duotone: the partner's VS challenge on the field (GPL-3.0, same as melonDS). VsPrompt.h.
*/
#include "VsPrompt.h"

#include <algorithm>

#include <QJsonArray>

#include "PanelStyle.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "VsPromptLook.h"

namespace
{
// today's words, and what state says in both looks
QString Text(const VsPrompt::Ask& a) { return QString("%1 wants a VS battle%2!").arg(a.name, a.level50 ? " (Lv. 50)" : ""); }
VsAnswers::Answer Named(const QString& target) { return target == "vs.accept" ? VsAnswers::Accept : target == "vs.decline" ? VsAnswers::Decline : VsAnswers::None; }
}

bool VsPrompt::set(bool show, const Ask& a, bool free)
{
    const bool changed = show != isShown || a.name != ask.name || a.level50 != ask.level50;
    if (show && !isShown) targets = {};   // (nothing answers a question that hasn't been drawn yet)
    isShown = show;
    ask = a;
    const int pointed = answers.pointed();
    answers.now(visible() && newPainted(), free, a.number);
    return changed || pointed != answers.pointed();
}

// u: today's card's unit, 1 in a window of 640 x 360
static qreal UnitIn(const AppView& v) { return std::max<qreal>(1.0, std::min(v.winW / 640.0, v.winH / 360.0)); }

qreal VsPrompt::lowerBy(qreal top, const QPainter& p, const AppView& v) const
{
    const qreal foot = taken(v, PanelStyle::DeviceScale(p));
    return foot > 0 ? std::max<qreal>(0, foot + 4 * UnitIn(v) - top) : 0;
}

void VsPrompt::paint(QPainter& p, const AppView& v)
{
    if (const RomArt* art = sideways.at(QSizeF(v.winW, v.winH), v.phone, v.keeps())) { paintLook(p, v, *art); return; }
    if (v.keeps()) targets = {};
    const int winW = v.winW;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal u = UnitIn(v);
    const QRectF card(winW / 2.0 - 190 * u, 14 * u + lowerBy(14 * u, p, v), 380 * u, 92 * u);
    PanelStyle::DuoCard(p, card, 10 * u);
    QFont f = p.font();
    PanelStyle::SetGameFont(f, int(16 * u));
    p.setFont(f);
    PanelStyle::OutlinedText(p, QRect(int(card.x()), int(card.y() + 10 * u), int(card.width()), int(26 * u)), Qt::AlignCenter,
                             Text(ask), PanelStyle::Duo::Text);
    const QRect accept(int(card.x() + 30 * u), int(card.y() + 46 * u), int(150 * u), int(34 * u));
    const QRect decline(int(card.right() - 180 * u), int(card.y() + 46 * u), int(150 * u), int(34 * u));
    PanelStyle::GameButton(p, accept, PanelStyle::Duo::Green, 8 * u);
    PanelStyle::GameButton(p, decline, PanelStyle::Duo::Pink, 8 * u);
    PanelStyle::OutlinedText(p, accept, Qt::AlignCenter, "Accept", PanelStyle::Duo::Text);
    PanelStyle::OutlinedText(p, decline, Qt::AlignCenter, "Decline", PanelStyle::Duo::Text);
    if (v.keeps()) hits = {accept, decline, card};
    p.restore();
}

void VsPrompt::paintLook(QPainter& p, const AppView& v, const RomArt& art)
{
    VsPromptLook::View view;
    view.name = ask.name;
    view.level50 = ask.level50;
    view.picked = answers.pointed();
    UiRoom room = v.phone ? UiRoom::Phone(TouchControls::ContentArea(v.winW, v.winH, 0), UiPage::Low) : UiRoom(QRectF(0, 0, v.winW, v.winH));
    // (there is much free room under the answers: all of it moves, at its own size)
    const qreal top = UiPage(p, room, art, v.game.rosa).toWindow(VsPromptLook::Window, UiPage::Top).top();
    room.at.translate(0, lowerBy(top, p, v));
    UiPage page(p, room, art, v.game.rosa, targets, v.keeps());
    VsPromptLook::Paint(page, art, view);
    if (!v.keeps()) return;
    hits.at = page.toWindow(VsPromptLook::Window, UiPage::Top);
    footAt = hits.at.bottom() / v.winH;
}

VsAnswers::Answer VsPrompt::answerAt(QPoint at) const
{
    if (newPainted()) return Named(targets.at(at));
    return hits.accept.contains(at) ? VsAnswers::Accept : hits.decline.contains(at) ? VsAnswers::Decline : VsAnswers::None;
}

void VsPrompt::give(VsAnswers::Answer a)
{
    if (a == VsAnswers::None) return;
    answer(a == VsAnswers::Accept);
    isShown = false;
    answers.now(false, false);
    host.redraw();
}

bool VsPrompt::press(QPoint at)
{
    const VsAnswers::Answer on = answerAt(at);
    if (on == VsAnswers::None) return false;
    if (newPainted())
    {
        answers.fingerDown();
        targets.press(at);
    }
    else give(on);
    return true;
}

void VsPrompt::release(QPoint at, bool lost)
{
    if (lost || !visible()) { targets.lost(); return; }   // (it went while the finger was down)
    give(answers.lifted(Named(targets.lift(at))));
}

bool VsPrompt::buttons(const AppFrame&, melonDS::u32& mask, const AppButtons& b)
{
    if (!visible() || !answers.takesButtons()) return false;
    mask |= DsButton::All;   // (the player stands still meanwhile)
    const int pointed = answers.pointed();
    if (b.pressed & DsButton::Up) answers.point(VsAnswers::Accept);
    if (b.pressed & DsButton::Down) answers.point(VsAnswers::Decline);
    if (b.pressed & DsButton::B) give(answers.b());
    else if (b.pressed & DsButton::A) give(answers.a());
    if (answers.pointed() != pointed) host.redraw();
    return true;
}

bool VsPrompt::key(int qtKey, const QString&)
{
    if (!answers.takesButtons()) return false;
    const bool enter = qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter;
    if (!enter && qtKey != Qt::Key_Escape) return false;
    give(enter ? answers.a() : answers.b());
    return true;
}

QJsonObject VsPrompt::state() const
{
    auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    const bool look = newPainted();
    static constexpr const char* Names[] = {"accept", "decline"};
    const int pointed = answers.pointed();
    return QJsonObject{{"shown", isShown}, {"text", Text(ask)},
                       {"accept", rect(look ? targets.rect("vs.accept").toRect() : hits.accept)},
                       {"decline", rect(look ? targets.rect("vs.decline").toRect() : hits.decline)},
                       {"at", QJsonArray{hits.at.x(), hits.at.y(), hits.at.width(), hits.at.height()}},
                       {"look", look}, {"picked", pointed < 0 ? "" : Names[pointed]}};
}

QString VsPrompt::act(const QJsonObject& args)
{
    if (args["act"].toString() != "stand_for") return QString("the VS prompt has no act '%1' (stand_for; control coop vs_answer answers it)").arg(args["act"].toString());
    answers.standFor(args["ms"].toInt(-1));
    return {};
}
