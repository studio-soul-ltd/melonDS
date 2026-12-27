#include "UiKeys.h"

namespace KeyColours
{
// a key's edge from top to foot, its corners, the face
struct Tones { QRgb top, middle, foot, corner, dot, face; };
constexpr Tones Sea = {0xFF20B29A, 0xFF189282, 0xFF186961, 0xFF184949, 0xFF385161, 0xFF182838},    // a sign's
                Pale = {0xFFAACBCB, 0xFF8AA2AA, 0xFF71929A, 0xFF415969, 0xFF415969, 0xFF182838},   // a word's
                Lit = {0xFFF3F3F3, 0xFFDBDBDB, 0xFFBABABA, 0xFF797979, 0xFF8A92A2, 0xFF616979},    // Shift, on
                Nate = {0xFFA8D8FF, 0xFF7AB8F8, 0xFF3A8CFF, 0xFF1C4F9C, 0xFF3A78C8, 0xFF1C5AA8},   // picked
                Rosa = {0xFFFFB8C8, 0xFFFF8AA4, 0xFFFF4A6E, 0xFF9C2440, 0xFFD05070, 0xFFB02848};
struct Under { QRgb edge, end, line; };                // the line under a letter's place, and where the next one goes
constexpr Under ALetter = {0xFF204149, 0xFF518A9A, 0xFF51B2CB}, NextLetter = {0xFF305961, 0xFF61A2B2, 0xFF79CBE3};
}

namespace { const std::vector<const char*> EnterArt = {"........##", "........##", "..#.....##", ".##.....##", "##########", ".##.......", "..#......."}; }

void UiKeys::Draw(UiPainter& ui, const QRect& r, const QString& label, Kind kind, State state, bool rosa)
{
    using namespace KeyColours;
    const Tones& t = state.lit ? (rosa ? Rosa : Nate) : state.on ? Lit : kind == Kind::Sign ? Sea : Pale;
    // (the edge's tone changes 13 and 15 of the game's 22 rows down, on a key of any height)
    const int rows = r.height() / Dot, bend = r.y() + qRound(rows * 13 / 22.0) * Dot, low = r.y() + qRound(rows * 15 / 22.0) * Dot;
    const int right = r.x() + r.width() - Dot, foot = r.y() + r.height() - Dot;
    ui.fill(r, t.face);
    for (int x : {r.x(), right})
    {
        ui.fill(QRect(x, r.y(), Dot, bend - r.y()), t.top);
        ui.fill(QRect(x, bend, Dot, low - bend), t.middle);
        ui.fill(QRect(x, low, Dot, r.y() + r.height() - low), t.foot);
    }
    ui.fill(QRect(r.x(), r.y(), r.width(), Dot), t.top);
    ui.fill(QRect(r.x(), foot, r.width(), Dot), t.foot);
    for (int x : {r.x(), right}) for (int y : {r.y(), foot}) ui.fill(QRect(x, y, Dot, Dot), t.corner);
    for (int x : {r.x() + Dot, right - Dot}) for (int y : {r.y() + Dot, foot - Dot}) ui.fill(QRect(x, y, Dot, Dot), t.dot);
    ui.text(r, label, !state.can ? Dead : kind == Kind::Sign || state.lit || state.on ? Letter : Word, UiType::Large, UiPainter::Centre);
}

void UiKeys::Enter(UiPainter& ui, QPoint at) { ui.pixels(at, Dot, EnterArt, {{'#', KeyColours::Word.letter}}); }

void UiKeys::Letters(UiPainter& ui, QPoint at, const QString& text, int most)
{
    constexpr int LineTop = 56, LetterHigh = 64;
    for (int i = 0; i < most; i++)
    {
        const int x = at.x() + i * PlaceStep;
        const auto& [edge, end, line] = i == text.size() ? KeyColours::NextLetter : KeyColours::ALetter;
        auto dots = [&](int from, int row, int n, QRgb ink) { ui.fill(QRect(x + from * Dot, at.y() + LineTop + row * Dot, n * Dot, Dot), ink); };
        dots(1, 1, 12, edge);
        dots(0, 2, 14, edge);
        dots(1, 2, 12, end);
        dots(2, 2, 10, line);
        dots(1, 3, 12, edge);
        if (i < text.size()) ui.text(QRect(x, at.y(), PlaceWide, LetterHigh), UiLine{{text.mid(i, 1), KeyColours::Letter, true}}, UiType::Large, UiPainter::Centre);
    }
}
