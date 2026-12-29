/*
    Duotone: the Pal Pad (GPL-3.0, same as melonDS). What it is and how its files divide it:
    MenuPalPad.h. Here: reading, input, the control port.
*/
#include "MenuPalPad.h"

#include <QJsonArray>

namespace PalPadScreen
{
bool MenuPalPad::read(const MenuReader& r)
{
    if (!MenuGadgetsWanted() || r.d8(GadgetData::OffPart) != 1) return false;
    const u32 info = r.d32(GadgetData::OffPlayerInfo);
    if (!MenuReader::ram(info)) return false;
    const QString n = r.name(info);
    const int i = r.rd16(info + 0x10);
    if (n != name || i != id) { name = n; id = i; changed = true; }
    const CoopFacts f = MenuGadgets::Coop();
    if (f.partners.size() != coop.partners.size() || f.phase != coop.phase || f.peers != coop.peers) changed = true;
    coop = f;
    return true;
}

void MenuPalPad::pad(MenuHost& host, const MenuPad& pd)
{
    if (pd.b) { host.answer(CmdGadgetBack); return; }
    if (pd.x || pd.start) { host.answer(CmdGadgetBack); return; }
    const int n = int(coop.partners.size());
    if (duo && pages() > 1 && (pd.l || pd.r)) { padShown = true; focus = std::min(focus, n - 1); turn(page() + (pd.r ? 1 : -1)); host.redraw(); return; }
    if (pd.dx || pd.dy)
    {
        if (!padShown) padShown = true;
        else if (focus < n && pd.dy && !sc.staysVisible(focus)) { focus = std::clamp(sc.nearestVisible(focus), 0, n - 1); follow(); }   // (a drag left it out of view)
        else if (focus < n && pd.dy)   // the list: one row at a time, scrolling
        {
            if (pd.dy < 0 && focus > 0) focus--;
            else if (pd.dy > 0 && focus + 1 < n) focus++;
            else if (pd.dy > 0 && !duo) focus = n + 1;   // below the list: the game's Pal Pad (the new look has it beside)
            if (focus < n) follow();
        }
        else if (focus < n && pd.dx > 0) focus = n;   // -> Open Co-op
        else
        {
            // (the new look's where they were painted, and only those two: B is its way back)
            const std::vector<QRectF> R = duo ? std::vector<QRectF>(keptButtons.begin(), keptButtons.begin() + std::min<size_t>(2, keptButtons.size())) : buttons(lastCanvas);
            const int at = Navigate(R, focus - n, pd.dx, pd.dy);
            if (at != focus - n) focus = n + at;
            else if (n > 0 && (pd.dx < 0 || pd.dy < 0)) focus = std::min(n - 1, sc.visibleFirst());
        }
        host.redraw();
    }
    if (pd.a) { padShown = true; activate(host, focus); }
}

void MenuPalPad::follow()
{
    if (!duo || !keys) sc.show(focus);
    else if (!sc.visible(focus)) turn(focus / seen);
}

void MenuPalPad::paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    if (const RomArt* art = look(host)) { paintLook(p, c, *art, host, keep); return; }
    if (keep) targets = {};
    paintToday(p, c, host, keep);
}

void MenuPalPad::press(MenuHost& host, QPointF at)
{
    const bool list = sc.press(at, keptList, newPainted() ? more.grip() : MenuScroll::Bar());
    targets.press(at);
    if (list || newPainted()) host.redraw();
}

void MenuPalPad::drag(MenuHost& host, QPointF, QPointF to)
{
    targets.drag(to);
    if (!sc.drag(to)) return;
    targets.lost();   // (the list follows the finger now: no tap)
    host.redraw();
}

void MenuPalPad::lost(MenuHost& host)
{
    sc.letGo();
    targets.lost();
    host.redraw();
}

QString MenuPalPad::todayAt(QPointF at) const
{
    for (int i = 0; i < int(keptRows.size()); i++) if (keptRows[i].contains(at)) return QString("palpad.partner.%1").arg(keptTop + i);
    static constexpr const char* names[] = {"palpad.coop", "palpad.game", "palpad.close"};
    for (int i = 0; i < int(keptButtons.size()); i++) if (keptButtons[i].contains(at)) return names[i];
    return {};
}

