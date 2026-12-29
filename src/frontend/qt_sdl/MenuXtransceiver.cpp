/*
    Duotone: the Xtransceiver (GPL-3.0, same as melonDS). What it is and how its files divide it:
    MenuXtransceiver.h. Here: the people, reading, input, the control port.
*/
#include "MenuXtransceiver.h"

#include <QJsonArray>

namespace XtransceiverScreen
{
namespace
{
// (the rival's name is the player's choice in the introduction; Hugh is the game's own)
const Who People[6] = {
    {"Professor Juniper", "The Pokémon Professor", "Ask her how one of your Pokémon evolves, and about your Pokédex.", "juniper"},
    {"Hugh", "Your rival", "Hugh tells you where he is and what he is up to.", "hugh"},
    {"Cheren", "Aspertia's Gym Leader", "Cheren explains type match-ups and Abilities.", "cheren"},
    {"Bianca", "The Professor's assistant", "Bianca checks how friendly your Pokémon are, and what their held items do.", "bianca"},
    {"Mom", "Home, Aspertia City", "Mom has a word for you.", "mom"},
    {"Yancy", "A friend from Nimbasa City", "The owner of the Xtransceiver you found.", "yancy"},
};
}  // namespace

bool MenuXtransceiver::read(const MenuReader& r)
{
    if (!MenuGadgetsWanted()) return false;
    const int pt = r.d8(GadgetData::OffPart);
    if (pt != 1 && pt != 2) return false;
    std::vector<int> list;
    for (int i = 0; i < 6; i++) if (r.d8(GadgetData::OffContacts + i) < 6) list.push_back(r.d8(GadgetData::OffContacts + i));
    const int rn = r.d8(GadgetData::OffRuns), sc = r.d16(GadgetData::OffScene);
    const u32 info = r.d32(GadgetData::OffPlayerInfo);
    const bool ro = MenuReader::ram(info) && r.rd8(info + 0x1D) == 1;
    if (pt != part || list != contacts || rn != runs || sc != scene || ro != rosa) changed = true;
    if (rn != runs && pt == 1) message = "The call has ended.";
    part = pt; contacts = list; runs = rn; scene = sc; rosa = ro;
    return true;
}

void MenuXtransceiver::pad(MenuHost& host, const MenuPad& pd)
{
    if (part == 2) { if (pd.a || pd.start) host.answer(CmdGadgetAnswer); return; }   // (a story call can only be answered)
    if (pd.b || pd.x || pd.start) { host.answer(CmdGadgetBack); return; }
    const int n = int(contacts.size());
    if (pd.dx || pd.dy)
    {
        message.clear();
        if (duo) { padShown = true; focus = std::clamp(focus + (pd.dy > 0) - (pd.dy < 0), 0, std::max(0, n - 1)); showPicked(); }   // (the picked one is always seen)
        else if (!padShown) padShown = true;
        else if (zone == 0)
        {
            if (pd.dy < 0 && focus > 0) focus--;
            else if (pd.dy > 0 && focus + 1 < n) focus++;
            else if (pd.dy > 0) { zone = 1; button = 1; }
            else if (pd.dx > 0 && n > 0) { zone = 1; button = 0; }
        }
        else
        {
            const std::vector<QRectF> B = buttons(lastCanvas);
            const int at = Navigate(B, button, pd.dx, pd.dy);
            if (at != button) button = at;
            else if ((pd.dx < 0 || pd.dy < 0) && n > 0) zone = 0;
        }
        host.redraw();
    }
    if (duo && pd.a) { padShown = true; press(host, 0); return; }
    if (duo && pd.y) { press(host, 1); return; }
    if (pd.a) { padShown = true; if (zone == 0) { zone = 1; button = 0; host.redraw(); } else press(host, button); }
    if (pd.y && n > 0) press(host, 0);
}

void MenuXtransceiver::paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    if (const RomArt* art = look(host)) { paintLook(p, c, *art, host, keep); return; }
    if (keep) targets = {};
    paintToday(p, c, host, keep);
}

void MenuXtransceiver::press(MenuHost& host, QPointF at)
{
    targets.press(at);
    if (!newPainted()) return;
    sc.press(at, keptList, part == 2 ? MenuScroll::Bar() : more.grip());   // (2: a call comes in, the list isn't there)
    host.redraw();
}

void MenuXtransceiver::drag(MenuHost& host, QPointF, QPointF to)
{
    targets.drag(to);
    if (!sc.drag(to)) return;
    targets.lost();   // (the list follows the finger now: no tap)
    host.redraw();
}

void MenuXtransceiver::lost(MenuHost& host)
{
    targets.lost();
    sc.letGo();
    if (newPainted()) host.redraw();
}

QString MenuXtransceiver::todayAt(QPointF at) const
{
    for (int i = 0; i < int(keptRows.size()); i++) if (keptRows[i].contains(at)) return QString("xtr.contact.%1").arg(i);
    static constexpr const char* names[] = {"xtr.call", "xtr.game", "xtr.back"};
    for (int i = 0; i < int(keptButtons.size()); i++) if (keptButtons[i].contains(at)) return part == 2 ? "xtr.answer" : names[i];
    return {};
}

