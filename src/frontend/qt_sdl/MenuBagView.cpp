/*
    Duotone: what the Bag says in the new look (GPL-3.0, same as melonDS; the page: MenuBagPage.h). Its data, input
    and state are both looks' (MenuBag.cpp), the paint is MenuBagLook.h's.
*/
#include "MenuBagPage.h"
#include "AppScreen.h"
#include "MenuBagArt.h"

#include <QLocale>

namespace BagScreen
{
BagRow MenuBag::rowOf(const Slot& s) const
{
    const QLocale plain = QLocale(QLocale::English);
    BagRow row;
    row.target = targetOf(s);
    row.name = nameOf(s);
    row.icon = s.material >= 0 ? BagArt::Material(s.material) : GameData::ItemIcon(s.item);
    if (GameData::MoveInfo mv; s.pocket == PocketTMs && tmMove(s.item, mv))
    {
        row.number = row.name;
        row.name = mv.name;
        row.value = QString("PP %1").arg(mv.pp);
    }
    else if (s.registered) row.mark = BagRow::Mark::On;
    else if (s.pocket == PocketKey && canRegister(s)) row.mark = BagRow::Mark::Can;
    else if (s.pocket != PocketKey || s.count > 1) row.value = QString("×%1").arg(plain.toString(s.count));
    return row;
}

void MenuBag::tell(BagView& v, const Slot& s) const
{
    v.title = nameOf(s);
    v.icon = rowOf(s).icon;
    if (s.material >= 0)
    {
        v.words = QString("Used on your island in the Pocket Dimension. You can hold up to %1 of each.").arg(materialsMost);
        return;
    }
    GameData::MoveInfo mv;
    v.isMove = s.pocket == PocketTMs && tmMove(s.item, mv);
    if (!v.isMove)
    {
        v.words = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, s.item).simplified();
        return;
    }
    constexpr int NeverMisses = 101;
    auto number = [](int n) { return n > 0 && n != NeverMisses ? QString::number(n) : QString("--"); };
    v.title = QString("No. %1 %2").arg(v.title.mid(2), mv.name);
    v.words = mv.description.simplified();
    v.move = {mv.type, mv.category, number(mv.power), number(mv.accuracy), QString::number(mv.pp)};
}

// What the page asks: the picked item's actions, how to sort, how many to throw away, whether to
BagAsk MenuBag::asked() const
{
    const BagDb& db = Db();
    const Slot* s = selected();
    auto game = [&](int line, const QStringList& words, const QString& own) { const QString t = db.expand(line, words, '\n'); return t.isEmpty() ? own : t; };
    BagAsk ask;
    ask.name = "bag.ask";
    if (modal == SortMenu)
    {
        static const char* const own[SortCount] = {"By Type", "By Name", "From Most", "From Fewest", "By Number"};
        ask.kind = BagAsk::Kind::Choices;
        ask.words = game(151, {}, "How do you want\nto sort items?");
        for (int by : sortChoices())
        {
            if (by < 0) ask.answers.push_back({"bag.ask.cancel", "CANCEL", true});
            else ask.answers.push_back({QString("bag.ask.sort%1").arg(by), game(152 + by, {}, own[by]), false});
        }
        ask.picked = sortFocus;
    }
    else if (!s) return BagAsk();
    else if (modal == TossCount)
    {
        const QString many = Plural(db.name(s->item), 2);
        ask.kind = BagAsk::Kind::Count;
        ask.words = game(53, {many, QString()}, QString("Throw away how\nmany %1?").arg(many));
        ask.count = QString("×%1").arg(tossCount);
    }
    else if (modal == TossConfirm)
    {
        const QString them = Plural(db.name(s->item), tossCount);
        ask.kind = BagAsk::Kind::YesNo;
        ask.words = game(55, {them, QString::number(tossCount)}, QString("Is it OK to throw away\n%1 %2?").arg(tossCount).arg(them));
        ask.answers = {{"bag.ask.ok", "YES"}, {"bag.ask.cancel", "NO"}};
        ask.picked = confirmYes ? 0 : 1;
    }
    else if (zone == Actions)
    {
        ask.kind = BagAsk::Kind::Choices;
        GameData::MoveInfo mv;
        const QString what = s->pocket == PocketTMs && tmMove(s->item, mv) ? mv.name : nameOf(*s);
        ask.words = QString("%1 is\nselected.").arg(what);
        for (const Action& a : actions())
        {
            // (two pockets' names are too long behind BACK TO)
            const QString back = QString("%1 ").arg(s->pocket == PocketTMs || s->pocket == PocketKey ? "TO" : "BACK TO");
            const QString words = a.key == "unfree" ? back + (s->pocket == PocketTMs ? PocketNames[PocketTMs] : QString(PocketNames[s->pocket]).toUpper()) : a.label.toUpper();
            ask.answers.push_back({"bag.action." + a.key, words, a.key == "cancel"});
        }
        ask.picked = actionFocus;
    }
    return ask;
}

