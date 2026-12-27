#include "EvPageLook.h"

#include <algorithm>
#include <functional>

#include "MenuBagShapes.h"
#include "MonPhone.h"

using namespace MonShapes;
using BagShapes::Window;

// What only the Stats page has
namespace StatsColours
{
// the picked stat: its name's side, its values' side and the line round that
struct RowTones { QRgb label, paper, line; };
constexpr RowTones Nate = {0xFF1C5AA8, 0xFFCFE2FF, 0xFF3A8CFF}, Rosa = {0xFFB02848, 0xFFFFD0DC, 0xFFFF4A6E};
constexpr UiColours::Octagon Off = {{0xFF8A929A, 0xFFF7FFFF, 0xFFDFE6EA, 0xFFCDD5DC}};   // a button that does nothing now
constexpr UiInk OffSign = {0xFF9AA2B0, 0xFFE8EEF4};
constexpr UiInk Aside = {0xFF606878, 0xFFE8EEF4}, Gained = {0xFFA87000, 0xFFF0EAD0};     // small words on paper; what EVs add
}
using namespace StatsColours;

namespace
{
// ---- where things stand ----------------------------------------------------------------------------
constexpr int High = 1080, FootTop = High - 176, Between = FootTop - 136;   // the page's height, where its foot starts, the room over it
constexpr QRect Head(34, 34, 1852, 102), Left(34, 136, 588, Between), Middle(622, 136, 826, Between), Side(1448, 136, 438, Between), Foot(34, FootTop, 1852, 142);
constexpr QRect Say(78, FootTop + 14, 808, 86), Prompts(900, FootTop + 30, 744, UiPrompts::High);
constexpr QRect FactsAt = Units(39, 306, 262, 141), StatsAt(634, 154, 808, FootTop - 164), AffixesAt(1458, 154, 392, FootTop - 164);
constexpr int FactColumn = 200, FactHigh = 84, StatColumn = 168, StatHigh = (StatsAt.height() - 128) / 12 * 2;   // (six stats)
constexpr int AffixFrom = AffixesAt.y() + 64, AffixRoom = AffixesAt.height() - 76, AffixWide = AffixesAt.width() - 48;
constexpr int AffixHigh = 156, AffixLow = 82, AffixWords = 46, AffixStep = 20, AffixFoot = 34, FineHigh = 18;
constexpr int NoteLines = 2, NoteStep = 32;   // a sentence that has room in so many lines has the letters of its name

constexpr QRect RowAt(int i) { return QRect(StatsAt.x(), StatsAt.y() + 64 + i * StatHigh, StatsAt.width(), StatHigh); }

// A row's four buttons. For a finger each has its own 84, a hair of paper between them; the bar gives the room
QRect ButtonAt(int row, int i, bool finger)
{
    const QRect r = RowAt(row);
    const int middle = r.y() + r.height() / 2 - 2;
    if (finger) return QRect(1096 + 84 * i, middle - 40, 80, 80);
    return QRect(1158 + 62 * i, middle - 28, i == 3 ? 82 : 56, 56);
}
int BarWide(bool finger) { return finger ? 136 : 208; }
QRect EvsAt(int row, bool finger) { return QRect(finger ? 1022 : 1090, RowAt(row).y() + 34, finger ? 60 : 56, Line); }

// ---- the left column -------------------------------------------------------------------------------
void DrawFacts(UiPainter& ui, const EvPageView& v)
{
    if (v.rows.empty()) return;
    Plate(ui, v.plate);
    ui.table(FactsAt, FactColumn, {0, 12});
    constexpr const char* Names[] = {"HP", "All EVs", "Stat limit"};
    const auto at = [](int i, int y, int high = Line) { return QRect(FactsAt.x() + FactColumn + 20, FactsAt.y() + 20 + i * FactHigh + y, 292, high); };
    for (int i = 0; i < 3; i++)
    {
        RowName(ui, QRect(FactsAt.x(), FactsAt.y() + 20 + i * FactHigh, FactsAt.width(), FactHigh), Names[i]);
        if (i < 2) RowLine(ui, FactsAt.x() + FactColumn + 2, FactsAt.y() + 18 + (i + 1) * FactHigh, 316);
    }
    ui.text(at(0, 12), QString("%1 / %2").arg(v.hp).arg(v.maxHp), UiInks::Soft, UiType::Note);
    ui.bar(QRect(at(0, 50).topLeft(), QSize(272, 12)), v.hp, v.maxHp, UiColours::Hp(v.hp, v.maxHp));
    ui.text(at(1, 28), QString("%1 / %2").arg(v.evs).arg(v.evsMost), UiInks::Soft, UiType::Note);
    const bool until = v.may < v.most;
    ui.text(at(2, until ? 14 : 28), QString::number(v.may), UiInks::Soft, UiType::Note);
    if (until) ui.text(at(2, 50, FineHigh), "until the next badge", Aside, Fine);
}

// The page's own words, shorter as approved: "▲ +9 the Swift", "15% + 0.8% Speed EVs"
QString Short(QString words) { return words.replace(" from ", " "); }

// ---- the six stats ---------------------------------------------------------------------------------
void DrawButton(UiPainter& ui, const QRect& r, int i, bool can, bool picked, bool rosa)
{
    ui.octagon(r, 7, can ? UiColours::OctagonOf(picked ? UiState::Picked : UiState::Plain, rosa) : Off);
    const UiInk ink = can ? UiInks::White : OffSign;
    if (i == 0 || i == 3) { ui.text(r, i ? "MAX" : "0", ink, UiType::Note, UiPainter::Centre); return; }
    // (the game's letters have no minus as wide as their plus)
    const QPoint middle = r.topLeft() + QPoint(r.width() / 2, r.height() / 2);
    ui.fill(QRect(middle.x() - 12, middle.y() - 2, 24, 4), ink.letter);
    if (i == 2) ui.fill(QRect(middle.x() - 2, middle.y() - 12, 4, 24), ink.letter);
}

void DrawStats(UiPainter& ui, const EvPageView& v, bool rosa)
{
    ui.table(StatsAt, StatColumn, {0, 20});
    const RowTones& tones = rosa ? Rosa : Nate;
    const int column = StatsAt.x() + StatColumn;
    for (int i = 0; i < int(v.rows.size()); i++)
    {
        const EvPageView::Row& row = v.rows[i];
        const QRect r = RowAt(i);
        const bool picked = i == v.picked;
        const int wide = StatsAt.width() - StatColumn - 8;
        if (picked)
        {
            const QRect paper(column + 2, r.y(), wide, StatHigh - 2);
            ui.fill(QRect(r.x() + 6, r.y(), StatColumn - 6, StatHigh - 2), tones.label);
            ui.fill(paper, tones.line);
            ui.fill(paper.adjusted(2, 2, -2, -2), tones.paper);
        }
        else if (i + 1 < int(v.rows.size()) && i + 1 != v.picked) RowLine(ui, column + 2, r.y() + StatHigh - 2, wide);
        RowName(ui, QRect(r.x(), r.y() - 2, StatColumn, StatHigh), row.name, NatureInk(row.nature), NatureSign(row.nature));
        const bool changed = !row.why.isEmpty();
        ui.text(QRect(column + 4, r.y() + 34, 68, Line), QString::number(row.value), changed ? UiInks::Red : UiInks::Soft, UiType::Note, UiPainter::Centre);
        EvBar(ui, QRect(878, r.y() + 42, BarWide(v.phone), 16), row.evs, row.once, v.may);
        const QRect evs = EvsAt(i, v.phone);
        ui.text(evs, QString::number(row.evs), UiInks::Soft, UiType::Note, UiPainter::Right);
        if (changed) ui.text(QRect(878, r.y() + 74, evs.x() + evs.width() - 878, FineHigh), Short(row.why), UiInks::Red, Fine);
        for (int k = 0; k < 4; k++) DrawButton(ui, ButtonAt(i, k, v.phone), k, row.can[k], picked, rosa);
    }
}

// ---- what its affixes do ---------------------------------------------------------------------------
// Up to four are told in words, each as high as it needs, in small letters only when it is a long one; more have only
// their name and their number
void DrawAffixes(UiPainter& ui, const EvPageView& v, bool rosa)
{
    ui.table(AffixesAt, 0, {20, 0});
    ui.text(QRect(AffixesAt.x() + 24, AffixesAt.y() + 24, 300, Line), "Affix Bonuses", UiInks::Ink, UiType::Note);
    const int x = AffixesAt.x() + 24, line = AffixesAt.x() + 6, wide = AffixesAt.width() - 12, n = int(v.affixes.size());
    RowLine(ui, line, AffixFrom - 2, wide);
    if (!n) { ui.text(QRect(x, AffixFrom + 24, AffixWide, Line), "None.", UiInks::Soft, UiType::Note); return; }
    const bool told = n <= 4;
    std::vector<QStringList> words;
    std::vector<bool> note;
    std::vector<int> high;
    int all = 0;
    for (const EvPageView::Affix& a : v.affixes)
    {
        words.push_back(told ? ui.lines(a.text, AffixWide, UiType::Note) : QStringList());
        note.push_back(words.back().size() <= NoteLines);
        if (!note.back()) words.back() = ui.lines(a.text, AffixWide, Fine);
        high.push_back(!told ? AffixLow : note.back() ? AffixHigh : std::max(AffixHigh, AffixWords + int(words.back().size()) * AffixStep + AffixFoot));
        all += high.back();
    }
    if (all > AffixRoom) high.assign(n, AffixRoom / n / 2 * 2);   // (then words that are too long end in "…")
    const RowTones& tones = rosa ? Rosa : Nate;
    int y = AffixFrom;
    for (int i = 0; i < n; y += high[i++])
    {
        const EvPageView::Affix& a = v.affixes[i];
        if (a.lit)
        {
            ui.fill(QRect(line, y, wide, high[i] - 2), tones.line);
            ui.fill(QRect(line + 2, y + 2, wide - 4, high[i] - 6), tones.paper);
        }
        RowLine(ui, line, y + high[i] - 2, wide);
        ui.text(QRect(x, y + (told ? 12 : 10), AffixWide, Line), a.name, a.prefix ? UiInks::Name : UiInks::Red, UiType::Note);
        const QRect foot(x, y + high[i] - (told ? 28 : 34), AffixWide, FineHigh);
        const int from = y + AffixWords + (note[i] && words[i].size() == 1 ? NoteStep / 4 : 0);   // (one line alone: nearer the middle)
        if (told) Lines(ui, QRect(x, from, AffixWide, foot.y() - 4 - from), words[i], UiInks::Soft, note[i] ? NoteStep : AffixStep, note[i] ? UiType::Note : Fine);
        if (a.now.isEmpty()) { ui.text(foot, "EVs don't change it", Aside, Fine); continue; }
        const int most = ui.text(foot, "max " + a.most, Aside, Fine, UiPainter::Right) + 12;
        ui.text(foot.adjusted(0, 0, -most, 0), told && !a.split.isEmpty() ? Short(a.split) : a.now + " now", a.split.isEmpty() ? Aside : Gained, Fine);
    }
}

// ---- the parts of either page ------------------------------------------------------------------------
void DrawHead(UiPainter& ui)
{
    ui.text(QRect(76, 86, 144, Line), "Stats", UiInks::Title, UiType::Note);
    ui.fill(QRect(78, 132, 1772, 2), UiColours::Box);
}

using Piece = std::function<void(const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw)>;
void Columns(const Piece& piece, const EvPageView& v, bool rosa)
{
    PictureKey facts("stats.facts");
    v.plate.add(facts);
    facts << v.hp << v.maxHp << v.evs << v.evsMost << v.may << v.most << v.rows.empty();
    piece(Left, facts, [&](UiPainter& ui) { DrawFacts(ui, v); });
    PictureKey stats("stats.rows");
    stats << v.picked << v.may << v.phone;
    for (const EvPageView::Row& r : v.rows) stats << r.name << r.nature << r.value << r.why << r.evs << r.once << r.can[0] << r.can[1] << r.can[2] << r.can[3];
    piece(Middle, stats, [&](UiPainter& ui) { DrawStats(ui, v, rosa); });
    PictureKey affixes("stats.affixes");
    for (const EvPageView::Affix& a : v.affixes) affixes << a.prefix << a.name << a.text << a.now << a.most << a.split << a.lit;
    piece(Side, affixes, [&](UiPainter& ui) { DrawAffixes(ui, v, rosa); });
}

void TouchRows(const std::function<void(const QString& name, const QRect& r)>& touch, const EvPageView& v)
{
    constexpr const char* Keys[] = {"none", "less", "more", "most"};
    for (int i = 0; i < int(v.rows.size()); i++)
    {
        const QString stat = QString::number(v.rows[i].stat);
        touch(QString(EvPageLook::Target) + "row:" + stat, RowAt(i));
        for (int k = 0; k < 4; k++)
        {
            const QRect r = ButtonAt(i, k, v.phone);
            touch(QString(EvPageLook::Target) + Keys[k] + ":" + stat, v.phone ? QRect(r.x() - 2, RowAt(i).y(), 84, StatHigh) : r);
        }
    }
}
}

