/*
    Duotone: the partner's VS challenge on the field (GPL-3.0, same as melonDS). docs/COOP.md
    (Engine 5, VS battles), docs/MENUS.md "App screens in the shell".

    A card at the top of the field, "<name> wants a VS battle!" with Accept (green) and Decline
    (pink), until it's answered or the challenge goes (a minute). The co-op page has the same two
    rows (the controller's way) and hides this card while it's open.

    An App screen (AppScreen.h; Refactor 6b step 6; in the shell's list, AppShell::screens, just
    in front of the Settings page and Test battles: drawn bright and answerable over them, D8 b),
    owned by the App shell, which feeds it the challenge (set()) and hands it three small functions
    when it is made: "is the co-op page open?" (then the card is hidden and takes no tap),
    "answer the challenge" (CoopSession::answerVs) and "how far down is the top edge taken?" (the FPS
    counter's foot: both looks move down when they would touch it). Threads: set() on the emulator thread,
    paint() / press() / state() on the GUI thread, all with the shell's mutex held.

    The new look (VsPromptLook.h, UiLook "vs"; sideways only): the game's dark window with ACCEPT and DECLINE under it,
    and where the player stands free on the map its buttons too (VsAnswers.h). Today's card takes no buttons.
*/
#ifndef VSPROMPT_H
#define VSPROMPT_H

#include <functional>
#include <utility>

#include <QRect>

#include "AppScreen.h"
#include "UiLook.h"
#include "UiPage.h"
#include "VsAnswers.h"

class VsPrompt : public AppScreen
{
public:
    // For C++ beginners: std::function<bool()> holds "something you can
    // call that returns a bool" (here a small lambda the shell writes), so this file needs to know
    // nothing about the co-op page or the co-op session.
    // taken: window units, 0 = nothing is there; density: the painter's (PanelStyle::DeviceScale)
    using TopTaken = std::function<qreal(const AppView& v, qreal density)>;
    VsPrompt(AppShellHost& host, std::function<bool()> pageOpen, std::function<void(bool accept)> answer, TopTaken taken)
        : host(host), pageOpen(std::move(pageOpen)), answer(std::move(answer)), taken(std::move(taken)) {}
    const char* name() const override { return "vs_prompt"; }

    // The challenge: whose, everyone at Lv. 50 or as they are, and its number: another one is another question
    struct Ask { QString name; bool level50 = true; melonDS::u32 number = 0; };
    // Emulator thread, every frame: the challenge waiting (shown = on the field); free: the player stands free on the
    // map, no talk, no menu, no page. true = what is drawn changed
    bool set(bool shown, const Ask& ask, bool free);
    bool shown() const { return isShown; }
    // a point on Accept or Decline (window pixels; as last painted)
    bool hit(int x, int y) const { return isShown && answerAt(QPoint(x, y)) != VsAnswers::None; }
    // the new look has the buttons now (so the stick is the D-pad of a menu, and a phone's on-screen buttons are away)
    bool takesButtons() const { return answers.takesButtons(); }
    // where the new look's window ends, a part of the window's height; 0: it isn't shown (the co-op line keeps clear)
    qreal foot() const { return visible() && newPainted() ? footAt : 0; }

    // (the co-op page hides it; only over the field, never over a battle or Bianca's starter scene)
    bool visible() const override { return isShown && !pageOpen() && host.overField(); }
    bool wantsPoint(QPoint at) const override { return hit(at.x(), at.y()); }   // Accept or Decline
    // the card, top centre (a window paint records where Accept / Decline are)
    void paint(QPainter& p, const AppView& v) override;
    void beginPaint(const AppView&) override { hits = {}; }   // (set again as the card paints)
    void saveHits() override { savedHits = hits; }
    void restoreHits() override { hits = savedHits; }
    // a tap on Accept or Decline answers the challenge and hides the card (the new look: once it is lifted)
    bool press(QPoint at) override;
    void drag(QPoint at) override { targets.drag(at); }
    void release(QPoint at, bool lost) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;
    melonDS::u32 eatsButtons() const override { return DsButton::A | DsButton::B; }   // (no talk by the A that answers)
    bool key(int qtKey, const QString& text) override;   // Enter and Escape, as A and B
    bool hidesControls(const AppView& v) const override { return v.phone && takesButtons(); }
    // control port state.vs_prompt: shown, text, accept / decline rects, at (the card, or the new look's window); look (the new one), picked ("accept",
    // "decline", "": the buttons aren't its own)
    QJsonObject state() const override;
    // {"act": "stand_for", "ms"}: as if it had stood so long at every press (UiFreshGuard; -1: real time)
    QString act(const QJsonObject& args) override;

private:
    AppShellHost& host;
    // where Accept and Decline were painted, and the card or window they belong to: forgotten at every
    // paint's start (the card is not drawn in battle), the window's kept across a test's picture
    struct Hits { QRect accept, decline; QRectF at; } hits;
    std::function<bool()> pageOpen;
    std::function<void(bool)> answer;
    TopTaken taken;
    qreal lowerBy(qreal top, const QPainter& p, const AppView& v) const;   // so far down what starts there moves
    bool isShown = false;
    Ask ask;
    VsAnswers::Answer answerAt(QPoint at) const;
    void give(VsAnswers::Answer a);
    // the new look
    void paintLook(QPainter& p, const AppView& v, const RomArt& art);
    UiLook::Sideways sideways{UiLook::Screen::Vs};
    bool newPainted() const { return !targets.rect("vs.accept").isEmpty(); }
    VsAnswers answers;
    UiTargets targets;     // as last painted; empty with today's look
    qreal footAt = 0;
    Hits savedHits;
};

#endif
