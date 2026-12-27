#include "UiPainter.h"

#include <algorithm>

#include <QBrush>
#include <QRegion>

namespace
{
constexpr int Dot = UiPainter::Dot;

// A shape as rows of DS pixels in a rectangle: each row from its first to its last column
class Shape
{
public:
    // `r` with a corner cut one column a row, `cut` rows high
    static Shape Stepped(const QRect& r, int cut)
    {
        Shape s(r);
        for (int y = 0; y < s.high(); y++)
        {
            const int in = std::max({0, cut - y, cut - (s.high() - 1 - y)});
            s.rows[y] = {in, s.wide() - 1 - in};
        }
        return s;
    }
    // `r` with the summary's long corners: aslant, straight down, aslant again
    static Shape Sheet(const QRect& r, UiCuts cuts)
    {
        Shape s(r);
        const std::vector<int> top = LongCorner(cuts.topRight), bottom = LongCorner(cuts.bottomLeft);
        auto in = [](const std::vector<int>& corner, int row) { return row < int(corner.size()) ? corner[row] : 0; };
        for (int y = 0; y < s.high(); y++) s.rows[y] = {in(bottom, s.high() - 1 - y), s.wide() - 1 - in(top, y)};
        return s;
    }
    // One DS pixel less all round, the slanted edges too
    Shape smaller() const
    {
        Shape s(at);
        for (int y = 1; y + 1 < high(); y++)
            s.rows[y] = {std::max({rows[y].from + 1, rows[y - 1].from, rows[y + 1].from}), std::min({rows[y].to - 1, rows[y - 1].to, rows[y + 1].to})};
        return s;
    }
    QRegion region() const
    {
        QRegion region;
        for (int y = 0; y < high(); y++)
            if (rows[y].from <= rows[y].to) region += dots(rows[y].from, y, rows[y].to - rows[y].from + 1);
        return region;
    }
    QRect dots(int column, int row, int n) const { return QRect(at.x() + column * Dot, at.y() + row * Dot, n * Dot, Dot); }
    int wide() const { return at.width() / Dot; }
    int high() const { return at.height() / Dot; }

    struct Row { int from = 0, to = -1; };
    std::vector<Row> rows;

private:
    explicit Shape(const QRect& r) : rows(std::max(0, r.height() / Dot)), at(r) {}
    static std::vector<int> LongCorner(int cut)
    {
        std::vector<int> in;
        int left = cut;
        for (int n = qRound(cut * 0.4); n > 0; n--) in.push_back(left--);
        in.insert(in.end(), qRound(cut * 0.5), left);
        while (left > 0) in.push_back(left--);
        return in;
    }
    QRect at;
};

void Fill(QPainter& p, const QRegion& region, QRgb colour)
{
    for (const QRect& r : region) p.fillRect(r, QColor::fromRgba(colour));
}

void Fill(UiPainter& ui, QPainter& p, const QRegion& region, const QRect& whole, const UiGround& ground)
{
    p.save();
    p.setClipRegion(region, Qt::IntersectClip);
    ui.fill(whole, ground);
    p.restore();
}

// Duotone's ring over `ring`: pink, then blue along the top and the left, up to whole DS pixels in the
// two corners between
void Ring(QPainter& p, const QRegion& ring, const QRect& r, int cut)
{
    Fill(p, ring, UiColours::RingPink);
    const int thick = std::max(2, cut) * Dot, end = std::max(2, cut / 2) * Dot;
    Fill(p, ring & (QRegion(r.x(), r.y(), r.width() - end, thick) + QRegion(r.x(), r.y(), thick, r.height() - end)), UiColours::RingBlue);
}

constexpr int WindowCut = 4;
constexpr int LabelIn = 28;    // a button's words from its left edge, grid pixels
}

// ---- letters -------------------------------------------------------------------------------------

int UiPainter::text(const QRect& r, const UiLine& line, UiType type, Align align)
{
    int wide = 0;
    for (const UiRun& run : line) wide += width(run.words, type);
    const int x = align == Left ? r.x() : align == Right ? r.x() + r.width() - wide : r.x() + (r.width() - wide) / 2;
    UiText::Draw(p, art, QPoint(x, r.y() + (r.height() - UiText::High(type)) / 2), line, type);
    return wide;
}

bool UiPainter::paragraph(const QRect& r, const QString& words, UiInk ink, UiType type, int gap)
{
    const QStringList lines = UiText::Wrap(art, words, r.width(), type);
    const int high = UiText::High(type);
    int y = r.y();
    for (const QString& line : lines)
    {
        if (y + high > r.y() + r.height()) return false;
        UiText::Draw(p, art, QPoint(r.x(), y), {{line, ink}}, type);
        y += high + gap;
    }
    return true;
}

// ---- pictures ------------------------------------------------------------------------------------

