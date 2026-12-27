#include "MenuBagShapes.h"

#include <algorithm>

#include "GameData.h"

// What only the Bag and the Shop have
namespace BagShapesColours
{
constexpr QRgb Dimmed = 0x80080818, TitleRule = 0xFFFBFBFB;
constexpr UiInk Said = {0xFFFBFBFB, 0xFF8A8A8A};                       // the number that is asked for
constexpr UiColours::Octagon MarkEmpty = {{0xFF282828, 0xFFF3F3F3, 0xFFBABABA, 0xFF595959}};
// the panel with the number: its edge, line, the line's soft corners, the two dots inside them, its ground
constexpr QRgb PanelEdge = 0xFF282828, PanelLine = 0xFFAAAAAA, PanelSoft = 0xFF717171, PanelDot = 0xFF202028, Panel = 0xFF414151;
// a type's sign, as the game draws it: its word and the word's shade
constexpr QRgb SignWord = 0xFFFFFFFF, SignShade = 0xFF525252;
}
using namespace BagShapesColours;

namespace
{
constexpr int Large = 4;                    // the questions' pixels
constexpr int SayLine = 64, FootOfSay = 1010;

// A type's sign with its word in the middle, 36 x 12: in the game's own, 32 wide, the long words touch the right end
QImage TypeSign(int type)
{
    const QImage own = GameData::TypeIcon(type).convertToFormat(QImage::Format_ARGB32);
    constexpr int Wide = 36, High = 12, OwnWide = 32, Above = 2;
    if (own.width() < OwnWide || own.height() < High + Above) return QImage();
    const QRgb edge = own.pixel(0, Above);
    QRgb face = own.pixel(1, Above + 1);
    int first = OwnWide, last = 0;
    std::vector<QPoint> word;
    for (int y = 1; y + 1 < High; y++)
        for (int x = 1; x + 1 < OwnWide; x++)
        {
            const QRgb q = own.pixel(x, y + Above);
            if (q == SignWord) { word.emplace_back(x, y); first = std::min(first, x); last = std::max(last, x + 1); }
            else if (q != SignShade && q != edge) face = q;
        }
    QImage sign(Wide, High, QImage::Format_ARGB32_Premultiplied);
    sign.fill(edge);
    for (int y = 1; y + 1 < High; y++)
        for (int x = 1; x + 1 < Wide; x++) sign.setPixel(x, y, face);
    if (word.empty()) return sign;
    const int by = (Wide - (last - first + 1)) / 2 - first;
    for (const QPoint& below : {QPoint(1, 0), QPoint(0, 1), QPoint(1, 1)})
        for (const QPoint& q : word) sign.setPixel(q + below + QPoint(by, 0), SignShade);
    for (const QPoint& q : word) sign.setPixel(q + QPoint(by, 0), SignWord);
    return sign;
}

// The panel with a number stands on the window's edge, open there
constexpr QRect Counter(1372, 818, 508, 192), CounterUp(1780, 822, 100, 92), CounterDown(1780, 914, 100, 92), CounterOk(1540, 866, 208, 96);

void DrawCounter(UiPainter& ui, const BagAsk& ask)
{
    constexpr int Cut = 5;
    const int rows = Counter.height() / Large;
    auto row = [&](int y, int from, QRgb colour) { ui.fill(QRect(Counter.x() + from * Large, Counter.y() + y * Large, Counter.width() - from * Large, Large), colour); };
    auto dot = [&](int x, int y, QRgb colour) { ui.fill(QRect(Counter.x() + x * Large, Counter.y() + y * Large, Large, Large), colour); };
    auto in = [&](int y, int cut) { return std::max({0, cut - y, cut - (rows - 1 - y)}); };
    for (int y = 0; y < rows; y++) row(y, in(y, Cut), PanelEdge);
    for (int y = 1; y + 1 < rows; y++) row(y, 1 + in(y - 1, Cut - 1), PanelLine);
    for (int y = 2; y + 2 < rows; y++) row(y, 2 + in(y - 2, Cut - 2), Panel);
    for (int y : {1, rows - 2}) dot(Cut, y, PanelSoft);
    for (int y : {Cut, rows - 1 - Cut}) dot(1, y, PanelSoft);
    for (int y : {3, rows - 4}) dot(3, y, PanelDot);
    UiPainter four = ui.at(Large);
    const QRect words(Counter.x() + 32, Counter.y() + (ask.under.isEmpty() ? 40 : 24), CounterOk.x() - Counter.x() - 40, UiText::High(UiType::Large));
    four.text(words, ask.count, Said, UiType::Large);
    if (!ask.under.isEmpty()) four.text(words.translated(0, 68).adjusted(0, 0, CounterOk.width(), 0), ask.under, Said, UiType::Large);
    four.part(Counter.topLeft() + QPoint(107, 4) * Large, Large, "sign.up");
    four.part(Counter.topLeft() + QPoint(107, 26) * Large, Large, "sign.down");
    four.pill(CounterOk, "OK", UiState::Plain);
}

// `words` as the white box has them: at its own breaks, and where a line is too long
QStringList Lines(const RomArt& art, const BagAsk& ask, int wide) { return UiText::Wrap(art, ask.words, wide - 40, UiType::Large); }

int SayWide(const BagAsk& ask) { return ask.kind == BagAsk::Kind::Count ? 652 : ask.kind == BagAsk::Kind::YesNo ? 892 : 700; }
}

