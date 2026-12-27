/*
    Duotone: the summary's Info, Moves and Affixes tabs (GPL-3.0, same as melonDS). What they are and do:
    SummaryExtras.cpp; the card beside them: SummaryPaint.cpp.

    Affixes (Duotone's docs/MENUS.md "The affixes' grades and numbers"): each affix is a card: its name and
    what it does, in numbers while the player asks for them (AffixLines.h). A card is as tall as the longer of
    the two, so nothing moves as they change.
*/
#include "AffixScreens.h"

#include <algorithm>

#include "GameData.h"
#include "MenuScreens.h"
#include "SummaryToday.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace SummaryToday;

namespace
{
const char* MarkShapes[6] = {"●", "▲", "■", "♥", "★", "◆"};
}

// Info: two columns (the game's Info and Trainer Memo pages), the memo in one line, markings,
// Pokerus, ribbons
void AffixScreens::paintInfoTab(QPainter& p, QPointF origin, qreal s, qreal px, qreal pw, qreal y, const Mon& m, bool keepRects)
{
    Canvas c;
    c.o = origin;
    c.s = s;
    const MenuStyle::Theme th = MenuStyle::ForPlayer(rosa);
    const qreal colW = (pw - 24) / 2, labW = 108;
    auto cell = [&](int col, int rowN, const QString& label, const QString& value, const QColor& vc = Duo::Text) {
        const qreal x = px + col * (colW + 24), yy = y + rowN * 46;
        Text(p, c.r(x, yy, labW, 30), Qt::AlignLeft | Qt::AlignVCenter, label, 13, s, Duo::Dim);
        Text(p, c.r(x + labW, yy, colW - labW, 30), Qt::AlignLeft | Qt::AlignVCenter, value, 15, s, vc);
        p.save();
        p.setPen(QPen(th.frame, 1 * s));
        p.drawLine(c.r(x, yy + 38, colW, 0).topLeft(), c.r(x, yy + 38, colW, 0).topRight());
        p.restore();
    };
    cell(0, 0, QString::fromUtf8("Pokédex No."), QString::number(m.species).rightJustified(3, '0'));
    cell(0, 1, "Species", speciesName(m.species));
    {
        Text(p, c.r(px, y + 92, labW, 30), Qt::AlignLeft | Qt::AlignVCenter, "Type", 13, s, Duo::Dim);
        DuoSpeciesFacts ty;
        if (duo_data_species(u16(m.species), &ty))
        {
            // our type badges, 28 across, on the row's line (tap one: its name, paintTypeTip;
            // slots 2-3 = the Info tab's)
            qreal x = px + labW;
            for (int k = 0; k < (ty.types[0] == ty.types[1] ? 1 : 2); k++)
            {
                const int t = ty.types[k];
                const QRectF at = c.r(x, y + 93, 28, 28);
                typeDrawn[2 + k] = TypeHit{TypeMark(p, at.left(), at.center().y(), at.height(), t, typeIcon(t)), t};
                x += TypeMarkStep(t, 28, 10);
            }
        }
        p.save();
        p.setPen(QPen(th.frame, 1 * s));
        p.drawLine(c.r(px, y + 92 + 38, colW, 0).topLeft(), c.r(px, y + 92 + 38, colW, 0).topRight());
        p.restore();
    }
    // OT in its gender's colour, as the game's summary draws it (blue / red)
    cell(0, 3, "OT", m.ot.isEmpty() ? QString("?") : m.ot, m.otFemale ? Duo::Pink : Duo::Blue);
    cell(0, 4, "ID No.", QString("%1").arg(m.tid, 5, 10, QChar('0')));
    const QString item = m.item ? GameData::ItemName(m.item) : QString();
    cell(0, 5, "Held item", item.isEmpty() ? QString("None") : item);
    const QString ability = GameData::AbilityName(m.ability);
    cell(1, 0, "Ability", ability.isEmpty() ? QString("?") : ability);
    const int inc = m.nature / 5, dec = m.nature % 5;
    static const char* Raise[5] = {"Atk", "Def", "Spe", "SpA", "SpD"};
    cell(1, 1, "Nature", inc == dec ? QString("%1 (no change)").arg(Natures[m.nature])
                                    : QString("%1 (+%2 -%3)").arg(Natures[m.nature]).arg(Raise[inc]).arg(Raise[dec]));
    cell(1, 2, "Characteristic", characteristic(m));
    cell(1, 3, m.eggPlace ? "Hatched" : "Met", m.eggPlace ? placeName(m.metPlace)
                                                          : QString("%1, Lv %2").arg(placeName(m.metPlace)).arg(m.metLevel));
    cell(1, 4, m.eggPlace ? "Date hatched" : "Date met", dateText(m.metDate).isEmpty() ? QString::fromUtf8("—") : dateText(m.metDate));
    {
        const int strain = m.pokerus >> 4, days = m.pokerus & 15;
        cell(1, 5, QString::fromUtf8("Pokérus"), !strain ? QString("None") : days ? QString("Infected") : QString("Cured"),
             !strain ? Duo::Dim : days ? Duo::Amber : Duo::Green);
    }
    // the memo in the game's words (one line, wrapped)
    Text(p, c.r(px, y + 280, pw, 40), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, metLine(m), 13, s, Duo::Dim, false);
    // markings: six toggles (a tap, or A then Left / Right / A), ribbons on the right
    const qreal my = y + 332;
    Text(p, c.r(px, my, 100, 44), Qt::AlignLeft | Qt::AlignVCenter, "MARKINGS", 13, s, Duo::Dim);
    for (int k = 0; k < 6; k++)
    {
        const QRectF r = c.r(px + 104 + k * 54, my, 44, 44);
        if (keepRects) markRects[k] = r;
        const bool on = m.markings & (1 << k);
        Rounded(p, r, 10 * s, on ? th.you : th.surfaceRaised, on ? th.youLight : th.frame, 1.5 * s);
        Text(p, r, Qt::AlignCenter, QString::fromUtf8(MarkShapes[k]), 18, s, on ? QColor(255, 255, 255) : Duo::Dim);
        if (markMode && k == markFocus)
        {
            QPainterPath path;
            path.addRoundedRect(r.adjusted(-4 * s, -4 * s, 4 * s, 4 * s), 13 * s, 13 * s);
            MenuStyle::DrawSelection(p, path, 3 * s, th);
        }
    }
    Text(p, c.r(px + pw - 150, my, 100, 44), Qt::AlignRight | Qt::AlignVCenter, "RIBBONS", 13, s, Duo::Dim);
    {
        const QRectF r = c.r(px + pw - 42, my + 4, 42, 36);
        Rounded(p, r, 18 * s, th.surfaceRaised, m.ribbons ? Duo::Amber : th.frame, 1.5 * s);
        Text(p, r, Qt::AlignCenter, QString::number(m.ribbons), 15, s, m.ribbons ? Duo::Amber : Duo::Dim);
    }
    // the last write's line
    if (noteAt >= 0 && clock.elapsed() - noteAt < 2500)
        Text(p, c.r(px, y + 396, pw, 26), Qt::AlignLeft | Qt::AlignVCenter, note, 13, s, Duo::Green);
    else if (!Phone() && extrasOn() && !markMode)
        Text(p, c.r(px, y + 396, pw, 26), Qt::AlignLeft | Qt::AlignVCenter, "A: markings (or tap one)", 12, s, Duo::Dim);
}

