// Duotone: a battle's words, a move's details and a Pokemon's, in the new look (BattlePanelTextLook.h). GPL-3.0, same as melonDS.
#include "BattlePanelTextLook.h"

#include <algorithm>

#include "AffixRoom.h"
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
constexpr int FirstHigh = 17, LargeHigh = 22;     // the row with a name, and what stands beside it; with larger letters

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
        if (const QString times = BattleLook::TimesWord(r.times4); !times.isEmpty()) one.push_back({" " + times, TimesInk(r.times4)});
        if (!r.words.isEmpty()) one.push_back({"  " + r.words, BattleLook::White});   // (two: "×1 97%" isn't "×197%")
        int own = 0;
        for (const UiRun& run : one) own += UiText::Width(art, run.words, type);
        const int gap = UiText::Width(art, QStringLiteral("   "), type);
        if (lines.empty() || used + gap + own > wide)
        {
            lines.push_back(one);
            used = own;
        }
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
    constexpr int Gap = 6, IconWide = 32, IconHigh = 16;
    const UiType type{UiType::Body.face, where.k};
    const int inner = (where.wide - 2 * Side) * where.k;
    const std::vector<UiLine> reach = ReachLines(art, move, inner, type);
    const QStringList words = UiText::Wrap(art, move.words, inner, type);
    const Box box(where, Above + FirstHigh + int(reach.size() + words.size()) * LineHigh + Under);
    PictureKey key("battle.move");
    key << where.foot.x() << where.foot.y() << where.wide << where.k << move.name << move.type << move.category << move.power << move.accuracy << move.pp << move.most << move.words;
    for (const Move::Reach& r : move.reach) key << r.name << r.times4 << r.words;
    page.piece(box.r, key, [&](UiPainter& ui)
    {
        const int k = box.k;
        box.ground(ui);
        const QRect first = box.row(Above, FirstHigh);
        int x = first.x() + ui.text(first, UiLine{{move.name, BattleLook::White}}, type) + Gap * k;
        for (const QImage& icon : {GameData::TypeIcon(move.type), GameData::CategoryIcon(move.category)})
        {
            if (!icon.isNull()) ui.picture(QPoint(x, first.y() + (FirstHigh - IconHigh) / 2 * k), k, icon);
            x += (IconWide + Gap) * k;
        }
        ui.text(first, QStringLiteral("Pow %1   Acc %2   PP %3/%4").arg(move.power, move.accuracy).arg(move.pp).arg(move.most), TextColours::Soft, type, UiPainter::Right);
        int top = Above + FirstHigh;
        for (const UiLine& line : reach)
        {
            ui.text(box.row(top), line, type);
            top += LineHigh;
        }
        for (const QString& line : words)
        {
            ui.text(box.row(top), line, TextColours::Soft, type);
            top += LineHigh;
        }
    }, where.place);
    return box.r;
}

// ---- the details panel ----------------------------------------------------------------------------
namespace
{
constexpr int Bar = 26, Pad = 8, Between = 12, HeadHigh = 21, Frame = 5, Edge = 2;   // Edge: the black line round the frame
constexpr int OneColumn = 278, LeastColumn = 220, TwoColumns = 556;                   // how wide the panel is

// The details as they will stand: its rows with their places, in the game's pixels from its corner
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

constexpr const char* Tiers[] = {"Plain", "Trained", "Gifted", "Champion", "Legendary"};
QString TierWord(const Details& d) { return QString(Tiers[std::clamp(d.rarity, 0, 4)]) + " "; }

// Fills a sheet from the top down, between two edges
struct Writer
{
    const RomArt& art;
    Sheet& s;
    int left, whole, k, y;