void BagShapes::Page(UiPainter& ui, bool rosa, const QString& title, const QString& name, const QString& money)
{
    const UiInk ink = UiInks::OnDots(rosa);
    ui.window(Window, UiGround::Dots(rosa), UiColours::DotsRim(rosa));
    const QRect line(76, 86, Window.x() + Window.width() - 36 - 76, 30);
    ui.text(line, title, ink, UiType::Note);
    const int wide = ui.text(line, money, UiInks::White, UiType::Note, UiPainter::Right);
    ui.text(line.adjusted(Tips.x() + Tips.width() - line.x(), 0, -wide - 20, 0), UiLine{{name, ink, true}}, UiType::Note, UiPainter::Right);
    ui.fill(QRect(78, 132, 1772, 2), TitleRule);
}

void BagShapes::Row(UiPainter& ui, const QRect& r, const BagRow& row, bool picked)
{
    constexpr int Foot = 2, Ends = 18, Name = 166;   // Name: a TM's, behind its number
    const UiState state = picked ? UiState::Picked : UiState::Plain;
    const UiInk ink = UiInks::Item(state);
    ui.itemRow(r, state, row.icon);
    const QRect words(r.x() + UiPainter::ItemWords * Foot + 2, r.y() + 26, r.width() - UiPainter::ItemWords * Foot - 2 - Ends, 30);
    int end = words.x() + words.width();
    if (row.mark != BagRow::Mark::None)
    {
        const QRect mark(r.x() + 496, r.y() + 20, 40, 40);
        constexpr int Cut = 5;
        if (row.mark == BagRow::Mark::On)
        {
            ui.octagon(mark, Cut, UiState::Picked);
            ui.text(mark.adjusted(1, 0, 1, 0), "Y", UiInks::White, UiType::Note, UiPainter::Centre);
        }
        else ui.octagon(mark, Cut, MarkEmpty);
        end = mark.x() - 12;
    }
    else if (!row.value.isEmpty()) end -= ui.text(words, row.value, ink, UiType::Note, UiPainter::Right) + 12;
    int from = words.x();
    if (!row.number.isEmpty())
    {
        ui.text(QRect(from, words.y(), Name - from + r.x(), 30), row.number, ink, UiType::Note);
        from = r.x() + Name - 2;
    }
    ui.text(QRect(from, words.y(), end - from, 30), row.name, ink, UiType::Note);
}

void BagShapes::Move::add(PictureKey& key) const
{
    key << type << category << power << accuracy << pp << GameData::TypeIcon(type).cacheKey() << GameData::CategoryIcon(category).cacheKey();
}