// Moves: four pills (type, name, PP), the focused one's details, "Move" (pick up / put back)
void AffixScreens::paintMovesTab(QPainter& p, QPointF origin, qreal s, qreal px, qreal pw, qreal y, const Mon& m, bool keepRects)
{
    Canvas c;
    c.o = origin;
    c.s = s;
    const MenuStyle::Theme th = MenuStyle::ForPlayer(rosa);
    const bool on = extrasOn();
    // the order shown: a drag in progress shows the two traded already
    int order[4] = {0, 1, 2, 3};
    const bool dragging = touch.on && touch.kind == 1 && touch.dragging && touch.over >= 0 && touch.over != touch.index;
    if (dragging) std::swap(order[touch.index], order[touch.over]);
    const int focus = touch.on && touch.kind == 1 ? (touch.over >= 0 ? touch.over : touch.index) : moveFocus;
    // the phone's taller tabs (paintSummary) start the panel 16 units lower: the rows, the details
    // box and the Move button sit 18 units closer together there so the last ends inside the panel
    const bool tight = Phone();
    const qreal step = tight ? 66 : 70, boxY = y + (tight ? 268 : 284), boxH = tight ? 110 : 112, btnY = y + (tight ? 388 : 406);
    for (int slot = 0; slot < 4; slot++)
    {
        const int i = order[slot];
        const QRectF r = c.r(px, y + slot * step, pw, 60);
        if (keepRects) moveRects[slot] = r;
        const int mv = m.moves[i];
        if (!mv) { Rounded(p, r, 10 * s, Duo::Card); Text(p, r, Qt::AlignCenter, QString::fromUtf8("—"), 18, s, Duo::Dim); continue; }
        GameData::MoveInfo info;
        const bool known = GameData::Move(mv, info);
        const int t = info.type;
        const bool lifted = grab == i || (dragging && i == touch.index);
        const QRectF rr = lifted ? r.translated(10 * s, 0) : r;
        GameButton(p, rr.toRect(), TypeColors[t % 18], 10 * s);
        // the move's type: our badge, 36 across, as the battle screen's move pills (tap it: its name,
        // decided when lifted; slots 4-7 = the rows as shown); the name follows it
        typeDrawn[4 + slot] = TypeHit{TypeMark(p, rr.left() + 14 * s, rr.center().y(), 36 * s, t, typeIcon(t)), t};
        const qreal nameX = (HasTypeSymbol(t) ? 62 : 92) * s;
        Text(p, QRectF(rr.left() + nameX, rr.top(), rr.width() - 158 * s - nameX, rr.height()), Qt::AlignLeft | Qt::AlignVCenter,
             known ? info.name : QString("?"), 19, s, Duo::Text);
        const int base = info.pp;
        const int maxPP = base * (5 + m.ppUps[i]) / 5;
        Text(p, QRectF(rr.right() - 160 * s, rr.top(), 144 * s, rr.height()), Qt::AlignRight | Qt::AlignVCenter,
             QString("PP %1/%2").arg(m.pp[i]).arg(maxPP), 17, s, Duo::Text);
        if (lifted)
            Text(p, QRectF(rr.right() - 250 * s, rr.top(), 84 * s, rr.height()), Qt::AlignRight | Qt::AlignVCenter, "MOVING", 11, s, Duo::Amber);
        if ((moveMode || touch.on || grab >= 0 || Phone()) && slot == focus && on)
        {
            QPainterPath path;
            path.addRoundedRect(rr.adjusted(-4 * s, -4 * s, 4 * s, 4 * s), 13 * s, 13 * s);
            MenuStyle::DrawSelection(p, path, 3 * s, th);
        }
    }
    // the details of the focused move (the slot's move, as shown)
    const QRectF box = c.r(px, boxY, pw, boxH);
    if (keepRects) detailRect = box;
    Rounded(p, box, 12 * s, th.surfaceRaised, th.frame, 1.5 * s);
    const int fm = m.moves[order[std::clamp(focus, 0, 3)]];
    if (fm)
    {
        GameData::MoveInfo info;
        const bool known = GameData::Move(fm, info);
        Text(p, c.r(px + 16, boxY + 8, 240, 26), Qt::AlignLeft | Qt::AlignVCenter, known ? info.name : QString("?"), 17, s, Duo::Text);
        Text(p, c.r(px + 220, boxY + 8, pw - 236, 26), Qt::AlignLeft | Qt::AlignVCenter,
             info.category == "physical" ? "Physical" : info.category == "special" ? "Special" : "Status", 13, s, Duo::Dim);
        const int pow = info.power, acc = info.accuracy, pri = info.priority;
        const QString facts = QString("POWER %1   ACCURACY %2   PRIORITY %3   TARGET %4")
                                  .arg(pow > 1 ? QString::number(pow) : QString::fromUtf8("—"))
                                  .arg(acc > 0 && acc <= 100 ? QString::number(acc) : QString::fromUtf8("—"))
                                  .arg(pri > 0 ? QString("+%1").arg(pri) : QString::number(pri))
                                  .arg(TargetWords(info.target));
        Text(p, c.r(px + 16, boxY + 36, pw - 32, 22), Qt::AlignLeft | Qt::AlignVCenter, facts, 12, s, th.accent(MenuStyle::AccentPokemon));
        Text(p, c.r(px + 16, boxY + 62, pw - 32, 46), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
             info.description, 12, s, Duo::Text, false);
    }
    // "Move" (pick the focused move up: a tap on another swaps them; again = put it back) and the
    // last write's line / a hint
    if (on)
    {
        // "Move" (reorder) and "Change moves" (the Moves screen: a party Pokemon only, not a box's)
        const bool change = !m.boxForm;
        const QRectF b = c.r(px, btnY, change ? 120 : 200, 46), cb = c.r(px + 130, btnY, 160, 46);
        if (keepRects) swapButton = b;
        if (keepRects && change) changeButton = cb;
        const QColor acc = th.accent(MenuStyle::AccentPokemon);
        GameButton(p, b.toRect(), grab >= 0 ? Duo::Amber : acc, 10 * s);
        Text(p, b, Qt::AlignCenter, grab >= 0 ? "Put back" : "Move", 16, s, Duo::Text);
        if (change)
        {
            GameButton(p, cb.toRect(), acc, 10 * s);
            Text(p, cb, Qt::AlignCenter, "Change moves", 15, s, Duo::Text);
        }
        const qreal hx = change ? 304 : 214;
        QString hint;
        if (noteAt >= 0 && clock.elapsed() - noteAt < 2500) hint = note;
        else if (grab >= 0) hint = QString("Now pick where %1 goes.").arg(GameData::MoveName(m.moves[grab]).isEmpty() ? QString("it") : GameData::MoveName(m.moves[grab]));
        else hint = Phone() ? QString("Tap a move: its details. Hold and drag: reorder. Swipe the card: the next Pokémon.")
                            : QString("Tap a move for its details · drag one onto another to swap");
        Text(p, c.r(px + hx, btnY, pw - hx, 46), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, hint, 12, s,
             noteAt >= 0 && clock.elapsed() - noteAt < 2500 ? Duo::Green : Duo::Dim, false);
    }
}

