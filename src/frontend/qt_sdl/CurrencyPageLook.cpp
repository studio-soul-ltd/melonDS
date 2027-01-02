/*
    Duotone: the currency screen's paint (GPL-3.0, same as melonDS). CurrencyPageLook.h.
*/
#include "CurrencyPageLook.h"

#include <functional>

#include "MenuBagShapes.h"

using namespace MonShapes;
using BagShapes::Window;

namespace
{
// ---- where things stand ----------------------------------------------------------------------------
constexpr QRect Head(34, 34, 1852, 102), Left(34, 136, 588, 780), Prefixes(622, 136, 622, 780), Suffixes(1244, 136, 642, 780), Foot(34, 916, 1852, 130);
constexpr QRect Tips(330, 82, 1200, UiPrompts::High), MonAt(244, 140, 192, 170), Plate(82, 322, 520, 128);
constexpr QRect Prev(110, 190, 64, 64), Next(510, 190, 64, 64);
constexpr QRect ItemName(70, 946, 310, 86), Say(390, 944, 1250, 88), Yes(1360, 950, 130, 76), No(1510, 950, 130, 76);
constexpr int ColumnTop = 160, ColumnWide = 606, SideWide = 118, HeadHigh = 88, RowHigh = 168;
constexpr QRgb SlotRim = 0xFF8A8F9E, SlotFill = 0xFF2A2F3C, PickedRim = 0xFFFBFBFB, PickedFill = 0xFF1C5AA8, Glow = 0x663A8CFF;
constexpr QRgb BarFill = 0xFF414151, MarkRim = 0xFFC89A10, MarkFill = 0xFFFFF3BD;

void Cut(UiPainter& ui, const QRect& r, QRgb colour)   // a rectangle with its corners off
{
    ui.fill(r.adjusted(6, 0, -6, 0), colour);
    ui.fill(r.adjusted(0, 6, 0, -6), colour);
    ui.fill(r.adjusted(2, 2, -2, -2), colour);
}

void Bar(UiPainter& ui, const QRect& r, const QString& words)
{
    ui.fill(r, BarFill);
    ui.text(r, words, UiInks::White, UiType::Note, UiPainter::Centre);
}

void DrawSlot(UiPainter& ui, const CurrencyPageView::Slot& s, const QRect& r, bool picked)
{
    if (picked) Cut(ui, r.adjusted(-6, -6, 6, 6), Glow);
    Cut(ui, r, picked ? PickedRim : SlotRim);
    Cut(ui, r.adjusted(3, 3, -3, -3), picked ? PickedFill : SlotFill);
    ui.icon(r.center() + QPoint(0, -4), 2, s.icon, s.able ? 1.0 : 0.35);
    ui.text(QRect(r.x(), r.bottom() - 30, r.width() - 8, 26), QString("×%1").arg(s.count), s.count ? UiInks::White : UiInks::Dim, Fine, UiPainter::Right);
}

void DrawLeft(UiPainter& ui, const CurrencyPageView& v)
{
    PlateShape(ui, Plate);
    Fitting(ui, QRect(Plate.x() + 28, Plate.y() + 26, Plate.width() - 60, Line), UiLine{{v.name, UiInks::Soft}, {v.gender == 0 ? QString(" ♂") : v.gender == 1 ? QString(" ♀") : QString(), v.gender == 0 ? UiInks::Name : UiInks::Red}});
    ui.text(QRect(Plate.x() + 28, Plate.y() + 74, 140, Line), QString("Lv. %1").arg(v.level), UiInks::Soft, UiType::Note);
    if (v.rarity >= 0) ui.rarity(QRect(Plate.x() + 200, Plate.y() + 74, Plate.width() - 232, Line), v.rarity, RarityWord(v.rarity), UiPainter::Right, UiInks::RarityOn::Paper, UiType::Note);
    for (const auto& [r, sign] : {std::pair{Prev, "<"}, std::pair{Next, ">"}})
    {
        ui.octagon(r, 7, UiState::Plain);
        ui.text(r, sign, UiInks::White, UiType::Note, UiPainter::Centre);
    }
    Bar(ui, QRect(82, 462, 510, 40), "Rarity");
    Bar(ui, QRect(82, 612, 510, 40), "Affixes");
    Bar(ui, QRect(82, 762, 130, 40), "Grade");
    Bar(ui, QRect(324, 762, 268, 40), "Fragments");
    for (int job = 1; job <= CurrencyPageView::Jobs; job++)
        if (job != v.job) DrawSlot(ui, v.held[job - 1], CurrencyPageLook::SlotAt(job), false);
    DrawSlot(ui, v.held[v.job - 1], CurrencyPageLook::SlotAt(v.job), true);   // (last: its glow lies over the others)
}

// One side's affixes, as a table: what the row is on the dark side, the affix on the paper
void DrawColumn(UiPainter& ui, const CurrencyPageView& v, int x, bool prefix)
{
    const QRect table(x, ColumnTop, ColumnWide, HeadHigh + CurrencyPageView::Side * RowHigh);
    ui.table(table, SideWide, {0, 20});
    const int paper = x + SideWide, words = paper + 18, wide = ColumnWide - SideWide - 36;
    RowName(ui, QRect(x, ColumnTop, SideWide, HeadHigh), prefix ? "Rarity" : "Affixes");
    const QRect value(words, ColumnTop + 30, wide, Line);
    if (!prefix) ui.text(value, QString::number(v.count), UiInks::Soft, UiType::Note);
    else if (v.rarity >= 0) ui.rarity(value, v.rarity, RarityWord(v.rarity), UiPainter::Left, UiInks::RarityOn::Paper, UiType::Note);
    for (int i = 0; i < CurrencyPageView::Side; i++)
    {
        const CurrencyPageView::Affix& a = (prefix ? v.prefixes : v.suffixes)[i];
        const int y = ColumnTop + HeadHigh + i * RowHigh;
        RowLine(ui, paper + 2, y - 2, ColumnWide - SideWide - 8);
        if (a.changed)
        {
            ui.fill(QRect(paper + 2, y, ColumnWide - SideWide - 8, RowHigh - 2), MarkRim);
            ui.fill(QRect(paper + 6, y + 4, ColumnWide - SideWide - 16, RowHigh - 10), MarkFill);
        }
        ui.text(QRect(x + 20, y + 12, SideWide - 20, Line), prefix ? "Prefix" : "Suffix", UiInks::White, Fine);
        if (!a.filled) { ui.text(QRect(words, y + 12, wide, Line), "empty", UiInks::Dim, UiType::Note); continue; }
        const int grade = a.grade.isEmpty() ? 0 : ui.text(QRect(words, y + 12, wide, Line), a.grade, UiInks::Soft, UiType::Note, UiPainter::Right) + 12;
        Fitting(ui, QRect(words, y + 12, wide - grade, Line), UiLine{{a.name, prefix ? UiInks::Name : UiInks::Red}});
        // (its words in the name's letters while three lines hold them, else in small ones)
        const QString said = a.subtitle.isEmpty() ? a.text : a.subtitle + "\n" + a.text;
        const bool large = ui.lines(said, wide, UiType::Note).size() <= 3;
        const UiType type = large ? UiType::Note : Fine;
        Lines(ui, QRect(words, y + 52, wide, RowHigh - 60), ui.lines(said, wide, type), UiInks::Soft, large ? 32 : 20, type);
    }
}
}  // namespace

