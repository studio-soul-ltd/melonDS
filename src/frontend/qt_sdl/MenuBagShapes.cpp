#include "MenuBagShapes.h"

#include <algorithm>
#include <string>

#include "GameData.h"
#include "MenuBagArt.h"

// What only the Bag and the Shop have
namespace BagShapesColours
{
constexpr QRgb Dimmed = 0x80080818, TitleRule = 0xFFFBFBFB;
constexpr UiInk Said = {0xFFFBFBFB, 0xFF8A8A8A};                       // the number that is asked for
constexpr UiInk TagNew = {0xFF78F0A0, 0xFF083018}, TagToday = {0xFFF8D038, 0xFF503800}, TooDear = {0xFFFF8878, 0xFF601008}, NotSold = {0xFFA2A2A2, 0xFF303030};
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

// The panel with a number stands on the window's edge, open there. Its arrows are felt inside it, clear of that edge
constexpr QRect Counter(1372, 818, 508, 192), CounterUp(1780, 822, 96, 92), CounterDown(1780, 914, 96, 92), CounterOk(1540, 866, 208, 96), CounterOkHigh(1560, 826, 208, 96);

// OK stands over what is under the number, clear of it
QRect OkAt(const BagAsk& ask) { return ask.under.isEmpty() ? CounterOk : CounterOkHigh; }

void DrawCounter(UiPainter& ui, const BagAsk& ask, const QRect& at)
{
    constexpr int Cut = 5;
    const int rows = at.height() / Large;
    const QRect ok = OkAt(ask).translated(at.topLeft() - Counter.topLeft());
    auto row = [&](int y, int from, QRgb colour) { ui.fill(QRect(at.x() + from * Large, at.y() + y * Large, at.width() - from * Large, Large), colour); };
    auto dot = [&](int x, int y, QRgb colour) { ui.fill(QRect(at.x() + x * Large, at.y() + y * Large, Large, Large), colour); };
    auto in = [&](int y, int cut) { return std::max({0, cut - y, cut - (rows - 1 - y)}); };
    for (int y = 0; y < rows; y++) row(y, in(y, Cut), PanelEdge);
    for (int y = 1; y + 1 < rows; y++) row(y, 1 + in(y - 1, Cut - 1), PanelLine);
    for (int y = 2; y + 2 < rows; y++) row(y, 2 + in(y - 2, Cut - 2), Panel);
    for (int y : {1, rows - 2}) dot(Cut, y, PanelSoft);
    for (int y : {Cut, rows - 1 - Cut}) dot(1, y, PanelSoft);
    for (int y : {3, rows - 4}) dot(3, y, PanelDot);
    UiPainter four = ui.at(Large);
    const QRect words(at.x() + 32, at.y() + (ask.under.isEmpty() ? 40 : 24), ok.x() - at.x() - 40, UiText::High(UiType::Large));
    four.text(words, ask.count, Said, UiType::Large);
    if (!ask.under.isEmpty()) four.text(words.translated(0, 76).adjusted(0, 0, CounterOkHigh.width(), 0), ask.under, Said, UiType::Large);
    four.part(at.topLeft() + QPoint(107, 4) * Large, Large, "sign.up");
    four.part(at.topLeft() + QPoint(107, 26) * Large, Large, "sign.down");
    four.pill(ok, "OK", UiState::Plain);
}

// ---- the pockets, as the game has them on its Bag's left side -------------------------------------
// In the game's pixels from the group's origin, drawn at 4 (the main bag starts left of the window). felt: where a finger opens it; none lies over another
constexpr QPoint Group(40, 500);
struct Side { BagPocket pocket; const char* part; QPoint nate, nateOpen, rosa, rosaOpen; QRect felt; };
constexpr Side Sides[] = {   // from the back to the front
    {BagPocket::Free, "bag.free", {52, -57}, {52, -64}, {52, -52}, {49, -50}, {52, -57, 39, 50}},
    {BagPocket::Items, "bag.items", {-6, -38}, {-6, -40}, {-2, -55}, {-2, -52}, {0, -38, 52, 56}},
    {BagPocket::Key, "bag.key", {65, -6}, {64, -18}, {65, -7}, {64, -19}, {65, -6, 43, 31}},
    {BagPocket::Medicine, "bag.medicine", {0, 18}, {0, 14}, {0, 18}, {0, 14}, {0, 18, 33, 44}},
    {BagPocket::Tms, "bag.tms", {33, 34}, {30, 31}, {33, 34}, {30, 31}, {33, 34, 34, 38}},
    {BagPocket::Berries, "bag.berries", {68, 24}, {67, 26}, {68, 22}, {67, 25}, {68, 26, 36, 34}},
};
constexpr int GroupTop = 244, GroupHigh = 544;   // all of them, open and shut, his and hers
constexpr QPoint CrateShut(484, 484), CrateOpen(484, 456);
constexpr QRect CrateFelt(484, 484, 180, 160);

// `words` as the white box has them: at its own breaks, and where a line is too long
QStringList Lines(const RomArt& art, const BagAsk& ask, int wide) { return UiText::Wrap(art, ask.words, wide - 40, UiType::Large); }

constexpr int TitleLeft = 76;

int SayWide(const BagAsk& ask)
{
    using Kind = BagAsk::Kind;
    return ask.kind == Kind::Count ? 652 : ask.kind == Kind::YesNo ? 892 : ask.kind == Kind::Said ? BagShapes::Box.width() : 700;
}
}