void UiPainter::fill(const QRect& r, const UiGround& ground)
{
    fill(r, ground.base);
    for (const UiGround::Lines& l : ground.lines)
        for (int at = l.at * Dot; at < (l.across ? r.height() : r.width()); at += l.every * Dot)
            fill((l.across ? QRect(r.x(), r.y() + at, r.width(), Dot) : QRect(r.x() + at, r.y(), Dot, r.height())) & r, l.colour);
}

void UiPainter::part(const QRect& r, const char* name, const RomArt::Tones& tones)
{
    p.drawImage(r, art.part(name, r.size() / Dot, tones));
}

void UiPainter::picture(QPoint at, int scale, const QImage& img, const QRect& from)
{
    const QRect piece = from.isNull() ? img.rect() : from;
    p.drawImage(QRect(at, piece.size() * scale), img, piece);
}

void UiPainter::pixels(QPoint at, int scale, const std::vector<const char*>& rows, const std::vector<std::pair<char, QRgb>>& colours)
{
    for (size_t row = 0; row < rows.size(); row++)
        for (int column = 0; rows[row][column]; column++)
            for (const auto& [sign, colour] : colours)
                if (rows[row][column] == sign) fill(QRect(at.x() + column * scale, at.y() + int(row) * scale, scale, scale), colour);
}

// ---- windows and paper ---------------------------------------------------------------------------

void UiPainter::window(const QRect& r, const UiGround& ground, QRgb rim)
{
    const Shape edge = Shape::Stepped(r, WindowCut), ring = edge.smaller(), line = ring.smaller();
    Fill(p, edge.region(), UiColours::Black);
    Ring(p, ring.region(), r, WindowCut);
    Fill(p, line.region(), rim);
    Fill(*this, p, line.smaller().region(), r, ground);
}

void UiPainter::panel(const QRect& r, const UiGround& ground, QRgb rim)
{
    const Shape edge = Shape::Stepped(r, WindowCut), line = edge.smaller();
    Fill(p, edge.region(), UiColours::Black);
    Fill(p, line.region(), rim);
    Fill(*this, p, line.smaller().region(), r, ground);
}

void UiPainter::sheet(const QRect& r, UiCuts cuts)
{
    const Shape s = Shape::Sheet(r, cuts);
    Fill(p, s.region(), UiColours::PaperEdge);
    Fill(*this, p, s.smaller().region(), r, UiGround::Paper());
    // three lines go down along a cut
    for (int y = 0; y < s.high(); y++)
        for (int k = 0; k < 3; k++)
        {
            if (y > 0 && s.rows[y].to < s.wide() - 1) fill(s.dots(s.rows[y].to - k, y, 1), UiColours::CutLines[k]);
            if (y < s.high() - 1 && s.rows[y].from > 0) fill(s.dots(s.rows[y].from + k, y, 1), UiColours::CutLines[k]);
        }
}

void UiPainter::band(const QRect& r)
{
    // its left end leans: one column every two rows
    Shape s = Shape::Stepped(r, 0);
    for (int y = 0; y < s.high(); y++) s.rows[y].from = (s.high() - 1 - y) / 2;
    Fill(*this, p, s.region(), r, UiGround{UiColours::Band, {{8, 0, UiColours::BandLines[1], false}, {32, 0, UiColours::BandLines[0], false}}});
    for (int y = 0; y < s.high(); y++)
    {
        const int from = s.rows[y].from, n = s.wide() - from;
        if (y < 2) fill(s.dots(from, y, n), y == 0 ? UiColours::BandLight : UiColours::BandLines[0]);
        else if ((s.high() - 1 - y) % 2 == 1 && from > 0) fill(s.dots(from - 1, y, 1), UiColours::BandLight);
    }
}

void UiPainter::table(const QRect& r, int column, UiCuts cuts)
{
    Shape s = Shape::Sheet(r, cuts);
    for (QRgb colour : UiColours::Frame)
    {
        Fill(p, s.region(), colour);
        s = s.smaller();
    }
    const int split = column > 0 ? (column / Dot) * Dot : 0;
    const QRegion inside = s.region();
    const QRect labels(r.x(), r.y(), split, r.height()), values(r.x() + split + (split ? Dot : 0), r.y(), r.width() - split - (split ? Dot : 0), r.height());
    if (split)
    {
        Fill(*this, p, inside & labels, r, UiGround::Navy());
        Fill(p, inside & QRect(r.x() + split, r.y(), Dot, r.height()), UiColours::Frame[1]);
    }
    Fill(*this, p, inside & values, r, UiGround::Paper());
    // under the frame's top the game's sheets have five lines
    for (const UiColours::TopLine& l : UiColours::TableTop)
    {
        const QRegion row = inside & QRect(r.x(), r.y() + l.row * Dot, r.width(), Dot);
        Fill(p, row & labels, l.labels);
        Fill(p, row & values, l.values);
    }
}

