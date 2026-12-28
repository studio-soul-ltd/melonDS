#include "MovesPageLook.h"

#include <algorithm>
#include <cmath>

#include "SummaryToday.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;

void MovesPage::NewLook::opened()
{
    summary.reset();
    more.opened();
    targets.lost();
}

bool MovesPage::NewLook::paint(QPainter& p, const AppView& v)
{
    const RomArt* parts = v.upright ? nullptr : UiLook::For(UiLook::Screen::Moves, v.phone);
    if (v.keeps()) art = parts;
    if (!parts) return false;
    const bool rosa = page.host.game().rosa;
    UiPage ui(p, v.phone ? TouchControls::PageRoom(v.winW, v.winH, UiPage::Low) : UiRoom(QRectF(0, 0, v.winW, v.winH)), *parts, rosa, targets, v.keeps());

    const MovesLook::List at = MovesLook::ListOf(ui);
    const QRectF row = ui.toWindow(QRect(at.at.x(), at.at.y(), at.at.width(), at.rowHigh));
    {
        const MenuScroll::Painting painting(v.keeps());
        page.list.layout(row.height(), at.rows, int(page.rows.size()));
    }
    page.list.step();

    std::vector<UiPrompt> tips;
    if (!v.phone)
    {
        const bool learns = page.asking() ? page.askOnLearn : page.zone == 1 && page.canLearn(page.rowCursor);
        if (learns || (page.zone == 0 && !page.asking() && !page.rows.empty())) tips.push_back({{UiButton::A}, learns ? "LEARN" : "PICK"});
        tips.push_back({{UiButton::B}, "BACK"});
    }
    MovesLook::Paint(ui, rosa, view(v.phone, at), UiPrompts([this](int action) { return page.host.controlHint(action); }, tips), more, page.host.clock().nowMs(), v.keeps());
    if (!v.phone) ui.moves(MonShapes::FigureAt);
    if (v.keeps())
    {
        page.listRect = ui.toWindow(at.at);
        keepHits();
    }
    return true;
}

// ---- what it shows ---------------------------------------------------------------------------------

MovesLook::Move MovesPage::NewLook::moveOf(int move) const
{
    MovesLook::Move m;
    m.name = GameData::MoveNamed(move);
    m.pp = m.maxPp = page.rom.basePp(move);
    GameData::MoveInfo info;
    if (!GameData::Move(move, info)) return m;
    m.type = GameData::TypeIcon(info.type);
    m.kind = GameData::CategoryIcon(info.category);
    m.power = info.power > 1 ? QString::number(info.power) : QString("-");   // (1: it isn't a fixed one)
    m.accuracy = info.accuracy >= 1 && info.accuracy <= 100 ? QString::number(info.accuracy) : QString("-");
    m.priority = info.priority > 0 ? QString("+%1").arg(info.priority) : QString::number(info.priority);
    m.target = SummaryToday::Capital(SummaryToday::TargetWords(info.target));
    m.words = info.description.simplified();
    return m;
}

QString MovesPage::NewLook::said() const
{
    if (page.asking()) return page.askLine();
    if (page.toastUp()) return page.toast;
    const bool free = !page.who.known[page.slotPick].move;
    if (page.rows.empty()) return free ? "This place is free." : "Nothing to learn for now.";
    if (page.zone == 0) return free ? "This place is free. Pick a move for it." : "Pick the move to replace.";
    const int move = page.rows[page.rowCursor].move;
    const QString name = GameData::MoveNamed(move);
    if (page.who.knows(move)) return QString("%1 knows %2 already.").arg(page.who.name, name);
    return free ? QString("%1 goes in the empty place, with full PP.").arg(name)
                : QString("%1 goes in %2's place, with full PP.").arg(name, GameData::MoveNamed(page.who.known[page.slotPick].move));
}

MovesLook::View MovesPage::NewLook::view(bool phone, const MovesLook::List& at)
{
    if (!summary) summary = page.summaryOf(page.who.whole, -1);
    MovesLook::View v;
    v.phone = phone;
    v.home = page.home.crumb();
    v.plate = summary->plate;
    v.credit = summary->credit;
    if (phone) v.icon = GameData::MonIcon(page.who.species);
    else v.figure = sprite.now(page.rom.file(), page.rom.fileLen(), page.who.whole);

    for (int i = 0; i < 4; i++)
    {
        const MoveKnown& known = page.who.known[i];
        if (!known.move) continue;
        v.known[i] = moveOf(known.move);
        v.known[i]->pp = known.pp;
        v.known[i]->maxPp = known.maxPp;
    }
    v.slot = page.slotPick;

    // (whole rows only: a finger that drags the list moves it row by row)
    v.all = int(page.rows.size());
    v.first = std::clamp(int(std::lround(page.list.at())), 0, std::max(0, v.all - at.rows));
    for (int i = v.first; i < std::min(v.all, v.first + at.rows); i++)
    {
        const MoveRow& from = page.rows[i];
        MovesLook::Row row;
        row.move = moveOf(from.move);
        row.known = page.who.knows(from.move);
        row.from = from.level == MoveRow::ByMew ? MovesLook::From::Mew : from.level == MoveRow::Asked ? MovesLook::From::Asked
                 : from.from ? MovesLook::From::Earlier : MovesLook::From::Level;
        row.when = from.whenWords();
        v.rows.push_back(std::move(row));
    }
    if ((page.zone == 1 || page.asking()) && !page.rows.empty())   // (another place tapped meanwhile: the question is about that one)
    {
        v.picked = page.rowCursor;
        v.offered = moveOf(page.rows[page.rowCursor].move);
    }
    v.said = said();
    v.refused = !page.asking() && page.toastUp() && page.toastRefused;
    v.answers = !page.asking() ? MovesLook::Answers::None : page.askOnLearn ? MovesLook::Answers::Learn : MovesLook::Answers::Back;
    return v;
}

// ---- what a finger is on ---------------------------------------------------------------------------

namespace
{
int IdOf(const QString& target)
{
    const auto numbered = [&](const char* name, int first) { return target.startsWith(name) ? first + QStringView(target).mid(int(qstrlen(name))).toInt() : -1; };
    if (target == MovesLook::Back) return MovesPage::HitClose;
    if (target == MovesLook::Learn) return MovesPage::HitLearn;
    if (target == MovesLook::No) return MovesPage::HitBack;
    return std::max(numbered(MovesLook::SlotTarget, MovesPage::HitSlot), numbered(MovesLook::RowTarget, MovesPage::HitRow));
}
}

int MovesPage::NewLook::idAt(QPoint at) const { return IdOf(targets.at(at)); }

// (for the control port: its tests tap the same ids in both looks)
void MovesPage::NewLook::keepHits()
{
    page.hits.clear();
    const auto keep = [&](const QString& target) {
        if (const QRectF r = targets.rect(target); !r.isEmpty()) page.hits.push_back({r, IdOf(target)});
    };
    for (int i = 0; i < 4; i++) keep(MovesLook::SlotTarget + QString::number(i));
    for (int i = 0; i < int(page.rows.size()); i++) keep(MovesLook::RowTarget + QString::number(i));
    for (const char* target : {MovesLook::Learn, MovesLook::No, MovesLook::Back}) keep(target);
}

void MovesPage::NewLook::addTo(QJsonObject& o) const
{
    if (!page.isOpen) return;   // (the offer has its own)
    o["look"] = on() ? "new" : "today";
    if (!on()) return;
    o["said"] = said();
    o["crowded"] = QJsonArray::fromStringList(targets.crowded());
    o["scroll_sign"] = more.state();
}