BagShapes::Frame::Frame(const UiPage& page)
{
    const int less = PixelCanvas::High - page.high();
    if (less <= 0) return;
    low = true;
    constexpr int Margin = 16;     // on so few rows the margins are smaller too, round the window and in it
    window = QRect(Window.x(), Margin, Window.width(), page.high() - 2 * Margin);
    lifted = Window.y() - Margin;
    raised = less - 42;
    for (QRect* r : {&message, &close, &back}) r->translate(0, -raised);
    top = window.y() + 106;
}

BagShapes::Places::Places(const UiPage& page, int all, int most, int under) : Frame(page), rows(most)
{
    if (low)
    {
        constexpr int Gap = 8, NearestStep = RowHigh + 4;
        tips.translate(0, -lifted);
        plate.translate(0, -raised);
        box.translate(0, 10 - raised);
        pockets = GroupTop - top - (plate.y() - Gap - top - GroupHigh) / 2;
        if (under > 0) under = std::max(under - 14, page.finger());   // (what stands there is felt by a finger too)
        const int room = box.y() - Gap - top - under;
        rows = std::clamp((room - RowHigh) / NearestStep + 1, 2, most);
        step = std::min(step, (room - RowHigh) / (rows - 1) / 2 * 2);
    }
    const int first = top + under;
    const int high = (rows - 1) * step + RowHigh;
    scroll = QRect(Box.x(), first, Box.width(), high);
    list = QRect(Box.x(), first, 1126, high);
    if (!page.onPhone())
    {
        bar = QRect(1836, first, 12, high);
        barFelt = bar.adjusted(-10, -10, 32, 10);
    }
    else if (all > rows)
    {
        sign = true;
        list.setWidth(Box.width() - UiScroll::Wide);
        rowWide = (list.width() - 24) / 2;
        barFelt = QRect(list.x() + list.width(), first, UiScroll::Wide, high);
        bar = QRect(barFelt.x() + (UiScroll::Wide - 12) / 2, first, 12, high);
    }
}

QRect BagShapes::TipsAt(const RomArt& art, const QString& title, const QRect& tips)
{
    constexpr int Gap = 20;
    const int after = (TitleLeft + UiText::Width(art, title, UiType::Note) + Gap + 1) / 2 * 2;   // (on the game's pixels, two of the grid's)
    return tips.adjusted(std::max(0, after - tips.x()), 0, 0, 0);
}