void EvPageLook::Paint(UiPage& page, bool rosa, const EvPageView& v, const UiPrompts& tips)
{
    // the window in five pieces, each with what stands on it: another stat, a press, draws only what says it
    page.back(UiColours::Shade);
    const auto piece = [&](const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw) {
        page.piece(r, key, [&](UiPainter& ui) {
            ui.window(Window, UiGround::Blueprint(), UiColours::RimViolet);
            Beams(ui);
            draw(ui);
        });
    };
    piece(Head, PictureKey("stats.head"), DrawHead);
    Columns(piece, v, rosa);
    piece(Foot, PictureKey("stats.foot") << v.said << tips.key(), [&](UiPainter& ui) {
        BagShapes::Said(ui, v.said, QString(), Say);
        tips.draw(ui, Prompts, UiPainter::Right);
        ui.octagon(BagShapes::Close, 9, UiState::Plain, "sign.close");
        ui.octagon(BagShapes::Back, 9, UiState::Plain, "sign.back");
    });
    PictureKey figure("stats.figure");
    v.figure.add(figure);
    page.piece(FigureAt, figure, [&](UiPainter& ui) { Figure(ui, v.figure); });

    page.touch("party.window", Window);
    page.touch("party.close", BagShapes::Close);
    page.touch("party.back", BagShapes::Back);
    TouchRows([&](const QString& name, const QRect& r) { page.touch(name, r); }, v);
}

