#include "RunLook.h"

#include <algorithm>

#include "CardParts.h"
#include "UiText.h"

// What only the run card has: its violet plate, an effect's three colours, a Roll's head
namespace RunColours
{
constexpr QRgb Dim = 0x73000000, Rule = 0xFF544C78, Between = 0xFFD8D8E0, Picked = 0xFFC8E4FC, PickedRosa = 0xFFFCD4DC;
constexpr UiColours::Octagon Plate = {{0xFF000000, 0xFF9078E0, 0xFF26222E, 0xFF1E1A26}}, Badge = {{0xFF000000, 0xFFB098F0, 0xFF5A40A8, 0xFF463288}};
constexpr UiInk Note = {0xFFB8B0D8, 0xFF303030}, Head = {0xFFC0B0F0, 0xFF000000}, Roll = {0xFFF8C838, 0xFF302000}, BadgeWord = {0xFFF8F8F8, 0xFF201040},
                Ok = {0xFFF8F8F8, 0xFF102840};
struct List { UiInk ink; QRgb square; };
constexpr List Buff = {{0xFF209040, 0xFFD0F0D8}, 0xFF40C060}, Debuff = {{0xFFD02868, 0xFFF8D0E0}, 0xFFE04880}, Neutral = {{0xFF505860, 0xFFE0E0E8}, 0xFFA0A8B0};
}

namespace RunLook
{
namespace
{
// Everything here is laid out in the game's pixels, `Dot` of the grid's each
constexpr int Dot = 3;
constexpr UiType Words = UiType::Body;
constexpr int Square = 5;
using CardParts::Line, CardParts::TextLine;

constexpr QRect Grid(const QRect& r) { return CardParts::Grid(r, Dot); }
int Wide(const RomArt& art, const QString& words) { return (UiText::Width(art, words, Words) + Dot - 1) / Dot; }
QStringList Wrap(const RomArt& art, const QString& words, int wide) { return UiText::Wrap(art, words, wide * Dot, Words); }

const RunColours::List& ColoursOf(const QString& list)
{
    return list == "buff" ? RunColours::Buff : list == "debuff" ? RunColours::Debuff : RunColours::Neutral;
}

// All that stands on the card for as long as it is up, from its corner
struct Sheet
{
    struct Word { QPoint at; int wide; QString words; UiInk ink; };
    struct Mark { QPoint at; QRgb colour; };
    struct Rule { QPoint at; int wide; QRgb colour; };
    QSize size;
    QRect ok;
    std::vector<QRect> papers;
    std::vector<Word> words;
    std::vector<Mark> squares;
    std::vector<Rule> rules;

