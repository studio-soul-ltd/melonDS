/*
    Duotone: the PC page's windows, what they do (GPL-3.0, same as melonDS): MenuPCWindows.h. Their
    painting: MenuPCWindowsPaint.cpp.
*/
#include "MenuPCWindows.h"

#include <QJsonArray>
#include <algorithm>

#include "MenuGadgets.h"
#include "MenuPCDraw.h"

using namespace MenuGadgets;
using namespace IronMailbox::Menu;   // the PC page's commands (IRONMENU_reader.h)

namespace PcPage
{
// Search's name, at most
constexpr int SearchTextMax = 12;

// ---- about the picked Pokemon ---------------------------------------------------------------------
PcWindow::Size DetailsWindow::size() const
{
    const Mon* m = view.picked();
    return m && m->prefixes.size() + m->suffixes.size() > 4 ? Size::Page : Size::Full;
}
void DetailsWindow::hit(int id)
{
    if (id == 1) view.closeWindow();
}
QJsonObject DetailsWindow::affixes() const
{
    const Mon* m = view.picked();
    if (!m) return {};
    QJsonArray all;
    for (const AffixLines::Line& l : lines.of(m->record))
    {
        QJsonObject o = AffixLines::Json(l.shown(asked.numbers(int(all.size()))));
        if (all.size() < int(asked.places().size())) o["rect"] = RectJson(asked.places()[size_t(all.size())]);
        all.append(o);
    }
    return {{"lines", all}, {"rect", RectJson(room)}, {"help", AffixLines::HelpFor(view.affixKey(), "an affix").full()}};
}

void ReleaseWindow::hit(int id)
{
    const Mon* m = view.picked();
    if (id == 2 && m) view.command(CmdPcRelease, 0, 0, QString("%1 was released. Bye-bye, %1!").arg(monName(*m)));
    if (id == 1 || id == 2) view.closeWindow();
}

void MarksWindow::hit(int id)
{
    if (id >= 10 && id < 16) draft ^= 1 << (id - 10);
    if (id == 2 && view.picked()) view.command(CmdPcMark, u32(draft), 0, "Markings changed.");
    if (id == 1 || id == 2) view.closeWindow();
}

void ItemWindow::hit(int id)
{
    const Mon* m = view.picked();
    if (id == 1) view.closeWindow();
    if (id == 2 && m && m->item) { view.command(CmdPcTake, 0, 0, QString("Took the %1 from %2.").arg(Db().itemName(m->item)).arg(monName(*m))); view.closeWindow(); }
    if (id == 3) scroll.wheel(-1);
    if (id == 4) scroll.wheel(1);
    if (id >= 100 && id - 100 < int(bag.size()) && m)
    {
        const int item = bag[id - 100].first;
        view.give(item, false, QString("Gave %1 the %2.").arg(monName(*m)).arg(Db().itemName(item)));
        view.closeWindow();
    }
}
ShownList ItemWindow::list(int focus)
{
    return {&scroll, listRect, focus >= 100 ? (focus - 100) / cols : -1};
}

void SwapItemWindow::hit(int id)
{
    const Mon* m = view.picked();
    if (id == 2 && m) view.give(item, true, QString("Gave %1 the %2.").arg(monName(*m)).arg(Db().itemName(item)));
    if (id == 1 || id == 2) view.closeWindow();
}

// ---- the game's boxes: Jump / Rename / Wallpaper ------------------------------------------------
int OptionsWindow::open(bool jump)
{
    if (jump) { tab = TabJump; return 200 + boxes.box(); }
    if (tab == TabRename) nameDraft = game.names[boxes.box()].left(BoxNameMax);
    return 20 + tab;
}
void OptionsWindow::setTab(int t)
{
    tab = std::clamp(t, int(TabJump), int(TabWallpaper));
}
void OptionsWindow::rename(const QString& name)
{
    nameDraft = name;
    saveName();
}
void OptionsWindow::saveName()
{
    const QString n = nameDraft.trimmed().left(BoxNameMax);
    if (n.isEmpty()) { view.say("A box needs a name."); return; }
    view.renameBox(boxes.box(), n);
}
bool OptionsWindow::type(QChar ch)
{
    if (nameDraft.size() >= BoxNameMax) return false;
    nameDraft += ch;
    return true;
}
void OptionsWindow::hit(int id)
{
    if (id == 1) view.closeWindow();
    const int curBox = boxes.box();
    if (id >= 20 && id < 23) { tab = id - 20; if (tab == TabRename) nameDraft = game.names[curBox].left(BoxNameMax); }
    if (id >= 200 && id < 200 + game.boxCount) { view.goToPage(id - 200); view.closeWindow(); }
    if (id >= 400 && id < 400 + Wallpapers) view.setWallpaper(curBox, id - 400);
    if (id >= 300 && id < 340)
    {
        QChar ch = KeyRows[(id - 300) / 10][(id - 300) % 10];
        if (lower && ch.isLetter()) ch = ch.toLower();
        type(ch);
    }
    if (id == 5) lower = !lower;
    if (id == 6) nameDraft.chop(1);
    if (id == 7) saveName();
}

// ---- the store's Sort ---------------------------------------------------------------------------
void SortWindow::hit(int id)
{
    if (id == 1) view.closeWindow();
    if (id >= 500 && id < 500 + int(PcStore::Order::Count)) { view.setOrder(PcStore::Order(id - 500)); view.closeWindow(); }
    if (id >= 600 && id < 600 + store.pageCount()) { view.goToPage(id - 600); view.closeWindow(); }
}

// ---- Search's filters -----------------------------------------------------------------------------
void SearchWindow::hit(int id)
{
    if (id == 1) view.closeToFresh();
    if (id == 3) filters.clear();
    if (id >= 30 && id < 35) filters.tier = id == 30 ? -1 : id - 30;
    if (id >= 40 && id < 58) filters.type = filters.type == id - 40 ? -1 : id - 40;
}
bool SearchWindow::type(QChar ch)
{
    if (filters.text.size() >= SearchTextMax) return false;
    filters.text += ch;
    return true;
}
}  // namespace PcPage