// (nothing is named that does nothing now)
std::vector<UiPrompt> MenuBag::prompts() const
{
    using namespace UiButton;
    if (modal == TossCount) return {{{Up, Down}, "HOW MANY"}, {{A}, "OK"}, {{B}, "BACK"}};
    if (modal != NoModal || zone == Actions) return {{{A}, "CHOOSE"}, {{B}, "BACK"}};
    if (moving >= 0) return {{{A}, "PUT IT HERE"}, {{B}, "CANCEL"}};
    if (std::vector<UiPrompt> theirs = filtersNow().prompts(); !theirs.empty())
    {
        if (!asksTypes()) theirs.push_back({{B}, "BACK"});
        return theirs;
    }
    const Slot* s = selected();
    std::vector<UiPrompt> tips;
    if (s && !actions().empty()) tips.push_back({{A}, "CHOOSE"});
    tips.push_back({{L, R}, "POCKET"});
    if (!filtersNow().empty()) tips.push_back({{X}, "FILTER"});
    if (s && canArrange(pocket)) tips.push_back({{Select}, "MOVE"});
    if (s && s->material < 0 && canRegister(*s)) tips.push_back({{Y}, s->registered ? "DESELECT" : "REGISTER"});
    else if (s && canArrange(pocket)) tips.push_back({{Y}, "SORT"});
    tips.push_back({{B}, "BACK"});
    return tips;
}

void MenuBag::paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    UiPage page(p, c.room(UiPage::Low), *look, data.rosa, targets, keep);
    const std::vector<Slot>& view = data.view[pocket];
    const std::vector<int> order = shownOrder();
    BagView v;
    for (int i = 0; i < PocketCount; i++)
        if (pocketShown(i)) v.pockets.push_back({PocketKeys[i], BagView::Pocket(i)});
    v.pocket = BagView::Pocket(pocket);
    v.pocketName = pocket == PocketTMs ? QString(PocketNames[pocket]) : QString(PocketNames[pocket]).toUpper();
    v.name = data.name;
    v.money = QString("₽%1").arg(QLocale(QLocale::English).toString(data.money));

    constexpr int Columns = BagShapes::Columns;
    const MenuFilters& f = filtersNow();
    v.filters = f.view(Names, c.phone);
    MenuScroll& sc = scroll[pocket];
    v.all = (int(view.size()) + Columns - 1) / Columns;
    const BagShapes::Places at = BagLook::PlacesOf(page, v);
    sc.layout(at.step * page.unit(), at.rows, v.all);
    sc.step();
    v.top = sc.top();
    v.pushed = sc.offsetPx() / (at.step * page.unit());
    for (int i = v.top * Columns; i < int(order.size()) && i < (v.top + sc.drawCount()) * Columns; i++)
    {
        if (i == cursor[pocket] && !f.inRow()) v.picked = int(v.rows.size());
        v.rows.push_back(rowOf(view[order[i]]));
    }
    v.moving = moving >= 0;
    const Slot* s = moving >= 0 && moving < int(view.size()) ? &view[moving] : selected();
    if (const ItemFilter* t = f.told(); t && moving < 0)
    {
        v.title = t->title;
        v.icon = MenuFilters::IconOf(*t);
        v.words = t->says;
    }
    else if (s) tell(v, *s);
    else if (pocket == Materials) v.words = "What you find goes in here.\nBuilding on your island takes Materials from its Crates first, then from here.";

    if (!message.isEmpty()) v.said = message;
    else if (!sortMoves.empty()) v.said = "Sorting...";
    else if (moving >= 0) v.said = "Where should it go?";
    else if (f.inRow()) v.said = "Choose what to show.";
    else if (!s && f.any()) v.said = "Nothing of that kind here.";
    else if (pocket == Materials) v.said = s ? "These are for your island." : "No Materials yet.";
    else if (!s) { const QString empty = Db().expand(135, {}); v.said = empty.isEmpty() ? QString("It's empty.") : empty; }
    else if (v.isMove)
    {
        const QStringList who = learners(s->item);
        v.said = who.isEmpty() ? QString("Nobody in the party can learn it.") : QString("Can learn: ");
        v.names = who.join(", ");
    }
    else v.said = "Choose an item.";
    v.ask = asksTypes() ? f.ask(Names) : asked();

    BagLook::Paint(p, page, *look, data.rosa, v, UiPrompts([&](int a) { return h.controlHint(a); }, prompts()));
    if (!v.ask) more.paint(page, at.scroll, {qreal(v.all), qreal(at.rows), sc.at()}, h.shell() ? h.shell()->clock().nowMs() : 0, keep);
    if (!keep) return;
    lastHits.rows = FilterLook::PlacesOf(page, v.all, false).rows;
    lastHits.under = FilterLook::PlacesOf(page, v.all, true).rows;
    lastHits.items = page.toWindow(at.list);
    lastHits.scrollBar = at.barFelt.isEmpty() ? QRectF() : page.toWindow(at.barFelt);
}
}  // namespace BagScreen