    UiType type() const { return {UiType::Body.face, k}; }
    void head(const QString& words, const QString& right) { s.rows.push_back({Sheet::Row::Head, left, y, whole, BattleLook::Yellow, words, right}); y += HeadHigh; }
    // words broken to a width; gives back where they end
    int say(int x, int from, int wide, const QString& words, UiInk ink)
    {
        for (const QString& line : UiText::Wrap(art, words, wide * k, type()))
        {
            s.rows.push_back({Sheet::Row::Text, x, from, wide, ink, line, {}});
            from += LineHigh;
        }
        return from;
    }
    void say(const QString& words, UiInk ink) { y = say(left, y, whole, words, ink); }
    void sync(const Details& d)
    {
        say(QStringLiteral("It's above %1 level cap, so it battles at Lv %2. It's Lv %3 again after the battle.").arg(d.ours ? "your" : "the").arg(d.level).arg(d.real), TextColours::Words);
        y += 2;
    }
    // an affix's subtitle: under its name, or without the room for that beside it (one too long for that goes)
    int subtitle(int x, int at, int column, const AffixLines::Shown& words, bool beside)
    {
        if (words.subtitle.isEmpty()) return at;
        if (!beside) return say(x, at, column, words.subtitle, TextColours::Quiet);
        const int from = (UiText::Width(art, words.name + "  ", type()) + k - 1) / k;
        if (from * k + UiText::Width(art, words.subtitle, type()) <= column * k)
            s.rows.push_back({Sheet::Row::Text, x + from, at - LineHigh, column - from, TextColours::Quiet, words.subtitle, {}});
        return at;
    }
    void affixes(const Details& d, int columns, const AffixRoom& as)
    {
        if (d.rarity <= 0) say(QStringLiteral("Plain Pokémon have no affixes."), TextColours::Quiet);
        const int found = int(d.affixes.size()), column = (whole - (columns - 1) * Between) / columns, each = std::max(1, (found + columns - 1) / columns);
        int foot = y;
        for (int i = 0, at = y; i < found; i++)
        {
            if (i % each == 0) at = y;
            const Details::Affix& a = d.affixes[i];
            const int x = left + i / each * (column + Between), from = at;
            at = say(x, at, column, a.words.name, a.prefix ? TextColours::Prefix : TextColours::Suffix);
            at = subtitle(x, at, column, a.words, as.beside);
            if (!a.words.text.isEmpty()) at = say(x, at, column, as.unbroken ? QString(a.words.text).replace('\n', ' ') : a.words.text, a.words.bright() ? BattleLook::White : TextColours::Words);
            if (!a.words.split.isEmpty()) at = say(x, at, column, a.words.split, TextColours::Quiet);
            s.affixes.push_back(a.asks ? QRect(x, from, column, at - from) : QRect());
            at += 4;
            foot = std::max(foot, at);
        }
        y = foot;
    }
};

// A foe's panel, `wide` of the game's pixels
Sheet FoeSheet(const RomArt& art, const Details& d, const AffixRoom& as, int columns, int wide, int k)
{
    Sheet s;
    s.wide = wide;
    Writer w{art, s, Frame + Pad, wide - 2 * (Frame + Pad), k, Frame + Bar};
    if (d.real > 0)
    {
        w.head(QStringLiteral("Level sync"), QStringLiteral("Lv %1 to Lv %2").arg(d.real).arg(d.level));
        w.sync(d);
    }
    w.head(QStringLiteral("Affixes"), d.rarity <= 0 ? QString() : QStringLiteral("%1 of %2–%3 found").arg(d.affixes.size()).arg(d.least).arg(d.most));
    w.affixes(d, columns, as);
    if (const QString hidden = StillHidden(d); d.rarity > 0 && !hidden.isEmpty()) w.say(hidden, TextColours::Quiet);
    s.foot = w.y + 4;
    if (!d.foot.isEmpty()) s.footLines = UiText::Wrap(art, d.foot, w.whole * k, w.type());
    s.high = s.foot + (s.footLines.isEmpty() ? 0 : 1 + 4 + int(s.footLines.size()) * LineHigh + 3) + Frame;
    return s;
}

// The row with a Pokemon's name in `line`: the rarity's shape and word and the name, the level at the right.
// `letters`: its scale, of the page's `k` or one more
int ShapeWide(int letters, int k) { return 12 * letters + 6 * k; }
UiLine NameWords(const Details& d, UiInk ink) { return {{TierWord(d), ink}, {d.name, ink, true}}; }
void DrawName(UiPainter& ui, const QRect& line, const Details& d, UiInk ink, int letters, int k)
{
    const UiType type{UiType::Body.face, letters};
    const QString level = QString::number(d.level), lv = QStringLiteral("Lv ");
    const int figures = ui.width(level, type), word = ui.width(lv, type), shape = ShapeWide(letters, k);
    ui.text(line, level, d.real > 0 ? BattleLook::Blue : ink, type, UiPainter::Right);
    ui.text(line.adjusted(0, 0, -figures, 0), lv, BattleLook::Yellow, type, UiPainter::Right);
    ui.at(letters).rarity(QRect(line.x(), line.y(), shape, line.height()), d.rarity, QString());
    ui.text(line.adjusted(shape, 0, -figures - word - 4 * k, 0), NameWords(d, ink), type);
}

// Whether that row's words fit in `wide` of the page's pixels
bool NameFits(const RomArt& art, const Details& d, int wide, int letters, int k)
{
    const UiType type{UiType::Body.face, letters};
    int used = ShapeWide(letters, k) + 4 * k + UiText::Width(art, QStringLiteral("Lv ") + QString::number(d.level), type);
    for (const UiRun& run : NameWords(d, BattleLook::White)) used += UiText::Width(art, run.words, type);
    return used <= wide;
}

// The player's own, in the dark box, below a first row `first` high
Sheet OwnSheet(const RomArt& art, const Details& d, const AffixRoom& as, int columns, int wide, int k, int first)
{
    Sheet s;
    s.wide = wide;
    Writer w{art, s, Side, wide - 2 * Side, k, Above + first};
    if (d.real > 0) w.sync(d);
    w.affixes(d, columns, as);
    for (const QString& words : {d.help, d.foot})
        if (!words.isEmpty()) w.say(words, TextColours::Quiet);
    s.high = w.y + Under;
    return s;
}

// Everything the details say
void Add(PictureKey& key, const Details& d)
{
    key << d.ours << d.name << d.rarity << d.level << d.real << d.least << d.most << d.help << d.foot;
    for (const Details::Affix& a : d.affixes) key << a.words.name << a.words.subtitle << a.words.text << a.words.split << a.words.numbers << a.prefix;
}

DetailsPlaces PlacesOf(const QRect& r, const Sheet& s, int k)
{
    DetailsPlaces places{r, {}};
    for (const QRect& a : s.affixes) places.affixes.push_back(a.isEmpty() ? QRect() : QRect(r.x() + a.x() * k, r.y() + a.y() * k, a.width() * k, a.height() * k));
    return places;
}

void DrawFrame(UiPainter& ui, const QRect& r, const Sheet& s, const Details& d, int k)
{
    const UiType type{UiType::Body.face, k};
    int in = 0;
    const auto inside = [&] { return r.adjusted(in * k, in * k, -in * k, -in * k); };
    for (const QRgb colour : {TextColours::Bright, TextColours::Bright, TextColours::Dull, TextColours::Dull, TextColours::Dark})
    {
        ui.fill(inside(), colour);
        in++;
    }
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
    DrawName(ui, bar.adjusted(6 * k, 0, -6 * k, 0), d, TextColours::Title, k + 1, k);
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

// How a panel's words give way (AffixRoom.h). Its "closer" is what each panel tries first anyway: more columns, smaller letters
namespace
{
// `letters`: the name's are one step larger than the rest, as a foe's, where there is room
struct OwnPlan { Sheet s; int k, letters; bool fits; };

OwnPlan PlanOwn(const RomArt& art, const OwnWhere& where, const Details& d, const AffixRoom& as)
{
    const int room = where.box.foot.y() - where.top, usual = where.box.wide * where.box.k;
    OwnPlan plan{{}, where.box.k, where.box.k, false};
    const auto fits = [&](int k) {
        for (const auto& [columns, wide] : {std::pair{1, usual}, {2, std::max(usual, where.widest)}, {3, std::max(usual, where.widest)}})
            for (const auto& [scale, first] : {std::pair{k + 1, LargeHigh}, {k, FirstHigh}})
            {
                plan = {OwnSheet(art, d, as, columns, wide / k, k, first), k, scale, false};
                if (plan.s.high * k <= room && (scale == k || NameFits(art, d, wide - 2 * Side * k, scale, k))) return plan.fits = true;
            }
        return false;
    };
    if (!fits(where.box.k) && where.box.k > UiType::Note.scale) fits(UiType::Note.scale);
    return plan;
}
}

DetailsPlaces PaintOwnDetails(UiPage& page, const RomArt& art, const OwnWhere& where, const Details& d)
{
    const auto lay = [&](const AffixRoom& as) { return PlanOwn(art, where, d, as); };
    const OwnPlan plan = AffixRoom::GiveWay(lay({}), lay);
    const Sheet& s = plan.s;
    const int k = plan.k, letters = plan.letters;
    const Box box({where.box.foot, s.wide, k, where.box.place}, s.high);
    PictureKey key("battle.own");
    key << box.r.x() << box.r.y() << box.r.width() << box.r.height() << k << letters;
    Add(key, d);
    page.piece(box.r, key, [&](UiPainter& ui)
    {
        box.ground(ui);
        DrawName(ui, box.row(Above, letters > k ? LargeHigh : FirstHigh), d, BattleLook::White, letters, k);
        DrawRows(ui, box.r, s, k);
    }, where.box.place);
    return PlacesOf(box.r, s, k);
}

namespace
{
struct FoePlan { Sheet s; QRect r; int k; bool fits; };

FoePlan LayFoe(const RomArt& art, const FoeWhere& where, const Details& d, const AffixRoom& as)
{
    FoePlan plan{{}, {}, where.k, false};
    const auto fits = [&](const QRect& room, int columns, int least, int most) {
        const int wide = std::min(most, room.width() / plan.k);
        if (wide < least) return false;
        plan.s = FoeSheet(art, d, as, columns, wide, plan.k);
        const QSize size(plan.s.wide * plan.k, plan.s.high * plan.k);
        plan.r = QRect(QPoint(room.x() + room.width() - size.width(), room.y()), size);
        return plan.fits = size.height() <= room.height();
    };
    for (const int k : {where.k, UiType::Note.scale})
    {
        plan.k = k;
        for (const QRect& room : where.beside)
            if (fits(room, 1, LeastColumn, OneColumn)) return plan;
        for (const int columns : {2, 3})
            if (fits(where.under, columns, 0, TwoColumns)) return plan;
    }
    return plan;
}

FoePlan PlanFoe(const RomArt& art, const FoeWhere& where, const Details& d)
{
    const auto lay = [&](const AffixRoom& as) { return LayFoe(art, where, d, as); };
    return AffixRoom::GiveWay(lay({}), lay);
}
}

QRect FoeDetailsFrame(const RomArt& art, const FoeWhere& where, const Details& d) { return PlanFoe(art, where, d).r; }

DetailsPlaces PaintFoeDetails(UiPage& page, const RomArt& art, const FoeWhere& where, const Details& d)
{
    const FoePlan plan = PlanFoe(art, where, d);
    const QRect &r = plan.r, black = r.adjusted(-Edge * plan.k, -Edge * plan.k, Edge * plan.k, Edge * plan.k);
    PictureKey key("battle.details");
    key << r.x() << r.y() << r.width() << r.height() << plan.k;
    Add(key, d);
    page.piece(black, key, [&](UiPainter& ui)
    {
        ui.fill(black, TextColours::Edge);
        DrawFrame(ui, r, plan.s, d, plan.k);
        DrawRows(ui, r, plan.s, plan.k);
    }, where.place);
    return PlacesOf(r, plan.s, plan.k);
}
}
