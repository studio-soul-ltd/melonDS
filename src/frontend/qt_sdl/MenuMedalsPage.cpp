/*
    Duotone: the Medal Box's page in the new look (GPL-3.0, same as melonDS; the page: MenuMedals.h): what it
    shows. Its painting: MenuMedalsLook.h.
*/
#include "MenuMedals.h"

#include <algorithm>

#include <QLocale>

#include "UiLook.h"

namespace MedalScreen
{
namespace
{
constexpr const char* Names[KindCount] = {"Special", "Adventure", "Battle", "Entertainment", "Challenge"};
QString Number(int n) { return QLocale(QLocale::English).toString(n); }
bool HintIn(const Medal& m) { return m.state == HintMedal || (m.state == Earned && m.dated()); }   // its Hint Medal is in the box
}

const RomArt* MenuMedals::look(MenuHost& host) { return UiLook::For(UiLook::Screen::Medals, host.phone()); }

void MenuMedals::tick(MenuHost& host)
{
    const bool now = look(host) != nullptr;
    if (now != duo) { duo = now; sc.reset(); follow(lastCanvas, int(shownList().size())); changed = true; }   // (its rows aren't today's)
    if (changed) { changed = false; host.redraw(); }
}

int MenuMedals::picture(int medal) const
{
    const Medal& m = medals[medal];
    if (m.state == Collected) return medal < int(pictures.size()) ? pictures[medal] : -1;
    return HintIn(m) ? MedalsLook::HintPicture : -1;
}

MedalsLook::View MenuMedals::view() const
{
    MedalsLook::View v;
    const std::vector<int> list = shownList();
    const int n = int(list.size()), from = sc.top() * MedalsLook::Columns;
    int collected = 0, hints = 0, waiting = 0;
    counts(collected, hints, waiting);
    v.kind = tab;
    v.mine = mine;
    v.collected = QString("%1 / %2").arg(collected).arg(MedalCount);
    v.rank = "Rank " + (rank < int(ranks.size()) ? ranks[rank] : QString::number(rank));
    v.hints = "Hints " + Number(hints);
    for (int k = from; k < n && k < from + sc.drawCount() * MedalsLook::Columns; k++)
    {
        const Medal& m = medals[list[k]];
        v.cells.push_back({list[k], m.state != None, picture(list[k]), m.state == Earned || m.state == HintWaiting, m.fresh && m.state != None, list[k] == favourite});
    }
    const bool onHint = n > 0 && HintIn(medals[list[std::clamp(focus, 0, n - 1)]]);
    if (!message.isEmpty() || !given) v.says = hint(collected, waiting);
    else if (mine) v.says = "Showing only the Medals you have.";
    else if (onHint) v.says = "Hint Medals show how to earn them.";
    else if (waiting > 0) v.says = QString("Mr. Medal has %1 new Medal%2 for you.").arg(waiting).arg(waiting == 1 ? "" : "s");
    else v.says = hint(collected, waiting);
    if (n == 0)
    {
        v.none = given ? "No medals of this kind in your box yet." : "No medals yet. Mr. Medal hands them out in Pokémon Centers.";
        return v;
    }
    const int at = std::clamp(focus, 0, n - 1), medal = list[at];
    v.picked = at >= from && at < from + int(v.cells.size()) ? at - from : -1;
    const Medal& m = medals[medal];
    const auto lines = [&](const std::vector<QString>& of) {
        for (const QString& s : line(of, medal).split('\n', Qt::SkipEmptyParts)) v.about.push_back(s);
    };
    v.chosen = true;
    v.picture = picture(medal);
    v.name = m.state == Collected ? line(names, medal) : onHint ? QString("Hint Medal") : QString("?????");
    v.number = QString("No. %1  %2").arg(medal + 1).arg(Names[kindOf(medal)]) + (medal == favourite ? " ★" : "");
    if (m.state == Collected) { lines(describedIn); v.status = "Collected"; }
    else if (onHint)
    {
        lines(hintedIn);
        if (v.about.empty() || v.about[0] == "None") v.about = {"This medal has no hint."};
        v.status = m.state == Earned ? "At Mr. Medal" : "Not earned yet";
    }
    else if (m.state == Earned) { v.about = {"You have earned this one.", "Mr. Medal is waiting to hand it over."}; v.status = "At Mr. Medal"; }
    else if (m.state == HintWaiting) { v.about = {"Mr. Medal has a Hint Medal for this one."}; v.status = "Hint waiting"; }
    else { v.about = {"Not found yet."}; v.status = "Not yet"; }
    if (m.dated() && (m.state == Collected || onHint))
    {
        v.dated = m.state == Collected ? "Date obtained" : "Date received";
        v.date = QString("%1/%2/20%3").arg(m.month).arg(m.day).arg(m.year, 2, 10, QChar('0'));
    }
    return v;
}

void MenuMedals::paintLook(QPainter& p, const Canvas& c, const RomArt& art, MenuHost& host, bool keep)
{
    using namespace MedalsLook;
    UiPage page(p, c.phone ? c.safe : c.window, art, host.theme().rosa, targets, keep);
    sc.layout(Step * page.unit(), Seen, (int(shownList().size()) + Columns - 1) / Columns);
    sc.step();
    View v = view();
    v.first = qRound(sc.offsetPx() / page.unit());
    v.at = sc.maxTop() > 0 ? (sc.top() + sc.offsetPx() / (Step * page.unit())) / sc.maxTop() : 0;
    const auto tips = [&](const std::vector<UiPrompt>& list) { return UiPrompts([&](int a) { return host.controlHint(a); }, list); };
    Paint(page, art, v, tips({{{UiButton::L, UiButton::R}, "KIND"}, {{UiButton::B}, "BACK"}}), tips({{{UiButton::Y}, ""}}), tips({{{UiButton::Select}, ""}}));
    if (!keep) return;
    lastCanvas = c;
    keptCells.clear();
    for (const Cell& cell : v.cells)
        if (const QRectF r = targets.rect(QString("medals.cell.%1").arg(cell.medal)); !r.isEmpty()) keptCells.push_back({cell.medal, r});
    keptTabs.clear();
    for (int i = 0; i < Kinds; i++) keptTabs.push_back(targets.rect(QString("medals.kind.%1").arg(i)));
    keptPages = {targets.rect("medals.prev"), targets.rect("medals.next")};
    keptButtons = {targets.rect("medals.game"), targets.rect("medals.mine")};
    keptClose = targets.rect("medals.close");
    keptGrid = page.toWindow(ListAt());
    keptBar = page.toWindow(SliderAt());
}
}  // namespace MedalScreen
