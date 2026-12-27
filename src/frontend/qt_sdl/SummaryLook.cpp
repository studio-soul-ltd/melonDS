#include "SummaryLook.h"

#include <algorithm>
#include <functional>

#include "MenuBagShapes.h"

using namespace MonShapes;

// What only the summary has
namespace SummaryColours
{
constexpr UiInk Dim = {0xFFA8A4C8, 0xFF101020}, Cap = {0xFFF8C060, 0xFF402000};
constexpr UiInk Aside = {0xFFA0A8B8, 0xFFF0F4F8}, Often = {0xFF9098A8, 0xFFE0E8F0};   // small words on paper
constexpr UiInk When = {0xFF3060E8, 0xFFE8EEF4};
constexpr UiColours::Bar Exp = {0xFF202020, 0xFFFBFBFB, 0xFF2848F8, 0xFF0000D3}, ExpHeld = {0xFF202020, 0xFFFBFBFB, 0xFFFBE341, 0xFFD8A810};
// a marking: its octagon and its sign, on and off; the picked one has the player's lines
constexpr UiColours::Octagon MarkOff = {{0xFF6D757D, 0xFFFFFFFF, 0xFFE4EAEE, 0xFFBEC7CF}}, MarkOn = {{0xFF000000, 0xFFFFD0DC, 0xFFFF7AA8, 0xFF9C2440}};
constexpr UiInk SignOff = {0xFF9AA2B0, 0xFFFFFFFF}, SignOn = {0xFFFFFFFF, 0xFF9C2440};
// a move's plate, from outside: its edge, its line (lighter at the top, darker at the foot), the line's shade, the face
struct PlateTones { QRgb edge, top, line, foot, shade, inner, face; };
constexpr PlateTones Plain = {0xFF202020, 0xFFC369F3, 0xFFBA59F3, 0xFFB249EB, 0xFF7130AA, 0xFF202020, 0xFF303030},
                     Nate = {0xFF202020, 0xFFA8D8FF, 0xFFA8D8FF, 0xFFA8D8FF, 0xFF1C4F9C, 0xFF202020, 0xFF215A9C},
                     Rosa = {0xFF202020, 0xFFFFB8C8, 0xFFFFB8C8, 0xFFFFB8C8, 0xFF9C2440, 0xFF202020, 0xFFB8304E},
                     Lifted = {0xFF202020, 0xFFF8E038, 0xFFF8E038, 0xFFF8E038, 0xFFA08000, 0xFF202020, 0xFF303030};
constexpr UiInk Pp = {0xFFC8C4E8, 0xFF101020};
}
using namespace SummaryColours;
using Tab = SummaryView::Tab;

