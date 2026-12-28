#include "MoveOfferLook.h"

#include <algorithm>
#include <cstdlib>

#include "MoveButton.h"
#include "UiText.h"

// What only this card has: the brown leather, its head, the paper, the tags and the plates
namespace OfferColours
{
constexpr QRgb Rim = 0xFF5A5A66, Leather = 0xFF3A2618, Diamond = 0xFF4A3020, HeadHigh = 0xFF000000, HeadLow = 0xFF181818, HeadLine = 0xFF303030,
               PaperRing = 0xFF808080, Paper = 0xFFFBFBFB, NewTag = 0xFFA04810, ForgetTag = 0xFFD01818,
               PlateRim = 0xFFCBCBCB, PlateHigh = 0xFF414141, PlateLow = 0xFF202020, Shut = 0x80000000;
constexpr UiInk Head = {0xFFF8F8F8, 0xFF181818}, Who = {0xFFA0A8B0, 0xFF303030}, Facts = {0xFF707880, 0xFFD0D8E0}, Forgotten = {0xFFC02818, 0xFFF0D0C8},
                None = {0xFFA8A8B0, 0xFF303030};
}

namespace MoveOfferLook
{
namespace
{
constexpr int Dot = 3, Gap = 4;   // Gap: between a line's parts, the game's pixels
constexpr UiType Words = UiType::Body, Capitals = {2, 3};
constexpr int Line = 15 * Dot, SignWide = 32 * Dot, SignHigh = 16 * Dot, TagHigh = 13 * Dot;

// (the game's pixels, from inside the card's edge and rim)
constexpr QRect On(int x, int y, int w, int h) { return QRect((x + 2) * Dot, (y + 2) * Dot, w * Dot, h * Dot); }
constexpr QRect Inset(const QRect& r, int by) { return r.adjusted(by * Dot, by * Dot, -by * Dot, -by * Dot); }

Places Laid(QSize size, int high, int paper, int moves, int step, QRect below, int idle, QRect learn, QRect skip)
{
    Places at{size * Dot, QSize(126, high), On(0, 0, size.width() - 4, 16), On(3, paper, 253, 80), below, learn, skip, {}, idle * Dot};
    for (int n = 0; n < 4; n++) at.moves[n] = On(3 + 127 * (n % 2), moves + step * (n / 2), 126, high);
    return at;
}

void Halves(UiPainter& ui, const QRect& r, QRgb high, QRgb low)
{
    const int half = r.height() / Dot / 2 * Dot;
    ui.fill(QRect(r.x(), r.y(), r.width(), half), high);
    ui.fill(QRect(r.x(), r.y() + half, r.width(), r.height() - half), low);
}

void Leather(UiPainter& ui, const QRect& r)
{
    QImage tile(r.size() / Dot, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < tile.height(); y++)
        for (int x = 0; x < tile.width(); x++)
            tile.setPixel(x, y, std::abs(2 * (x % 8) - 7) + std::abs(2 * (y % 8) - 7) <= 8 ? OfferColours::Diamond : OfferColours::Leather);
    ui.picture(r.topLeft(), Dot, tile);
}

void Paper(UiPainter& ui, const QRect& r)
{
    ui.fill(Inset(r, -1), OfferColours::PaperRing);
    ui.fill(r, UiColours::Black);
    ui.fill(Inset(r, 1), OfferColours::Paper);
}

int TagWide(const UiPainter& ui, const QString& word) { return (ui.width(word, Capitals) + Dot - 1) / Dot * Dot + 6 * Dot; }
void Tag(UiPainter& ui, QPoint at, const QString& word, QRgb colour)
{
    const QRect r(at, QSize(TagWide(ui, word), TagHigh));
    ui.fill(r, UiColours::Black);
    ui.fill(Inset(r, 1), colour);
    ui.text(Inset(r, 1), word, UiInks::White, Capitals, UiPainter::Centre);
}

// Learn and Skip: a plate with a point at each side
void Plate(UiPainter& ui, const QRect& r, const QString& word, int cut, bool lit, bool rosa, UiType type)
{
    const UiColours::Octagon you = UiColours::OctagonOf(UiState::Picked, rosa);
    const auto layer = [&](int in, QRgb high, QRgb low) {
        const QRect at = Inset(r, in);
        const int rows = at.height() / Dot;
        for (int y = 0; y < rows; y++)
        {
            const int start = cut * std::abs(2 * y + 1 - rows) / rows * Dot;
            ui.fill(QRect(at.x() + start, at.y() + y * Dot, at.width() - 2 * start, Dot), y < rows / 2 ? high : low);
        }
    };
    layer(0, UiColours::Black, UiColours::Black);
    const QRgb rim = lit ? you.layers[1] : OfferColours::PlateRim;
    layer(1, rim, rim);
    layer(2, lit ? you.layers[2] : OfferColours::PlateHigh, lit ? you.layers[3] : OfferColours::PlateLow);
    ui.text(r, word, OfferColours::Head, type, UiPainter::Centre);
}

// ---- a move's words ----
QString Number(const UiPainter& ui, int n, bool any)
{
    const QString none = QString::fromUtf8("—");
    return any ? QString::number(n) : ui.has(none, Words) ? none : QString("-");
}
QString Power(const UiPainter& ui, const Move& m) { return "Pow " + Number(ui, m.power, m.power > 0); }
QString Facts(const UiPainter& ui, const Move& m, const QString& pp)
{
    return QString("%1   Acc %2   PP %3").arg(Power(ui, m), Number(ui, m.accuracy, m.accuracy > 0 && m.accuracy <= 100), pp);
}

void Signs(UiPainter& ui, QPoint at, const Move& m)
{
    if (!m.typeSign.isNull()) ui.picture(at, Dot, m.typeSign);
    if (!m.categorySign.isNull()) ui.picture(at + QPoint(SignWide + Gap * Dot, 0), Dot, m.categorySign);
}

// A box's lines one under the other, in its height's middle; what a box says never changes where another stands
struct Lines
{
    QRect in;
    int y;
    Lines(const QRect& box, int high) : in(box.adjusted(5 * Dot, 0, -5 * Dot, 0)), y(box.y() + (box.height() - high) / Dot / 2 * Dot) {}
    QRect next(int high) { const QRect r(in.x(), y, in.width(), high); y += high + Dot; return r; }
};
// ... the sum of what they take
int Height(std::initializer_list<int> lines)
{
    int all = -Dot;
    for (int l : lines) all += l + Dot;
    return all;
}

// Words of any length for a box: as the rest when they take two lines, else in the smaller letters
struct Text { UiType type; int gap, high; };
Text TextFor(const UiPainter& ui, const QString& words, int wide)
{
    const auto high = [&](UiType type, int gap) { const int n = int(ui.lines(words, wide, type).size()); return n * (UiText::High(type) + gap) - gap; };
    const int two = 2 * Line + Dot, asRest = high(Words, Dot);
    if (asRest <= two) return {Words, Dot, asRest};
    return {UiType::Note, 0, high(UiType::Note, 0)};
}

void Offered(UiPainter& ui, const QRect& box, const View& v)
{
    Paper(ui, box);
    const Text about = TextFor(ui, v.about, box.width() - 10 * Dot);
    Lines at(box, Height({SignHigh, Line, about.high}));
    QRect first = at.next(SignHigh);
    Tag(ui, first.topLeft() + QPoint(0, Dot), "NEW", OfferColours::NewTag);
    first.setX(first.x() + TagWide(ui, "NEW") + Gap * Dot);
    const int signs = first.x() + first.width() - 2 * SignWide - Gap * Dot;
    ui.text(QRect(first.x(), first.y(), signs - first.x(), first.height()), v.offered.name, UiInks::Ink, Words);
    Signs(ui, QPoint(signs, first.y()), v.offered);
    ui.text(at.next(Line), Facts(ui, v.offered, QString::number(v.offered.maxPp)), OfferColours::Facts, Words);
    ui.paragraph(at.next(about.high), v.about, UiInks::Ink, about.type, about.gap);
}

void Known(UiPainter& ui, const QRect& r, QSize size, const Move& m, bool picked, bool rosa)
{
    const bool free = m.name.isEmpty();
    using MoveButton::Ground;
    QImage button = MoveButton::Picture(m.type, picked && !free ? (rosa ? Ground::Rosa : Ground::Nate) : Ground::Plain, size);
    if (free)
    {
        QPainter shut(&button);
        shut.setCompositionMode(QPainter::CompositionMode_SourceAtop);
        shut.fillRect(button.rect(), QColor::fromRgba(OfferColours::Shut));
    }
    ui.picture(r.topLeft(), Dot, button);
    if (free) { ui.text(r, "-", OfferColours::None, Words, UiPainter::Centre); return; }

    const int high = Line + SignHigh, gap = size.height() > 36 ? Dot : 0, top = r.y() + (r.height() - high - gap) / Dot / 2 * Dot;
    ui.text(QRect(r.x() + 9 * Dot, top, r.width() - 18 * Dot, Line), m.name, UiInks::White, Words, UiPainter::Centre);
    const int y = top + Line + gap;
    if (picked)
    {
        const int wide = TagWide(ui, "FORGET");
        Tag(ui, QPoint(r.x() + (r.width() - wide) / Dot / 2 * Dot, y + Dot), "FORGET", OfferColours::ForgetTag);
        return;
    }
    const QString power = m.category == "status" ? QString("Status") : Power(ui, m);
    const int wide = SignWide + Gap * Dot + ui.width(power, Words), x = r.x() + (r.width() - wide) / Dot / 2 * Dot;
    if (!m.typeSign.isNull()) ui.picture(QPoint(x, y), Dot, m.typeSign);
    ui.text(QRect(x + SignWide + Gap * Dot, y, wide - SignWide, SignHigh), power, UiInks::White, Words);
}

void Below(UiPainter& ui, const QRect& box, const View& v, const Move* forgotten)
{
    Paper(ui, box);
    const Text said = TextFor(ui, v.said, box.width() - 10 * Dot);
    Lines at(box, forgotten ? Height({SignHigh, Line, said.high}) : said.high);
    if (forgotten)
    {
        const QRect first = at.next(SignHigh);
        const int wide = ui.text(first, forgotten->name, OfferColours::Forgotten, Words);
        Signs(ui, first.topLeft() + QPoint((wide + Dot - 1) / Dot * Dot + Gap * Dot, 0), *forgotten);
        ui.text(at.next(Line), Facts(ui, *forgotten, QString("%1/%2").arg(forgotten->pp).arg(forgotten->maxPp)), OfferColours::Facts, Words);
    }
    ui.paragraph(at.next(said.high), v.said, UiInks::Ink, said.type, said.gap);
}

PictureKey operator<<(PictureKey key, const Move& m)
{
    key << m.name << m.type << m.power << m.accuracy << m.pp << m.maxPp << m.category;
    return key;
}
}

const Places& PlacesOf(bool phone)
{
    static const Places computer = Laid({263, 333}, 36, 21, 106, 40, On(3, 190, 253, 70), 38, On(3, 288, 156, 30), On(163, 288, 93, 30)),
                        onPhone = Laid({263, 325}, 45, 20, 104, 48, On(3, 204, 253, 66), 66, On(3, 275, 160, 40), On(167, 275, 89, 40));
    return phone ? onPhone : computer;
}

QPoint InBattle(bool phone) { return phone ? QPoint(1081, 51) : QPoint(1127, 40); }

QPoint OnMap(bool phone)
{
    const QSize s = PlacesOf(phone).size;
    return QPoint((PixelCanvas::Wide - s.width()) / 2, (PixelCanvas::High - s.height()) / 2);
}

QRectF BattleRoom(QPointF sidePanel, qreal unit)
{
    const QPointF corner(1095, 37.5);   // the side panel's on a page (BattlePanel::sideGeom: 584, 20 of 1024 x 576)
    return QRectF(sidePanel - corner * unit, QSizeF(PixelCanvas::Wide, PixelCanvas::High) * unit);
}

const char* MoveTarget(int slot)
{
    static constexpr const char* Names[] = {"offer.move.0", "offer.move.1", "offer.move.2", "offer.move.3"};
    return Names[slot];
}

void Paint(UiPage& page, const View& v, bool rosa, QPoint at)
{
    const bool phone = page.onPhone();
    const Places& on = PlacesOf(phone);
    const QRect card(at, on.size);
    page.piece(card, PictureKey("offer.card") << phone, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        ui.fill(card, UiColours::Black);
        ui.fill(Inset(card, 1), OfferColours::Rim);
        Leather(ui, Inset(card, 2));
        const QRect head = on.head.translated(at), words = head.adjusted(4 * Dot, 0, -4 * Dot, 0);
        Halves(ui, head, OfferColours::HeadHigh, OfferColours::HeadLow);
        ui.fill(QRect(head.x(), head.y() + head.height(), head.width(), Dot), OfferColours::HeadLine);
        const int wide = ui.text(words, "Moves", OfferColours::Head, Capitals);
        ui.text(words.adjusted(wide + 8 * Dot, 0, 0, 0), "New move", UiInks::White, Words);
        ui.text(words, rosa ? "Rosa" : "Nate", OfferColours::Who, Words, UiPainter::Right);
    });
    const QRect paper = on.paper.translated(at);
    page.piece(Inset(paper, -1), PictureKey("offer.new") << v.offered << v.about, [&](UiPainter& ui) {
        UiPainter in = ui.at(Dot);
        Offered(in, paper, v);
    });

