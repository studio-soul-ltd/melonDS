/*
    Duotone: the Pal Pad in the Duotone look (GPL-3.0, same as melonDS). Screen 91 on the menu
    framework (MenuScreens.h, docs/MENUS.md "The gadgets"), from mock-up B (build/mockups/B/
    pal-pad.html). The game's Pal Pad is the Friend Roster of Nintendo WFC (Friend Codes), which is
    gone; ours lists the people this save has played co-op with (MenuGadgets::Coop().partners: name,
    last played, sessions, battles together) and is a door to co-op: "Open Co-op" leaves for the
    map the game's own way and opens Duotone's co-op page there. The game's own Friend Roster
    (still in the save, unused) is one button away ("The game's Pal Pad").

    The game's side (src/code/menu/gadget_screens.h): the Pal Pad's proc is ours while this page is
    up (the map is closed, as under the game's Pal Pad). Its data (the mailbox's +0x40 block):
      +0 part (1), +4 GameData, +8 the player's info (+0 name, +0x10 u16 ID, +0x1D sex).
    Commands: 90 Back (to the Bag / the map, as the game's own Back), 91 Leave (close everything),
    93 Game (the game's own screen runs from here).

    Its files: MenuPalPad.cpp (reading, input, the control port), MenuPalPadPaint.cpp (today's layout and
    painting) and MenuPalPadPage.cpp (the page in the new look: what it shows; its painting:
    MenuPalPadLook.h). This header is theirs alone.
*/
#ifndef MENUPALPAD_H
#define MENUPALPAD_H

#include <vector>

#include "MenuGadgets.h"
#include "MenuPalPadLook.h"
#include "MenuScroll.h"
#include "PanelStyle.h"

namespace PalPadScreen
{
using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace MenuGadgets;

const int MaxRows = 4;

class MenuPalPad : public Menu
{
public:
    bool read(const MenuReader& r) override;
    void tick(MenuHost& host) override;
    void opened() override { focus = 0; sc.reset(); more.opened(); padShown = false; message.clear(); }
    void pad(MenuHost& host, const MenuPad& pd) override;
    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override;

    // the partners follow the finger (MenuScroll: docs/MENUS.md "Scrolling")
    void press(MenuHost& host, QPointF at) override;
    void drag(MenuHost& host, QPointF from, QPointF to) override;
    void lost(MenuHost& host) override;
    void wheel(MenuHost& host, int steps) override { sc.wheel(steps); host.redraw(); }
    bool scrollStick(MenuHost& host, float y) override;   // the new look's
    bool animating() override { return sc.moving(); }
    void lift(MenuHost& host, QPointF from, QPointF to) override;
    bool key(MenuHost& host, int qtKey, const QString&) override;
    void refused(int why) override { message = QString("The game didn't take that (reason %1).").arg(why); }

    QJsonObject state() const override;
    // menu_act: {"act": "press", "item": "coop" | "game" | "close"}
    QString act(MenuHost& host, const QJsonObject& a) override;

private:
    // What can be tapped has a name, the same in both looks: the new one asks its targets, today's its rects.
    // tap() alone knows what a name does ("palpad.partner.<n>": today's look only)
    bool newPainted() const { return !targets.rect("palpad.page").isEmpty(); }
    QString todayAt(QPointF at) const;
    void tap(MenuHost& host, const QString& name);
    void follow();                    // the focus moved in the list: it stays in sight

    // the new look (MenuPalPadPage.cpp), or null: today's
    static const RomArt* look(MenuHost& host);
    void paintLook(QPainter& p, const Canvas& c, const RomArt& art, MenuHost& host, bool keep);
    PalPadLook::View view() const;
    int listed() const;               // the partners it can show
    int places() const;               // the list's rows: empty ones too
    int pages() const;
    int page() const;                 // from 0
    int seen = PalPadLook::Seen;      // partners in sight, as last painted
    bool keys = true;                 // it is turned by its keys, not scrolled: no phone
    UiScroll more;
    void turn(int to);
    bool duo = false;                 // the new look is on, asked once a frame
    UiTargets targets;                // as last painted; empty with today's look

    // today's look (MenuPalPadPaint.cpp)
    void paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep);
    QRectF listRect(const Canvas& c) const;
    QRectF youRect(const Canvas& c) const;
    qreal rowHeight(const Canvas& c) const;
    // 0 Open Co-op, 1 the game's Pal Pad, 2 Close
    std::vector<QRectF> buttons(const Canvas& c) const;

    QString hint() const;
    void activate(MenuHost& host, int i);

    QString name, message;
    int id = 0, focus = 0, keptTop = 0;
    MenuScroll sc;   // the partners' scroll (rows)
    QRectF keptList;
    bool padShown = false, changed = false;
    CoopFacts coop;
    Canvas lastCanvas = MakeCanvas(1024, 576, false);
    std::vector<QRectF> keptRows, keptButtons;
};
}  // namespace PalPadScreen

#endif
