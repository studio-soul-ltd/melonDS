/*
    Duotone: the Pokedex's buttons and typing in the new look (GPL-3.0, same as melonDS; the page: MenuPokedexPage.h).
    The list's own buttons are both looks' (MenuPokedex.cpp).
*/
#include "MenuPokedexPage.h"
#include "AppScreen.h"

#include <algorithm>

#include "UiKeySheet.h"

namespace PokedexScreen
{
using namespace IronMailbox::Menu;

namespace
{
constexpr int NameMost = 12;   // letters
}

bool MenuPokedex::key(MenuHost& h, int qtKey, const QString& text)
{
    host = &h;
    if (qtKey == Qt::Key_Escape)
    {
        if (typing()) { choosing = false; h.redraw(); }
        else goBack(h);
        return true;
    }
    if (!typing()) return false;
    if (qtKey == Qt::Key_Backspace) tap(h, "erase");
    else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) tap(h, "show");
    else if (text.size() == 1 && text[0].isPrint()) type(typed + text);
    else return false;
    return true;
}

void MenuPokedex::type(const QString& after)
{
    typed = after.left(NameMost);
    rebuild();
    redraw();
}

// On a phone: the keys that slide up from below
void MenuPokedex::openKeys(MenuHost& h)
{
    if (!newLook || !naming() || !h.shell() || !TouchControls::PhoneLayout()) return;
    UiKeySheet::Field f;
    f.text = [this] { return typed; };
    f.type = [this](const QString& s) { type(typed + s); };
    f.erase = [this] { type(typed.chopped(typed.isEmpty() ? 0 : 1)); };
    f.done = [] {};   // (the page shows whom the name finds; its START leaves the search)
    f.letters = UiKeySheet::Letters::Name;
    f.most = NameMost;
    f.over = UiRoom::Phone(QRectF(), UiPage::Low);
    h.shell()->keySheet().open(*newLook, [this, &h] { return newLook && naming() && h.isUp(*this); }, f);
}

// The pages in the order they stand in at the foot. Up and down go through the looks where the page lists them
void MenuPokedex::padEntryLook(MenuHost& h, const MenuPad& p)
{
    static constexpr int Order[] = {TabInfo, TabArea, TabCry, TabForms, TabMega};
    if (p.b) { goBack(h); return; }
    if (p.dx)
    {
        const int pages = hasMega() ? 5 : 4, at = int(std::find(std::begin(Order), std::end(Order), tab) - std::begin(Order));
        tab = Order[((at + p.dx) % pages + pages) % pages];
        formsShown = -1;
    }
    else if (p.dy) { if (walksForms()) stepForm(p.dy); else stepEntry(h, p.dy); }
    if (p.y) cry(h, entrySpecies);
    if (p.select || p.x) showBack = !showBack;
    if ((p.l || p.r) && tab == TabArea) places.wheel(p.r ? 1 : -1);
    if (p.a)
    {
        if (tab == TabCry) cry(h, entrySpecies);
        else if (tab == TabArea) { season = (season + 1) % 4; places.reset(); }
        else if (tab == TabInfo) nextLook(1);
        else stepForm(1);
    }
    h.redraw();
}

std::vector<std::pair<QString, QRectF>> MenuPokedex::choices() const
{
    static constexpr const char* Kinds[] = {"order:", "key:", "type:", "color:", "shape:"};
    std::vector<std::pair<QString, QRectF>> out;
    for (const auto& one : lastHits.keys)
        if (one.first.startsWith(Kinds[searchRow]) || (searchRow == PokedexSearchView::Name && (one.first == "erase" || one.first.startsWith("result:")))) out.push_back(one);
    return out;
}

// Up and down the rows at the left; right or A goes to the picked one's choices, B (or left out of them) comes back
void MenuPokedex::padSearchLook(MenuHost& h, const MenuPad& p)
{
    const bool name = searchRow == PokedexSearchView::Name;
    if (p.start) { tap(h, "show"); return; }
    if (p.x) { tap(h, choosing && name ? "erase" : "reset"); return; }
    if (p.b)
    {
        if (choosing) choosing = false;
        else goBack(h);
        h.redraw();
        return;
    }
    if (!choosing)
    {
        if (p.dy) searchRow = PokedexSearchView::Row(std::clamp(int(searchRow) + p.dy, 0, PokedexSearchView::Rows - 1));
        else if (p.a && name && TouchControls::PhoneLayout()) openKeys(h);
        else if (p.a || p.dx > 0)
        {
            const std::vector<std::pair<QString, QRectF>> all = choices();
            searchFocus = searchRow == PokedexSearchView::Order ? QString("order:%1").arg(order) : searchRow == PokedexSearchView::Type && !searchTypes.empty() ? QString("type:%1").arg(searchTypes[0])
                          : searchRow == PokedexSearchView::Color ? QString("color:%1").arg(std::max(0, color)) : searchRow == PokedexSearchView::Shape && shape >= 0 ? QString("shape:%1").arg(shape)
                          : all.empty() ? QString() : all[0].first;
            choosing = !all.empty();
        }
        h.redraw();
        return;
    }
    if (p.dx || p.dy)
    {
        const QString to = stepped(choices(), searchFocus, p.dx, p.dy);
        if (to == searchFocus && p.dx < 0) choosing = false;
        searchFocus = to;
    }
    else if (p.a) { const QString to = searchFocus; tap(h, to); }
    h.redraw();
}
}  // namespace PokedexScreen
