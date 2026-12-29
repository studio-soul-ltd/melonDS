/*
    Duotone: the pictures /team shows on Discord (see AccountCardLook.h). GPL-3.0, like melonDS.
*/
#include "AccountCardLook.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include <QPainter>
#include <QPolygonF>

#include "UiPainter.h"

namespace
{
namespace CardColours
{
constexpr QRgb Rim = 0xFF6D6996, Rule = 0xFFF8F8F8;
constexpr UiInk Prefix = {0xFF8AB4FF, 0xFF142050}, Suffix = {0xFFFF8A94, 0xFF4A1020}, None = {0xFFA8A4C8, 0xFF101020};
constexpr UiInk Of(bool prefix) { return prefix ? Prefix : Suffix; }
// the hexagon: its ground and its lines, and what a stat is made of
constexpr QRgb HexGround = 0xFF383C50, HexLine = 0xFF565C74;
struct Layer { QRgb face, edge; };
constexpr Layer Own = {0xFFB8C4DC, 0xFF7888A8}, Trained = {0xFFFBE341, 0xFFD8A810}, Raised = {0xFFF04838, 0xFFA01818};
}

// the whole team's
constexpr UiType Small{0, 2}, Middle{0, 3}, Large{0, 4};
constexpr int Side = 34, Wide = AccountCardLook::Size.width(), High = AccountCardLook::Size.height();
constexpr int TypeStep = 68;

using AccountCardLook::Mon;

// The page it stands on: whose it is, a line under it, and what it is at the foot
void Ground(UiPainter& ui, const UiLine& title, const QString& command)
{
    ui.window(QRect(0, 0, Wide, High), UiGround::Blueprint(), CardColours::Rim);
    ui.text(QRect(Side, 36, 700, 48), title, Large);
    ui.fill(QRect(Side, 100, Wide - 2 * Side, 2), CardColours::Rule);
    const QRect foot(Side, High - 48, Wide - 2 * Side, 30);
    ui.text(foot, "Duotone", UiInks::Dim, Small);
    ui.text(foot, command, UiInks::Dim, Small, UiPainter::Right);
}

// Its name and its sign beside it; a long name ends in "…" and the sign stays. How wide it all is
int Name(UiPainter& ui, const QRect& r, const MonPlate& mon)
{
    constexpr int Gap = 8;
    const QString sign = mon.gender == 0 ? QStringLiteral("♂") : mon.gender == 1 ? QStringLiteral("♀") : QString();
    const int signWide = sign.isEmpty() ? 0 : Gap + ui.width(sign, Middle);
    const int wide = std::min(ui.width(mon.name, Middle), r.width() - signWide);
    ui.text(QRect(r.x(), r.y(), wide, r.height()), UiLine{{mon.name, UiInks::White, true}}, Middle);
    if (signWide) ui.text(QRect(r.x() + wide + Gap, r.y(), signWide, r.height()), sign, UiInks::Player(mon.gender == 1), Middle);
    return wide + signWide;
}

void Types(UiPainter& ui, int right, int y, const Mon& mon)
{
    const int count = int(std::count_if(mon.types.begin(), mon.types.end(), [](const QImage& t) { return !t.isNull(); }));
    for (int i = 0; i < count; i++) ui.picture(QPoint(right - TypeStep * (count - i), y), 2, mon.types[i]);
}

// At r's right; beside a long name only the word, without its shape
void Rarity(UiPainter& ui, const QRect& r, int rarity)
{
    constexpr int Shape = 36;
    const QString word = MonShapes::RarityWord(rarity);
    if (ui.width(word, Small) + Shape <= r.width()) ui.rarity(r, rarity, word, UiPainter::Right, UiInks::RarityOn::Dark, Small);
    else ui.text(r, word, UiInks::Rarity(rarity), Small, UiPainter::Right);
}

void Plate(UiPainter& ui, const QRect& r, const Mon& mon)
{
    ui.card(r, 118, UiState::Plain);
    const auto in = [&](int x, int y, int w, int h) { return QRect(r.x() + x, r.y() + y, w, h); };
    ui.picture(in(8, -12, 0, 0).topLeft(), 4, mon.icon);
    const int nameEnds = 144 + Name(ui, in(144, 14, 300, 44), mon.plate);
    ui.text(in(144, 62, 120, 30), QString("Lv.%1").arg(mon.plate.level), UiInks::White, Small);
    if (mon.plate.rarity >= 0) Rarity(ui, in(nameEnds + 12, 24, r.width() - 28 - nameEnds - 12, 26), mon.plate.rarity);
    Types(ui, r.width() + r.x() - 28, r.y() + 68, mon);
    if (!mon.affixesOn) return;
    const auto line = [&](int y, const MonAffix& a) { ui.text(in(28, y, 500, 40), a.name, CardColours::Of(a.prefix), Middle); };
    const auto first = [&](bool prefix) { return std::find_if(mon.affixes.begin(), mon.affixes.end(), [&](const MonAffix& a) { return a.prefix == prefix; }); };
    int shown = 0;
    for (bool prefix : {true, false})
        if (const auto a = first(prefix); a != mon.affixes.end()) line(130 + 44 * shown++, *a);
    if (!shown) ui.text(in(28, 130, 500, 40), "No affixes", CardColours::None, Middle);
    if (const int more = int(mon.affixes.size()) - shown; more > 0)
        ui.text(in(328, 178, 200, 30), QString("+%1 more").arg(more), UiInks::White, Small, UiPainter::Right);
}

// ---- one Pokemon, where its summary has it ---------------------------------------------------------------
constexpr int Out = 34;                            // the summary's window starts here: this picture is that window
constexpr int Left = 78, Right = 634, Column = 592, Across = 1148, Top = 154;
constexpr QRect HexAt(Right, Top, Column, 556);
constexpr QRect MoveAt(int i) { return QRect(Right, HexAt.y() + HexAt.height() + 24 + 84 * i, Column, 78); }
constexpr int FactsHigh = 2 * MonTables::FactHigh + 24, FactsLeast = MoveAt(3).y() + 78 - FactsHigh;
constexpr int Between = 24, FootHigh = 82;

// The stats clockwise from the top, as the game's own chart has them
constexpr std::array<int, 6> Clockwise{0, 1, 2, 3, 5, 4};
constexpr const char* StatNames[] = {"HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def"};

// What each stat is made of, the largest one out to the edge; a dot is two of the picture's
QImage Hexagon(const std::array<Mon::Stat, 6>& stats)
{
    constexpr int Half = 78, Radius = 75, Rings = 4;
    QImage img(2 * Half, 2 * Half, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    const auto shape = [&](const std::function<qreal(int stat)>& part) {
        QPolygonF all;
        for (int k = 0; k < 6; k++)
        {
            const qreal turn = k * std::acos(-1.0) / 3, out = Radius * part(Clockwise[k]);
            all << QPointF(Half + out * std::sin(turn), Half - out * std::cos(turn));
        }
        return all;
    };
    p.setPen(QColor(CardColours::HexLine));
    p.setBrush(QColor(CardColours::HexGround));
    p.drawPolygon(shape([](int) { return 1.0; }));
    int most = 1;
    for (const Mon::Stat& s : stats) most = std::max(most, s.now);
    // (an affix can lower a stat: nothing stands out over what it is now)
    const auto layer = [&](const CardColours::Layer& tone, int Mon::Stat::*what) {
        p.setPen(QColor(tone.edge));
        p.setBrush(QColor(tone.face));
        p.drawPolygon(shape([&](int stat) { return qreal(std::min(stats[stat].*what, stats[stat].now)) / most; }));
    };
    layer(CardColours::Raised, &Mon::Stat::now);
    layer(CardColours::Trained, &Mon::Stat::trained);
    layer(CardColours::Own, &Mon::Stat::own);
    p.setPen(QColor(CardColours::HexLine));
    p.setBrush(Qt::NoBrush);
    for (int ring = 1; ring < Rings; ring++) p.drawPolygon(shape([&](int) { return qreal(ring) / Rings; }));
    for (const QPointF& corner : shape([](int) { return 1.0; })) p.drawLine(QPointF(Half, Half), corner);
    return img;
}

void Stats(UiPainter& ui, const Mon& mon)
{
    constexpr int Step = 34, High = MonShapes::Line;
    ui.table(HexAt, 0, {16, 0});
    const QImage hexagon = Hexagon(mon.stats);
    const QPoint middle(HexAt.center().x(), 408);
    ui.picture(middle - QPoint(hexagon.width(), hexagon.height()), 2, hexagon);
    // its corners' words: over the top one, under the lowest, beside the others
    const auto say = [&](int stat, const QRect& at, UiPainter::Align align, bool ownLine) {
        const Mon::Stat& s = mon.stats[stat];
        const int nature = MonTables::NatureMoves(mon.nature, stat), more = s.now - s.trained;
        UiLine name{{StatNames[stat], UiInks::Soft}}, value{{QString::number(s.now), UiInks::Ink}};
        if (nature) name.push_back({" " + MonShapes::NatureSign(nature), nature > 0 ? UiInks::Red : UiInks::Name});
        if (more) value.push_back({QString(" %1%2").arg(more > 0 ? "+" : "").arg(more), UiInks::Red});
        std::vector<UiLine> lines{name, value, UiLine{{QString("%1 EVs").arg(s.evs), UiInks::Soft}}};
        if (!ownLine)
        {
            name.push_back({"  ", UiInks::Soft});
            name.insert(name.end(), value.begin(), value.end());
            lines = {name, lines[2]};
        }
        for (size_t i = 0; i < lines.size(); i++) ui.text(QRect(at.x(), at.y() + int(i) * Step, at.width(), High), lines[i], UiType::Note, align);
    };
    const QRect whole(HexAt.x() + 20, 0, HexAt.width() - 40, 0);
    constexpr int Beside = 140, Upper = 282, Lower = 432;
    const auto side = [&](int y, bool right) { return QRect(right ? whole.right() + 1 - Beside : whole.x(), y, Beside, 0); };
    say(Clockwise[0], whole.translated(0, 178), UiPainter::Centre, false);
    say(Clockwise[1], side(Upper, true), UiPainter::Left, true);
    say(Clockwise[2], side(Lower, true), UiPainter::Left, true);
    say(Clockwise[3], whole.translated(0, 574), UiPainter::Centre, false);
    say(Clockwise[4], side(Lower, false), UiPainter::Right, true);
    say(Clockwise[5], side(Upper, false), UiPainter::Right, true);

    struct Key { const char* word; CardColours::Layer tone; };
    std::vector<Key> keys{{"Its own", CardColours::Own}, {"EVs", CardColours::Trained}};
    if (mon.affixesOn) keys.push_back({"Affixes", CardColours::Raised});
    constexpr int Square = 20, Near = 10, Apart = 36, KeyTop = 660;
    int wide = -Apart;
    for (const Key& k : keys) wide += Square + Near + ui.width(k.word, UiType::Note) + Apart;
    int x = middle.x() - wide / 2;
    for (const Key& k : keys)
    {
        const QRect square(x, KeyTop + 6, Square, Square);
        ui.fill(square, k.tone.edge);
        ui.fill(square.adjusted(2, 2, -2, -2), k.tone.face);
        const int word = ui.width(k.word, UiType::Note);
        ui.text(QRect(x + Square + Near, KeyTop, word, High), k.word, UiInks::Soft, UiType::Note);
        x += Square + Near + word + Apart;
    }
}

template <class Draw>
QImage Picture(const RomArt& art, bool rosa, QSize size, const Draw& draw, QPoint from = {})
{
    QImage all(size, QImage::Format_ARGB32_Premultiplied);
    all.fill(Qt::black);
    QPainter p(&all);
    p.translate(-from);
    UiPainter ui(p, art, rosa);
    draw(ui);
    return all;
}
}

QImage AccountCardLook::Team(const RomArt& art, const Who& who, const std::vector<Mon>& mons)
{
    return Picture(art, who.rosa, Size, [&](UiPainter& ui) {
        const QString trainer = who.trainer.isEmpty() ? QString() : "Trainer: " + who.trainer;
        Ground(ui, UiLine{{who.player, UiInks::White, true}, {"'s team", UiInks::White}}, "/team");
        ui.text(QRect(Wide - Side - 400, 44, 400, 34), UiLine{{trainer, UiInks::Title, true}}, Middle, UiPainter::Right);
        for (int i = 0; i < 6; i++)
        {
            const QRect r(Side + 578 * (i % 2), 126 + 248 * (i / 2), 556, 232);
            if (i < int(mons.size())) Plate(ui, r, mons[i]);
            else ui.card(r, 118, UiState::Locked);
        }
    });
}

QImage AccountCardLook::One(const RomArt& art, const Who& who, const std::vector<Mon>& mons, int at)
{
    const Mon& mon = mons.at(at);
    // how high it gets comes first: the strips' words push down what stands under them
    int facts = FactsLeast;
    Picture(art, who.rosa, {1, 1}, [&](UiPainter& ui) { facts = std::max(facts, MonTables::Strips(ui, mon.strips) + 16); });
    int end = facts + FactsHigh;
    const MonTables::AffixPlace place{QPoint(Left, end + Between), Across, 16, 0, Out + OneMost - FootHigh - end - Between, false};
    if (mon.affixesOn)
        for (const MonTables::AffixTable& table : MonTables::LayAffixes(art, mon.affixes, place).tables) end = std::max(end, table.at.y() + table.at.height());

    const QRect window(Out, Out, OneWide, end + FootHigh - Out);
    return Picture(art, who.rosa, window.size(), [&](UiPainter& ui) {
        ui.window(window, UiGround::Blueprint(), UiColours::RimViolet);
        MonShapes::Beams(ui, {}, window.y() + window.height());
        ui.text(QRect(Left, 72, Across, 48), UiLine{{who.player, UiInks::Title, true}, {"'s ", UiInks::Title}, {mon.plate.name, UiInks::Title, true}});
        ui.fill(QRect(Left, 130, Across, 2), UiColours::Box);

        MonShapes::Figure(ui, mon.figure);
        MonShapes::Plate(ui, mon.plate);
        MonTables::Strips(ui, mon.strips);
        const QRect table(Left, facts, MonShapes::BlockWide, FactsHigh);
        ui.table(table, MonTables::Labels, {0, 8});
        MonTables::Fact(ui, table, facts + 12, MonTables::NatureFact(mon.nature), true);
        MonTables::ValueLine(ui, table, MonTables::Labels, facts + 12 + MonTables::FactHigh - 2);
        MonTables::Fact(ui, table, facts + 12 + MonTables::FactHigh, {"Type", {}, UiInks::Soft, {}, mon.types}, true);

        Stats(ui, mon);
        for (int i = 0; i < 4; i++) MonTables::Move(ui, MoveAt(i), MonTables::MoveState::Plain, who.rosa, mon.moves[i].name, mon.moves[i].sign);
        if (mon.affixesOn) MonTables::Affixes(ui, art, mon.affixes, mon.plate.rarity, place, true);

        const QRect foot(Left, window.y() + window.height() - 56, Across, MonShapes::Line);
        ui.text(foot, "Duotone", UiInks::Dim, UiType::Note);
        ui.text(foot, QString("/team %1").arg(at + 1), UiInks::Dim, UiType::Note, UiPainter::Right);
    }, window.topLeft());
}
