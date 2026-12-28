// Duotone: a battle's words, a move's details and a Pokemon's, in the new look (BattlePanelTextLook.h). GPL-3.0, same as melonDS.
#include "BattlePanelTextLook.h"

#include <algorithm>
#include <functional>

#include "GameData.h"

namespace TextColours
{
constexpr QRgb Edge = 0xFF000000, Line = 0xFFCBCBD3, Upper = 0xFF283038, Lower = 0xFF202830, More = 0xFFF02818;
constexpr UiInk Soft{0xFFC8D0D8, 0xFF303030}, Reach{0xFFC8D0D8, 0xFF101018}, Four{0xFFFF7060, 0xFF101018}, Two{0xFFF8A040, 0xFF101018}, Less{0xFF78B0FF, 0xFF101018};
struct Bar { QRgb upper, lower; };
constexpr Bar Bars[] = {{0xFF34343E, 0xFF24242C}, {0xFF1C6C38, 0xFF145028}, {0xFF2458A0, 0xFF183C74}, {0xFFA02850, 0xFF741838}, {0xFFA06810, 0xFF744808}};
constexpr QRgb Bright = 0xFFF8F8F8, Dull = 0xFFC8C8D0, Dark = 0xFF303038, Ground = 0xFF20222C, FootGround = 0xFF14151C, Rule = 0xFF484A58;
constexpr UiInk Title{0xFFF8F8F8, 0xFF181820}, Words{0xFFE8E8F0, 0xFF101018}, Quiet{0xFFA8A8B8, 0xFF101018}, Prefix{0xFF78B0FF, 0xFF102040}, Suffix{0xFFFF88B0, 0xFF401020};
}

namespace BattleTextLook
{
namespace
{
constexpr int LineHigh = 14;   // the game's pixels

// ---- the dark box ---------------------------------------------------------------------------------
constexpr int Side = 10, Above = 5, Under = 6;   // from its edge to its words

struct Box
{
    QRect r;
    int k;
    UiType type;