void MenuXtransceiver::lift(MenuHost& host, QPointF from, QPointF to)
{
    const QString mine = targets.lift(to);
    if (sc.lift(to)) { host.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    if (newPainted()) { host.redraw(); tap(host, mine); return; }
    const QString name = todayAt(from);
    if (name == todayAt(to)) tap(host, name);
}

void MenuXtransceiver::tap(MenuHost& host, const QString& name)
{
    if (name.isEmpty() || name == "xtr.page") return;
    if (name == "xtr.answer") { if (part == 2) host.answer(CmdGadgetAnswer); return; }
    if (part == 2) return;   // (a story call can only be answered)
    padShown = false;
    message.clear();
    if (name.startsWith("xtr.contact.")) { focus = name.section('.', -1).toInt(); zone = 0; host.redraw(); }
    else if (name == "xtr.video") { message = "Video chat with other players used DS wireless and Nintendo WFC, which are gone. Co-op takes its place."; host.redraw(); }
    else press(host, name == "xtr.call" ? 0 : name == "xtr.game" ? 1 : 2);
}

bool MenuXtransceiver::key(MenuHost& host, int qtKey, const QString&)
{
    if (qtKey == Qt::Key_Escape && part == 1) { host.answer(CmdGadgetBack); return true; }
    return false;
}

QJsonObject MenuXtransceiver::state() const
{
    QJsonArray list;
    for (size_t i = 0; i < contacts.size(); i++)
    {
        QJsonObject o{{"contact", contacts[i]}, {"name", who(contacts[i]).name}};
        if (i < keptRows.size()) o["rect"] = RectJson(keptRows[i]);
        list.append(o);
    }
    QJsonObject o{{"part", part}, {"contacts", list}, {"focus", focus}, {"zone", zone}, {"button", button}, {"runs", runs},
                  {"scene", scene}, {"message", message}, {"pad_shown", padShown}};
    static const char* keys[3] = {"call", "game", "close"};
    if (newPainted())
    {
        o["back"] = RectJson(targets.rect("xtr.back"));
        o["sign"] = more.state();
        o["scroller"] = sc.json();
        o["scroll_list"] = RectJson(keptList);
        o["video"] = RectJson(targets.rect("xtr.video"));
        o["pressed"] = targets.pressed();
    }
    for (int i = 0; i < 3 && i < int(keptButtons.size()); i++) o[part == 2 && i == 0 ? "answer" : keys[i]] = RectJson(keptButtons[i]);
    return o;
}

QString MenuXtransceiver::act(MenuHost& host, const QJsonObject& a)
{
    const QString what = a["act"].toString();
    if (what == "focus") { focus = std::clamp(a["to"].toInt(), 0, std::max(0, int(contacts.size()) - 1)); zone = 0; padShown = true; showPicked(); host.redraw(); return {}; }
    if (what == "call")
    {
        if (part != 1) return "an incoming call is up";
        host.answer(CmdGadgetCall, u32(a["contact"].toInt()));   // (tests: any contact, the game refuses the unlisted)
        return {};
    }
    if (what != "press") return "unknown act (call, press, focus)";
    const QString item = a["item"].toString();
    if (item == "answer") { if (part != 2) return "no incoming call"; host.answer(CmdGadgetAnswer); return {}; }
    if (part != 1) return "an incoming call is up (answer)";
    const int i = item == "call" ? 0 : item == "game" ? 1 : item == "close" ? 2 : -1;
    if (i < 0) return "no such item (call, game, close, answer)";
    press(host, i);
    return {};
}

Who MenuXtransceiver::who(int contact) const
{
    Who w = People[std::clamp(contact, 0, 5)];
    if (contact == 5 && rosa) { w.name = "Curtis"; w.portrait = "curtis"; }   // (Rosa's friend is Curtis)
    return w;
}

QString MenuXtransceiver::hint() const
{
    if (!message.isEmpty()) return message;
    const int n = int(contacts.size());
    if (padShown && zone == 1 && button == 1) return "The game's own Xtransceiver list.";
    if (padShown && zone == 1 && button == 2) return "Back.";
    if (n == 0) return "Nobody to call yet.";
    return QString("Call %1? Calls play the game's own call scene.").arg(who(contacts[std::clamp(focus, 0, n - 1)]).name);
}

void MenuXtransceiver::press(MenuHost& host, int i)
{
    const int n = int(contacts.size());
    if (i == 0)
    {
        if (n == 0) return;
        // the call scene is the game's: faces and talk on the top screen, and what you can say
        // ("I'd like to talk." / ... / "Good-bye.") as buttons on the touch screen: shown
        host.showGameScreen();
        host.answer(CmdGadgetCall, u32(contacts[std::clamp(focus, 0, n - 1)]));
    }
    else if (i == 1) { host.showGameScreen(); host.answer(CmdGadgetGame); }
    else host.answer(CmdGadgetBack);
}
}  // namespace XtransceiverScreen

using XtransceiverScreen::MenuXtransceiver;
DUO_MENU_SCREEN(IronMailbox::Menu::ScreenXtransceiver, "xtransceiver", MenuXtransceiver);