    void word(int x, int y, int wide, const QString& said, UiInk ink) { words.push_back({{x, y}, wide, said, ink}); }
    void effect(int x, int y, int wide, const Effect& e)
    {
        squares.push_back({{x, y + 5}, ColoursOf(e.list).square});
        word(x + 2 * Square, y, wide - 2 * Square, e.name, ColoursOf(e.list).ink);
    }
};

// The little square of an effect's list; `at` on the grid
void PaintSquare(UiPainter& ui, QPoint at, QRgb colour)
{
    const QRect r(at, QSize(Square, Square) * Dot);
    ui.fill(r, UiColours::Black);
    ui.fill(CardParts::Inset(r, 1, Dot), colour);
}

// ---- the loot's lines ----
// As they stand: one under the other, or, when that takes more than `most` rows, side by side, the last row
// ending in how many more there are
constexpr int Apart = 12;
std::vector<QStringList> Rows(const RomArt& art, const QStringList& lines, int wide, int most)
{
    std::vector<QStringList> rows;
    if (lines.size() <= most)
    {
        for (const QString& l : lines) rows.push_back({l});
        return rows;
    }
    const auto length = [&](const QStringList& row) {
        int x = -Apart;
        for (const QString& l : row) x += Apart + Wide(art, l);
        return x;
    };
    const auto more = [&](qsizetype from) { return QString("and %1 more").arg(lines.size() - from); };
    qsizetype next = 0;
    while (next < lines.size() && int(rows.size()) < most)
    {
        const bool last = int(rows.size()) + 1 == most;
        QStringList row = last ? lines.mid(next) : QStringList();
        if (last && length(row) <= wide) { rows.push_back(row); break; }
        row.clear();
        for (; next < lines.size(); next++)
        {
            QStringList longer = row + QStringList(lines[next]);
            if (last && next + 1 < lines.size()) longer << more(next + 1);
            if (!row.isEmpty() && length(longer) > wide) break;
            row << lines[next];
        }
        if (last && next < lines.size()) row << more(next);
        rows.push_back(row);
    }
    return rows;
}

// A section from (x, y) down; gives back where the next one begins
int Put(Sheet& s, const RomArt& art, const Section& section, int x, int y, int wide, int most, int indent)
{
    if (!section.head.isEmpty())
    {
        s.word(x, y, wide, section.head, section.waits ? RunColours::Roll : RunColours::Head);
        y += Line;
    }
    for (const QStringList& row : Rows(art, section.lines, wide - indent, most))
    {
        int at = x + indent;
        for (const QString& l : row)
        {
            s.word(at, y, row.size() == 1 ? wide - indent : Wide(art, l), l, UiInks::White);
            at += Wide(art, l) + Apart;
        }
        y += Line;
    }
    return y;
}

// ---- every effect in full, or a payout ----
constexpr int Narrow = 330, Broad = 442, Edge = 12, TextEdge = 5;   // Broad: with what waits beside what came
constexpr QSize Ok(80, 28);

Sheet Told(const RomArt& art, const View& v, int most)
{
    Sheet s;
    const bool waits = std::any_of(v.sections.begin(), v.sections.end(), [](const Section& x) { return x.waits; });
    const int wide = waits ? Broad : Narrow, inside = wide - 2 * Edge;
    s.word(Edge, 9, inside, v.title, UiInks::White);
    int y = 25;
    const QStringList note = Wrap(art, v.note, inside);
    for (const QString& l : note)
    {
        s.word(Edge, y, inside, l, RunColours::Note);
        y += Line;
    }
    if (!v.more.isEmpty())
    {
        const int more = Wide(art, v.more);
        const bool beside = note.size() == 1 && Wide(art, v.note) + Apart + more <= inside;
        s.word(beside ? wide - Edge - more : Edge, beside ? y - Line : y, more, v.more, RunColours::Note);
        if (!beside) y += Line;
    }
    y += 4;
    if (waits)
    {
        s.rules.push_back({{Edge - 1, y - 2}, inside + 2, RunColours::Rule});
        y += 3;
    }
    for (const Effect& e : v.effects)
    {
        const QStringList text = Wrap(art, e.text, inside - 2 * TextEdge);
        const QRect paper(Edge - 2, y, inside + 4, 18 + TextLine * int(text.size()));
        s.papers.push_back(paper);
        s.effect(paper.x() + TextEdge, y + 2, paper.width() - 2 * TextEdge, e);
        for (int i = 0; i < text.size(); i++) s.word(paper.x() + TextEdge, y + 16 + TextLine * i, paper.width() - 2 * TextEdge, text[i], UiInks::Ink);
        y += paper.height() + 4;
    }
    if (!v.effects.empty()) y += 2;

    // what came at the left, what waits at the right; OK stands at the right too
    constexpr int Between = 5;
    const int half = wide / 2, besideOk = wide - Ok.width() - 2 * Edge - 4;
    int left = y, right = y;
    for (const Section& section : v.sections)
    {
        if (section.waits) right = Put(s, art, section, half, right, half - Edge, most, 10) + Between;
        else left = Put(s, art, section, Edge, left, waits ? half - Edge - Apart : besideOk, most, 10) + Between;
    }
    const int foot = waits ? std::max(left, right) + 1 : std::max(left + 7 - Ok.height() - 10, y);
    s.ok = QRect(QPoint(wide - Edge - Ok.width(), foot), Ok);
    s.size = QSize(wide, foot + Ok.height() + 10);
    return s;
}

// ---- only the names, a column a Roll ----
constexpr int Pad = 9, Gap = 5, ColumnTop = 38, TextHigh = 52;
struct Names
{
    Sheet sheet;
    QRect text;                // the picked effect's
    std::vector<QRect> rows;   // the effects', on the paper
};

int ColumnWide(bool phone) { return phone ? 165 : 177; }
// ... the columns are wider when what stands over them needs it
int ColumnWide(const RomArt& art, const View& v, bool phone)
{
    const int count = int(v.heads.size()), between = (count - 1) * Gap;
    const int head = Wide(art, v.title) + 10 + Wide(art, v.note) + (v.more.isEmpty() ? 0 : Apart + Wide(art, v.more)) + 6;
    return std::max(ColumnWide(phone), (head - between + count - 1) / count);
}

// `finger`: what one needs on this page, on the grid
Names Named(const RomArt& art, const View& v, bool phone, int finger)
{
    Names n;
    Sheet& s = n.sheet;
    const int count = int(v.heads.size()), column = ColumnWide(art, v, phone), inside = count * column + (count - 1) * Gap, wide = inside + 2 * Pad;
    const int row = phone ? std::max(24, (finger + Dot - 1) / Dot) : 22;
    const int title = Wide(art, v.title), more = Wide(art, v.more);
    s.word(Pad + 3, 6, title, v.title, UiInks::White);
    s.word(Pad + 3 + title + 10, 6, Wide(art, v.note), v.note, RunColours::Note);
    if (!v.more.isEmpty()) s.word(wide - Pad - 3 - more, 6, more, v.more, RunColours::Note);

    std::vector<int> under(count, 0);
    for (const Effect& e : v.effects)
        n.rows.push_back(QRect(Pad + e.column * (column + Gap) + 3, ColumnTop + 3 + row * under[e.column]++, column - 6, row - 1));
    const int high = row * *std::max_element(under.begin(), under.end()) + 4;
    for (int c = 0; c < count; c++)
    {
        const int x = Pad + c * (column + Gap);
        s.word(x + 3, 23, column - 3, v.heads[c], RunColours::Roll);
        s.papers.push_back(QRect(x, ColumnTop, column, high));
        for (int r = 1; r < under[c]; r++) s.rules.push_back({{x + 4, ColumnTop + 2 + row * r}, column - 8, RunColours::Between});
    }
    for (size_t i = 0; i < v.effects.size(); i++)
    {
        const QRect& r = n.rows[i];
        s.effect(r.x() + 6, r.y() + (r.height() - Line) / 2, r.width() - 9, v.effects[i]);
    }

    n.text = QRect(Pad, ColumnTop + high + 6, inside, TextHigh);
    const int y = n.text.y() + n.text.height() + 6;
    s.ok = QRect(wide - 91, y + 3, 82, 30);
    for (const Section& section : v.sections) Put(s, art, section, Pad + 3, y, s.ok.x() - Pad - 3 - Apart, 1, 0);
    s.size = QSize(wide, y + 40);
    return n;
}

int NamedTextWide(const QRect& box) { return box.width() - 16; }

// ---- the paint ----
void Draw(UiPainter& ui, const Sheet& s, const QRect& card)
{
    const auto on = [&](int x, int y, int wide, int high) { return Grid(QRect(x, y, wide, high)).translated(card.topLeft()); };
    CardParts::CutPlate(ui, card, Dot, 10, RunColours::Plate);
    for (const QRect& r : s.papers) CardParts::Paper(ui, Grid(r).translated(card.topLeft()), Dot);
    for (const Sheet::Rule& r : s.rules) ui.fill(on(r.at.x(), r.at.y(), r.wide, 1), r.colour);
    for (const Sheet::Mark& m : s.squares) PaintSquare(ui, card.topLeft() + m.at * Dot, m.colour);
    for (const Sheet::Word& w : s.words) ui.text(on(w.at.x(), w.at.y(), w.wide, Line), w.words, w.ink, Words);
}

PictureKey KeyOf(const Sheet& s)
{
    PictureKey key("run.card");
    key << s.size.width() << s.size.height();
    for (const Sheet::Word& w : s.words) key << w.at.x() << w.at.y() << w.words << w.ink.letter;
    return key;
}

// The game's sign for money in the place of the texts' "$"
QString Money(QString words) { return words.replace('$', QChar(0x20BD)); }
View Written(View v)
{
    v.note = Money(v.note);
    for (Section& s : v.sections) for (QString& l : s.lines) l = Money(l);
    return v;
}
}

QString EffectTarget(int n) { return QString("run.effect.%1").arg(n); }

void PaintBadge(UiPage& page, const RomArt& art, const std::vector<Effect>& effects, const QString& word)
{
    constexpr int Side = 7, Step = Square + 3;
    const int marks = effects.empty() ? 0 : int(effects.size()) * Step + 3, letters = Wide(art, word);
    const QRect badge = Grid(QRect(10, BadgeTop / Dot, 2 * Side + marks + letters, BadgeHigh / Dot));
    constexpr UiPlace Corner{UiPlace::Left, UiPlace::Top};
    PictureKey key(BadgeTarget);
    key << word;
    for (const Effect& e : effects) key << e.list;
    page.piece(badge, key, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        CardParts::PointedPlate(ui, badge, Dot, 5, RunColours::Badge);
        QRect at = badge.adjusted(Side * Dot, 0, 0, 0);
        for (const Effect& e : effects)
        {
            PaintSquare(ui, {at.x(), badge.y() + 8 * Dot}, ColoursOf(e.list).square);
            at.setX(at.x() + Step * Dot);
        }
        at.setX(badge.x() + (Side + marks) * Dot);
        at.setWidth(letters * Dot);
        ui.text(at, word, RunColours::BadgeWord, Words);
    }, Corner);
    page.touch(BadgeTarget, badge, Corner);
}

