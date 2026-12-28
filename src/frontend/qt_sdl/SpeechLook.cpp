#include "SpeechLook.h"

#include <algorithm>

namespace SpeechLook
{
namespace
{
constexpr int Dot = 4, Left = 12, Wide = 1896, Margin = 12, TwoLines = 292;
constexpr int Letters = 90;                                // how high a line's letters' rectangle is (its Pitch: the .h)
constexpr int WordsX = 52, WordsY = 44, WordsWide = 1740;  // in the box
constexpr QRect Arrow(1756, -80, 42, 24);                  // in the box; y from its foot

// The tail's foot, from the box's left edge: its tip under the speaker, all of it on the box's straight part
UiPainter::Tail TailTo(qreal speaker, bool below)
{
    using Tail = UiPainter::Tail;
    constexpr int Corner = 12 * Dot, Tip = 2 * Dot;        // the tip's distance to the tail's outer edge
    const bool left = speaker < Wide / 2.0;
    const int from = qRound(speaker) - (left ? Tip : Tail::Wide * Dot - Tip);
    return {left ? Tail::ToLeft : Tail::ToRight, std::clamp(from, Corner, Wide - Corner - Tail::Wide * Dot) / Dot * Dot, below};
}
}

PictureKey Lines(PictureKey key, const std::vector<UiLine>& lines)
{
    for (const UiLine& line : lines)
    {
        key << line.size();
        for (const UiRun& run : line) key << run.words << run.ink.letter;
    }
    return key;
}

void MoreArrow(UiPainter& ui, QPoint at, QRgb colour)
{
    for (int row = 0; row < 4; row++) ui.fill(QRect(at.x() + 6 * row, at.y() + 6 * row, 42 - 12 * row, 6), colour);
}

QRect Box(bool atTop, int rows)
{
    const int high = TwoLines + Pitch * std::max(0, rows - 2);
    return QRect(Left, atTop ? Margin : 1080 - Margin - high, Wide, high);
}

Placed Paint(UiPage& page, const RomArt& art, const View& v)
{
    Placed at;
    at.place = v.atTop ? UiPage::Top : UiPage::Foot;
    for (const UiLine& line : v.lines)
    {
        const std::vector<UiLine> broken = UiText::Wrap(art, line, WordsWide, UiType::Speech);
        if (broken.empty()) at.lines.push_back({});        // (an empty line keeps its place)
        at.lines.insert(at.lines.end(), broken.begin(), broken.end());
    }
    const int rows = std::max<int>(1, at.lines.size() - (v.scrolled > 0));
    at.box = Box(v.atTop, rows);
    const int high = at.box.height();

    UiPainter::Tail tail;
    QRect whole = at.box;
    if (v.speaker)
    {
        const QRectF drawn = page.toWindow(at.box, at.place);
        tail = TailTo((*v.speaker - drawn.x()) / page.unit(), v.atTop);
        constexpr int Over = UiPainter::Tail::Over * Dot;
        at.tail = QRect(at.box.x() + tail.foot, v.atTop ? at.box.y() + high : at.box.y() - Over, UiPainter::Tail::Wide * Dot, Over);
        whole |= at.tail;
    }
    page.piece(whole, PictureKey("speech.box") << v.kind << high << tail.way << tail.foot << tail.below, [&](UiPainter& ui) {
        ui.at(Dot).speech(at.box, tail, v.kind == Kind::Sign ? UiColours::Sign : UiColours::Talk);
    }, at.place);

    // the piece is as high as the lines that are seen: a line that scrolls in or out is cut there
    const QRect words(at.box.x() + WordsX, at.box.y() + WordsY - (Pitch - Letters) / 2, WordsWide, Pitch * std::max(2, rows));
    page.piece(words, Lines(PictureKey("speech.words") << v.scrolled << high, at.lines), [&](UiPainter& ui) {
        int y = words.y() + (Pitch - Letters) / 2 - v.scrolled * Pitch / LineHigh;
        for (const UiLine& line : at.lines)
        {
            ui.text(QRect(words.x(), y, words.width(), Letters), line, UiType::Speech);
            y += Pitch;
        }
    }, at.place);

    if (v.more)
    {
        const QRect arrow = Arrow.translated(at.box.x(), at.box.y() + high);
        page.piece(arrow, PictureKey("speech.more"), [&](UiPainter& ui) { MoreArrow(ui, arrow.topLeft(), UiInks::Speech.letter); }, at.place);
    }
    return at;
}
}
