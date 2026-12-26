/*
    Duotone: the summary card's Affixes tab (part of AffixScreens.cpp, which includes it at its end:
    it draws with that file's helpers). Duotone's docs/MENUS.md "The affixes' grades and numbers".

    Each affix is a card: its name and what it does, in numbers while the player asks for them
    (AffixLines.h). A card is as tall as the longer of the two, so nothing moves as they change.
*/

namespace
{
struct AffixSizes { qreal name, text; };
// Big first; the tab takes the first that all of the Pokemon's affixes fit with
const AffixSizes OneColumn[] = {{18, 14}, {15, 12}}, TwoColumns[] = {{15, 12}, {14, 11}, {13, 10}};
const qreal AffixGap = 8, TitleHeight = 22, SectionGap = 12, TextLeft = 14, ColumnGap = 12;

// The height of an affix's words in a card `w` wide (canvas units)
qreal AffixWordsHeight(QPainter& p, const AffixLines::Shown& a, qreal w, qreal px, qreal s)
{
    qreal h = WrappedHeight(p, a.text, (w - 2 * TextLeft) * s, px, s) / s;
    if (!a.split.isEmpty()) h += WrappedHeight(p, a.split, (w - 2 * TextLeft) * s, px, s) / s;
    return h;
}
qreal AffixCardHeight(QPainter& p, const AffixLines::Line& a, qreal w, const AffixSizes& size, qreal s)
{
    return 12 + size.name + 6 + std::max(AffixWordsHeight(p, a.shown(false), w, size.text, s), AffixWordsHeight(p, a.shown(true), w, size.text, s)) + 8;
}
}

void AffixScreens::pressAffix(int x, int y)
{
    for (size_t i = 0; i < affixCardRects.size(); i++)
        if (affixCardRects[i].contains(x, y)) { asked.press(int(i), AffixLines::NowMs()); ver++; }
}

bool AffixScreens::releaseAffix(int x)
{
    if (asked.pressedOn() < 0) return false;
    if (x < 0) asked.cancel();   // (the touch was lost)
    else asked.release(AffixLines::NowMs());
    ver++;
    return true;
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
                const QRectF at(r.x() + k * (w + ColumnGap), y, w, AffixCardHeight(p, lines[i], w, *size, s));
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
    const qreal y = r.y() + 12 + namePx + 4, h = WrappedHeight(p, a.text, w * s, textPx, s) / s;
    Text(p, c.r(x, y, w, h + 4), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, a.text, textPx, s, a.numbers ? Duo::Text : Duo::Dim, false);
    if (!a.split.isEmpty())
        Text(p, c.r(x, y + h, w, r.bottom() - y - h), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, a.split, textPx, s, Duo::Dim, false);
}