namespace
{
struct AffixSizes { qreal name, text; };
// Big first; the tab takes the first that all of the Pokemon's affixes fit with
const AffixSizes OneColumn[] = {{18, 14}, {15, 12}}, TwoColumns[] = {{15, 12}, {14, 11}, {13, 10}};
const qreal AffixGap = 8, TitleHeight = 22, SectionGap = 12, TextLeft = 14, ColumnGap = 12;

// How high words are in a card `w` wide, in window units
AffixLines::Measure AffixWords(QPainter& p, qreal w, qreal px, qreal s)
{
    return [&p, room = (w - 2 * TextLeft) * s, px, s](const QString& words) { return WrappedHeight(p, words, room, px, s); };
}
qreal AffixCardHeight(QPainter& p, const AffixLines::Line& a, qreal w, const AffixSizes& size, qreal s)
{
    return 12 + size.name + 6 + AffixLines::WordsHeight(a, AffixWords(p, w, size.text, s)) / s + 8;
}
}

void AffixScreens::paintAffixesTab(QPainter& p, QPointF origin, qreal s, const QRectF& r, const Mon& m)
{
    const Canvas c{origin, s};
    const std::vector<AffixLines::Line>& lines = affixLines.of(m.record);
    if (lines.empty())
    {
        Text(p, c.r(r.x(), r.y() + 150, r.width(), 30), Qt::AlignCenter, "A plain Pokémon: no rarity, no affixes.", 17, s, Duo::Dim);
        return;
    }
    const size_t columns = lines.size() > 4 ? 2 : 1;
    const qreal w = (r.width() - (columns - 1) * ColumnGap) / columns;
    // the rows of each kind: which lines, how high
    struct Row { size_t first, count; qreal height; };
    const auto rowsOf = [&](bool prefix, const AffixSizes& size) {
        std::vector<Row> rows;
        for (size_t i = 0; i < lines.size(); i++)
        {
            if (lines[i].prefix != prefix) continue;
            if (rows.empty() || rows.back().count == columns) rows.push_back({i, 0, 0});
            rows.back().count++;
            rows.back().height = std::max(rows.back().height, AffixCardHeight(p, lines[i], w, size, s));
        }
        return rows;
    };
    const auto heightOf = [&](const std::vector<Row>& rows) {
        qreal h = rows.empty() ? 0 : TitleHeight + SectionGap - AffixGap;
        for (const Row& row : rows) h += row.height + AffixGap;
        return h;
    };
    const AffixSizes* size = columns == 1 ? OneColumn : TwoColumns;
    const AffixSizes* const smallest = columns == 1 ? std::end(OneColumn) - 1 : std::end(TwoColumns) - 1;
    while (size != smallest && heightOf(rowsOf(true, *size)) + heightOf(rowsOf(false, *size)) - SectionGap > r.height()) size++;

    const auto count = [&](bool prefix) { return int(std::count_if(lines.begin(), lines.end(), [&](const AffixLines::Line& l) { return l.prefix == prefix; })); };
    const auto counted = [](int n, const char* one, const char* more) { return QString("%1 %2").arg(n).arg(n == 1 ? one : more); };
    Text(p, c.r(r.x(), r.y(), r.width(), 18), Qt::AlignRight | Qt::AlignVCenter,
         QString("%1 rarity · %2, %3").arg(TierName(m.rarity), counted(count(true), "prefix", "prefixes"), counted(count(false), "suffix", "suffixes")),
         12, s, TierColor(m.rarity));
    qreal y = r.y();
    for (const bool prefix : {true, false})
    {
        const std::vector<Row> rows = rowsOf(prefix, *size);
        if (rows.empty()) continue;
        Text(p, c.r(r.x(), y, r.width(), 18), Qt::AlignLeft | Qt::AlignVCenter, prefix ? "PREFIXES" : "SUFFIXES", 13, s, Duo::Dim);
        y += TitleHeight;
        for (const Row& row : rows)
        {
            for (size_t k = 0; k < row.count; k++)
            {
                const size_t i = row.first + k;
                const QRectF at(r.x() + k * (w + ColumnGap), y, w, row.height);
                paintAffixCard(p, c.o, s, at, lines[i], asked.numbers(int(i)), size->name, size->text);
            }
            y += row.height + AffixGap;
        }
        y += SectionGap - AffixGap;
    }
}