    const Move* forgotten = nullptr;
    for (int n = 0; n < 4; n++)
    {
        const Move& m = v.known[n];
        const bool picked = v.picked == n;
        const QRect r = on.moves[n].translated(at);
        if (picked && !m.name.isEmpty()) forgotten = &m;
        page.piece(r, PictureKey("offer.move") << phone << m << picked, [&](UiPainter& ui) {
            UiPainter in = ui.at(Dot);
            Known(in, r, on.button, m, picked, rosa);
        });
        if (!m.name.isEmpty()) page.touch(MoveTarget(n), r);
    }

    QRect below = on.below.translated(at);
    if (!forgotten) below.setHeight(on.belowIdle);
    page.piece(Inset(below, -1), PictureKey("offer.below") << phone << v.said << (forgotten ? *forgotten : Move()), [&](UiPainter& ui) {
        UiPainter in = ui.at(Dot);
        Below(in, below, v, forgotten);
    });
    const auto plate = [&](const QRect& place, const char* target, const char* word, bool lit) {
        const QRect r = place.translated(at);
        page.piece(r, PictureKey(target) << phone << lit, [&](UiPainter& ui) {
            UiPainter in = ui.at(Dot);
            Plate(in, r, word, phone ? 8 : 6, lit, rosa, phone ? UiType::Large : Words);
        });
        page.touch(target, r);
    };
    plate(on.learn, LearnTarget, "Learn", v.picked >= 0);
    plate(on.skip, SkipTarget, "Skip", false);

    if (!v.cursor || v.picked < 0) return;
    const int out = MoveButton::CursorOut * Dot;
    const QRect round = on.moves[v.picked].translated(at);
    page.piece(round.adjusted(-out, -out, out, out), PictureKey("offer.cursor") << phone, [&](UiPainter& ui) { MoveButton::Cursor(ui, round, Dot, rosa); });
}
}