void MenuPalPad::lift(MenuHost& host, QPointF from, QPointF to)
{
    const QString mine = targets.lift(to);
    if (sc.lift(to)) { host.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    if (newPainted()) { host.redraw(); tap(host, mine); return; }
    const QString name = todayAt(from);
    if (name == todayAt(to)) tap(host, name);
}

void MenuPalPad::tap(MenuHost& host, const QString& name)
{
    const int n = int(coop.partners.size()), number = name.section('.', -1).toInt();
    int to = -1;
    if (name.startsWith("palpad.partner.")) to = number;
    else if (name == "palpad.coop") to = n;
    else if (name == "palpad.game") to = n + 1;
    else if (name == "palpad.close" || name == "palpad.back") to = n + 2;
    else if (name.startsWith("palpad.key.")) { padShown = false; turn(number - 1); host.redraw(); return; }
    if (to < 0) return;
    padShown = false;
    focus = std::min(to, duo ? n + 1 : n + 2);   // (the new look's cross and arrow are never picked)
    activate(host, to);
}

bool MenuPalPad::key(MenuHost& host, int qtKey, const QString&)
{
    if (qtKey == Qt::Key_Escape) { host.answer(CmdGadgetBack); return true; }
    return false;
}

QJsonObject MenuPalPad::state() const
{
    QJsonArray partners;
    for (size_t i = 0; i < coop.partners.size(); i++)
    {
        const Partner& pt = coop.partners[i];
        QJsonObject o{{"name", pt.name}, {"last", double(pt.last)}, {"sessions", pt.sessions}, {"battles", pt.battles}};
        if (int(i) >= keptTop && int(i) - keptTop < int(keptRows.size())) o["rect"] = RectJson(keptRows[i - keptTop]);
        partners.append(o);
    }
    QJsonObject o{{"name", name}, {"id", id}, {"partners", partners}, {"focus", focus}, {"pad_shown", padShown}, {"message", message},
                  {"coop_phase", coop.phase}, {"scroller", sc.json()}, {"scroll_list", RectJson(keptList)}};
    if (newPainted())
    {
        QJsonArray pageKeys;
        for (int i = 0; i < PalPadLook::MostPages; i++) pageKeys.append(RectJson(targets.rect(QString("palpad.key.%1").arg(i + 1))));
        o["sign"] = more.state();
        o["page"] = page() + 1;
        o["pages"] = pages();
        o["page_keys"] = pageKeys;
        o["back"] = RectJson(targets.rect("palpad.back"));
        o["pressed"] = targets.pressed();
    }
    static const char* keys[3] = {"coop", "game", "close"};
    for (int i = 0; i < 3 && i < int(keptButtons.size()); i++) o[keys[i]] = RectJson(keptButtons[i]);
    return o;
}

QString MenuPalPad::act(MenuHost& host, const QJsonObject& a)
{
    if (a["act"].toString() != "press") return "unknown act (press)";
    const QString item = a["item"].toString();
    const int n = int(coop.partners.size());
    const int i = item == "coop" ? 0 : item == "game" ? 1 : item == "close" ? 2 : -1;
    if (i < 0) return "no such item (coop, game, close)";
    activate(host, n + i);
    return {};
}

QString MenuPalPad::hint() const
{
    if (!message.isEmpty()) return message;
    const int n = int(coop.partners.size());
    if (padShown && focus < n) return QString("%1: %2 co-op session%3, %4 battle%5 together.").arg(coop.partners[focus].name)
        .arg(coop.partners[focus].sessions).arg(coop.partners[focus].sessions == 1 ? "" : "s")
        .arg(coop.partners[focus].battles).arg(coop.partners[focus].battles == 1 ? "" : "s");
    if (padShown && focus == n + 1) return "The game's own Pal Pad: its Friend Roster and Friend Codes.";
    if (padShown && focus == n + 2) return "Back.";
    if (padShown && focus == n) return "Co-op: host on this Wi-Fi, join a game nearby, or use a room code.";
    return "People you've played with.";
}

void MenuPalPad::activate(MenuHost& host, int i)
{
    const int n = int(coop.partners.size());
    message.clear();
    if (i < n) { host.redraw(); return; }   // (a partner: the strip says more)
    if (i == n)
    {
        if (!coop.available) { message = "Co-op isn't in this build."; host.redraw(); return; }
        host.openDuotonePage(ShellPage::Coop);   // the co-op page, once the game is back on the map
        host.answer(CmdGadgetLeave);
    }
    else if (i == n + 1) { host.showGameScreen(); host.answer(CmdGadgetGame); }
    else host.answer(CmdGadgetBack);
}
}  // namespace PalPadScreen

using PalPadScreen::MenuPalPad;
DUO_MENU_SCREEN(IronMailbox::Menu::ScreenPalPad, "palpad", MenuPalPad);