void UiPainter::message(const QRect& r, const QString& words)
{
    const QRect line = r.adjusted(Dot, Dot, -Dot, -Dot), box = line.adjusted(Dot, Dot, -Dot, -Dot);
    fill(r, UiColours::Black);
    Ring(p, line, line, 0);
    fill(box, UiColours::Box);
    fill(QRect(line.x(), r.y() + r.height(), r.width() - Dot, 2 * Dot), UiColours::BoxShadow);
    if (!words.isEmpty()) text(r.adjusted(9 * Dot, 0, -9 * Dot, 0), words, UiInks::Soft);
}

void UiPainter::heading(const QRect& r, const QString& words, UiInk ink, QRgb rule)
{
    const int end = text(r, words, ink, UiType::Capitals) + 4 * Dot;
    if (end < r.width()) fill(QRect(r.x() + end, r.y() + r.height() / 2, r.width() - end, Dot), rule);
}

void UiPainter::rule(int x, int y, int wide)
{
    const int half = wide / 2 / Dot * Dot;
    fill(QRect(x, y, half, Dot), UiColours::RingBlue);
    fill(QRect(x + half, y, wide - half, Dot), UiColours::RingPink);
}

// ---- controls ------------------------------------------------------------------------------------

void UiPainter::tile(const QRect& r, UiState state) { part(r, "xmenu.tile", UiColours::Tile(state, rosa)); }

void UiPainter::pill(const QRect& r, const QString& words, UiState state, Align align)
{
    part(r, "pill", UiColours::Pill(state, rosa));
    const UiInk ink = state == UiState::Locked ? UiInks::Dim : UiInks::White;
    text(align == Centre ? r : r.adjusted(LabelIn, 0, -LabelIn, 0), words, ink, r.height() < 76 ? UiType::Note : UiType::Body, align);
}

void UiPainter::toggle(const QRect& r, const QString& words, bool on, bool picked)
{
    if (picked)   // a white line round it, in its shape
        for (const QPoint& by : {QPoint(-2 * Dot, 0), QPoint(2 * Dot, 0), QPoint(0, -2 * Dot), QPoint(0, 2 * Dot)})
            part(r.translated(by), "pill", {{"edge", UiColours::Box}, {"rim", UiColours::Box}, {"rim_soft", UiColours::Box}, {"face", UiColours::Box}});
    part(r, "pill", on ? UiColours::Pill(UiState::Picked, rosa) : UiColours::ToggleOff());
    text(r, words, on ? UiInks::White : UiInks::Dim, UiType::Note, Centre);
}

void UiPainter::tab(const QRect& r, const QString& words, bool on)
{
    part(r, "tab", on ? UiColours::TabOn() : RomArt::Tones{});
    text(r, words, on ? UiInks::White : UiInks::Pale, UiType::Note, Centre);
}

void UiPainter::octagon(const QRect& r, int cut, UiState state, const char* sign)
{
    Shape s = Shape::Stepped(r, cut);
    for (QRgb colour : UiColours::OctagonOf(state, rosa).layers)
    {
        Fill(p, s.region(), colour);
        s = s.smaller();
    }
    if (!sign) return;
    const QImage picture = art.part(sign);
    this->picture(QPoint(r.x() + (r.width() - picture.width() * Dot) / 2, r.y() + (r.height() - picture.height() * Dot) / 2), Dot, picture);
}

void UiPainter::scrollBar(const QRect& r, int first, int seen, int all)
{
    fill(r, UiColours::Groove);
    fill(r.adjusted(Dot, 0, -Dot, -Dot), UiColours::GrooveIn);
    if (all <= seen) return;
    constexpr int Wide = 8 * Dot, High = 16 * Dot;
    const int y = r.y() + (r.height() - High) * std::clamp(first, 0, all - seen) / (all - seen) / Dot * Dot;
    const QRect h(r.x() + (r.width() - Wide) / 2, y, Wide, High);
    fill(h.adjusted(Dot, 0, -Dot, 0), UiColours::HandleEdge);
    fill(h.adjusted(0, Dot, 0, -Dot), UiColours::HandleEdge);
    fill(h.adjusted(Dot, Dot, -Dot, -Dot), UiColours::HandleSoft);
    fill(h.adjusted(Dot, 2 * Dot, -Dot, -2 * Dot), UiColours::Handle);
}

void UiPainter::bar(const QRect& r, int now, int most, const UiColours::Bar& tone)
{
    fill(r, tone.frame);
    const QRect in = r.adjusted(Dot, Dot, -Dot, -Dot);
    fill(in, tone.empty);
    if (now <= 0 || most <= 0) return;
    // (more than nothing always shows)
    const int wide = std::clamp(int(qint64(in.width() / Dot) * now / most), 1, in.width() / Dot) * Dot, light = in.height() / Dot / 2 * Dot;
    fill(QRect(in.x(), in.y(), wide, light), tone.light);
    fill(QRect(in.x(), in.y() + light, wide, in.height() - light), tone.dark);
}

std::vector<QRect> UiPainter::Stack(QPoint end, int count, QSize each)
{
    std::vector<QRect> at;
    for (int i = 0; i < count; i++) at.emplace_back(QPoint(end.x() - each.width(), end.y() - (count - i) * each.height()), each);
    return at;
}
