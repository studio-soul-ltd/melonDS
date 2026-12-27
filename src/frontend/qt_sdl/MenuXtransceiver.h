/*
    Duotone: the Xtransceiver in the Duotone look (GPL-3.0, same as melonDS). Screen 92 on the menu
    framework (MenuScreens.h, docs/MENUS.md "The gadgets"), from mock-up B (build/mockups/B/
    xtransceiver.html).

    What the game's Xtransceiver does (overlay 259): the item opens a list of the people the save
    has registered (the contact block, save block 66 +0xB4: +8 + contact; 0 the Professor, 1 the
    rival, 2 Cheren, 3 Bianca, 4 Mom, 5 Curtis / Yancy; names = system text 393) and calls one: a
    call scene with the game's own talk (Cheren's type advice, Bianca's friendship check, the
    Professor's evolution notes ...). Its four-way video chat between players used DS wireless /
    Nintendo WFC and is gone. The story's own calls (script command CallXTransceiver, 8 scenes)
    run the same app.

    Ours: part 1 = the contacts with a Call button; Call hands over to the GAME'S call scene for
    that person (the game's side runs the game's own app in its "call now" mode: src/code/menu/
    gadget_screens.h; faces and talk on the top screen, what you can say on the touch screen, which is
    shown meanwhile) and this page comes back when the call ends. Part 2 = an incoming story
    call: a card with Answer, then the game's scene. The player-to-player chat is shown greyed
    with the reason (co-op's chat takes its place).

    The game's data (the mailbox's +0x40 block): +0 part (1 the item, 2 an incoming call), +1
    contacts, +2 times a call came back, +3 the contact last called, +4 GameData, +8 the player's
    info, +0xC the contact block, +0x14 u8 contacts[6] (0xFF unused), +0x1A u16 scene, +0x1C its
    second value. Commands: 90 Back, 92 Call (contact), 93 Game (the game's own list), 94 Answer.

    Its files: MenuXtransceiver.cpp (reading, input, the control port), MenuXtransceiverPaint.cpp (today's
    layout and painting) and MenuXtransceiverPage.cpp (the page in the new look: what it shows; its painting:
    MenuXtransceiverLook.h). This header is theirs alone.
*/
#ifndef MENUXTRANSCEIVER_H
#define MENUXTRANSCEIVER_H

#include <map>
#include <string>
#include <vector>

#include <QImage>

#include "MenuGadgets.h"
#include "MenuScroll.h"
#include "MenuXtransceiverLook.h"
#include "PanelStyle.h"

namespace XtransceiverScreen
{
using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace MenuGadgets;

struct Who { const char* name; const char* role; const char* about; const char* portrait; };

class MenuXtransceiver : public Menu
{
public:
    bool read(const MenuReader& r) override;
    void tick(MenuHost& host) override;
    void opened() override { padShown = false; sc.reset(); more.opened(); if (focus >= int(contacts.size())) focus = 0; onCall = true; }
    void pad(MenuHost& host, const MenuPad& pd) override;
    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override;
    void press(MenuHost& host, QPointF at) override;
    void drag(MenuHost& host, QPointF from, QPointF to) override;
    void lost(MenuHost& host) override;
    void lift(MenuHost& host, QPointF from, QPointF to) override;
    void wheel(MenuHost& host, int steps) override { if (duo) { sc.wheel(steps); host.redraw(); } }
    bool scrollStick(MenuHost& host, float y) override;   // the new look's
    bool animating() override { return duo && sc.moving(); }
    bool key(MenuHost& host, int qtKey, const QString&) override;
    void refused(int why) override { message = why == 90 ? QString("They can't be called now.") : QString("The game didn't take that (reason %1).").arg(why); }

    QJsonObject state() const override;
    // menu_act: {"act": "call", "contact": n}, {"act": "press", "item": "call" | "game" | "close" | "answer"}, {"act": "focus", "to": row}
    QString act(MenuHost& host, const QJsonObject& a) override;

private:
    Who who(int contact) const;
    // What can be tapped has a name, the same in both looks: the new one asks its targets, today's its rects.
    // tap() alone knows what a name does ("xtr.video": the new look only)
    bool newPainted() const { return !targets.rect("xtr.page").isEmpty(); }
    QString todayAt(QPointF at) const;
    void tap(MenuHost& host, const QString& name);

    // the new look (MenuXtransceiverPage.cpp), or null: today's. Its cursor stays in the list: A calls, Y is the
    // game's list
    static const RomArt* look(MenuHost& host);
    void paintLook(QPainter& p, const Canvas& c, const RomArt& art, MenuHost& host, bool keep);
    XtransceiverLook::View view() const;
    bool duo = false;                 // the new look is on, asked once a frame
    UiTargets targets;                // as last painted; empty with today's look
    MenuScroll sc;                    // the new look's list, on a page that doesn't show all of it
    UiScroll more;
    QRectF keptList;
    void showPicked();

    // today's look (MenuXtransceiverPaint.cpp)
    void paintToday(QPainter& p, const Canvas& c, MenuHost& host, bool keep);
    void paintIncoming(QPainter& p, const Canvas& c, MenuHost& host, bool keep);
    void drawFace(QPainter& p, const Canvas& c, MenuHost& host, const QRectF& box, const Who& w, bool big);
    QRectF listRect(const Canvas& c) const;
    QRectF cardRect(const Canvas& c) const;
    // 0 Call (Answer on an incoming call), 1 the game's list, 2 Close
    std::vector<QRectF> buttons(const Canvas& c) const;
    QRectF incomingRect(const Canvas& c) const;

    QString hint() const;
    void press(MenuHost& host, int i);

    int part = 1, runs = 0, scene = 0, focus = 0, zone = 0, button = 0, ticks = 0;
    bool rosa = false, padShown = false, changed = false, onCall = false;
    std::vector<int> contacts;
    QString message;
    std::map<std::string, QImage> faces;   // GUI thread
    Canvas lastCanvas = MakeCanvas(1024, 576, false);
    std::vector<QRectF> keptRows, keptButtons;
};
}  // namespace XtransceiverScreen

#endif
