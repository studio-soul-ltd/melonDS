#include "MonTables.h"

#include <algorithm>

#include "SummaryToday.h"

using namespace MonShapes;
using namespace MonTables;

namespace MonTableColours
{
// a move's plate, from outside: its edge, its line (lighter at the top, darker at the foot), the line's shade, the face
struct PlateTones { QRgb edge, top, line, foot, shade, inner, face; };
constexpr PlateTones PlatePlain = {0xFF202020, 0xFFC369F3, 0xFFBA59F3, 0xFFB249EB, 0xFF7130AA, 0xFF202020, 0xFF303030},
                     PlateNate = {0xFF202020, 0xFFA8D8FF, 0xFFA8D8FF, 0xFFA8D8FF, 0xFF1C4F9C, 0xFF202020, 0xFF215A9C},
                     PlateRosa = {0xFF202020, 0xFFFFB8C8, 0xFFFFB8C8, 0xFFFFB8C8, 0xFF9C2440, 0xFF202020, 0xFFB8304E},
                     PlateLifted = {0xFF202020, 0xFFF8E038, 0xFFF8E038, 0xFFF8E038, 0xFFA08000, 0xFF202020, 0xFF303030};
}
using namespace MonTableColours;

namespace
{
// A plate pointed at both ends, a column every two rows
void DrawPlate(UiPainter& ui, const QRect& r, const PlateTones& t)
{
    constexpr int Dot = 2, Deep = 10, Least = 2;
    const int high = r.height() / Dot, wide = r.width() / Dot;
    const auto in = [&](int row) { return std::max(Least, Deep - std::min(row, high - 1 - row) / 2); };
    const auto span = [&](int row, int from, int to, QRgb colour) { ui.fill(QRect(r.x() + from * Dot, r.y() + row * Dot, (to - from) * Dot, Dot), colour); };
    for (int row = 0; row < high; row++)
    {
        const int end = std::min(row, high - 1 - row), from = in(row);
        if (end == 0) { span(row, from, wide - from, t.edge); continue; }
        // where the edge steps the line is as long as the step, so it stays whole
        const int line = from + 1, next = line + 1 + (end > 1 && in(end - 1) > from ? 1 : 0);
        span(row, from, wide - from, t.edge);
        span(row, line, wide - line, row < 12 || end == 1 ? t.top : row < 27 ? t.line : t.foot);
        if (end == 1) continue;
        span(row, next, wide - next, row == high - 3 ? t.shade : t.inner);
        if (end > 2) span(row, next + 1, wide - next - 1, t.face);
    }
}

// The first that all of them fit with
constexpr AffixRows Roomy = {24, 80, 40, 34, UiType::Note}, Tight = {12, 50, 34, 12, UiType::Note}, Smallest = {12, 48, 24, 12, Fine};

constexpr int AffixTop = 24, RarityHigh = 80;

int AffixHigh(const RomArt& art, const MonAffix& a, const AffixRows& how, int wide)
{
    const auto lines = [&](const QString& words) { return int(UiText::Wrap(art, words, wide, how.type).size()); };
    const int most = lines(a.subtitle) + std::max({1, lines(a.plain), lines(a.numbers) + lines(a.numbersSplit)});
    return how.words + (most - 1) * how.step + UiText::High(how.type) + how.under;
}
}

void MonStrips::add(PictureKey& key) const { key << ability << abilityWords << item << itemWords << itemPicture.cacheKey(); }

// A row's values: from its table's dark side to a little before its end
QRect MonTables::ValueAt(const QRect& table, int column, int y, int high) { return QRect(table.x() + column + 20, y + (high - Line) / 2, table.width() - column - 44, Line); }

void MonTables::ValueLine(UiPainter& ui, const QRect& table, int column, int y) { RowLine(ui, table.x() + column + 2, y, table.width() - column - 8); }