    Box(const Where& where, int high) : r(where.foot.x(), where.foot.y() - high * where.k, where.wide * where.k, high * where.k), k(where.k), type{UiType::Body.face, where.k} {}
    int inner() const { return r.width() - 2 * Side * k; }
    QRect row(int top, int high = LineHigh) const { return QRect(r.x() + Side * k, r.y() + top * k, inner(), high * k); }
    void ground(UiPainter& ui) const
    {
        const QRect in = r.adjusted(2 * k, 2 * k, -2 * k, -2 * k);
        ui.fill(r, TextColours::Edge);
        ui.fill(r.adjusted(k, k, -k, -k), TextColours::Line);
        ui.fill(in, TextColours::Lower);
        ui.fill(QRect(in.topLeft(), QSize(in.width(), in.height() / 2)), TextColours::Upper);
    }
};

QString TimesWord(int times4)
{
    switch (times4)
    {
    case 16: return QStringLiteral("×4");
    case 8: return QStringLiteral("×2");
    case 4: return QStringLiteral("×1");
    case 2: return QStringLiteral("×½");
    case 1: return QStringLiteral("×¼");
    case 0: return QStringLiteral("×0");
    default: return QString();
    }
}
UiInk TimesInk(int times4)
{
    return times4 >= 16 ? TextColours::Four : times4 >= 8 ? TextColours::Two : times4 == 1 || times4 == 2 ? TextColours::Less : TextColours::Reach;
}

// What the move does to each it reaches, as lines no wider than the box: a Pokemon stays on one line with its numbers
std::vector<UiLine> ReachLines(const RomArt& art, const Move& move, int wide, UiType type)
{
    std::vector<UiLine> lines;
    int used = 0;
    for (const Move::Reach& r : move.reach)
    {
        UiLine one{{r.name, TextColours::Reach, true}};
        if (const QString times = TimesWord(r.times4); !times.isEmpty()) one.push_back({" " + times, TimesInk(r.times4)});
        if (!r.words.isEmpty()) one.push_back({" " + r.words, BattleLook::White});
        int own = 0;
        for (const UiRun& run : one) own += UiText::Width(art, run.words, type);
        const int gap = UiText::Width(art, QStringLiteral("   "), type);
        if (lines.empty() || used + gap + own > wide) lines.push_back(one), used = own;
        else
        {
            lines.back().back().words += QStringLiteral("   ");
            lines.back().insert(lines.back().end(), one.begin(), one.end());
            used += gap + own;
        }
    }
    return lines;
}

QStringList WordLines(const RomArt& art, const Where& where, const QString& words)
{
    return UiText::Wrap(art, words, (where.wide - 2 * Side - 4) * where.k, {UiType::Body.face, where.k});
}
int WordRows(const QStringList& lines, int least) { return std::max(least, int(lines.size())) * LineHigh + 2 + Above + Under; }
}

int WordsHigh(const RomArt& art, const Where& where, const QString& words, int least)
{
    return WordRows(WordLines(art, where, words), least) * where.k;
}

QRect PaintWords(UiPage& page, const RomArt& art, const Where& where, const QString& words, int shown, bool more, int least)
{
    const UiType type{UiType::Body.face, where.k};
    const QStringList lines = WordLines(art, where, words);
    const Box box(where, WordRows(lines, least));
    // the lines as far as they are printed: what a break ate counts as a letter too
    QStringList now;
    for (int i = 0, from = 0; i < lines.size() && from < shown; from += lines[i].size() + 1, i++) now << lines[i].left(shown - from);
    PictureKey key("battle.words");
    key << where.foot.x() << where.foot.y() << where.wide << where.k << lines.size() << more;
    for (const QString& line : now) key << line;
    page.piece(box.r, key, [&](UiPainter& ui)
    {
        box.ground(ui);
        for (int i = 0; i < now.size(); i++) ui.text(box.row(Above + 2 + i * LineHigh), UiLine{{now[i], BattleLook::White, true}}, type);
        if (more)
            ui.pixels(QPoint(box.r.right() + 1 - (Side + 7) * box.k, box.r.bottom() + 1 - (8 + 4) * box.k), box.k, {"rrrrrrr", ".rrrrr.", "..rrr..", "...r..."}, {{'r', TextColours::More}});
    }, where.place);
    return box.r;
}

QRect PaintMove(UiPage& page, const RomArt& art, const Where& where, const Move& move)
{
    constexpr int First = 17, Gap = 6, IconWide = 32, IconHigh = 16;
    const UiType type{UiType::Body.face, where.k};
    const int inner = (where.wide - 2 * Side) * where.k;
    const std::vector<UiLine> reach = ReachLines(art, move, inner, type);
    const QStringList words = UiText::Wrap(art, move.words, inner, type);
    const Box box(where, Above + First + int(reach.size() + words.size()) * LineHigh + Under);
    PictureKey key("battle.move");
    key << where.foot.x() << where.foot.y() << where.wide << where.k << move.name << move.type << move.category << move.power << move.accuracy << move.pp << move.most << move.words;
    for (const Move::Reach& r : move.reach) key << r.name << r.times4 << r.words;
    page.piece(box.r, key, [&](UiPainter& ui)
    {
        const int k = box.k;
        box.ground(ui);
        const QRect first = box.row(Above, First);
        int x = first.x() + ui.text(first, UiLine{{move.name, BattleLook::White}}, type) + Gap * k;
        for (const QImage& icon : {GameData::TypeIcon(move.type), GameData::CategoryIcon(move.category)})
        {
            if (!icon.isNull()) ui.picture(QPoint(x, first.y() + (First - IconHigh) / 2 * k), k, icon);
            x += (IconWide + Gap) * k;
        }
        ui.text(first, QStringLiteral("Pow %1   Acc %2   PP %3/%4").arg(move.power, move.accuracy).arg(move.pp).arg(move.most), TextColours::Soft, type, UiPainter::Right);
        int top = Above + First;
        for (const UiLine& line : reach) ui.text(box.row(top), line, type), top += LineHigh;
        for (const QString& line : words) ui.text(box.row(top), line, TextColours::Soft, type), top += LineHigh;
    }, where.place);
    return box.r;
}

// ---- the details panel ----------------------------------------------------------------------------
namespace
{
constexpr int Bar = 26, Pad = 8, OneColumn = 278, TwoColumns = 556, Between = 12, HeadHigh = 21, Frame = 5;

// The panel as it will stand: its rows with their places, in the game's pixels from its corner
struct Sheet
{
    struct Row { enum Kind { Head, Text } kind; int x, y, wide; UiInk ink; QString words, right; };
    std::vector<Row> rows;
    std::vector<QRect> affixes;
    int wide = 0, foot = 0, high = 0;
    QStringList footLines;
};

QString StillHidden(const Details& d)
{
    const int found = int(d.affixes.size());
    if (d.ours || found >= d.most) return QString();
    if (found >= d.least && found > 0) return QStringLiteral("??? It may have more. They show when they do something in battle.");
    return found > 0 ? QStringLiteral("??? The others show when they do something in battle.") : QStringLiteral("??? They show when they do something in battle.");
}

Sheet LayOut(const RomArt& art, const Details& d, int columns, int k)
{
    const UiType type{UiType::Body.face, k};
    Sheet s;
    s.wide = columns == 2 ? TwoColumns : OneColumn;
    const int whole = s.wide - 2 * (Frame + Pad), column = columns == 2 ? (whole - Between) / 2 : whole;
    int y = Frame + Bar;
    const auto head = [&](const QString& words, const QString& right) { s.rows.push_back({Sheet::Row::Head, Frame + Pad, y, whole, BattleLook::Yellow, words, right}); y += HeadHigh; };
    // words broken to a width; gives back where they end
    const auto say = [&](int x, int from, int wide, const QString& words, UiInk ink)
    {
        for (const QString& line : UiText::Wrap(art, words, wide * k, type)) s.rows.push_back({Sheet::Row::Text, x, from, wide, ink, line, {}}), from += LineHigh;
        return from;
    };
    if (d.real > 0)
    {
        head(QStringLiteral("Level sync"), QStringLiteral("Lv %1 to Lv %2").arg(d.real).arg(d.level));
        y = say(Frame + Pad, y, whole, QStringLiteral("It's above %1 level cap, so it battles at Lv %2. It's Lv %3 again after the battle.").arg(d.ours ? "your" : "the").arg(d.level).arg(d.real), TextColours::Words) + 2;
    }
    const int found = int(d.affixes.size());
    head(QStringLiteral("Affixes"), d.rarity <= 0 ? QString() : d.ours ? QString::number(found) : QStringLiteral("%1 of %2–%3 found").arg(found).arg(d.least).arg(d.most));
    if (d.rarity <= 0) y = say(Frame + Pad, y, whole, QStringLiteral("Plain Pokémon have no affixes."), TextColours::Quiet);
    const int first = columns == 2 ? (found + 1) / 2 : found;   // so many in the left column
    int foot = y;
    for (int i = 0, at = y; i < found; i++)
    {
        if (i == first) at = y;
        const Details::Affix& a = d.affixes[i];
        const int x = Frame + Pad + (i < first ? 0 : column + Between), from = at;
        at = say(x, at, column, a.words.name, a.prefix ? TextColours::Prefix : TextColours::Suffix);
        if (!a.words.text.isEmpty()) at = say(x, at, column, a.words.text, a.words.numbers ? BattleLook::White : TextColours::Words);
        if (!a.words.split.isEmpty()) at = say(x, at, column, a.words.split, TextColours::Quiet);
        s.affixes.push_back(a.asks ? QRect(x, from, column, at - from) : QRect());
        at += 4;
        foot = std::max(foot, at);
    }
    y = foot;
    if (const QString hidden = StillHidden(d); d.rarity > 0 && !hidden.isEmpty()) y = say(Frame + Pad, y, whole, hidden, TextColours::Quiet);
    s.foot = y + 4;
    for (const QString& words : {d.help, d.foot})
        if (!words.isEmpty()) s.footLines += UiText::Wrap(art, words, whole * k, type);
    s.high = s.foot + (s.footLines.isEmpty() ? 0 : 1 + 4 + int(s.footLines.size()) * LineHigh + 3) + Frame;
    return s;
}

void DrawFrame(UiPainter& ui, const QRect& r, const Sheet& s, const Details& d, int k)
{
    const UiType type{UiType::Body.face, k}, large{UiType::Body.face, k + 1};
    int in = 0;
    const auto inside = [&] { return r.adjusted(in * k, in * k, -in * k, -in * k); };
    for (const QRgb colour : {TextColours::Bright, TextColours::Bright, TextColours::Dull, TextColours::Dull, TextColours::Dark}) ui.fill(inside(), colour), in++;
    const QRect body = inside(), bar(body.x(), body.y(), body.width(), Bar * k);
    ui.fill(body, TextColours::Ground);
    const TextColours::Bar& tone = TextColours::Bars[std::clamp(d.rarity, 0, 4)];
    ui.fill(bar, tone.lower);
    ui.fill(QRect(bar.topLeft(), QSize(bar.width(), bar.height() / 2)), tone.upper);
    if (!s.footLines.isEmpty())
    {
        const int top = r.y() + s.foot * k;
        ui.fill(QRect(body.x(), top, body.width(), body.y() + body.height() - top), TextColours::FootGround);
        ui.fill(QRect(body.x(), top, body.width(), k), TextColours::Rule);
        for (int i = 0; i < s.footLines.size(); i++)
            ui.text(QRect(body.x() + Pad * k, top + (5 + i * LineHigh) * k, body.width() - 2 * Pad * k, LineHigh * k), s.footLines[i], TextColours::Quiet, type);
    }
    // the bar: the rarity's shape and word and the name, the level at the right
    const QRect line = bar.adjusted(6 * k, 0, -6 * k, 0);
    const QString level = QString::number(d.level), lv = QStringLiteral("Lv ");
    const int figures = ui.width(level, large), word = ui.width(lv, large), shape = 12 * (k + 1) + 6 * k;
    ui.text(line, level, d.real > 0 ? BattleLook::Blue : TextColours::Title, large, UiPainter::Right);
    ui.text(line.adjusted(0, 0, -figures, 0), lv, BattleLook::Yellow, large, UiPainter::Right);
    ui.at(k + 1).rarity(QRect(line.x(), line.y(), shape, line.height()), d.rarity, QString());
    static constexpr const char* Tiers[] = {"Plain", "Trained", "Gifted", "Champion", "Legendary"};
    ui.text(line.adjusted(shape, 0, -figures - word - 4 * k, 0), UiLine{{QString(Tiers[std::clamp(d.rarity, 0, 4)]) + " ", TextColours::Title}, {d.name, TextColours::Title, true}}, large);
}

void DrawRows(UiPainter& ui, const QRect& r, const Sheet& s, int k)
{
    const UiType type{UiType::Body.face, k};
    for (const Sheet::Row& row : s.rows)
    {
        QRect at(r.x() + row.x * k, r.y() + row.y * k, row.wide * k, LineHigh * k);
        if (row.kind == Sheet::Row::Text)
        {
            ui.text(at, row.words, row.ink, type);
            continue;
        }
        at.translate(0, 5 * k);
        const int from = ui.text(at, row.words, row.ink, type), right = row.right.isEmpty() ? 0 : ui.text(at, row.right, BattleLook::Grey, type, UiPainter::Right) + 5 * k;
        ui.fill(QRect(at.x() + from + 5 * k, at.y() + LineHigh / 2 * k, at.width() - from - 5 * k - right, k), TextColours::Rule);
    }
}
}

DetailsPlaces PaintDetails(UiPage& page, const RomArt& art, const DetailsWhere& where, const Details& d)
{
    constexpr int MostInOne = 5;
    int k = where.k, columns = int(d.affixes.size()) > MostInOne ? 2 : 1;
    Sheet s = LayOut(art, d, columns, k);
    const auto fits = [&] { return s.high * k <= where.clear.height(); };
    if (!fits() && columns == 1 && d.affixes.size() > 1) s = LayOut(art, d, columns = 2, k);
    if (!fits() && k > UiType::Note.scale) s = LayOut(art, d, columns, k = UiType::Note.scale);
    const QSize size(s.wide * k, s.high * k);
    const QRect& c = where.clear;
    const int x = std::clamp(where.at.x(), c.x(), std::max(c.x(), c.x() + c.width() - size.width()));
    const int y = std::max(c.y(), std::min(columns == 2 ? where.below : where.at.y(), c.y() + c.height() - size.height()));
    const QRect r(QPoint(x, y), size);

    PictureKey key("battle.details");
    key << x << y << k << columns << d.ours << d.name << d.rarity << d.level << d.real << d.least << d.most << d.help << d.foot;
    for (const Details::Affix& a : d.affixes) key << a.words.name << a.words.text << a.words.split << a.words.numbers << a.prefix;
    page.piece(r.adjusted(-2 * k, -2 * k, 2 * k, 2 * k), key, [&](UiPainter& ui)
    {
        ui.fill(r.adjusted(-2 * k, -2 * k, 2 * k, 2 * k), TextColours::Edge);
        DrawFrame(ui, r, s, d, k);
        DrawRows(ui, r, s, k);
    }, where.place);

    DetailsPlaces places{r, {}};
    for (const QRect& a : s.affixes) places.affixes.push_back(a.isEmpty() ? QRect() : QRect(x + a.x() * k, y + a.y() * k, a.width() * k, a.height() * k));
    return places;
}
}
