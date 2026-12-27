#include "ReportPageLook.h"

#include <algorithm>

#include <QTextBoundaryFinder>

// What only this page has: its field, and how it went
namespace ReportColours
{
constexpr QRgb FieldLine = 0xFFA2B2D3, Caret = 0xFF1882FB, Off = 0xFF303838;
constexpr UiInk Words = {0xFFFBFBFB, 0xFF717171}, Typed = {0xFF484848, 0xFFD0D0D0}, Example = {0xFFA2A2AA, 0xFFE3E3E3},
                Good = {0xFF61FB61, 0xFF186818}, Bad = {0xFFFB7161, 0xFF6A1810};
}

namespace ReportLook
{
namespace
{
// ---- where things are: the approved picture's numbers --------------------------------------------
// The page is laid out in the game's pixels, 4 wide, from its corner inside the frame
constexpr int Dot = 4;
constexpr int X(int at) { return 160 + at * Dot; }
constexpr int Y(int at) { return 124 + at * Dot; }
constexpr QRect At(int x, int y, int w, int h) { return QRect(X(x), Y(y), w * Dot, h * Dot); }

constexpr QRect Window(154, 118, 1612, 844), Title = At(0, 0, 400, 24), Foot = At(0, 184, 400, 24);
constexpr QRect Field = At(6, 66, 388, 52), Holds = At(6, 121, 388, 60), Row = At(119, 110, 162, 12);
constexpr QRect Close(1558, 870, 84, 84), Back(1654, 870, 84, 84), Tips(800, 138, 924, UiPrompts::High);
constexpr int FieldLeft = X(12), FieldTop = Y(69), FieldStep = 15 * Dot, FieldWide = 376 * Dot;
// The pieces: the bar at the top, what is under it, the bar at the foot
constexpr QRect Top(154, 118, 1612, 102), Middle(154, 220, 1612, 636), Bottom(154, 856, 1612, 106);

const char* const What = "The report holds what the game was doing (its memory, with your\ntrainer's name and team), the app's last steps and your "
                         "device's type\n(model, system, memory). Nothing else about you.";
const char* const Where = "SEND uploads this report to the Duotone developer.";

QRect lineAt(int x, int y, UiType type) { return QRect(X(x), Y(y), X(394) - X(x), UiText::High(type)); }

void drawFrame(UiPainter& ui)
{
    ui.window(Window, UiGround::Flat(UiColours::Well), UiColours::RowOf(UiState::Plain).line);
    ui.at(Dot).titleBar(Title);
    ui.at(Dot).promptBar(Foot);
}

QRect buttonAt(int i, int count) { return At(202 - 67 * count + 134 * i, 186, 130, 20); }

void drawField(UiPainter& ui, const View& v)
{
    ui.fill(Field, UiColours::Well);
    ui.fill(Field.adjusted(Dot, Dot, -Dot, -Dot), ReportColours::FieldLine);
    ui.fill(Field.adjusted(2 * Dot, 2 * Dot, -2 * Dot, -2 * Dot), UiColours::Box);
    const FieldText& text = *v.field;
    const bool empty = text.lines().size() == 1 && text.lines()[0].words.isEmpty();
    if (empty) ui.text(QRect(FieldLeft, FieldTop, FieldWide, UiText::High(UiType::Large)), v.example, ReportColours::Example, UiType::Large);
    for (int i = v.first; i < std::min(int(text.lines().size()), v.first + FieldLines); i++)
    {
        const int y = FieldTop + (i - v.first) * FieldStep, from = std::max(v.chosenFrom, text.lines()[i].from), to = std::min(v.chosenTo, text.endOf(i));
        if (from < to) ui.fill(QRect(FieldLeft + text.left(i, from), y, text.left(i, to) - text.left(i, from), FieldStep - 2 * Dot), ReportColours::FieldLine);
        ui.text(QRect(FieldLeft, y, FieldWide + 4 * Dot, UiText::High(UiType::Large)), UiLine{{text.lines()[i].words, ReportColours::Typed, true}}, UiType::Large);
    }
    if (v.caret >= 0)
        if (const QRect at = CaretAt(text, v.caret, v.first); Field.contains(at)) ui.fill(at, ReportColours::Caret);
}

void drawAsking(UiPainter& ui, const View& v)
{
    ui.text(lineAt(8, 47, UiType::Large), v.question, UiInks::Row(UiState::Plain), UiType::Large);
    drawField(ui, v);
    ui.at(Dot).well(Holds);
    int y = 123;
    for (const QString& line : QString(What).split('\n'))
    {
        ui.text(lineAt(12, y, UiType::Body), line, UiInks::Row(UiState::Locked));
        y += 13;
    }
    ui.text(lineAt(12, 164, UiType::Body), Where, ReportColours::Words);
}

void drawSending(UiPainter& ui, const View& v)
{
    const UiInk lit = UiInks::Row(UiState::Plain);
    ui.text(At(0, 86, 400, 15), "Sending...", ReportColours::Words, UiType::Large, UiPainter::Centre);
    ui.fill(Row, UiColours::Black);
    for (int k = 0; k < Lights; k++)
    {
        const QRect light = At(120 + 16 * k, 111, 14, 8);
        ui.fill(light, k < v.lights ? lit.letter : ReportColours::Off);
        if (k < v.lights) ui.fill(light.adjusted(0, 5 * Dot, 0, 0), lit.shadow);
    }
}

// How it went: in the middle, a line each; what is too long for the approved places goes on upwards, then smaller
void drawTold(UiPainter& ui, const RomArt& art, const View& v)
{
    constexpr int Wide = 384 * Dot, Highest = 48, Lowest = 183;
    const QStringList outcome = UiText::Wrap(art, v.outcome, Wide, UiType::Large);
    int y = std::max(Highest, 82 - 17 * (int(outcome.size()) - 1));
    for (const QString& line : outcome)
    {
        ui.text(At(0, y, 400, 15), UiLine{{line, v.good ? ReportColours::Good : ReportColours::Bad, true}}, UiType::Large, UiPainter::Centre);
        y += 17;
    }
    y += 7;
    for (const auto& [type, step] : {std::pair(UiType::Body, 17), std::pair(UiType::Note, 9)})
    {
        QStringList lines;
        for (const QString& s : v.more) lines += UiText::Wrap(art, s, Wide, type);
        if (type.scale != UiType::Note.scale && y + step * int(lines.size()) > Lowest) continue;
        for (const QString& line : lines)
        {
            ui.text(QRect(X(0), Y(y), 400 * Dot, UiText::High(type)), UiLine{{line, ReportColours::Words, true}}, type, UiPainter::Centre);
            y += step;
        }
        return;
    }
}

PictureKey middleKey(const View& v)
{
    PictureKey key("report.middle");
    key << v.kind << v.what << v.question << v.example << v.first << v.caret << v.chosenFrom << v.chosenTo << v.good << v.outcome << v.more.join('\n') << v.lights;
    if (v.field)
        for (const FieldText::Line& line : v.field->lines()) key << line.from << line.words;
    return key;
}
}

FieldText::FieldText(const RomArt& art, const QString& words)
{
    all.clear();
    stops.clear();
    int from = 0;
    for (const QString& paragraph : words.split('\n'))
    {
        // where each letter ends (one with an accent of its own is one)
        std::vector<Stop> ends{{0, 0}};
        QTextBoundaryFinder letters(QTextBoundaryFinder::Grapheme, paragraph);
        for (int at = 0, next; (next = int(letters.toNextBoundary())) > 0; at = next)
            ends.push_back({next, ends.back().left + UiText::Width(art, paragraph.mid(at, next - at), UiType::Large)});
        size_t first = 0;
        do
        {
            // as many as fit, back to after the last space where the rest goes on in the next line
            size_t last = first;
            while (last + 1 < ends.size() && ends[last + 1].left - ends[first].left <= FieldWide) last++;
            if (last + 1 < ends.size())
            {
                size_t space = last;
                while (space > first && paragraph[ends[space].place - 1] != ' ') space--;
                last = space > first ? space : std::max(last, first + 1);
            }
            std::vector<Stop> line;
            for (size_t i = first; i <= last; i++) line.push_back({from + ends[i].place, ends[i].left - ends[first].left});
            all.push_back({line.front().place, paragraph.mid(ends[first].place, ends[last].place - ends[first].place)});
            stops.push_back(std::move(line));
            first = last;
        } while (first + 1 < ends.size());
        from += int(paragraph.size()) + 1;
    }
}

int FieldText::lineOf(int place) const
{
    int line = 0;
    while (line + 1 < int(all.size()) && all[line + 1].from <= place) line++;
    return line;
}

int FieldText::left(int line, int place) const
{
    int left = 0;
    for (const Stop& s : stops[line])
        if (s.place <= place) left = s.left;
    return left;
}

int FieldText::placeAt(int line, int left) const
{
    line = std::clamp(line, 0, int(stops.size()) - 1);
    const std::vector<Stop>& on = stops[line];
    // (where a line goes on in the next, its end is that one's start: not on this line)
    const bool goesOn = line + 1 < int(all.size()) && on.size() > 1 && all[line + 1].from == on.back().place;
    return std::min_element(on.begin(), on.end() - goesOn, [&](const Stop& a, const Stop& b) { return std::abs(a.left - left) < std::abs(b.left - left); })->place;
}

int FieldText::endOf(int line) const { return stops[line].back().place; }

QRect FieldAt() { return Field; }

Spot SpotAt(QPoint at) { return {std::clamp((at.y() - FieldTop) / FieldStep, 0, FieldLines - 1), at.x() - FieldLeft}; }

QRect CaretAt(const FieldText& text, int place, int first)
{
    // (nothing typed: before the example's first letter)
    const bool empty = text.lines().size() == 1 && text.lines()[0].words.isEmpty();
    const int line = text.lineOf(place);
    return QRect(FieldLeft + (empty ? -2 * Dot : text.left(line, place)), FieldTop + (line - first) * FieldStep + Dot, Dot, 13 * Dot);
}

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips)
{
    const UiCentred window(page);
    page.back(UiColours::Black);
    // (the ground only where the page doesn't cover it: over, under and beside it, and under its round corners)
    const QRect all = page.all(), under = Window.adjusted(3 * Dot, 3 * Dot, -3 * Dot, -3 * Dot).translated(0, window.up);
    const QRect ground[] = {QRect(all.topLeft(), QPoint(all.right(), under.top() - 1)), QRect(QPoint(all.left(), under.bottom() + 1), all.bottomRight()),
                            QRect(QPoint(all.left(), under.top()), QPoint(under.left() - 1, under.bottom())),
                            QRect(QPoint(under.right() + 1, under.top()), QPoint(all.right(), under.bottom()))};
    for (const QRect& r : ground)
        page.piece(r, PictureKey("report.ground") << r.x() << r.y() << r.width() << r.height(), [&](UiPainter& ui) {
            constexpr int Cross = 32 * Dot;
            for (int y = r.top() - r.top() % Cross - Cross; y <= r.bottom(); y += Cross)
                for (int x = r.left() - r.left() % Cross - Cross; x <= r.right(); x += Cross) ui.part(QPoint(x, y), Dot, "ground.crosses");
        });
    window.piece(Top, PictureKey("report.top") << v.title, [&](UiPainter& ui) {
        drawFrame(ui);
        ui.text(QRect(X(10), Y(3), Tips.x() - X(10), UiText::High(UiType::Large)), v.title, ReportColours::Words, UiType::Large);
    });
    window.piece(Middle, middleKey(v), [&](UiPainter& ui) {
        drawFrame(ui);
        ui.text(lineAt(8, 29, UiType::Large), v.what, ReportColours::Words, UiType::Large);
        if (v.kind == View::Kind::Asking) drawAsking(ui, v);
        else if (v.kind == View::Kind::Sending) drawSending(ui, v);
        else drawTold(ui, art, v);
    });
    const int count = int(v.buttons.size());
    PictureKey foot("report.foot");
    foot << v.lit;
    for (const View::Button& b : v.buttons) foot << b.words;
    window.piece(Bottom, foot, [&](UiPainter& ui) {
        drawFrame(ui);
        for (int i = 0; i < count; i++) ui.at(Dot).tab(buttonAt(i, count), v.buttons[i].words, i == v.lit);
        if (!count) return;
        ui.part(Close.topLeft() + QPoint(10, 10), Dot, "sign.close");
        ui.part(Back.topLeft() + QPoint(10, 10), Dot, "sign.back");
    });
    for (int i = 0; i < count; i++) window.touch("report." + v.buttons[i].target, buttonAt(i, count));
    if (count)
    {
        window.touch("report.cross", Close);
        window.touch("report.arrow", Back);
    }
    if (!tips.empty()) window.piece(Tips, PictureKey("report.tips") << tips.key(), [&](UiPainter& ui) { drawFrame(ui); tips.draw(ui, Tips, UiPainter::Right); });
}
}
