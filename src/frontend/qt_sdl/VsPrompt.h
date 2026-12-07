/*
    Duotone: the partner's VS challenge on the field (GPL-3.0, same as melonDS). docs/COOP.md
    (Engine 5, VS battles), docs/MENUS.md "App screens in the shell".

    A card at the top of the field, "<name> wants a VS battle!" with Accept (green) and Decline
    (pink), until it's answered or the challenge goes (a minute). The co-op page has the same two
    rows (the controller's way) and hides this card while it's open.

    An App screen (Refactor 6, branch 2): its own file and state on the menu screens' interface,
    owned by the App shell (BattlePanel), which feeds it the challenge (set()) and carries out the
    answer (hit() / accepts() say which). Threads: set() on the emulator thread, paint() / hit() / state() on
    the GUI thread, all with the shell's mutex held.
*/
#ifndef VSPROMPT_H
#define VSPROMPT_H

#include <QRect>

#include "MenuScreens.h"

class VsPrompt : public MenuScreen
{
public:
    // Emulator thread, every frame: the challenge waiting (shown = on the field). true = it changed
    bool set(bool shown, const QString& text);
    bool shown() const { return isShown; }
    void hide() { isShown = false; }
    // a point on Accept or Decline (window pixels; as last painted)
    bool hit(int x, int y) const { return isShown && (hits.accept.contains(x, y) || hits.decline.contains(x, y)); }
    bool accepts(int x, int y) const { return hits.accept.contains(x, y); }
    // where Accept and Decline were painted (the shell keeps the window's across a test's picture)
    struct Hits { QRect accept, decline; } hits;

    bool read(const MenuReader&) override { return isShown; }
    void pad(MenuHost&, const MenuPad&) override {}   // (the co-op page is the controller's way)
    // the card, top centre (keep = record where Accept / Decline are)
    void paint(QPainter& p, const MenuStyle::Canvas& c, MenuHost& host, bool keep) override;
    void lift(MenuHost&, QPointF, QPointF) override {}
    // control port state.vs_prompt: shown, text, accept / decline rects
    QJsonObject state() const override;
    QString act(MenuHost& host, const QJsonObject& args) override;

private:
    bool isShown = false;
    QString text;
};

#endif