void BagShapes::MoveFacts(UiPainter& ui, bool rosa, const QRect& box, const Move& m)
{
    const UiInk ink = UiInks::InBox(rosa);
    const int y = box.y() + 212;
    auto word = [&](int x, const QString& words) { ui.text(QRect(box.x() + x, y, 220, 30), words, ink, UiType::Note); };
    word(38, "TYPE");
    ui.picture(box.topLeft() + QPoint(106, 214), 2, TypeSign(m.type));
    word(280, "CATEGORY");
    ui.picture(box.topLeft() + QPoint(400, 210), 2, GameData::CategoryIcon(m.category));
    word(562, "POWER");
    word(646, m.power);
    word(782, "ACCURACY");
    word(910, m.accuracy);
    word(1046, "PP");
    ui.text(QRect(box.x() + 1090, y, 58, 30), m.pp, ink, UiType::Note);
}

void BagShapes::Said(UiPainter& ui, const QString& words, const QString& theirs)
{
    if (!theirs.isEmpty()) return ui.message(Message, UiLine{{words, UiInks::Soft}, {theirs, UiInks::Soft, true}});
    constexpr int In = 18, High = 30;
    const QStringList lines = ui.lines(words, Message.width() - 2 * In, UiType::Note);
    if (lines.size() <= 1) return ui.message(Message, UiLine{{words, UiInks::Soft, true}});   // (the game's own words, a player's name in them)
    ui.message(Message);
    for (int i = 0; i < 2; i++)
    {
        // (a third line: what is left of the words ends in "…")
        const QString line = i == 0 ? lines[0] : QStringList(lines.mid(1)).join(' ');
        ui.text(QRect(Message.x() + In, Message.y() + 12 + i * (High + 2), Message.width() - 2 * In, High), UiLine{{line, UiInks::Soft, true}}, UiType::Note);
    }
}

void BagShapes::Dim(UiPainter& ui) { ui.fill(Window.adjusted(6, 6, -6, -6), Dimmed); }

QRect BagShapes::SayAt(const RomArt& art, const BagAsk& ask)
{
    const int wide = SayWide(ask), high = 32 + SayLine * std::max(1, int(Lines(art, ask, wide).size()));
    return QRect(Message.x(), FootOfSay - high, wide, high - 4);
}

std::vector<QRect> BagShapes::AnswersAt(const BagAsk& ask)
{
    if (ask.kind == BagAsk::Kind::Count) return {};
    return UiPainter::Stack(QPoint(1850, FootOfSay), int(ask.answers.size()), QSize(ask.kind == BagAsk::Kind::YesNo ? 240 : 432, 96));
}

void BagShapes::Ask(UiPage& page, const RomArt& art, const BagAsk& ask)
{
    if (!ask) return;
    const QRect say = SayAt(art, ask);
    page.piece(say.adjusted(0, 0, 0, 4), PictureKey("bag.say") << ask.words << say.width(), [&](UiPainter& ui) {
        ui.message(say);
        const QStringList lines = Lines(art, ask, say.width());
        for (int i = 0; i < lines.size(); i++)
            ui.text(QRect(say.x() + 22, say.y() + 18 + i * SayLine, say.width() - 40, UiText::High(UiType::Large)), UiLine{{lines[i], UiInks::Soft, true}}, UiType::Large);
    });
    page.touch(ask.name + ".say", say);
    if (ask.kind == BagAsk::Kind::Count)
    {
        page.piece(Counter, PictureKey("bag.count") << ask.count << ask.under, [&](UiPainter& ui) { DrawCounter(ui, ask); });
        page.touch(ask.name + ".panel", Counter);
        page.touch(ask.name + ".plus", CounterUp);
        page.touch(ask.name + ".minus", CounterDown);
        page.touch(ask.name + ".ok", CounterOk);
        return;
    }
    const std::vector<QRect> at = AnswersAt(ask);
    for (size_t i = 0; i < at.size(); i++)
    {
        const BagAsk::Answer& a = ask.answers[i];
        const QRect r = at[i];
        const bool picked = int(i) == ask.picked;
        page.piece(r, PictureKey("bag.answer") << a.words << a.back << picked, [&](UiPainter& ui) {
            UiPainter four = ui.at(Large);
            four.pill(r, a.words, picked ? UiState::Picked : UiState::Plain, UiPainter::Left);
            if (a.back) four.part(QPoint(r.x() + r.width() - 96, r.y() + 16), Large, "sign.back");
        });
        page.touch(a.target, r);
    }
}