void AffixScreens::paintAffixCard(QPainter& p, QPointF origin, qreal s, const QRectF& r, const AffixLines::Line& line, bool numbers, qreal namePx, qreal textPx)
{
    const Canvas c{origin, s};
    const AffixLines::Shown& a = line.shown(numbers);
    const QRectF card = c.r(r.x(), r.y(), r.width(), r.height());
    Rounded(p, card, 10 * s, Duo::Card);
    affixCardsDrawn.push_back(card);   // (tests: state; taps)
    affixCardsInkDrawn.push_back(p.transform().mapRect(card));
    const qreal x = r.x() + TextLeft, w = r.width() - 2 * TextLeft;
    const QRectF head = c.r(x, r.y() + 8, w, namePx + 4);
    Text(p, head, Qt::AlignLeft | Qt::AlignVCenter, a.name, namePx, s, line.prefix ? Duo::Blue : Duo::Pink);
    if (line.weight == "rare" || line.weight == "uncommon")
        Text(p, head, Qt::AlignRight | Qt::AlignVCenter, line.weight, 11, s, Duo::Dim);
    const qreal y = r.y() + 12 + namePx + 4;
    AffixLines::PaintWords(c.r(x, y, w, r.bottom() - y), a, AffixWords(p, r.width(), textPx, s), [&](const QRectF& at, const QString& words, bool split) {
        Text(p, at, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, words, textPx, s, a.numbers && !split ? Duo::Text : Duo::Dim, false);
    });
}
