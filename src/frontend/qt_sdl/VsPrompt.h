/*
    Duotone: the partner's VS challenge on the field (GPL-3.0, same as melonDS). docs/COOP.md
    (Engine 5, VS battles), docs/MENUS.md "App screens in the shell".

    A card at the top of the field, "<name> wants a VS battle!" with Accept (green) and Decline
    (pink), until it's answered or the challenge goes (a minute). The co-op page has the same two
    rows (the controller's way) and hides this card while it's open.

    An App screen (AppScreen.h; Refactor 6b step 6; in the shell's list, AppShell::screens, just
    in front of the Settings page and Test battles: drawn bright and answerable over them, D8 b),
    owned by the App shell, which feeds it the challenge (set()) and hands it two small functions
    when it is made: "is the co-op page open?" (then the card is hidden and takes no tap) and
    "answer the challenge" (CoopSession::answerVs). Threads: set() on the emulator thread,
    paint() / press() / state() on the GUI thread, all with the shell's mutex held.
*/
#ifndef VSPROMPT_H
#define VSPROMPT_H

#include <functional>
#include <utility>

#include <QRect>

#include "AppScreen.h"

class VsPrompt : public AppScreen
{
public:
    // For C++ beginners: std::function<bool()> holds "something you can
    // call that returns a bool" (here a small lambda the shell writes), so this file needs to know
    // nothing about the co-op page or the co-op session.
    VsPrompt(AppShellHost& host, std::function<bool()> pageOpen, std::function<void(bool accept)> answer)
        : host(host), pageOpen(std::move(pageOpen)), answer(std::move(answer)) {}
    const char* name() const override { return "vs_prompt"; }

    // Emulator thread, every frame: the challenge waiting (shown = on the field). true = it changed
    bool set(bool shown, const QString& text);
    bool shown() const { return isShown; }
    // a point on Accept or Decline (window pixels; as last painted)
    bool hit(int x, int y) const { return isShown && (hits.accept.contains(x, y) || hits.decline.contains(x, y)); }

    // (the co-op page hides it; only over the field, never over a battle or Bianca's starter scene)
    bool visible() const override { return isShown && !pageOpen() && host.overField(); }
    bool wantsPoint(QPoint at) const override { return hit(at.x(), at.y()); }   // Accept or Decline
    // the card, top centre (a window paint records where Accept / Decline are)
    void paint(QPainter& p, const AppView& v) override;
    void beginPaint(const AppView&) override { hits = {}; }   // (set again as the card paints)
    void saveHits() override { savedHits = hits; }
    void restoreHits() override { hits = savedHits; }
    // a tap on Accept or Decline answers the challenge and hides the card
    bool press(QPoint at) override;
    // control port state.vs_prompt: shown, text, accept / decline rects
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    AppShellHost& host;
    // where Accept and Decline were painted: forgotten at every paint's start (the card is not
    // drawn in battle), the window's kept across a test's picture
    struct Hits { QRect accept, decline; } hits;
    std::function<bool()> pageOpen;
    std::function<void(bool)> answer;
    bool isShown = false;
    QString text;
    Hits savedHits;
};

#endif
