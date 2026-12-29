#include "UiPainter.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "UiShape.h"

namespace
{
void Fill(QPainter& p, const QRegion& region, QRgb colour)
{
    for (const QRect& r : region) p.fillRect(r, QColor::fromRgba(colour));
}

// Duotone's ring over `ring`: pink, then blue along the top and the left, up to whole pixels of the game's in
// the two corners between
void Ring(QPainter& p, const QRegion& ring, const QRect& r, int cut, int dot)
{
    Fill(p, ring, UiColours::RingPink);
    const int thick = std::max(2, cut) * dot, end = std::max(2, cut / 2) * dot;
    Fill(p, ring & (QRegion(r.x(), r.y(), r.width() - end, thick) + QRegion(r.x(), r.y(), thick, r.height() - end)), UiColours::RingBlue);
}

constexpr int WindowCut = 4;
}

void UiPainter::whole(const QRect& r, const char* what) const
{
    if (r.width() % dot || r.height() % dot)
        RomArt::Mistake(QString("%1 is asked for %2 x %3, not whole pixels of %4").arg(what).arg(r.width()).arg(r.height()).arg(dot));
}

void UiPainter::fill(const QRegion& region, const QRect& r, const UiGround& ground)
{
    p.save();
    p.setClipRegion(region, Qt::IntersectClip);
    fill(r, ground);
    p.restore();
}

// ---- letters -------------------------------------------------------------------------------------

void UiPainter::known(const QString& words, UiType type) const
{
    if (const QString sign = UiText::Lacks(art, words, type); !sign.isEmpty()) RomArt::Mistake(QString("the font has no \"%1\": \"%2\"").arg(sign, words));
}

int UiPainter::text(const QRect& r, const UiLine& line, UiType type, Align align)
{
    const UiLine fits = UiText::Fit(art, line, r.width(), type);
    int wide = 0;
    for (const UiRun& run : fits) wide += width(run.words, type);
    // (a long name of theirs may push our words out: they have to fit without it)
    QString ours;
    for (const UiRun& run : line)
        if (!run.theirs) ours += run.words;
    known(ours, type);
    if (width(ours, type) - type.scale > r.width()) RomArt::Mistake(QString("\"%1\" doesn't fit into %2").arg(ours).arg(r.width()));
    const int x = align == Left ? r.x() : align == Right ? r.x() + r.width() - wide : r.x() + (r.width() - wide) / 2;
    UiText::Draw(p, art, QPoint(x, r.y() + (r.height() - UiText::High(type)) / 2), fits, type);
    return wide;
}

bool UiPainter::paragraph(const QRect& r, const QString& words, UiInk ink, UiType type, int gap)
{
    known(words, type);
    const QStringList lines = UiText::Wrap(art, words, r.width(), type);
    const int high = UiText::High(type);
    int y = r.y();
    for (const QString& line : lines)
    {
        if (y + high > r.y() + r.height())
        {
            RomArt::Mistake(QString("\"%1\" doesn't fit into %2 x %3").arg(words).arg(r.width()).arg(r.height()));
            return false;
        }
        UiText::Draw(p, art, QPoint(r.x(), y), {{line, ink}}, type);
        y += high + gap;
    }
    return true;
}

// ---- pictures ------------------------------------------------------------------------------------

void UiPainter::fill(const QRect& r, const UiGround& ground)
{
    if (ground.solid < 1)
    {
        // (made whole first: its lines lie over its colour, not over what shows through)
        QImage whole(r.size(), QImage::Format_ARGB32_Premultiplied);
        QPainter g(&whole);
        g.translate(-r.topLeft());
        UiPainter(g, art, rosa, dot).fill(r, ground.seeThrough(1));
        g.end();
        p.save();
        p.setOpacity(p.opacity() * ground.solid);
        p.drawImage(r, whole);
        p.restore();
        return;
    }
    fill(r, ground.base);
    for (const UiGround::Lines& l : ground.lines)
    {
        // the first line at or after r's edge
        const int every = l.every * dot, edge = l.across ? r.y() : r.x(), corner = ground.ofPage ? 0 : edge;
        int at = corner + l.at * dot;
        if (ground.ofPage) at += int(std::ceil(double(edge - dot + 1 - at) / every)) * every;
        for (; at < (l.across ? r.y() + r.height() : r.x() + r.width()); at += every)
            fill((l.across ? QRect(r.x(), at, r.width(), dot) : QRect(at, r.y(), dot, r.height())) & r, l.colour);
    }
    if (!ground.strips.top) return;
    // (inside a window's frame, three pixels wide)
    constexpr int Dot = 4;
    const QRect in = r.adjusted(3 * dot, 3 * dot, -3 * dot, -3 * dot);
    const QSize own = art.part(ground.strips.top).size(), size((in.width() + Dot - 1) / Dot, own.height());
    if (size.width() < own.width() || in.height() < 2 * own.height() * Dot) return;
    p.save();
    p.setClipRect(in, Qt::IntersectClip);
    p.drawImage(QRect(in.topLeft(), size * Dot), art.part(ground.strips.top, size));
    p.drawImage(QRect(QPoint(in.x(), in.y() + in.height() - size.height() * Dot), size * Dot), art.part(ground.strips.foot, size));
    p.restore();
}