void MonTables::Fact(UiPainter& ui, const QRect& table, int y, const MonFact& f, bool phone)
{
    RowName(ui, QRect(table.x(), y, table.width(), FactHigh), f.label);
    const QRect at = ValueAt(table, Labels, y, FactHigh);
    int x = at.x();
    for (const QImage& sign : f.signs)
        if (!sign.isNull()) { ui.picture(QPoint(x, at.y() - 1), 2, sign); x += 68; }
    if (f.value.isEmpty()) return;
    // (on a phone both can be read, as long as the row has room for them)
    const bool large = phone && ui.width(f.value, UiType::Note) + 12 + ui.width(f.more, UiType::Note) <= at.width();
    const int more = f.more.isEmpty() ? 0 : ui.width(f.more, FineOn(large)) + 12, room = at.width() - more;
    const int wide = ui.text(at.adjusted(0, 0, -more, 0), UiLine{{f.value, f.ink, true}}, ui.width(f.value, UiType::Note) <= room ? UiType::Note : Fine);
    if (more) ui.text(large ? QRect(at.x() + wide + 12, at.y(), more, Line) : QRect(at.x() + wide + 12, at.y() + 4, more, 18), f.more, Aside, FineOn(large));
}

MonFact MonTables::NatureFact(int nature)
{
    static constexpr const char* Moved[] = {"Atk", "Def", "Spe", "SpA", "SpD"};
    const int raised = nature / 5, lowered = nature % 5;
    return {"Nature", SummaryToday::Natures[nature], UiInks::Name, raised == lowered ? QString("no change") : QString("+%1 -%2").arg(Moved[raised], Moved[lowered])};
}

int MonTables::NatureMoves(int nature, int stat)
{
    const int raised = nature / 5, lowered = nature % 5;
    return stat == 0 || raised == lowered ? 0 : stat - 1 == raised ? 1 : stat - 1 == lowered ? -1 : 0;
}

int MonTables::Strips(UiPainter& ui, const MonStrips& s)
{
    constexpr int Room = BlockWide - 52, Wide = 40, Close = 32;
    const QStringList does = ui.lines(s.abilityWords, Room, UiType::Note), item = ui.lines(s.itemWords, Room, UiType::Note);
    // (an item of three lines: closer together, so both still end over the party)
    const int step = std::max(does.size(), item.size()) > 2 ? Close : Wide;
    const int under = BlockUnder(ui, QPoint(78, 612), {"Ability", s.ability, {}, does}, step, 2);
    return BlockUnder(ui, QPoint(78, step == Wide ? 756 : under + 12), {"Item", s.item.isEmpty() ? QString("None") : s.item, s.itemPicture, item}, step, 2);
}

void MonTables::Move(UiPainter& ui, const QRect& r, MoveState state, bool rosa, const QString& name, const QImage& sign)
{
    DrawPlate(ui, r, state == MoveState::Lifted ? PlateLifted : state == MoveState::Plain ? PlatePlain : rosa ? PlateRosa : PlateNate);
    const int middle = r.y() + (r.height() - 32) / 2;
    const QRect at(r.x() + 120, middle, 320, Line);
    if (name.isEmpty()) { ui.text(at, "-", UiInks::Dim, UiType::Note); return; }
    ui.picture(QPoint(r.x() + 40, middle), 2, sign);
    ui.text(at, name, UiInks::White, UiType::Note);
}

MonTables::AffixPage MonTables::LayAffixes(const RomArt& art, const std::vector<MonAffix>& affixes, const AffixPlace& place)
{
    // over four: the prefixes beside the suffixes
    const bool two = affixes.size() > 4;
    const int wide = two ? (place.wide - place.gap) / 2 : place.wide;
    AffixPage page;
    for (const AffixRows& how : {Roomy, Tight, Smallest})
    {
        page = {how, {}, {}};
        int most = 0;
        for (int t = 0; t < (two ? 2 : 1); t++)
        {
            AffixTable table{QRect(place.at.x() + t * (wide + place.gap), place.at.y(), wide, 0), two ? 120 : Labels, t == 0, {}};
            page.tables.push_back(table);
        }
        // (with none, a line under the rarity says so)
        std::vector<int> foot(page.tables.size(), place.at.y() + AffixTop + (affixes.empty() ? 2 : 1) * RarityHigh);
        for (const MonAffix& a : affixes)
        {
            const int t = two && !a.prefix ? 1 : 0;
            AffixTable& table = page.tables[t];
            const int high = AffixHigh(art, a, how, table.at.width() - table.column - 44);
            page.where.push_back({t, int(table.rows.size())});
            table.rows.emplace_back(table.at.x(), foot[t], table.at.width(), high);
            foot[t] += high;
        }
        for (int y : foot) most = std::max(most, y + 8 - place.at.y());
        for (AffixTable& table : page.tables) table.at.setHeight(std::clamp(most, place.least, place.grows ? std::max(most, place.least) : place.most) / 2 * 2);
        if (most <= place.most || (place.grows && how.step == Tight.step)) break;   // (it grows: no smaller letters)
    }
    return page;
}

