/*
    Duotone: the Xtransceiver's page in the new look (GPL-3.0, same as melonDS; the page: MenuXtransceiver.h):
    what it shows. Its painting: MenuXtransceiverLook.h.
*/
#include "MenuXtransceiver.h"

#include <algorithm>

#include "AppScreen.h"
#include "UiLook.h"

namespace XtransceiverScreen
{
namespace
{
using XtransceiverLook::Face;
// by contact, as People: the picture the game's own call has of them, and what they are asked
struct Asked { Face face; const char* about; };
constexpr Asked Calls[6] = {
    {Face::Juniper, "Ask how one of your Pokémon evolves, or about your Pokédex."},
    {Face::Hugh, "Hear what Hugh is up to."},
    {Face::Cheren, "Ask about the types and Abilities."},
    {Face::Bianca, "Ask how friendly your Pokémon are, and what held items do."},
    {Face::Mom, "Talk to Mom."},
    {Face::Audio, "Talk to %1."},   // (the game's call has no picture of Yancy or Curtis)
};
}

const RomArt* MenuXtransceiver::look(MenuHost& host) { return UiLook::For(UiLook::Screen::Xtransceiver, host.phone()); }

void MenuXtransceiver::tick(MenuHost& host)
{
    const bool now = look(host) != nullptr;
    if (now != duo) { duo = now; zone = button = 0; changed = true; }   // (the new look's cursor stays in the list)
    if (!duo && part == 2 && ++ticks % 20 == 0) changed = true;         // (today's ring)
    if (changed) { changed = false; host.redraw(); }
}

// (the last one with the row under it, which nothing picks)
void MenuXtransceiver::showPicked() { sc.show(focus + 1 < int(contacts.size()) ? focus : focus + 1); }

bool MenuXtransceiver::scrollStick(MenuHost& host, float y)
{
    if (!duo || !host.shell()) return false;
    if (sc.stick(y, host.shell()->clock().nowMs())) host.redraw();
    return true;
}

XtransceiverLook::View MenuXtransceiver::view() const
{
    XtransceiverLook::View v;
    v.incoming = part == 2;
    const int n = int(contacts.size());
    for (const int c : contacts) v.contacts.push_back(who(c).name);
    v.says = message;
    if (n == 0)
    {
        if (v.says.isEmpty()) v.says = "Nobody to call yet. People are added as you meet them in the story.";
        return v;
    }
    v.picked = std::clamp(focus, 0, n - 1);
    const int contact = std::clamp(contacts[v.picked], 0, 5);
    const Who w = who(contact);
    v.face = Calls[contact].face;
    v.name = w.name;
    v.role = w.role;
    v.about = QString(Calls[contact].about);
    if (v.about.contains("%1")) v.about = v.about.arg(v.name);
    return v;
}

void MenuXtransceiver::paintLook(QPainter& p, const Canvas& c, const RomArt& art, MenuHost& host, bool keep)
{
    UiPage page(p, c.room(XtransceiverLook::PhoneRows), art, host.theme().rosa, targets, keep);
    using XtransceiverLook::Rows, XtransceiverLook::SeenOn, XtransceiverLook::ListAt;
    const int seen = SeenOn(page.high()), rows = seen == Rows ? Rows : int(contacts.size()) + 1;
    sc.layout(XtransceiverLook::Step * page.unit(), seen, rows);
    sc.step();
    XtransceiverLook::View v = view();
    v.list = {qreal(rows), qreal(seen), sc.at()};
    std::vector<UiPrompt> prompts;
    if (!contacts.empty()) prompts.push_back({{UiButton::A}, "CALL"});
    prompts.push_back({{UiButton::Y}, "THE GAME’S LIST"});
    prompts.push_back({{UiButton::B}, "BACK"});
    XtransceiverLook::Paint(page, art, v, UiPrompts([&](int a) { return host.controlHint(a); }, prompts));
    if (host.shell() && !v.incoming) more.paint(page, ListAt(page.high()), v.list, host.shell()->clock().nowMs(), keep);
    if (!keep) return;
    lastCanvas = c;
    keptList = v.incoming ? QRectF() : page.toWindow(ListAt(page.high()));
    keptRows.clear();
    for (int i = 0; part == 1 && i < int(contacts.size()); i++) keptRows.push_back(targets.rect(QString("xtr.contact.%1").arg(i)));
    if (part == 2) keptButtons = {targets.rect("xtr.answer")};
    else keptButtons = {targets.rect("xtr.call"), targets.rect("xtr.game"), targets.rect("xtr.back")};
}
}  // namespace XtransceiverScreen