void UiPainter::part(const QRect& r, const char* name, const RomArt::Tones& tones)
{
    whole(r, name);
    p.drawImage(r, art.part(name, r.size() / dot, tones));
}

void UiPainter::picture(QPoint at, int scale, const QImage& img, const QRect& from)
{
    const QRect piece = from.isNull() ? img.rect() : from;
    p.drawImage(QRect(at, piece.size() * scale), img, piece);
}

QRect UiPainter::DrawnOf(const QImage& img)
{
    QRect drawn;
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
            if (qAlpha(img.pixel(x, y))) drawn |= QRect(x, y, 1, 1);
    return drawn;
}

void UiPainter::icon(QPoint middle, int scale, const QImage& img, qreal opacity)
{
    const QRect drawn = DrawnOf(img);
    if (drawn.isEmpty()) return;
    p.save();
    p.setOpacity(p.opacity() * opacity);
    picture(middle - QPoint(drawn.width() * scale / 2, drawn.height() * scale / 2), scale, img, drawn);
    p.restore();
}

void UiPainter::photo(const QRect& r, const QImage& img, const QRectF& from)
{
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    // (much smaller than it is, the painter would leave pixels out: made smaller first, each pixel counted)
    const QSize shown = p.deviceTransform().mapRect(QRectF(r)).size().toSize();
    if (from.width() > shown.width()) p.drawImage(r, img.copy(from.toAlignedRect()).scaled(shown, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    else p.drawImage(QRectF(r), img, from);
    p.restore();
}

void UiPainter::standing(QPoint foot, int scale, const QImage& img)
{
    const QRect drawn = DrawnOf(img);
    if (!drawn.isEmpty()) picture(foot - QPoint(drawn.width() * scale / 2, drawn.height() * scale), scale, img, drawn);
}

void UiPainter::pixels(QPoint at, int scale, const std::vector<const char*>& rows, const std::vector<std::pair<char, QRgb>>& colours)
{
    for (size_t row = 0; row < rows.size(); row++)
        for (int column = 0; rows[row][column]; column++)
            for (const auto& [sign, colour] : colours)
                if (rows[row][column] == sign) fill(QRect(at.x() + column * scale, at.y() + int(row) * scale, scale, scale), colour);
}

int UiPainter::rarity(const QRect& r, int rarity, const QString& word, Align align, UiInks::RarityOn ground, UiType type)
{
    static const std::vector<const char*> Shapes[] = {
        {".....", ".....", ".....", ".###.", "#####", "#####", "#####", ".###."},
        {".....#.....", ".....#.....", "....###....", "....###....", "...#####...", "...#####...", "..#######..", "..#######..", ".#########.", ".#########.", "###########"},
        {"...........", ".#########.", ".#########.", ".#########.", ".#########.", ".#########.", ".#########.", ".#########.", ".#########.", ".#########."},
        {".....#.....", "....###....", "...#####...", "..#######..", ".#########.", "###########", "###########", ".#########.", ".#########.", "..#######..", "..#######.."},
        {"....###....", "..#######..", "###########", "###########", "###########", "###########", "###########", "###########", "###########", "..#######..", "....###...."},
    };
    constexpr int High = 12, Gap = 6;   // the game's pixels, the shadow included
    const UiInk ink = UiInks::Rarity(rarity, ground);
    type.scale = type.scale * dot / 2;
    const std::vector<const char*>& shape = Shapes[std::clamp(rarity, 0, 4)];
    const int sign = (int(std::char_traits<char>::length(shape[0])) + 1 + Gap) * dot, wide = sign + width(word, type);
    if (!word.isEmpty() && wide - type.scale > r.width()) RomArt::Mistake(QString("\"%1\" and its shape don't fit into %2").arg(word).arg(r.width()));
    const int x = align == Left ? r.x() : align == Right ? r.x() + r.width() - wide : r.x() + (r.width() - wide) / 2;
    const QPoint at(x, r.y() + (r.height() - High * dot) / 2);
    pixels(at + QPoint(dot, dot), dot, shape, {{'#', ink.shadow}});
    pixels(at, dot, shape, {{'#', ink.letter}});
    text(QRect(x + sign, r.y(), wide - sign, r.height()), word, ink, type);
    return wide;
}

// ---- windows and paper ---------------------------------------------------------------------------

void UiPainter::window(const QRect& r, const UiGround& ground, QRgb rim)
{
    whole(r, "a window");
    const UiShape edge = UiShape::Stepped(r, dot, WindowCut), ring = edge.smaller(), line = ring.smaller();
    const QRegion inside = line.smaller().region();
    Fill(p, edge.region() - ring.region(), UiColours::Black);
    Ring(p, ring.region() - line.region(), r, WindowCut, dot);
    Fill(p, line.region() - inside, rim);
    fill(inside, r, ground);
}

void UiPainter::panel(const QRect& r, const UiGround& ground, QRgb rim)
{
    whole(r, "a panel");
    const UiShape edge = UiShape::Stepped(r, dot, WindowCut), line = edge.smaller();
    const QRegion inside = line.smaller().region();
    Fill(p, edge.region() - line.region(), UiColours::Black);
    Fill(p, line.region() - inside, rim);
    fill(inside, r, ground);
}

void UiPainter::sheet(const QRect& r)
{
    whole(r, "a sheet");
    const QRect inside = r.adjusted(dot, dot, -dot, -dot);
    fill(r, UiColours::PaperEdge);
    fill(inside, r.adjusted(-31 * dot, -15 * dot, 0, 0), UiGround::Paper());   // (where its lines begin in the game's)
    fill(QRect(inside.topLeft(), QSize(inside.width(), dot)), UiColours::PaperLight);   // lit from the top left
    fill(QRect(inside.topLeft(), QSize(dot, inside.height())), UiColours::PaperLight);
}

void UiPainter::band(const QRect& r)
{
    whole(r, "a band");
    // its left end leans: one column every two rows
    UiShape s = UiShape::Stepped(r, dot, 0);
    for (int y = 0; y < s.high(); y++) s.rows[y].from = (s.high() - 1 - y) / 2;
    fill(s.region(), r, UiGround{UiColours::Band, {{8, 0, UiColours::BandLines[1], false}, {32, 0, UiColours::BandLines[0], false}}, 1, true});
    for (int y = 0; y < s.high(); y++)
    {
        const int from = s.rows[y].from, n = s.wide() - from;
        if (y < 2) fill(s.dots(from, y, n), y == 0 ? UiColours::BandLight : UiColours::BandLines[0]);
        else if ((s.high() - 1 - y) % 2 == 1 && from > 0) fill(s.dots(from - 1, y, 1), UiColours::BandLight);
    }
}

void UiPainter::table(const QRect& r, int column, UiCuts cuts)
{
    whole(r, "a table");
    UiShape s = UiShape::Sheet(r, dot, cuts);
    for (QRgb colour : UiColours::Frame)
    {
        Fill(p, s.region(), colour);
        s = s.smaller();
    }
    const int split = column > 0 ? column / dot * dot : 0, from = split + (split ? dot : 0);
    const QRegion inside = s.region();
    const QRect labels(r.x(), r.y(), split, r.height()), values(r.x() + from, r.y(), r.width() - from, r.height());
    if (split)
    {
        fill(inside & labels, labels, UiGround::Labels());
        Fill(p, inside & QRect(r.x() + split, r.y(), dot, r.height()), UiColours::Frame[1]);
    }
    fill(inside & values, r.adjusted(-5 * dot, -3 * dot, 0, 0), UiGround::Paper());   // (where its lines begin in the game's)
    // under the frame's top the game's sheets have five lines
    for (const UiColours::TopLine& l : UiColours::TableTop)
    {
        const QRegion row = inside & QRect(r.x(), r.y() + l.row * dot, r.width(), dot);
        Fill(p, row & labels, l.labels);
        Fill(p, row & values, l.values);
    }
}

void UiPainter::card(const QRect& r, int strip, UiState state)
{
    whole(r, "a card");
    const UiColours::CardTones t = UiColours::CardOf(state, rosa);
    const UiShape s = UiShape::Slanted(r, dot);
    const int high = s.high(), between = high - 4 - strip / dot;
    if (high < 8 || s.wide() < 16) return fill(r, t.top);
    QRegion edge, line, soft, top, middle, low;
    for (int y = 0; y < high; y++)
    {
        // seen from its own corner each slant is the same: top left, and bottom right turned round
        const int up = high - 1 - y, from = s.rows[y].from, to = s.rows[y].to;
        if (y == 0 || up == 0) { edge += s.dots(from, y, to - from + 1); continue; }
        if (y == 1 || up == 1) line += s.dots(from + 1, y, to - from - 1);
        else if (y == 2 || up == 2) edge += s.dots(from, y, to - from + 1);
        else (y < between ? top : y == between ? middle : low) += s.dots(from, y, to - from + 1);
        const bool frame = y > 1 && up > 1;
        auto end = [&](int own, int first, int step) {
            const bool slant = own < UiShape::SlantHigh;
            edge += s.dots(first, y, 1);
            if (own == 1) soft += s.dots(first + step, y, 1);
            if (!frame) return;
            const int wide = slant ? 3 : 2, at = own % 2 ? 1 : 3;   // (its line, softened on the outside, then on the inside)
            for (int i = 1; i <= wide; i++) (slant && i == at ? soft : line) += s.dots(first + i * step, y, 1);
            edge += s.dots(first + (wide + 1) * step, y, 1);
        };
        end(y, from, 1);
        end(up, to, -1);
    }
    for (const auto& [region, colour] : {std::pair(top, t.top), std::pair(middle, t.between), std::pair(low, t.strip), std::pair(edge, t.edge), std::pair(line, t.line), std::pair(soft, t.soft)})
        fill(region, r, UiGround::Over(colour));
}

void UiPainter::tabCard(const QRect& r, int tab, int strip, UiState state, Stripes stripes)
{
    whole(r, "a tabbed card");
    constexpr int Body = 12;   // rows of the tab over the card
    const UiColours::CardTones t = UiColours::CardOf(state, stripes == Stripes::Both ? rosa : stripes == Stripes::Rosa);
    UiShape s = UiShape::Slanted(r, dot);
    const int columns = tab / dot, between = s.high() - 4 - strip / dot;
    for (int y = 0; y < std::min(Body, s.high()); y++) s.rows[y].to = std::min(s.rows[y].to, columns + y);
    for (QRgb colour : {t.edge, t.line, t.line, t.edge})
    {
        Fill(p, s.region(), colour);
        s = s.thinner();
    }
    const QRegion inside = s.region();
    auto rows = [&](int from, int to) { return inside & QRect(r.x(), r.y() + from * dot, r.width(), (to - from) * dot); };
    fill(rows(0, between), r, UiGround::Over(t.top));
    fill(rows(between, between + 1), r, UiGround::Over(t.between));
    fill(rows(between + 1, s.high()), r, UiGround::Over(t.strip));
    // four stripes, leaning as the tab's end does
    constexpr int Light = 4, Dark = 2, Turn = 10;   // columns; where blue ends and pink begins
    for (int y = 0; y < 8; y++)
        for (int k = 0; k < 4; k++)
        {
            const int lean = y / 2 * 2, first = lean + k * (Light + Dark);
            for (int i = 0; i < Light + Dark; i++)
            {
                const bool pink = stripes == Stripes::Both ? first + i >= Turn : stripes == Stripes::Rosa;
                const UiColours::Stripe tone = UiColours::StripeOf(pink, IsPicked(state));
                fill(s.dots(columns - 29 + first + i, 5 + y, 1), i < Light ? tone.light : tone.dark);
            }
        }
}

void UiPainter::titleBar(const QRect& r)
{
    whole(r, "a title bar");
    fill(r, UiColours::Black);
    for (int y = 0; y < int(std::size(UiColours::TitleBar)); y++) fill(QRect(r.x(), r.y() + y * dot, r.width(), dot) & r, UiColours::TitleBar[y]);
}

void UiPainter::promptBar(const QRect& r)
{
    whole(r, "a prompt bar");
    fill(r, UiColours::Black);
    for (int y = 0; y < int(std::size(UiColours::PromptBar)); y++) fill(QRect(r.x(), r.y() + y * dot, r.width(), dot) & r, UiColours::PromptBar[y]);
}

void UiPainter::crosses(const QRect& r)
{
    whole(r, "a ground of crosses");
    constexpr int Every = 32;
    fill(r, UiColours::Black);
    p.save();
    p.setClipRect(r, Qt::IntersectClip);
    // an arm to each side, two wide, 8 long; soft along its sides and one more at its ends
    auto arms = [&](QPoint middle, int thick, int reach, QRgb colour) {
        fill(QRect(middle.x() - thick * dot, middle.y() - reach * dot, 2 * thick * dot, 2 * reach * dot), colour);
        fill(QRect(middle.x() - reach * dot, middle.y() - thick * dot, 2 * reach * dot, 2 * thick * dot), colour);
    };
    for (int y = r.y(); y <= r.y() + r.height() + 9 * dot; y += Every * dot)
        for (int x = r.x(); x <= r.x() + r.width() + 9 * dot; x += Every * dot)
        {
            arms({x, y}, 2, 8, UiColours::CrossSoft);
            arms({x, y}, 1, 9, UiColours::CrossSoft);
            arms({x, y}, 1, 8, UiColours::Cross);
        }
    p.restore();
}

void UiPainter::well(const QRect& r)
{
    whole(r, "a well");
    const UiColours::RowTones t = UiColours::RowOf(UiState::Locked);
    const UiShape edge = UiShape::Stepped(r, dot, 2), inner = UiShape::Stepped(r.adjusted(2 * dot, 2 * dot, -2 * dot, -2 * dot), dot, 1);
    Fill(p, edge.region(), t.edge);
    Fill(p, edge.smaller().region(), t.line);
    Fill(p, inner.region(), t.edge);
    Fill(p, inner.smaller().region(), UiColours::Well);
}

void UiPainter::message(const QRect& r, const UiLine& words, BoxKind kind)
{
    whole(r, "a message");
    const bool slanted = kind == BoxKind::Slanted;
    if (slanted)
    {
        const UiShape edge = UiShape::Slanted(r, dot), line = edge.thinner();
        for (int down : {dot, 2 * dot}) Fill(p, edge.region().translated(0, down), UiColours::BoxShadow);
        Fill(p, edge.region(), UiColours::Black);
        // the ring turns from blue to pink on the line between the two corners that aren't cut
        for (int y = 0; y < line.high(); y++)
        {
            const auto [from, to] = line.rows[y];
            const int turn = std::clamp((line.wide() * (line.high() - y) - 1) / line.high() + 1, from, std::max(from, to + 1));
            fill(line.dots(from, y, turn - from), UiColours::RingBlue);
            fill(line.dots(turn, y, to + 1 - turn), UiColours::RingPink);
        }
        Fill(p, line.thinner().region(), UiColours::Box);
    }
    else
    {
        const QRect line = r.adjusted(dot, dot, -dot, -dot), box = line.adjusted(dot, dot, -dot, -dot);
        fill(r, UiColours::Black);
        Ring(p, line, line, 0, dot);
        fill(box, UiColours::Box);
        fill(QRect(line.x(), r.y() + r.height(), r.width() - dot, 2 * dot), UiColours::BoxShadow);
    }
    const int in = (slanted ? 15 : 9) * dot;
    text(r.adjusted(in, 0, -in, 0), words, letters());
}

void UiPainter::speech(const QRect& r, Tail tail, const UiColours::SpeechTones& tones)
{
    whole(r, "a speech box");
    const UiShape edge = UiShape::Spoken(r, dot), line = edge.smaller(), face = line.smaller();
    const int high = edge.high();
    Fill(p, edge.region(), tones.edge);
    Fill(p, line.region(), tones.right);
    for (int y = 1; y + 1 < high; y++) fill(line.dots(line.rows[y].from, y, y == 1 ? line.rows[y].to - line.rows[y].from + 1 : 1), tones.left);
    // its face darkens over 36 rows; in a higher box the middle ones are stretched, the ten at each end not
    constexpr int Own = 40, End = 10, First = 2, Last = Own - 3;
    for (int y = First; y + First < high; y++)
    {
        const int row = y < End ? y : y >= high - End ? Own - high + y : End + (y - End) * (Own - 2 * End) / std::max(1, high - 2 * End);
        auto one = [&](int top, int foot) { return top + (foot - top) * (std::clamp(row, First, Last) - First) / (Last - First); };
        const QRgb a = tones.top, b = tones.foot;
        fill(face.dots(face.rows[y].from, y, face.rows[y].to - face.rows[y].from + 1), qRgb(one(qRed(a), qRed(b)), one(qGreen(a), qGreen(b)), one(qBlue(a), qBlue(b))));
    }
    if (tail.way == Tail::None) return;
    // a column a row on its outer side, less than half of one on the inner; its foot opens into the box
    const bool left = tail.way == Tail::ToLeft;
    auto cell = [&](int x, int y, int n, QRgb colour) {
        const int top = tail.below ? r.y() + r.height() + (Tail::Over - 1 - y) * dot : r.y() + (y - Tail::Over) * dot;
        if (n > 0) fill(QRect(r.x() + tail.foot + (left ? Tail::Wide - x - n : x) * dot, top, n * dot, dot), colour);
    };
    for (int y = 0; y < Tail::High; y++)
    {
        const int from = Tail::High - 1 - y, to = y == 0 ? Tail::Wide - 1 : (2490 - 43 * y) / 100;
        cell(from, y, to - from + 1, tones.edge);
        if (y > 0) cell(from + 1, y, to - from - 1, tail.below ? tones.foot : tones.tail);
        if (y > 1) cell(to - 1, y, 1, tones.right);
        if (y > 0) cell(from + 1, y, 1, tones.left);
    }
}

void UiPainter::mapWindow(const QRect& r)
{
    if (dot != 4) return at(4).mapWindow(r);
    // a white line all round; inside it, over and under, two grey rows and a dark one, and a dark line at the sides
    const auto rows = [&](const QRect& in, int high, QRgb colour) {
        fill(QRect(in.x(), in.y(), in.width(), high * dot), colour);
        fill(QRect(in.x(), in.y() + in.height() - high * dot, in.width(), high * dot), colour);
    };
    const auto sides = [&](const QRect& in, QRgb colour) {
        fill(QRect(in.x(), in.y(), dot, in.height()), colour);
        fill(QRect(in.x() + in.width() - dot, in.y(), dot, in.height()), colour);
    };
    const QRect grey = r.adjusted(dot, dot, -dot, -dot), dark = grey.adjusted(0, 2 * dot, 0, -2 * dot);
    fill(dark.adjusted(dot, dot, -dot, -dot), UiColours::FoundFace);   // (see-through: nothing lies under it)
    rows(r, 1, UiColours::FoundLine);
    sides(r, UiColours::FoundLine);
    rows(grey, 2, UiColours::FoundGrey);
    rows(dark, 1, UiColours::FoundDark);
    sides(dark, UiColours::FoundDark);
}

void UiPainter::plate(const QRect& r, const QString& word, bool arrows)
{
    if (dot != 4) return at(4).plate(r, word, arrows);
    whole(r, "a plate");
    // the pill's shape; its face a colour a row
    constexpr QRgb Face = UiColours::PlateFace;
    QImage img = art.part("pill", r.size() / dot, {{"edge", UiColours::PlateEdge}, {"rim", UiColours::PlateLine}, {"rim_soft", UiColours::PlateSoft}, {"face", Face}})
                     .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    constexpr int First = 3;
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
            if (img.pixel(x, y) == Face) img.setPixel(x, y, y >= First && y < First + int(std::size(UiColours::Plate)) ? UiColours::Plate[y - First] : y < First ? UiColours::Plate[0] : UiColours::Black);
    p.drawImage(r, img);
    // (the dialogue's letters, as the game has them on its Bag's bar: a capital six rows from the top)
    text(QRect(r.x() + 32 * dot, r.y() + 4 * dot, r.width() - 64 * dot, UiText::High(UiType::Large)), word, UiInks::Plate, UiType::Large, Centre);
    if (!arrows) return;
    part(r.topLeft() + QPoint(12, 4) * dot, dot, "sign.left");
    part(QPoint(r.x() + r.width() - 25 * dot, r.y() + 4 * dot), dot, "sign.right");
}

void UiPainter::itemBox(const QRect& r, const QString& name, bool strip)
{
    whole(r, "an item's box");
    fill(r, UiColours::Black);
    part(r.adjusted(dot, dot, -dot, -dot), rosa ? "bag.words.rosa" : "bag.words.nate");
    if (strip) part(BoxStrip(r), rosa ? "bag.words.strip.rosa" : "bag.words.strip.nate");
    if (name.isEmpty()) return;
    text(QRect(r.x() + dot, r.y() + 8 * dot, r.width() - 2 * dot, 15 * dot), name, UiInks::InBox(rosa), UiType::Note, Centre);
    part(Well(r) - QPoint(54, 30), 2, rosa ? "bag.words.well.rosa" : "bag.words.well.nate");
}

void UiPainter::heading(const QRect& r, const QString& words, UiInk ink, QRgb rule)
{
    const int end = text(r, words, ink, {UiType::Capitals.face, dot}) + 4 * dot;
    if (end < r.width()) fill(QRect(r.x() + end, r.y() + r.height() / 2, r.width() - end, dot), rule);
}

void UiPainter::rule(int x, int y, int wide)
{
    const int half = wide / 2 / dot * dot;
    fill(QRect(x, y, half, dot), UiColours::RingBlue);
    fill(QRect(x + half, y, wide - half, dot), UiColours::RingPink);
}

// ---- controls ------------------------------------------------------------------------------------

void UiPainter::tile(const QRect& r, UiState state) { part(r, "xmenu.tile", UiColours::Tile(state, rosa)); }

void UiPainter::row(const QRect& r, UiState state, int name, RowKind kind)
{
    whole(r, "a row");
    const UiColours::RowTones t = UiColours::RowOf(state);
    const bool thin = kind == RowKind::Thin;
    const UiShape edge = UiShape::Stepped(r, dot, thin ? 3 : 2), line = edge.smaller();
    const QRect in = r.adjusted(2 * dot, 2 * dot, -2 * dot, -2 * dot);
    const UiShape second = UiShape::Stepped(in, dot, 1), face = thin ? line.smaller() : second.smaller();
    Fill(p, edge.region(), thin ? UiColours::Black : t.edge);
    Fill(p, line.region(), thin && IsPicked(state) ? UiColours::ThinPicked : t.line);
    if (!thin)
    {
        // the line is soft where it turns
        for (int y : {1, 2, line.high() - 3, line.high() - 2})
            if (y > 0 && y < line.high())
                for (int x : {line.rows[y].from, line.rows[y].to}) fill(line.dots(x, y, 1), t.corner);
        Fill(p, second.region(), t.edge);
    }
    const QRegion inside = face.region();
    Fill(p, inside, name > 0 ? t.values : t.name);
    if (name <= 0) return;
    const int columns = name / dot;
    if (thin) return Fill(p, inside & QRect(r.x(), r.y(), columns * dot, r.height()), t.name);
    // the point: a column further every two rows, to the middle; its edge soft in the first of each two
    for (int y = 3, rows = face.high() - 6; y < face.high() + 1 && rows > 0 && y - 3 < face.high() - 2; y++)
    {
        const int k = std::min(y - 3, face.high() - 3 - (y - 3)), end = columns + (k + 1) / 2;
        const QRect strip(r.x(), r.y() + y * dot, end * dot, dot);
        Fill(p, inside & strip, t.name);
        if (k % 2 == 0) Fill(p, inside & QRect(strip.x() + strip.width(), strip.y(), dot, dot), t.point);
    }
}

void UiPainter::bullet(QPoint at, UiState state, bool lit)
{
    const UiColours::BulletTones t = UiColours::BulletOf(state, lit);
    const QRect r(at, QSize(5 * dot, 7 * dot));
    Fill(p, UiShape::Stepped(r, dot, 1).region(), t.edge);
    fill(r.adjusted(dot, dot, -dot, -dot), t.soft);
    fill(r.adjusted(dot, 2 * dot, -dot, -2 * dot), t.light);
}

void UiPainter::valueArrow(QPoint at, bool right)
{
    // pointing right; its rows go to the middle and back
    constexpr UiShape::Row Rows[] = {{1, 2}, {0, 4}, {0, 6}, {0, 7}};
    UiShape s = UiShape::Stepped(QRect(at, QSize(8 * dot, 8 * dot)), dot, 0);
    for (int y = 0; y < 8; y++)
    {
        const auto [from, to] = Rows[y < 4 ? y : 7 - y];
        s.rows[y] = right ? UiShape::Row{from, to} : UiShape::Row{7 - to, 7 - from};
    }
    Fill(p, s.region(), UiColours::ArrowEdge);
    Fill(p, s.smaller().region(), UiColours::Arrow);
}

void UiPainter::itemRow(const QRect& r, UiState state, const QImage& icon)
{
    whole(r, "an item's row");
    constexpr int End = 34;   // where the plate begins over the light end its picture stands on
    for (const auto& [at, t] : {std::pair(r, UiColours::ItemEnd), std::pair(r.adjusted(End * dot, 0, 0, 0), UiColours::ItemOf(state))})
    {
        const UiShape edge = UiShape::Bent(at, dot), line = edge.smaller(), inner = line.smallerWide();
        Fill(p, edge.region(), t.edge);
        Fill(p, line.region(), t.line);
        for (int y = 2; y + 2 < edge.high(); y++)   // where the edge steps its line is two wide
            if (line.rows[y].from + 2 == inner.rows[y].from && y > 2 && y + 3 < edge.high())
                for (int x : {line.rows[y].from, line.rows[y].to - 1}) fill(line.dots(x, y, 2), t.step);
        Fill(p, inner.region(), t.inner);
        Fill(p, inner.smaller().region(), t.face);
    }
    this->icon(QPoint(r.x() + 18 * dot, r.y() + r.height() / 2), dot, icon);
}

// Where a control's line stands: its capitals in the height's middle, on whole pixels
QRect UiPainter::lineIn(const QRect& r, int lower) const
{
    constexpr int Rows = 15, Over = 2, Capital = 10;   // the dialogue's letters: a line, what is empty over a capital, a capital
    return QRect(r.x(), r.y() + ((r.height() / dot - Capital) / 2 - Over + lower) * dot, r.width(), Rows * dot);
}

// A control's words, `from` its left edge or in its middle; with an icon they stand at the left, behind it
void UiPainter::words(const QRect& r, int from, const QString& words, UiInk ink, Align align, const QImage& icon, qreal iconOpacity)
{
    const QRect line = lineIn(r, dot >= 4 ? 1 : 0);   // (the game's own button has them a pixel lower)
    if (icon.isNull()) { text(align == Centre ? line.adjusted(4 * dot, 0, -4 * dot, 0) : line.adjusted(from, 0, -from, 0), words, ink, letters(), align); return; }
    // (the icon's middle and the words, in the approved pictures: 19 and 32 in a low control, 22 and 44 in a high one)
    const bool high = r.height() > 32 * dot;
    this->icon(QPoint(r.x() + (high ? 22 : 19) * dot, r.y() + r.height() / 2), dot, icon, iconOpacity);
    text(line.adjusted((high ? 44 : 32) * dot, 0, -4 * dot, 0), words, ink, letters());
}

void UiPainter::pill(const QRect& r, const QString& words, UiState state, Align align, const QImage& icon)
{
    const bool large = dot >= 4;
    part(r, "pill", UiColours::Pill(state, rosa, large));
    this->words(r, (large ? 8 : 14) * dot, words, UiInks::Button(state, large), align, icon, IsLocked(state) ? UiColours::IconOff : 1);
}

void UiPainter::toggle(const QRect& r, const QString& words, bool on, bool picked, const QImage& icon)
{
    if (picked)   // a white line round it, in its shape
        for (const QPoint& by : {QPoint(-2 * dot, 0), QPoint(2 * dot, 0), QPoint(0, -2 * dot), QPoint(0, 2 * dot)})
            part(r.translated(by), "pill", {{"edge", UiColours::Box}, {"rim", UiColours::Box}, {"rim_soft", UiColours::Box}, {"face", UiColours::Box}});
    const bool large = dot >= 4;
    part(r, "pill", on ? UiColours::Pill(UiState::Picked, rosa, large) : UiColours::ToggleOff());
    this->words(r, 14 * dot, words, on ? UiInks::Button(UiState::Picked, large) : UiInks::ToggleOff, Centre, icon, on ? 1 : UiColours::IconOff);
}

void UiPainter::tab(const QRect& r, const QString& words, bool on)
{
    part(r, "tab", on ? UiColours::TabOn() : RomArt::Tones{});
    text(lineIn(r), words, UiInks::Tab(on), letters(), Centre);
}

void UiPainter::octagon(const QRect& r, int cut, const UiColours::Octagon& tone, const char* sign)
{
    whole(r, "an octagon");
    UiShape s = UiShape::Stepped(r, dot, cut);
    for (QRgb colour : tone.layers)
    {
        Fill(p, s.region(), colour);
        s = s.smaller();
    }
    if (!sign) return;
    const QImage picture = art.part(sign);
    this->picture(QPoint(r.x() + (r.width() - picture.width() * dot) / 2, r.y() + (r.height() - picture.height() * dot) / 2), dot, picture);
}

void UiPainter::scrollBar(const QRect& r, int first, int seen, int all)
{
    fill(r, UiColours::Groove);
    fill(r.adjusted(dot, 0, -dot, -dot), UiColours::GrooveIn);
    if (all <= seen) return;
    const int Wide = 8 * dot, High = 16 * dot, y = r.y() + (r.height() - High) * std::clamp(first, 0, all - seen) / (all - seen) / dot * dot;
    const QRect h(r.x() + (r.width() - Wide) / 2, y, Wide, High);
    fill(h.adjusted(dot, 0, -dot, 0), UiColours::HandleEdge);
    fill(h.adjusted(0, dot, 0, -dot), UiColours::HandleEdge);
    fill(h.adjusted(dot, dot, -dot, -dot), UiColours::HandleSoft);
    fill(h.adjusted(dot, 2 * dot, -dot, -2 * dot), UiColours::Handle);
}

void UiPainter::scrollBar(const QRect& r, int first, int seen, int all, const UiColours::Scroll& tone)
{
    whole(r, "a scroll bar");
    const QRect in = tone.bare ? r.adjusted(r.width() / 4, 0, -r.width() / 4, 0) : r.adjusted(dot, dot, -dot, -dot);
    if (!tone.bare) fill(r, tone.frame);
    fill(in, tone.groove);
    if (all <= seen) return;
    const int rows = r.height() / dot, high = std::max(6, qRound(double(rows) * seen / all)), y = qRound(double(rows - high) * std::clamp(first, 0, all - seen) / (all - seen));
    if (tone.bare) return fill(QRect(r.x(), r.y() + y * dot, r.width(), high * dot), tone.handle);
    const QRect handle(in.x(), r.y() + (y + 1) * dot, in.width(), (high - 2) * dot);
    fill(handle, tone.handle);
    fill(QRect(handle.topLeft(), QSize(std::max(1, in.width() / dot / 4) * dot, handle.height())), tone.light);
}

void UiPainter::moreArrow(QPoint at, bool down, bool more)
{
    p.save();
    if (!more) p.setOpacity(p.opacity() * UiColours::MoreOff);
    part(at, dot, down ? "more.down" : "more.up", UiColours::More());
    p.restore();
}

void UiPainter::moreAside(QPoint at, bool right)
{
    picture(at, dot, art.part("more.up", UiColours::More()).transformed(QTransform().rotate(right ? 90 : -90)));
}

void UiPainter::bar(const QRect& r, int now, int most, const UiColours::Bar& tone)
{
    fill(r, tone.frame);
    const QRect in = r.adjusted(dot, dot, -dot, -dot);
    fill(in, tone.empty);
    if (now <= 0 || most <= 0) return;
    // (more than nothing always shows)
    const int wide = std::clamp(int(qint64(in.width() / dot) * now / most), 1, in.width() / dot) * dot, light = in.height() / dot / 2 * dot;
    fill(QRect(in.x(), in.y(), wide, light), tone.light);
    fill(QRect(in.x(), in.y() + light, wide, in.height() - light), tone.dark);
}

std::vector<QRect> UiPainter::Stack(QPoint end, int count, QSize each)
{
    std::vector<QRect> at;
    for (int i = 0; i < count; i++) at.emplace_back(QPoint(end.x() - each.width(), end.y() - (count - i) * each.height()), each);
    return at;
}