QRectF PaintToast(UiPage& page, const RomArt& art, const QStringList& lines)
{
    constexpr int Side = 8, Edge = 5, Under = 4;
    QStringList said;
    int wide = 0;
    for (const QString& l : lines) said << Money(l);
    for (const QString& l : said) wide = std::max(wide, Wide(art, l));
    const QRect toast = Grid(QRect(10, (BadgeTop + BadgeHigh) / Dot + Under, 2 * Side + wide, 2 * Edge + int(said.size()) * TextLine));
    constexpr UiPlace Corner{UiPlace::Left, UiPlace::Top};
    PictureKey key("run.toast");
    key << said.join('\n');
    page.piece(toast, key, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        CardParts::CutPlate(ui, toast, Dot, 4, RunColours::Plate);
        for (int i = 0; i < int(said.size()); i++)
            ui.text(QRect(toast.x() + Side * Dot, toast.y() + (Edge + i * TextLine) * Dot, wide * Dot, TextLine * Dot), said[i], RunColours::BadgeWord, Words);
    }, Corner);
    return page.toWindow(toast, Corner);
}

QRectF Paint(UiPage& page, const RomArt& art, const View& said, const UiPrompts& close, bool rosa)
{
    page.back(RunColours::Dim);
    const View v = Written(said);
    const bool phone = page.onPhone(), columns = !v.heads.isEmpty() && !v.effects.empty();
    Names names;
    if (columns) names = Named(art, v, phone, page.finger());
    else
    {
        // as many of the loot's lines under each other as the window has room for
        int most = 1;
        for (const Section& s : v.sections) most = std::max(most, int(s.lines.size()));
        do names.sheet = Told(art, v, most); while (names.sheet.size.height() * Dot > page.high() - 8 * Dot && --most > 0);
    }
    const Sheet& s = names.sheet;
    const QSize size = s.size * Dot;
    const QRect card(QPoint((PixelCanvas::Wide - size.width()) / 2, (page.high() - size.height()) / 2), size);
    const auto on = [&](const QRect& r) { return Grid(r).translated(card.topLeft()); };
    page.piece(card, KeyOf(s), [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        Draw(ui, s, card);
    });

    if (columns)
    {
        const int picked = std::clamp(v.picked, 0, int(v.effects.size()) - 1);
        const Effect& e = v.effects[picked];
        const auto name = [&](UiPainter& ui, int x, int y, int wide) {
            PaintSquare(ui, QPoint(x, y + 5) * Dot, ColoursOf(e.list).square);
            ui.text(Grid(QRect(x + 2 * Square, y, wide - 2 * Square, Line)), e.name, ColoursOf(e.list).ink, Words);
        };
        const QRect row = names.rows[picked];
        page.piece(on(row), PictureKey("run.picked") << e.name << e.list, [&](UiPainter& plain) {
            UiPainter ui = plain.at(Dot);
            ui.fill(on(row), rosa ? RunColours::PickedRosa : RunColours::Picked);
            const QPoint corner = card.topLeft() / Dot;
            name(ui, corner.x() + row.x() + 6, corner.y() + row.y() + (row.height() - Line) / 2, row.width() - 9);
        });
        CardParts::Cursor(page, "run.cursor", on(row), Dot, rosa);
        const QRect box = on(names.text);
        page.piece(CardParts::Inset(box, -1, Dot), PictureKey("run.text") << e.name << e.list << e.text, [&](UiPainter& plain) {
            UiPainter ui = plain.at(Dot);
            CardParts::Paper(ui, box, Dot);
            name(ui, box.x() / Dot + 8, box.y() / Dot + 4, NamedTextWide(names.text));
            ui.paragraph(QRect(box.x() + 8 * Dot, box.y() + 19 * Dot, NamedTextWide(names.text) * Dot, 2 * Line * Dot), e.text, UiInks::Ink, Words);
        });
        for (size_t i = 0; i < names.rows.size(); i++) page.touch(EffectTarget(int(i)), on(names.rows[i]));
    }

    const QRect ok = on(s.ok);
    const bool sign = columns && !close.empty();
    page.piece(ok, PictureKey(OkTarget) << v.ok << (sign ? close.key() : QString()), [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        CardParts::PointedPlate(ui, ok, Dot, 6, UiColours::OctagonOf(UiState::Picked, rosa));
        if (!sign) { ui.text(ok, v.ok, RunColours::Ok, Words, UiPainter::Centre); return; }
        const int button = close.width(plain), wide = button + 5 * Dot + ui.width(v.ok, Words);
        QRect at((ok.x() + (ok.width() - wide) / 2), ok.y(), button, ok.height());
        close.draw(plain, at);
        at.translate(button + 5 * Dot, 0);
        at.setWidth(wide - button - 5 * Dot);
        ui.text(at, v.ok, RunColours::Ok, Words);
    });
    page.touch(OkTarget, ok);
    if (!columns && !phone) CardParts::Cursor(page, "run.okcursor", ok, Dot, rosa);
    return page.toWindow(card);
}

int Step(const std::vector<Effect>& effects, int picked, int dx, int dy)
{
    if (picked < 0 || picked >= int(effects.size())) return 0;
    const auto column = [&](int of) {
        std::vector<int> in;
        for (size_t i = 0; i < effects.size(); i++) if (effects[i].column == of) in.push_back(int(i));
        return in;
    };
    std::vector<int> in = column(effects[picked].column);
    int row = int(std::find(in.begin(), in.end(), picked) - in.begin());
    if (dx)
    {
        std::vector<int> next = column(effects[picked].column + dx);
        if (!next.empty()) in = std::move(next);
    }
    row = std::clamp(row + dy, 0, int(in.size()) - 1);
    return in[row];
}

int TextLines(const RomArt& art, const View& v, bool phone, int effect)
{
    const QString& text = v.effects[effect].text;
    if (v.heads.isEmpty()) return int(Wrap(art, text, Narrow - 2 * Edge - 2 * TextEdge).size());
    return int(Wrap(art, text, NamedTextWide(Named(art, v, phone, 0).text)).size());
}
}