void MonTables::Affixes(UiPainter& ui, const RomArt& art, const std::vector<MonAffix>& affixes, int rarity, const AffixPlace& place, bool phone)
{
    const AffixPage page = LayAffixes(art, affixes, place);
    for (const AffixTable& table : page.tables)
    {
        ui.table(table.at, table.column, {16, 0});
        const int y = table.at.y() + AffixTop;
        ValueLine(ui, table.at, table.column, y + RarityHigh - 2);
        const QRect at = ValueAt(table.at, table.column, y, RarityHigh);
        if (table.rarity)
        {
            RowName(ui, QRect(table.at.x(), y, table.at.width(), RarityHigh), "Rarity");
            const int wide = ui.rarity(at, std::max(0, rarity), RarityWord(rarity));
            const int n = int(affixes.size());
            if (n && page.tables.size() == 1) ui.text(phone ? QRect(at.x() + wide + 20, at.y(), 200, Line) : QRect(at.x() + wide + 20, at.y() + 6, 200, 18), n == 1 ? QString("1 affix") : QString("%1 affixes").arg(n), Often, FineOn(phone));
        }
        else
        {
            RowName(ui, QRect(table.at.x(), y, table.at.width(), RarityHigh), "Affixes");
            ui.text(at, QString::number(affixes.size()), UiInks::Soft, UiType::Note);
        }
        if (affixes.empty()) ui.text(at.translated(0, RarityHigh), "A plain Pokémon: no rarity, no affixes.", UiInks::Soft, UiType::Note);
    }
    for (size_t i = 0; i < affixes.size(); i++)
    {
        const MonAffix& a = affixes[i];
        const AffixTable& table = page.tables[page.where[i].first];
        const QRect& row = table.rows[page.where[i].second];
        const AffixRows& how = page.how;
        RowName(ui, row, a.prefix ? "Prefix" : "Suffix");
        const QRect at(row.x() + table.column + 20, row.y() + how.name, row.width() - table.column - 44, Line);
        const int often = a.often.isEmpty() ? 0 : ui.text(phone ? at : at.adjusted(0, 4, 0, -8), a.often, Often, FineOn(phone), UiPainter::Right) + 12;
        ui.text(at.adjusted(0, 0, -often, 0), a.name, a.prefix ? UiInks::Name : UiInks::Red, UiType::Note);
        const QStringList subtitle = ui.lines(a.subtitle, at.width(), how.type), text = ui.lines(a.text, at.width(), how.type), split = ui.lines(a.split, at.width(), how.type);
        int y = row.y() + how.words;
        const int foot = std::min(row.y() + row.height(), table.at.y() + table.at.height() - 8);
        for (const auto& [lines, ink] : {std::pair<const QStringList&, UiInk>{subtitle, Aside}, {text, UiInks::Soft}, {split, Aside}})
        {
            if (lines.isEmpty() || y + UiText::High(how.type) > foot) continue;
            Lines(ui, QRect(at.x(), y, at.width(), foot - y), lines, ink, how.step, how.type);
            y += int(lines.size()) * how.step;
        }
        if (page.where[i].second + 1 < int(table.rows.size())) ValueLine(ui, table.at, table.column, row.y() + row.height() - 2);
    }
}