namespace
{
// ---- where things stand ----------------------------------------------------------------------------
constexpr int High = 1080, FootTop = High - 68;   // the page's height, and where its foot starts: what stands low hangs on it
constexpr QRect Window(34, 34, 1852, High - 68);
constexpr QRect Head(34, 34, 1852, 102), Left(34, 136, 588, FootTop - 136), Body(622, 136, 1264, FootTop - 136), Foot(34, FootTop, 1852, 34);
constexpr QRect Tips(224, 98 - UiPrompts::High / 2, 988, UiPrompts::High);
constexpr QRect TabAt[] = {Units(614, 24, 86, 38), Units(708, 24, 87, 38), Units(803, 24, 122, 38)};
constexpr QRect ButtonAt(int i) { return QRect(944 + 92 * i, 48, 84, 76); }
constexpr QRect Column(78, 136, 524, FootTop - 136);     // where a swipe steps through the party
constexpr QRect PartyAt(int i) { return QRect(88 + 84 * i, FootTop - 86, 64, 64); }
constexpr QRect FactsAt = Units(317, 77, 296, 308), ExpAt = Units(317, 409, 296, 98), StatsAt = Units(629, 77, 296, 308), MarksAt = Units(629, 409, 296, 98);
constexpr int Labels = 200;                    // a table's dark side
constexpr int FactHigh = 60, StatHigh = 68, StatMore = 32;
constexpr QRect LearnAt = Units(629, 96, 296, 172), NumbersAt = Units(317, 280, 296, 175), WordsAt = Units(629, 280, 296, 175);
constexpr QRect MoveAt(int i) { return Units(317, 96 + 44 * i, 296, 40); }
constexpr QRect Said(634, FootTop - 86, 1216, 80), SaidBeside(634, FootTop - 86, 944, 80), Change(1594, FootTop - 84, 256, 76);

QRect MarkAt(int i, bool finger) { return finger ? QRect(1270 + 96 * i, 896, 72, 72) : Units(738 + 30 * i, 430, 28, 28); }

// A row's values: from its table's dark side to a little before its end
QRect ValueAt(const QRect& table, int column, int y, int high) { return QRect(table.x() + column + 20, y + (high - Line) / 2, table.width() - column - 44, Line); }

void ValueLine(UiPainter& ui, const QRect& table, int column, int y) { RowLine(ui, table.x() + column + 2, y, table.width() - column - 8); }

// ---- the left column -------------------------------------------------------------------------------
void DrawColumn(UiPainter& ui, const SummaryView& v)
{
    Plate(ui, v.plate);
    constexpr int Room = BlockWide - 52, Wide = 40, Close = 32;
    const QStringList does = ui.lines(v.abilityWords, Room, UiType::Note), item = ui.lines(v.itemWords, Room, UiType::Note);
    // (an item of three lines: closer together, so both still end over the party)
    const int step = std::max(does.size(), item.size()) > 2 ? Close : Wide;
    const int under = BlockUnder(ui, QPoint(78, 612), {"Ability", v.ability, {}, does}, step, 2);
    BlockUnder(ui, QPoint(78, step == Wide ? 756 : under + 12), {"Item", v.item.isEmpty() ? QString("None") : v.item, v.itemPicture, item}, step, 2);

    const QRect words(88, FootTop - 108, 504, 20);
    if (!v.place.isEmpty()) { ui.text(QRect(88, FootTop - 72, 504, Line), v.place, Dim, UiType::Note); return; }
    ui.text(words, "▲▼ Pokémon", Dim, Fine);
    ui.text(words, QString("%1 / %2").arg(v.shown + 1).arg(v.count), Dim, Fine, UiPainter::Right);
    for (int i = 0; i < int(v.party.size()); i++)
    {
        const SummaryView::Place& one = v.party[i];
        const QRect r = PartyAt(i);
        ui.octagon(r, 8, !one.there ? UiState::Locked : i == v.shown ? UiState::Picked : UiState::Plain);
        if (one.there && one.egg) ui.text(r, "Egg", UiInks::White, Fine, UiPainter::Centre);
        else if (one.there) ui.picture(r.topLeft() - QPoint(0, 12), 2, one.picture);
    }
}

void AddColumn(PictureKey& key, const SummaryView& v)
{
    v.plate.add(key);
    key << v.ability << v.abilityWords << v.item << v.itemWords << v.itemPicture.cacheKey() << v.shown << v.count << v.place;
    for (const SummaryView::Place& one : v.party) key << one.there << one.egg << one.picture.cacheKey();
}

// ---- Info ------------------------------------------------------------------------------------------
void DrawFact(UiPainter& ui, const QRect& table, int y, const SummaryView::Fact& f)
{
    RowName(ui, QRect(table.x(), y, table.width(), FactHigh), f.label);
    const QRect at = ValueAt(table, Labels, y, FactHigh);
    int x = at.x();
    for (const QImage& sign : f.signs)
        if (!sign.isNull()) { ui.picture(QPoint(x, at.y() - 1), 2, sign); x += 68; }
    if (f.value.isEmpty()) return;
    const int more = f.more.isEmpty() ? 0 : ui.width(f.more, Fine) + 12, room = at.width() - more;
    const int wide = ui.text(at.adjusted(0, 0, -more, 0), UiLine{{f.value, f.ink, true}}, ui.width(f.value, UiType::Note) <= room ? UiType::Note : Fine);
    if (more) ui.text(QRect(at.x() + wide + 12, at.y() + 4, more, 18), f.more, Aside, Fine);
}

void DrawStats(UiPainter& ui, const SummaryView& v)
{
    ui.table(StatsAt, Labels, {16, 0});
    const int column = StatsAt.x() + Labels, right = StatsAt.x() + StatsAt.width();
    int y = StatsAt.y() + 32;
    for (size_t i = 0; i < v.stats.size(); i++)
    {
        const SummaryView::Stat& s = v.stats[i];
        const bool health = i == 0, raised = !s.why.isEmpty();
        const int high = StatHigh + (health && raised ? StatMore : 0);
        RowName(ui, QRect(StatsAt.x(), y, StatsAt.width(), StatHigh), s.name, NatureInk(s.nature), NatureSign(s.nature));
        // what an affix adds stands under the value, across the paper
        const int line = health || raised ? y + 4 : y + (StatHigh - Line) / 2 + 2;
        ui.text(QRect(column + 16, line, 166, Line), s.value, raised ? UiInks::Red : UiInks::Soft, UiType::Note, UiPainter::Centre);
        if (health) HpBar(ui, QPoint(column + 28, y + 36), 140, v.hp, v.maxHp);
        const int evs = raised ? line : y + (StatHigh - Line) / 2 + 2;
        EvBar(ui, QRect(column + 196, evs + 8, 124, 16), s.evs, s.evs, 252);
        ui.text(QRect(right - 72, evs, 56, Line), QString::number(s.evs), UiInks::Soft, UiType::Note, UiPainter::Right);
        if (raised) Fitting(ui, QRect(column + 20, y + high - Line - 4, right - column - 36, Line), UiLine{{s.why, UiInks::Red}});
        y += high;
        ValueLine(ui, StatsAt, Labels, y - 2);
    }
    const std::pair<const char*, const QString&> last[] = {{"EVs", v.evs}, {"IVs", v.ivs}};
    for (const auto& [name, value] : last)
    {
        RowName(ui, QRect(StatsAt.x(), y, StatsAt.width(), StatHigh), name);
        ui.text(ValueAt(StatsAt, Labels, y, StatHigh), value, UiInks::Soft, UiType::Note);
        y += StatHigh;
        if (&value == &v.evs) ValueLine(ui, StatsAt, Labels, y - 2);
    }
}

UiColours::Octagon MarkTone(bool on, bool picked, bool rosa)
{
    UiColours::Octagon tone = on ? MarkOn : MarkOff;
    if (!picked) return tone;
    const UiColours::Octagon player = UiColours::OctagonOf(UiState::Picked, rosa);
    for (int layer = 0; layer < 3; layer++) tone.layers[layer] = player.layers[layer];
    return tone;
}

void DrawMarks(UiPainter& ui, bool rosa, const SummaryView& v)
{
    constexpr const char* Signs[] = {"●", "▲", "■", "♥", "★", "◆"};
    const QString ribbons = QString::number(v.ribbons);
    if (v.finger)
    {
        // each as wide as a finger: all of the paper is theirs, the words over them
        ui.table(MarksAt, 0, {0, 12});
        const QRect words(MarksAt.x() + 28, MarksAt.y() + 26, MarksAt.width() - 56, Line);
        ui.text(words, "Markings", UiInks::Soft, UiType::Note);
        ui.text(words, "Ribbons  " + ribbons, UiInks::Soft, UiType::Note, UiPainter::Right);
    }
    else
    {
        constexpr int High = 100, Top = MarksAt.y() + 20;
        ui.table(MarksAt, Labels, {0, 12});
        RowName(ui, QRect(MarksAt.x(), Top, MarksAt.width(), High), "Markings");
        ValueLine(ui, MarksAt, Labels, Top + High - 2);
        RowName(ui, QRect(MarksAt.x(), Top + High, MarksAt.width(), FactHigh), "Ribbons");
        ui.text(ValueAt(MarksAt, Labels, Top + High, FactHigh), ribbons, UiInks::Soft, UiType::Note);
    }
    for (int i = 0; i < 6; i++)
    {
        const bool on = v.markings >> i & 1;
        const QRect r = MarkAt(i, v.finger);
        ui.octagon(r, v.finger ? 9 : 7, MarkTone(on, i == v.mark, rosa));
        ui.text(r, Signs[i], on ? SignOn : SignOff, v.finger ? UiType::Body : UiType::Note, UiPainter::Centre);
    }
}

void DrawInfo(UiPainter& ui, bool rosa, const SummaryView& v)
{
    ui.table(FactsAt, Labels, {16, 0});
    for (size_t i = 0; i < v.facts.size(); i++)
    {
        const int y = FactsAt.y() + 12 + int(i) * FactHigh;
        DrawFact(ui, FactsAt, y, v.facts[i]);
        if (i + 1 < v.facts.size()) ValueLine(ui, FactsAt, Labels, y + FactHigh - 2);
    }
    const QRect cap = Units(323, 390, 290, 15);
    ui.text(cap, v.cap, Cap, UiType::Note);
    ui.text(cap, v.until, Cap, Fine, UiPainter::Right);
    ui.table(ExpAt, Labels, {0, 8});
    for (size_t i = 0; i <= v.exp.size(); i++)
    {
        const int y = ExpAt.y() + 12 + int(i) * FactHigh;
        if (i < v.exp.size())
        {
            DrawFact(ui, ExpAt, y, v.exp[i]);
            ValueLine(ui, ExpAt, Labels, y + FactHigh - 2);
            continue;
        }
        RowName(ui, QRect(ExpAt.x(), y, ExpAt.width(), FactHigh), "EXP");
        ui.bar(QRect(ExpAt.x() + Labels + 24, y + 24, 300, 12), v.expNow, v.expMost, v.full ? ExpHeld : Exp);
    }
    DrawStats(ui, v);
    DrawMarks(ui, rosa, v);
}

void AddInfo(PictureKey& key, const SummaryView& v)
{
    for (const std::vector<SummaryView::Fact>* list : {&v.facts, &v.exp})
        for (const SummaryView::Fact& f : *list) key << f.label << f.value << f.ink.letter << f.more << f.signs[0].cacheKey() << f.signs[1].cacheKey();
    key << v.cap << v.until << v.expNow << v.expMost << v.full << v.hp << v.maxHp << v.evs << v.ivs << v.markings << v.mark << v.ribbons << v.finger;
    for (const SummaryView::Stat& s : v.stats) key << s.name << s.value << s.why << s.nature << s.evs;
}

// ---- Moves -----------------------------------------------------------------------------------------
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

void DrawMoves(UiPainter& ui, bool rosa, const SummaryView& v)
{
    ui.heading(Units(317, 77, 296, 13), "KNOWS", UiInks::White);
    for (int i = 0; i < int(v.moves.size()); i++)
    {
        const SummaryView::Move& m = v.moves[i];
        const QRect r = MoveAt(i);
        DrawPlate(ui, r, m.lifted ? Lifted : i == v.move && m.there ? (rosa ? Rosa : Nate) : Plain);
        const QRect name(r.x() + 120, r.y() + 24, 320, Line);
        if (!m.there) { ui.text(name, "-", UiInks::Dim, UiType::Note); continue; }
        ui.picture(QPoint(r.x() + 40, r.y() + 24), 2, m.sign);
        ui.text(name, m.name, UiInks::White, UiType::Note);
        ui.text(QRect(r.x() + r.width() - 152, r.y() + 30, 112, 18), m.lifted ? QString("MOVING") : m.pp, m.lifted ? UiInks::Gold : Pp, Fine, UiPainter::Right);
    }

    ui.heading(Units(629, 77, 296, 13), "CAN LEARN", UiInks::White);
    constexpr int Signs = 112, RowHigh = 44;
    ui.table(LearnAt, Signs, {16, 0});
    const int rows = int(v.learns.size()) + (v.learnsMore > 0);
    for (int i = 0; i < rows; i++)
    {
        const int y = LearnAt.y() + 24 + i * RowHigh;
        const QRect at = ValueAt(LearnAt, Signs, y, RowHigh);
        if (i == int(v.learns.size())) ui.text(at, QString("+%1 more").arg(v.learnsMore), UiInks::Soft, UiType::Note);
        else
        {
            const SummaryView::Learn& one = v.learns[i];
            ui.picture(QPoint(LearnAt.x() + 24, y + 6), 2, one.sign);
            ui.text(at.adjusted(0, 0, -100, 0), one.name, UiInks::Soft, UiType::Note);
            ui.text(at.adjusted(0, 4, 4, -8), one.when, When, Fine, UiPainter::Right);
        }
        if (i + 1 < SummaryLook::Learns) ValueLine(ui, LearnAt, Signs, y + RowHigh - 2);
    }
    if (!rows) ui.text(ValueAt(LearnAt, Signs, LearnAt.y() + 24, RowHigh), "Nothing new for now.", UiInks::Soft, UiType::Note);

    constexpr int NumberHigh = 62;
    ui.table(NumbersAt, Labels, {16, 0});
    const std::pair<const char*, const QString&> numbers[] = {{"Move", v.facing.name}, {"Power", v.facing.power}, {"Accuracy", v.facing.accuracy}, {"Priority", v.facing.priority}, {"Target", v.facing.target}};
    int y = NumbersAt.y() + 24;
    for (const auto& [label, value] : numbers)
    {
        RowName(ui, QRect(NumbersAt.x(), y, NumbersAt.width(), NumberHigh), label);
        const QRect at = ValueAt(NumbersAt, Labels, y, NumberHigh);
        const bool first = &value == &v.facing.name;
        const int wide = ui.text(first ? at.adjusted(0, 0, -80, 0) : at, value, UiInks::Soft, UiType::Note);
        if (first && !v.facing.category.isNull()) ui.picture(at.topLeft() + QPoint(wide + 16, -1), 2, v.facing.category);
        y += NumberHigh;
        if (&value != &v.facing.target) ValueLine(ui, NumbersAt, Labels, y - 2);
    }
    ui.table(WordsAt, 0, {0, 12});
    const QRect words = Units(643, 300, 270, 142);
    Lines(ui, words, ui.lines(v.facing.words, words.width(), UiType::Note), UiInks::Soft, 48);

    BagShapes::Said(ui, v.said, QString(), v.change ? SaidBeside : Said);
    if (v.change) ui.pill(Change, "CHANGE MOVES", UiState::Plain);
}

void AddMoves(PictureKey& key, const SummaryView& v)
{
    for (const SummaryView::Move& m : v.moves) key << m.there << m.lifted << m.name << m.pp << m.sign.cacheKey();
    key << v.move << v.facing.name << v.facing.power << v.facing.accuracy << v.facing.priority << v.facing.target << v.facing.words << v.facing.category.cacheKey();
    key << v.learns.size() << v.learnsMore << v.said << v.change;
    for (const SummaryView::Learn& one : v.learns) key << one.name << one.when << one.sign.cacheKey();
}

// ---- Affixes ---------------------------------------------------------------------------------------
// How an affix's row is laid out: its name and its words from its top, the words' lines, what is left under them.
// The first that all of them fit with
struct AffixRows { int name, words, step, under; UiType type; };
constexpr AffixRows Roomy = {24, 80, 40, 34, UiType::Note}, Tight = {12, 50, 34, 12, UiType::Note}, Smallest = {12, 48, 24, 12, Fine};

struct AffixTable { QRect at; int column = 0; bool rarity = false; std::vector<QRect> rows; };
struct AffixPage { AffixRows how = Roomy; std::vector<AffixTable> tables; std::vector<std::pair<int, int>> where; };   // where: an affix's table and row

constexpr int AffixTop = 24, RarityHigh = 80, AffixLeast = 616, AffixMost = FootTop - 162;

int AffixHigh(const RomArt& art, const SummaryView::Affix& a, const AffixRows& how, int wide)
{
    const auto lines = [&](const QString& words) { return int(UiText::Wrap(art, words, wide, how.type).size()); };
    const int most = std::max({1, lines(a.plain), lines(a.numbers) + lines(a.numbersSplit)});
    return how.words + (most - 1) * how.step + UiText::High(how.type) + how.under;
}

AffixPage LayAffixes(const RomArt& art, const SummaryView& v)
{
    // over four: the prefixes beside the suffixes
    const bool two = v.affixes.size() > 4;
    AffixPage page;
    for (const AffixRows& how : {Roomy, Tight, Smallest})
    {
        page = {how, {}, {}};
        int most = 0;
        for (int t = 0; t < (two ? 2 : 1); t++)
        {
            AffixTable table{two ? QRect(634 + t * 616, 154, 600, 0) : QRect(634, 154, 1216, 0), two ? 120 : Labels, t == 0, {}};
            page.tables.push_back(table);
        }
        std::vector<int> foot(page.tables.size(), 154 + AffixTop + RarityHigh);
        for (const SummaryView::Affix& a : v.affixes)
        {
            const int t = two && !a.prefix ? 1 : 0;
            AffixTable& table = page.tables[t];
            const int high = AffixHigh(art, a, how, table.at.width() - table.column - 44);
            page.where.push_back({t, int(table.rows.size())});
            table.rows.emplace_back(table.at.x(), foot[t], table.at.width(), high);
            foot[t] += high;
        }
        for (int y : foot) most = std::max(most, y + 8 - 154);
        for (AffixTable& table : page.tables) table.at.setHeight(std::clamp(most, AffixLeast, AffixMost) / 2 * 2);
        if (most <= AffixMost) break;
    }
    return page;
}

void DrawAffixes(UiPainter& ui, const RomArt& art, const SummaryView& v)
{
    const AffixPage page = LayAffixes(art, v);
    for (const AffixTable& table : page.tables)
    {
        ui.table(table.at, table.column, {16, 0});
        const int y = table.at.y() + AffixTop;
        ValueLine(ui, table.at, table.column, y + RarityHigh - 2);
        const QRect at = ValueAt(table.at, table.column, y, RarityHigh);
        if (table.rarity)
        {
            RowName(ui, QRect(table.at.x(), y, table.at.width(), RarityHigh), "Rarity");
            const int wide = ui.rarity(at, std::max(0, v.plate.rarity), RarityWord(v.plate.rarity));
            const int n = int(v.affixes.size());
            if (n && page.tables.size() == 1) ui.text(QRect(at.x() + wide + 20, at.y() + 6, 200, 18), n == 1 ? QString("1 affix") : QString("%1 affixes").arg(n), Often, Fine);
        }
        else
        {
            RowName(ui, QRect(table.at.x(), y, table.at.width(), RarityHigh), "Affixes");
            ui.text(at, QString::number(v.affixes.size()), UiInks::Soft, UiType::Note);
        }
        if (v.affixes.empty()) ui.text(at.translated(0, RarityHigh), "A plain Pokémon: no rarity, no affixes.", UiInks::Soft, UiType::Note);
    }
    for (size_t i = 0; i < v.affixes.size(); i++)
    {
        const SummaryView::Affix& a = v.affixes[i];
        const AffixTable& table = page.tables[page.where[i].first];
        const QRect& row = table.rows[page.where[i].second];
        const AffixRows& how = page.how;
        RowName(ui, row, a.prefix ? "Prefix" : "Suffix");
        const QRect at(row.x() + table.column + 20, row.y() + how.name, row.width() - table.column - 44, Line);
        const int often = a.often.isEmpty() ? 0 : ui.text(at.adjusted(0, 4, 0, -8), a.often, Often, Fine, UiPainter::Right) + 12;
        ui.text(at.adjusted(0, 0, -often, 0), a.name, a.prefix ? UiInks::Name : UiInks::Red, UiType::Note);
        const QStringList text = ui.lines(a.text, at.width(), how.type), split = ui.lines(a.split, at.width(), how.type);
        int y = row.y() + how.words;
        const int foot = std::min(row.y() + row.height(), table.at.y() + table.at.height() - 8);
        for (const auto& [lines, ink] : {std::pair<const QStringList&, UiInk>{text, UiInks::Soft}, {split, Aside}})
        {
            if (lines.isEmpty() || y + UiText::High(how.type) > foot) continue;
            Lines(ui, QRect(at.x(), y, at.width(), foot - y), lines, ink, how.step, how.type);
            y += int(lines.size()) * how.step;
        }
        if (page.where[i].second + 1 < int(table.rows.size())) ValueLine(ui, table.at, table.column, row.y() + row.height() - 2);
    }
}

void AddAffixes(PictureKey& key, const SummaryView& v)
{
    key << v.plate.rarity;
    for (const SummaryView::Affix& a : v.affixes) key << a.prefix << a.name << a.often << a.text << a.split << a.plain << a.numbers << a.numbersSplit;
}

// ---- the head and the foot -------------------------------------------------------------------------
void DrawHead(UiPainter& ui, const SummaryView& v, const UiPrompts& tips)
{
    ui.text(QRect(76, 86, 144, Line), "Summary", UiInks::Title, UiType::Note);
    ui.fill(QRect(78, 132, 1772, 2), UiColours::Box);
    tips.draw(ui, v.buttons ? Tips.adjusted(0, 0, ButtonAt(0).x() - 16 - Tips.x() - Tips.width(), 0) : Tips);
    constexpr const char* Names[] = {"INFO", "MOVES", "AFFIXES"};
    for (int i = 0; i < 3; i++) ui.pill(TabAt[i], Names[i], i == int(v.tab) ? UiState::Picked : UiState::Plain);
    constexpr const char* Signs[] = {"sign.up", "sign.down", "sign.back"};
    for (int i = 0; i < 3 && v.buttons; i++) ui.octagon(ButtonAt(i), 9, i == v.held ? UiState::Picked : UiState::Plain, Signs[i]);
}

void DrawFoot(UiPainter& ui, const SummaryView& v)
{
    const QRect at(88, FootTop - 2, 1762, Line);
    const int foot = v.foot.isEmpty() ? 0 : ui.text(at, v.foot, v.done ? UiInks::White : UiInks::Violet, UiType::Note, UiPainter::Right) + 40;
    Fitting(ui, at.adjusted(0, 0, -foot, 0), UiLine{{v.credit, Dim, true}});
}
}