QRectF EvPageLook::PaintPhone(QPainter& p, UiPage& page, bool rosa, const EvPageView& v, PageScroll& scroll, UiScroll& more, qint64 nowMs, bool keep)
{
    constexpr QRect Close(1674, 48, 84, 76), Back = Close.translated(92, 0);
    MonPhone::Page on(p, page, FootTop, MonPhone::SaidHigh, scroll, more, nowMs, keep);
    page.back(UiColours::Shade);
    on.head(PictureKey("stats.phone.head"), [&](UiPainter& ui) {
        DrawHead(ui);
        ui.octagon(Close, 9, UiState::Plain, "sign.close");
        ui.octagon(Back, 9, UiState::Plain, "sign.back");
    });
    on.foot(PictureKey("stats.phone.foot") << v.said, [&](UiPainter& ui) { BagShapes::Said(ui, v.said, QString(), on.said()); });
    on.sheet([&] {
        Columns([&](const QRect& r, const PictureKey& key, const MonPhone::Draw& draw) { on.piece(r, key, draw); }, v, rosa);
        PictureKey figure("stats.figure");
        v.figure.add(figure);
        on.bare(FigureAt, figure, [&](UiPainter& ui) { Figure(ui, v.figure); });
    });
    page.touch("party.window", page.all());
    on.fixed("party.close", Close);
    on.fixed("party.back", Back);
    TouchRows([&](const QString& name, const QRect& r) { on.felt(name, r); }, v);
    return on.view();
}