void BagShapes::Page(UiPainter& ui, bool rosa, const QString& title, const QString& name, const QString& money, const QRect& window)
{
    const UiInk ink = UiInks::OnDots(rosa);
    ui.window(window, UiGround::Dots(rosa), UiColours::DotsRim(rosa));
    const QRect line(TitleLeft, window.y() + 52, Window.x() + Window.width() - 36 - TitleLeft, 30);
    ui.text(line, title, ink, UiType::Note);
    const int wide = money.isEmpty() ? 0 : ui.text(line, money, UiInks::White, UiType::Note, UiPainter::Right) + 20;
    ui.text(line.adjusted(Tips.x() + Tips.width() - line.x(), 0, -wide, 0), UiLine{{name, ink, true}}, UiType::Note, UiPainter::Right);
    ui.fill(QRect(78, window.y() + 98, 1772, 2), TitleRule);
}

void BagShapes::Pockets(UiPainter& ui, const RomArt& art, bool rosa, BagPocket open, int raised, bool materials, bool empty)
{
    const QPoint up(0, -raised);
    using Crate = BagArt::Crate;
    const bool crate = open == BagPocket::Materials;
    if (materials) ui.picture((crate ? CrateOpen : CrateShut) + up, Large, BagArt::MaterialCrate(!crate ? Crate::Shut : empty ? Crate::Empty : Crate::Open, rosa));
    for (const Side& s : Sides)
    {
        const bool on = s.pocket == open;
        const QPoint at = rosa ? on ? s.rosaOpen : s.rosa : on ? s.nateOpen : s.nate;
        const QImage picture = art.part((std::string(s.part) + (on ? ".open" : "") + (rosa ? ".rosa" : ".nate")).c_str());
        const int cut = std::max(0, -at.x());
        ui.picture(Group + up + QPoint(at.x() + cut, at.y()) * Large, Large, picture, QRect(cut, 0, picture.width() - cut, picture.height()));
    }
}

QRect BagShapes::PocketAt(BagPocket pocket, int raised)
{
    const QPoint up(0, -raised);
    for (const Side& s : Sides)
        if (s.pocket == pocket) return QRect(Group + up + s.felt.topLeft() * Large, s.felt.size() * Large);
    return CrateFelt.translated(up);
}

void BagShapes::MoneyPlate(UiPainter& ui, const QRect& r, const QString& money)
{
    ui.plate(r, QString(), false);
    const QRect words(r.x() + 46, r.y() + 22, r.width() - 92, UiText::High(UiType::Large));
    const int wide = ui.text(words, money, BagShapesColours::Said, UiType::Large, UiPainter::Right);
    ui.text(words.adjusted(0, 0, -wide, 0), "Money", BagShapesColours::Said, UiType::Large);
}