void SummaryLook::Paint(UiPage& page, const RomArt& art, bool rosa, const SummaryView& v, const UiPrompts& tips)
{
    // the window in four pieces, each with what stands on it: a move of the cursor draws only its own again. The
    // light over all of the page is behind each
    page.back(UiColours::Black);
    const auto piece = [&](const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw) {
        page.piece(r, key, [&](UiPainter& ui) {
            ui.window(Window, UiGround::Blueprint(), UiColours::RimViolet);
            Beams(ui);
            draw(ui);
        });
    };
    piece(Head, PictureKey("summary.head") << v.tab << v.buttons << v.held << tips.key(), [&](UiPainter& ui) { DrawHead(ui, v, tips); });
    PictureKey column("summary.column");
    AddColumn(column, v);
    piece(Left, column, [&](UiPainter& ui) { DrawColumn(ui, v); });
    PictureKey body(v.tab == Tab::Info ? "summary.info" : v.tab == Tab::Moves ? "summary.moves" : "summary.affixes");
    if (v.tab == Tab::Info) AddInfo(body, v);
    else if (v.tab == Tab::Moves) AddMoves(body, v);
    else AddAffixes(body, v);
    piece(Body, body, [&](UiPainter& ui) {
        if (v.tab == Tab::Info) DrawInfo(ui, rosa, v);
        else if (v.tab == Tab::Moves) DrawMoves(ui, rosa, v);
        else DrawAffixes(ui, art, v);
    });
    piece(Foot, PictureKey("summary.foot") << v.credit << v.foot << v.done, [&](UiPainter& ui) { DrawFoot(ui, v); });
    PictureKey figure("summary.figure");
    v.figure.add(figure);
    page.piece(FigureAt, figure, [&](UiPainter& ui) { Figure(ui, v.figure); });

    page.touch("summary.tab.info", TabAt[0]);
    page.touch("summary.tab.moves", TabAt[1]);
    page.touch("summary.tab.affixes", TabAt[2]);
    if (v.buttons)
    {
        page.touch("summary.up", ButtonAt(0));
        page.touch("summary.down", ButtonAt(1));
        page.touch("summary.back", ButtonAt(2));
    }
    page.touch("summary.card", Column);
    page.touch("summary.figure", FigureAt.intersected(Column));
    if (v.place.isEmpty())
        for (int i = 0; i < int(v.party.size()); i++)
            if (v.party[i].there) page.touch(QString("summary.party.%1").arg(i), PartyAt(i));
    if (v.tab == Tab::Info)
        for (int i = 0; i < 6; i++) page.touch(QString("summary.mark.%1").arg(i), MarkAt(i, v.finger));
    if (v.tab == Tab::Moves)
    {
        for (int i = 0; i < int(v.moves.size()); i++)
            if (v.moves[i].there) page.touch(QString("summary.move.%1").arg(i), MoveAt(i));
        page.touch("summary.words", WordsAt);
        if (v.change) page.touch("summary.change", Change);
    }
    if (v.tab == Tab::Affixes)
    {
        const AffixPage laid = LayAffixes(art, v);
        for (size_t i = 0; i < laid.where.size(); i++)
            page.touch(QString("summary.affix.%1").arg(i), laid.tables[laid.where[i].first].rows[laid.where[i].second] & laid.tables[laid.where[i].first].at);
    }
}
