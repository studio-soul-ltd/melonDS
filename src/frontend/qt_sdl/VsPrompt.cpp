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

void VsPrompt::paint(QPainter& p, const AppView& v)
{
    if (const RomArt* art = v.upright ? nullptr : UiLook::For(UiLook::Screen::Vs, v.phone)) { paintLook(p, v, *art); return; }
    if (v.keeps()) targets = {};
    const int winW = v.winW, winH = v.winH;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal u = std::max<qreal>(1.0, std::min(winW / 640.0, winH / 360.0));
    const QRectF card(winW / 2.0 - 190 * u, 14 * u, 380 * u, 92 * u);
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
    if (v.keeps()) { hits.accept = accept; hits.decline = decline; }
    p.restore();
}

void VsPrompt::paintLook(QPainter& p, const AppView& v, const RomArt& art)
{
    VsPromptLook::View view;
    view.name = ask.name;
    view.level50 = ask.level50;
    view.picked = answers.pointed();
    UiPage page(p, v.phone ? UiRoom::Phone(TouchControls::ContentArea(v.winW, v.winH, 0), UiPage::Low) : UiRoom(QRectF(0, 0, v.winW, v.winH)), art, v.game.rosa, targets, v.keeps());
    VsPromptLook::Paint(page, art, view);
    if (v.keeps()) footAt = page.toWindow(VsPromptLook::Window, UiPage::Top).bottom() / v.winH;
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
                       {"look", look}, {"picked", pointed < 0 ? "" : Names[pointed]}};
}

QString VsPrompt::act(const QJsonObject& args)
{
    if (args["act"].toString() != "stand_for") return QString("the VS prompt has no act '%1' (stand_for; control coop vs_answer answers it)").arg(args["act"].toString());
    answers.standFor(args["ms"].toInt(-1));
    return {};
}
