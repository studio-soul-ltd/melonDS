/*
    Duotone: what the PC page's windows show in the new look (GPL-3.0, same as melonDS): MenuPCWindows.h. The
    painting: MenuPCLook.h; what a tap on their ids does, shared with today's look: MenuPCWindows.cpp.
*/
#include "MenuPCWindows.h"

#include <algorithm>
#include <set>

#include "AffixScreens.h"
#include "MenuPCDraw.h"
#include "MenuPCLook.h"
#include "PanelStyle.h"

namespace PcWindowColours { constexpr QRgb Egg = 0xFFFBF3DB; }   // its dot in the list of boxes

namespace PcPage
{
namespace
{
using Over = PcLook::View::Over;

QString named(int id) { return QString("pc.win.%1").arg(LookAt::Ids + id); }

// lit: the pad is on it, or it is the main one and there is no pad
PcLook::Button button(const LookAt& at, int id, const QString& words, bool primary = false)
{
    const bool lit = at.focus == id || (at.focus < 0 && primary);
    return {named(id), words, lit ? UiState::Picked : UiState::Plain};
}

// "an Oran Berry", "a Potion", "Leftovers"
QString withArticle(const QString& item)
{
    if (item.endsWith('s') && !item.endsWith("ss") && !item.endsWith("Lens")) return item;
    return (QString("AEIOU").contains(item.left(1).toUpper()) ? "an " : "a ") + item;
}
}

void DetailsWindow::look(PcLook::View& v, const LookAt& at)
{
    const Mon* m = view.picked();
    if (!m) return;
    if (m->pid != about) { about = m->pid; asked.reset(); }
    asked.setHeld(view.affixKey().held);
    v.over = Over::Details;
    v.message = QString("%1's details.").arg(monName(*m));
    const auto joined = [](const AffixLines::Shown& s) { return s.split.isEmpty() ? s.text : s.text + "  " + s.split; };
    const std::vector<AffixLines::Line>& all = lines.of(m->record);
    for (int i = 0; i < int(all.size()) && !m->egg; i++)
    {
        const bool asks = asked.numbers(i);
        const QString plain = joined(all[size_t(i)].shown(false)), numbered = joined(all[size_t(i)].shown(true));
        v.affixes.push_back({all[size_t(i)].shown(asks).name, asks ? numbered : plain, plain, numbered, all[size_t(i)].plain.subtitle, all[size_t(i)].shown(!asks).name});
    }
    v.help = AffixLines::HelpFor(view.affixKey(), "an affix").full();
    v.buttons = {button(at, 1, "BACK", true)};
}
void DetailsWindow::placed(const std::vector<QRectF>& affixes, const QRectF& all)
{
    asked.setPlaces(affixes);
    room = all;
}

void ReleaseWindow::look(PcLook::View& v, const LookAt& at)
{
    const Mon* m = view.picked();
    if (!m) return;
    v.over = Over::Ask;
    v.message = QString("Release %1? It won't come back.").arg(monName(*m));
    if (m->item) v.message += QString(" Its %1 goes into the Bag.").arg(Db().itemName(m->item));
    v.buttons = {button(at, 2, "YES"), button(at, 1, "NO", true)};
}

void SwapItemWindow::look(PcLook::View& v, const LookAt& at)
{
    const Mon* m = view.picked();
    if (!m) return;
    v.over = Over::Ask;
    v.message = QString("%1 is holding %2. Swap it for %3?").arg(monName(*m), withArticle(Db().itemName(m->item)), withArticle(Db().itemName(item)));
    v.buttons = {button(at, 2, "YES", true), button(at, 1, "NO")};
}

void MarksWindow::look(PcLook::View& v, const LookAt& at)
{
    const Mon* m = view.picked();
    if (!m) return;
    v.over = Over::Marks;
    v.message = "Touch the Mark!";
    v.heading = QString("Marks for %1").arg(monName(*m));
    v.marks = draft;
    v.markFocus = at.focus >= 10 && at.focus < 16 ? at.focus - 10 : -1;
    v.buttons = {button(at, 2, "CONFIRM", true), button(at, 1, "CANCEL")};
}

void ItemWindow::look(PcLook::View& v, const LookAt& at)
{
    const Mon* m = view.picked();
    if (!m) return;
    constexpr int Across = 2;
    const int count = int(bag.size()), rows = (count + Across - 1) / Across;
    if (at.keep) cols = Across;
    scroll.layout(at.itemStep * at.unit, PcLook::ItemRows, rows);
    scroll.step();
    v.over = Over::Items;
    v.message = "Give which item?";
    v.heading = m->item ? QString("%1 holds %2.").arg(monName(*m), withArticle(Db().itemName(m->item))) : QString("%1 holds nothing.").arg(monName(*m));
    v.itemsUp = int(scroll.offsetPx() / at.unit);
    v.itemRows = rows;
    v.itemsAt = scroll.at();
    for (int k = scroll.top() * Across; k < std::min(count, (scroll.top() + scroll.drawCount()) * Across); k++)
        v.items.push_back({named(100 + k), Db().itemName(bag[size_t(k)].first), QString("×%1").arg(bag[size_t(k)].second), Db().itemIcon(bag[size_t(k)].first), at.focus == 100 + k});
    v.buttons = {m->item ? button(at, 2, "TAKE ITEM") : PcLook::Button(), button(at, 1, "CANCEL")};
    if (rows > PcLook::ItemRows && !v.phone)   // (a phone has the scroll sign)
    {
        v.buttons.push_back(button(at, 3, "sign.up"));
        v.buttons.push_back(button(at, 4, "sign.down"));
    }
}

void OptionsWindow::look(PcLook::View& v, const LookAt& at)
{
    const int now = boxes.box();
    const char* const tabs[] = {"JUMP", "RENAME", "WALLPAPER"};
    for (int i = 0; i < 3; i++) v.buttons.push_back({named(20 + i), tabs[i], tab == i ? UiState::Picked : UiState::Plain, at.focus == 20 + i});
    if (tab == TabJump)
    {
        v.over = Over::Jump;
        v.message = "Go to which box?";
        for (int b = 0; b < game.boxCount; b++)
        {
            PcLook::View::Box box{named(200 + b), game.names[size_t(b)], QString("%1/%2").arg(game.monsIn(b)).arg(Slots), {}, game.walls[size_t(b)], b == now, at.focus == 200 + b, game.monsIn(b) == 0, {}};
            int found = 0;
            for (const Mon& m : game.boxes[size_t(b)])
            {
                const bool match = filters.matches(m);
                found += filters.any() && match ? 1 : 0;
                // a dot in its type's colour; with a search, only those it found
                const bool shows = m.valid && (!filters.any() || match);
                box.dots.push_back(!shows ? 0 : m.egg ? PcWindowColours::Egg : PanelStyle::TypeColour(Db().typesOf(m.species)[0]).rgb());
            }
            if (found) box.found = QString::number(found);
            v.all.push_back(std::move(box));
        }
    }
    else if (tab == TabRename)
    {
        v.over = Over::Rename;
        v.message = "What is its new name?";
        v.heading = game.names[size_t(now)];
        v.typed = nameDraft;
        v.room = QString("%1 / %2").arg(nameDraft.size()).arg(BoxNameMax);
        v.wantedFocus = at.focus == LookAt::Field;
        v.buttons.push_back(button(at, 7, "SAVE", true));
        v.buttons.push_back(button(at, 1, "CANCEL"));
    }
    else
    {
        v.over = Over::Wallpaper;
        v.message = QString("Which wallpaper for %1?").arg(game.names[size_t(now)]);
        for (int w = 0; w < Wallpapers; w++)
            v.walls.push_back({named(400 + w), QString(Walls[w].name).replace("Poke", "Poké"), w == game.walls[size_t(now)], at.focus == 400 + w});
    }
}

void SearchWindow::look(PcLook::View& v, const LookAt& at)
{
    v.over = Over::Search;
    v.title = "SEARCH";
    v.message = "Choose what to look for.";
    v.wanted = filters.text;
    v.wantedFocus = at.focus == LookAt::Field;
    for (int k = 0; k < 5; k++)
    {
        const bool on = filters.tier == (k == 0 ? -1 : k);
        v.tiers.push_back({named(30 + k), k == 0 ? QString("Any") : AffixScreens::TierName(k), on ? UiState::Picked : UiState::Plain});
        if (at.focus == 30 + k) v.tierFocus = k;
    }
    for (int t = 0; t < 18; t++) v.types.push_back({named(40 + t), GameData::TypeIcon(t), filters.type == t, at.focus == 40 + t});
    if (filters.any())
    {
        const std::vector<int> found = view.grid().find([this](const Mon& m) { return filters.matches(m); });
        std::set<int> in;
        for (int key : found) in.insert(key >> 5);
        v.found = found.empty() ? QString("No Pokémon found") : QString("%1 Pokémon found in %2 box%3").arg(found.size()).arg(in.size()).arg(in.size() == 1 ? "" : "es");
    }
    else v.found = "Every Pokémon is shown";
    v.buttons = {button(at, 3, "RESET"), button(at, 1, "SHOW", true)};
}
}  // namespace PcPage