void CurrencyPageLook::Paint(UiPage& page, const RomArt& art, bool rosa, const CurrencyPageView& v, const UiPrompts& tips)
{
    Q_UNUSED(art);
    Q_UNUSED(rosa);
    // the window in pieces, each with what stands on it: a step of the cursor draws only what says it
    page.back(UiColours::Shade);
    const auto piece = [&](const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw) {
        page.piece(r, key, [&](UiPainter& ui) {
            ui.window(Window, UiGround::Blueprint(), UiColours::RimViolet);
            Beams(ui);
            draw(ui);
        });
    };
    piece(Head, PictureKey("cur.head") << tips.key(), [&](UiPainter& ui) {
        ui.text(QRect(76, 86, 240, Line), "Currency", UiInks::Title, UiType::Note);
        tips.draw(ui, Tips, UiPainter::Left);
        ui.fill(QRect(78, 132, 1772, 2), UiColours::Box);
    });
    PictureKey left("cur.left");
    left << v.read << v.name << v.gender << v.level << v.rarity << v.job;
    for (const CurrencyPageView::Slot& s : v.held) left << s.count << s.able;
    piece(Left, left, [&](UiPainter& ui) { if (v.read) DrawLeft(ui, v); });
    for (const bool prefix : {true, false})
    {
        PictureKey column(prefix ? "cur.prefixes" : "cur.suffixes");
        column << v.read << v.rarity << v.count;
        for (const CurrencyPageView::Affix& a : prefix ? v.prefixes : v.suffixes) column << a.filled << a.changed << a.name << a.grade << a.subtitle << a.text;
        piece(prefix ? Prefixes : Suffixes, column, [&](UiPainter& ui) { if (v.read) DrawColumn(ui, v, prefix ? 628 : 1244, prefix); });
    }
    piece(Foot, PictureKey("cur.foot") << v.item << v.said << v.asking << v.yes, [&](UiPainter& ui) {
        Fitting(ui, ItemName, UiLine{{v.item, UiInks::Gold}});
        BagShapes::Said(ui, v.said, QString(), v.asking ? Say.adjusted(0, 0, Yes.x() - 20 - Say.right(), 0) : Say);
        if (v.asking)
        {
            ui.pill(Yes, "Yes", v.yes ? UiState::Picked : UiState::Plain);
            ui.pill(No, "No", v.yes ? UiState::Plain : UiState::Picked);
        }
        ui.octagon(BagShapes::Close, 9, UiState::Plain, "sign.close");
        ui.octagon(BagShapes::Back, 9, UiState::Plain, "sign.back");
    });
    PictureKey figure("cur.figure");
    v.figure.add(figure);
    page.piece(MonAt, figure, [&](UiPainter& ui) { ui.icon(MonAt.center(), 2, v.figure.picture); });

    page.touch("party.window", Window);
    page.touch("party.close", BagShapes::Close);
    page.touch("party.back", BagShapes::Back);
    if (!v.read) return;
    const QString target = Target;
    if (v.asking)
    {
        page.touch(target + "yes", Yes);
        page.touch(target + "no", No);
        return;
    }
    page.touch(target + "prev", Prev);
    page.touch(target + "next", Next);
    for (int job = 1; job <= CurrencyPageView::Jobs; job++) page.touch(target + "job:" + QString::number(job), SlotAt(job));
}