void BagShapes::Row(UiPainter& ui, const QRect& r, const BagRow& row, bool picked)
{
    constexpr int Foot = 2, Ends = 18, Name = 166, Have = 134, Mark = 56;   // Name: a TM's, behind its number. From the row's end: what stands before a price ends at Have, a mark begins at Mark
    const UiState state = picked ? UiState::Picked : UiState::Plain;
    const UiInk ink = UiInks::Item(state);
    ui.itemRow(r, state, row.icon);
    const QRect words(r.x() + UiPainter::ItemWords * Foot + 2, r.y() + 26, r.width() - UiPainter::ItemWords * Foot - 2 - Ends, 30);
    int end = words.x() + words.width();
    if (row.mark != BagRow::Mark::None)
    {
        const QRect mark(r.x() + r.width() - Mark, r.y() + 20, 40, 40);
        constexpr int Cut = 5;
        if (row.mark == BagRow::Mark::On)
        {
            ui.octagon(mark, Cut, UiState::Picked);
            ui.text(mark.adjusted(1, 0, 1, 0), "Y", UiInks::White, UiType::Note, UiPainter::Centre);
        }
        else ui.octagon(mark, Cut, MarkEmpty);
        end = mark.x() - 12;
    }
    else if (!row.price.isEmpty())
    {
        ui.text(words, row.price, row.pay == BagRow::Pay::TooDear ? TooDear : row.pay == BagRow::Pay::NotSold ? NotSold : ink, UiType::Note, UiPainter::Right);
        const QRect have(words.x(), words.y(), r.x() + r.width() - Have - words.x(), words.height());
        const int wide = row.tag == BagRow::Tag::New ? ui.text(have, "NEW", TagNew, UiType::Note, UiPainter::Right) : row.tag == BagRow::Tag::Today ? ui.text(have, "TODAY", TagToday, UiType::Note, UiPainter::Right)
                         : row.value.isEmpty() ? 0 : ui.text(have, row.value, ink, UiType::Note, UiPainter::Right);
        end = have.x() + have.width() - wide - (wide ? 12 : 0);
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

QImage BagShapes::TypeSign(int type)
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

void BagShapes::Said(UiPainter& ui, const QString& words, const QString& theirs, const QRect& at)
{
    if (!theirs.isEmpty()) return ui.message(at, UiLine{{words, UiInks::Soft}, {theirs, UiInks::Soft, true}});
    constexpr int In = 18, High = 30;
    const QStringList lines = ui.lines(words, at.width() - 2 * In, UiType::Note);
    if (lines.size() <= 1) return ui.message(at, UiLine{{words, UiInks::Soft, true}});   // (the game's own words, a player's name in them)
    ui.message(at);
    for (int i = 0; i < 2; i++)
    {
        // (a third line: what is left of the words ends in "…")
        const QString line = i == 0 ? lines[0] : QStringList(lines.mid(1)).join(' ');
        ui.text(QRect(at.x() + In, at.y() + 12 + i * (High + 2), at.width() - 2 * In, High), UiLine{{line, UiInks::Soft, true}}, UiType::Note);
    }
}

void BagShapes::Arrow(UiPainter& ui, QPoint line, QRgb colour)
{
    ui.pixels(line + QPoint(0, 8), 2, {"##...", ".##..", "..##.", "...##", "..##.", ".##..", "##..."}, {{'#', colour}});
}

void BagShapes::Dim(UiPainter& ui, const QRect& window) { ui.fill(window.adjusted(6, 6, -6, -6), Dimmed); }

QRect BagShapes::SayAt(const RomArt& art, const BagAsk& ask, int raised)
{
    const int wide = SayWide(ask), high = 32 + SayLine * std::max(1, int(Lines(art, ask, wide).size()));
    return QRect(Message.x(), FootOfSay - raised - high, wide, high - 4);
}

std::vector<QRect> BagShapes::AnswersAt(const BagAsk& ask, int raised)
{
    if (ask.kind == BagAsk::Kind::Count) return {};
    return UiPainter::Stack(QPoint(1850, FootOfSay - raised), int(ask.answers.size()), QSize(ask.kind == BagAsk::Kind::YesNo ? 240 : 432, 96));
}

void BagShapes::Ask(UiPage& page, const RomArt& art, const BagAsk& ask, int raised)
{
    if (!ask) return;
    const QRect say = SayAt(art, ask, raised);
    page.piece(say.adjusted(0, 0, 0, 4), PictureKey("bag.say") << ask.words << say.width(), [&](UiPainter& ui) {
        ui.message(say);
        const QStringList lines = Lines(art, ask, say.width());
        for (int i = 0; i < lines.size(); i++)
            ui.text(QRect(say.x() + 22, say.y() + 18 + i * SayLine, say.width() - 40, UiText::High(UiType::Large)), UiLine{{lines[i], UiInks::Soft, true}}, UiType::Large);
    });
    page.touch(ask.name + ".say", say);
    if (ask.kind == BagAsk::Kind::Count)
    {
        const QRect counter = Counter.translated(0, -raised);
        page.piece(counter, PictureKey("bag.count") << ask.count << ask.under, [&](UiPainter& ui) { DrawCounter(ui, ask, counter); });
        page.touch(ask.name + ".panel", counter);
        page.touch(ask.name + ".plus", CounterUp.translated(0, -raised));
        page.touch(ask.name + ".minus", CounterDown.translated(0, -raised));
        page.touch(ask.name + ".ok", OkAt(ask).translated(0, -raised));
        return;
    }
    const std::vector<QRect> at = AnswersAt(ask, raised);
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
