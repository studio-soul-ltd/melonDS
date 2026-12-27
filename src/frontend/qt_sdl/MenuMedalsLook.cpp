#include "MenuMedalsLook.h"

#include <algorithm>

#include "MenuGadgetsLook.h"

// What only this page has. The game's own, taken from its Medal Box
namespace MedalsColours
{
constexpr QRgb Ground = 0xFF303841, Top[2] = {0xFF696969, 0xFF495159}, Under[2] = {0xFF202830, 0xFF181818},
               Band = 0xFF9AAAC3, BandTop[2] = {0xFFB2C3DB, 0xFFAABAD3}, BandFoot[2] = {0xFF798A9A, 0xFF181818},
               Field = 0xFF182028, FieldLine = 0xFF202A32, Side[2] = {0xFF181818, 0xFF515159};
constexpr QRgb GlassEdge = 0xFF101010, GlassLine = 0xFF348A8A, GlassTop[2] = {0xFF8AFFFF, 0xFF9EFFFF}, GlassRows[2] = {0xFF4DFFFF, 0xFF34EBEB};
constexpr QRgb PillEdge = 0xFF596171, PillLine = 0xFF181818, PillOn = 0xFF30AABA, BoxOn = 0xFF51EBFB;
constexpr QRgb PickedGlow = 0xFF186971, CellLine = 0xFF616941, CellGlow = 0xFF202020, CellFace = 0xFF384149, NoneLine = 0xFF303841, NoneFace = 0xFF202830;
constexpr QRgb NewEdge = 0xFF101010, New = 0xFFF33020;
constexpr QRgb Slot = 0xFFDBDBDB, SlotIn = 0xFF515151, KnobEdge = 0xFF101010;
constexpr UiInk Words = {0xFFFBFBFB, 0xFF717171}, OnGlass = {0xFF45719A, 0xFF5DBEB6};
}

namespace MedalsLook
{
using namespace GadgetsLook;
namespace
{
// ---- where things are: the approved picture's numbers, in the game's pixels ----------------------
constexpr int FieldTop = 49, FieldWide = 286, FootTop = 226;
constexpr QRect List = At(0, FieldTop, FieldWide, FootTop - FieldTop), Glass = At(290, 51, 168, 124), Mine = At(290, 178, 168, 22), Game = At(290, 201, 168, 22);
constexpr QRect Previous = At(6, 226, 20, 24), Next = At(128, 226, 20, 24), Slider = At(30, 228, 96, 20), Says = At(156, 228, 160, 20);
// ... of a page of fewer rows: the bars at the foot, what is said under the glass
constexpr QRect MineLow = At(4, 227, 168, 22), GameLow = At(174, 227, 168, 22), SaysLow = At(291, 218, 166, 7);
constexpr int KnobWay = 89, KnobWide = 7;
constexpr int CellWide = 44, CellHigh = 37, Across = 34, Down = Step / Dot;

struct Kind { const char* name; int x, wide; };
constexpr Kind KindOf[Kinds] = {{"ALL", 6, 34}, {"SPECIAL", 44, 66}, {"ADVENTURE", 114, 80}, {"BATTLE", 198, 58}, {"ENTERTAINMENT", 260, 108}, {"CHALLENGE", 372, 80}};
constexpr QRect Pill(int i) { return At(KindOf[i].x, 28, KindOf[i].wide, 17); }

// The page is kept in four pieces that lie beside each other, each with its share of the ground: the window's
// edge is theirs too
constexpr QRect Upper(Window.x(), Window.y(), Window.width(), List.y() - Window.y()),
                Left(Window.x(), List.y(), List.x() + List.width() - Window.x(), List.height()),
                Right(Left.x() + Left.width(), List.y(), Window.width() - Left.width(), List.height()),
                Lower(Window.x(), List.y() + List.height(), Window.width(), Window.y() + Window.height() - List.y() - List.height());

// The honeycomb of a computer's page or a phone's, the medals from the first row in sight on
struct Comb
{
    Comb(const View& v, bool phone) : v(v), columns(Columns(phone)), left(phone ? 14 : 4) {}
    QPoint at(int i) const
    {
        const int column = i % columns;
        return QPoint(P(left + Across * column), P(50 + (column % 2 ? Down / 2 : 0)) - v.first + i / columns * Step);
    }
    QRect medal(int i) const { return QRect(at(i) + QPoint(8, 5) * Dot, QSize(29, 29) * Dot); }   // what a finger taps: they don't lie over each other
    const View& v;
    const int columns, left;
};

// `r` with its corners cut: how far in each row from the top begins (the same from the foot)
void cut(UiPainter& ui, const QRect& r, std::initializer_list<int> in, QRgb colour)
{
    const int rows = r.height() / Dot;
    int y = 0;
    for (const int x : in)
    {
        ui.fill(QRect(r.x() + x * Dot, r.y() + y * Dot, r.width() - 2 * x * Dot, Dot), colour);
        ui.fill(QRect(r.x() + x * Dot, r.y() + (rows - 1 - y) * Dot, r.width() - 2 * x * Dot, Dot), colour);
        y++;
    }
    ui.fill(r.adjusted(0, y * Dot, 0, -y * Dot), colour);
}

void drawGlass(UiPainter& ui, const QRect& r, bool large)
{
    using namespace MedalsColours;
    const int high = r.height() / Dot;
    ui.fill(r, GlassEdge);
    const QRect line = r.adjusted(Dot, Dot, -Dot, -Dot);
    if (large) cut(ui, line, {2, 1}, GlassLine);
    else ui.fill(line, GlassLine);
    for (int y = 2; y < high - 2; y++)
    {
        const int in = large && (y < 4 || y > high - 5) ? 4 : 2;
        ui.fill(QRect(r.x() + in * Dot, r.y() + y * Dot, r.width() - 2 * in * Dot, Dot), y == 2 ? GlassTop[0] : y == 3 && large ? GlassTop[1] : GlassRows[y % 2]);
    }
}

void drawGround(UiPainter& ui, int high)
{
    using namespace MedalsColours;
    Frame(ui, high, Ground);
    const auto row = [&](int y, int high, QRgb colour) { ui.fill(At(0, y, 460, high), colour); };
    row(0, 1, Top[0]);
    row(1, 1, Top[1]);
    row(22, 1, Under[0]);
    row(23, 1, Under[1]);
    row(24, 1, BandTop[0]);
    row(25, 1, BandTop[1]);
    row(26, 21, Band);
    row(47, 1, BandFoot[0]);
    row(48, 1, BandFoot[1]);
    const QRect field = ListAt(high);
    ui.fill(field, Field);
    for (int i = 0; i < 5; i++) ui.fill(At(0, FieldTop + 37 * i, FieldWide, 9) & field, FieldLine);
    for (int i = 0; i < 2; i++) ui.fill(QRect(P(FieldWide + i), field.y(), Dot, field.height()), Side[i]);
}

void drawUpper(UiPainter& ui, const View& v)
{
    using namespace MedalsColours;
    const auto glass = [&](int x, int wide, const QString& left, const QString& right) {
        drawGlass(ui, At(x, 4, wide, 16), false);
        const int said = WriteTo(ui, QPoint(P(x + wide - 4), P(5)), (wide - 8) * Dot, right, OnGlass, UiType::Large, false);
        Write(ui, QPoint(P(x + 4), P(5)), (wide - 12) * Dot - said, left, OnGlass, UiType::Large);
    };
    Write(ui, QPoint(P(6), P(5)), 108 * Dot, "MEDAL BOX", Words, UiType::Large, false);
    glass(118, 150, "Collected", v.collected);
    glass(276, 180, v.rank, v.hints);
    for (int i = 0; i < Kinds; i++)
    {
        const QRect r = Pill(i);
        const bool on = i == v.kind;
        cut(ui, r, {2, 1}, PillEdge);
        cut(ui, r.adjusted(Dot, Dot, -Dot, -Dot), {1}, on ? PillOn : PillLine);
        if (on)
            for (int y = 2; y < 15; y++) ui.fill(QRect(r.x() + 2 * Dot, r.y() + y * Dot, r.width() - 4 * Dot, Dot), GlassRows[y % 2]);
        ui.text(QRect(r.x(), P(30), r.width(), UiText::High(UiType::Body)), KindOf[i].name, on ? OnGlass : Words, UiType::Body, UiPainter::Centre);
    }
}

// A cell of the honeycomb from the game's picked one: only that has its line as a picture of its own. Inside
// the line it is filled; outside of it the glow is the picked one's alone
QImage cell(const RomArt& art, QRgb line, QRgb soft, QRgb glow, QRgb face, bool glows)
{
    const QImage edge = art.part("med.cell", {{"line", UiColours::Black}, {"soft", UiColours::Black}, {"glow", 0}});
    QImage all = art.part("med.cell", {{"line", line}, {"soft", soft}, {"glow", glow}}).convertToFormat(QImage::Format_ARGB32);
    if (all.size() != QSize(CellWide, CellHigh) || edge.size() != all.size()) return all;   // (no ROM: the tests')
    for (int y = 0; y < CellHigh; y++)
    {
        int from = 0, to = CellWide - 1;
        while (from < CellWide && edge.pixel(from, y) != UiColours::Black) from++;
        while (to >= from && edge.pixel(to, y) != UiColours::Black) to--;
        for (int x = 0; x < CellWide; x++)
        {
            const bool inside = x > from && x < to;
            if (inside && qAlpha(all.pixel(x, y)) == 0) all.setPixel(x, y, face);
            if (!inside && x != from && x != to && !glows) all.setPixel(x, y, 0);
        }
    }
    return all;
}

QImage medal(const RomArt& art, int picture) { return art.part(QByteArray("med.medal." + QByteArray::number(std::clamp(picture, 0, Pictures - 1))).constData()); }

void drawField(UiPainter& ui, const RomArt& art, const Comb& comb)
{
    const View& v = comb.v;
    using namespace MedalsColours;
    const QImage picked = cell(art, BoxOn, PillOn, PickedGlow, CellFace, true),
                 plain = cell(art, CellLine, CellLine, CellGlow, CellFace, false),
                 none = cell(art, NoneLine, NoneLine, NoneFace, NoneFace, false);
    const auto draw = [&](int i) {
        const Cell& c = v.cells[i];
        const QPoint at = comb.at(i);
        ui.picture(at, Dot, i == v.picked ? picked : c.known ? plain : none);
        if (c.picture >= 0) ui.picture(at + QPoint(6, 3) * Dot, Dot, medal(art, c.picture));
        else if (c.waits) ui.text(QRect(at, QSize(CellWide, CellHigh) * Dot), "!", UiInks::Gold, UiType::Large, UiPainter::Centre);
        const auto corner = [&](int x, int y, const char* sign) { ui.text(QRect(at + QPoint(x, y) * Dot, QSize(12 * Dot, UiText::High(UiType::Body))), sign, UiInks::Gold, UiType::Body, UiPainter::Centre); };
        if (c.picture >= 0 && c.waits) corner(3, 1, "!");
        if (c.favourite) corner(29, 23, "★");
        if (c.fresh)
        {
            ui.fill(QRect(at + QPoint(31, 3) * Dot, QSize(6, 6) * Dot), NewEdge);
            ui.fill(QRect(at + QPoint(32, 4) * Dot, QSize(4, 4) * Dot), New);
        }
    };
    for (int i = 0; i < int(v.cells.size()); i++)
        if (i != v.picked) draw(i);
    if (v.picked >= 0 && v.picked < int(v.cells.size())) draw(v.picked);   // (its glow over the cells beside it)
    if (!v.none.isEmpty()) ui.paragraph(At(24, 124, 240, 48), v.none, UiInks::White);
}

void drawBar(UiPainter& ui, const QRect& r, const QString& words, const bool* on)
{
    using namespace MedalsColours;
    ui.at(Dot).part(r, "med.bar");
    if (!on) ui.fill(QRect(r.topLeft() + QPoint(152, 3) * Dot, QSize(11, 17) * Dot), PillEdge);   // (nothing to tick)
    else if (*on)
    {
        ui.fill(QRect(r.topLeft() + QPoint(154, 7) * Dot, QSize(6, 8) * Dot), PillOn);
        ui.fill(QRect(r.topLeft() + QPoint(155, 8) * Dot, QSize(4, 6) * Dot), BoxOn);
    }
    Write(ui, r.topLeft() + QPoint(16, 4) * Dot, 116 * Dot, words, Words, UiType::Body, false);
}

// The two bars, each with its key
void drawBars(UiPainter& ui, const View& v, const QRect& mineAt, const QRect& gameAt, const UiPrompts& mine, const UiPrompts& game)
{
    drawBar(ui, mineAt, "Only my box", &v.mine);
    drawBar(ui, gameAt, "The game’s Medal Box", nullptr);
    for (const auto& [tips, r] : {std::pair(&mine, mineAt), std::pair(&game, gameAt)})
        if (!tips->empty()) tips->draw(ui, QRect(r.x() + 100 * Dot, r.y() + (r.height() - UiPrompts::High) / 2, 46 * Dot, UiPrompts::High), UiPainter::Right);
}

void drawGlassSide(UiPainter& ui, const RomArt& art, const View& v)
{
    using namespace MedalsColours;
    drawGlass(ui, Glass, true);
    if (v.chosen)
    {
        if (v.picture >= 0) ui.picture(QPoint(P(296), P(57)), Dot, medal(art, v.picture));
        const int right = P(450);
        WriteTo(ui, QPoint(right, P(58)), 119 * Dot, v.name, OnGlass, UiType::Large);
        WriteTo(ui, QPoint(right, P(74)), 119 * Dot, v.number, OnGlass, UiType::Body);
        int wide = 0;
        for (const QString& line : v.about) wide = std::max(wide, ui.width(line, UiType::Body));
        const int x = std::min(P(298), P(374) - wide / 2);   // (the game's longest lines are a little wider than the rest of the glass's words)
        for (int i = 0; i < int(v.about.size()) && i < 3; i++) Write(ui, QPoint(x, P(94 + 15 * i)), 162 * Dot, v.about[i], OnGlass, UiType::Body);
        const auto row = [&](int y, const QString& left, const QString& said) {
            Write(ui, QPoint(P(298), P(y)), 80 * Dot, left, OnGlass, UiType::Body, false);
            WriteTo(ui, QPoint(right, P(y)), 90 * Dot, said, OnGlass, UiType::Body, false);
        };
        row(141, "Status", v.status);
        if (!v.date.isEmpty()) row(156, v.dated, v.date);
    }
}

int knobAt(const View& v) { return v.list.all > v.list.shown ? qRound(std::clamp(v.list.at / (v.list.all - v.list.shown), 0.0, 1.0) * KnobWay) : 0; }

void drawSlider(UiPainter& ui, const View& v)
{
    using namespace MedalsColours;
    ui.part(Previous.topLeft() + QPoint(1, 4) * Dot, Dot, "sign.left");
    ui.part(Next.topLeft() + QPoint(1, 4) * Dot, Dot, "sign.right");
    ui.fill(At(30, 236, 96, 4), Slot);
    ui.fill(QRect(P(30) + 2, P(236) + 2, 96 * Dot - 4, 2 * Dot), SlotIn);
    const QRect knob(P(30) + knobAt(v) * Dot, P(232), KnobWide * Dot, 12 * Dot);
    ui.fill(knob, KnobEdge);
    ui.fill(knob.adjusted(Dot, Dot, -Dot, -Dot), Slot);
}

void drawSays(UiPainter& ui, const View& v)
{
    using MedalsColours::Words;
    if (v.says.isEmpty()) return;
    if (ui.width(v.says, UiType::Body) <= Says.width()) Write(ui, QPoint(Says.x(), P(231)), Says.width(), v.says, Words, UiType::Body);
    else ui.paragraph(Says, v.says, Words, UiType::Note);
}
}

int SeenOn(int high) { return std::clamp((ListAt(high).height() - 21 * Dot) / Step, 1, Seen); }   // (the lower half of every second column, and the last ones' glow)
QRect ListAt(int high) { return UiLower::Body(List, high); }
QRect SliderAt() { return Slider; }

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips, const UiPrompts& mine, const UiPrompts& game)
{
    const int high = page.high();
    const bool phone = page.onPhone(), low = UiLower::Less(high) > 0;
    const Comb comb(v, phone);
    const QRect list = ListAt(high), mineAt = low ? UiLower::Foot(MineLow, high) : Mine, gameAt = low ? UiLower::Foot(GameLow, high) : Game;
    page.back(UiColours::Shade);
    page.touch("medals.page", UiLower::Body(Window, high));
    const auto piece = [&](const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw) {
        page.piece(r, key, [&](UiPainter& ui) { drawGround(ui, high); draw(ui); });
    };
    piece(Upper, PictureKey("medals.upper") << v.collected << v.rank << v.hints << v.kind, [&](UiPainter& ui) { drawUpper(ui, v); });
    PictureKey cells("medals.cells");
    cells << v.first << v.picked << v.none << phone;
    for (const Cell& c : v.cells) cells << c.medal << c.known << c.picture << c.waits << c.fresh << c.favourite;
    piece(UiLower::Body(Left, high), cells, [&](UiPainter& ui) { drawField(ui, art, comb); });
    PictureKey right("medals.right"), foot("medals.lower");
    right << v.chosen << v.picture << v.name << v.number << v.status << v.dated << v.date;
    for (const QString& line : v.about) right << line;
    (low ? foot : right) << v.mine << mine.key() << game.key();
    (low ? right : foot) << v.says;
    if (!phone) foot << knobAt(v);
    piece(UiLower::Body(Right, high), right, [&](UiPainter& ui) {
        drawGlassSide(ui, art, v);
        if (!low) drawBars(ui, v, mineAt, gameAt, mine, game);
        else ui.text(UiLower::Foot(SaysLow, high), UiLine{{v.says, MedalsColours::Words, true}}, UiType::Note);
    });
    piece(UiLower::Foot(Lower, high), foot, [&](UiPainter& ui) {
        if (low) { drawBars(ui, v, mineAt, gameAt, mine, game); return; }
        if (!phone) drawSlider(ui, v);
        drawSays(ui, v);
    });

    for (int i = 0; i < Kinds; i++) page.touch(QString("medals.kind.%1").arg(i), Pill(i));
    for (int i = 0; i < int(v.cells.size()); i++)
        if (list.contains(comb.medal(i))) page.touch(QString("medals.cell.%1").arg(v.cells[i].medal), comb.medal(i));
    page.touch("medals.mine", mineAt);
    page.touch("medals.game", gameAt);
    if (!phone)
    {
        page.touch("medals.prev", Previous);
        page.touch("medals.slider", Slider);
        page.touch("medals.next", Next);
    }
    page.touch("medals.close", UiLower::Foot(Close, high));
    page.touch("medals.back", UiLower::Foot(Back, high));
    Prompts(page, "medals.tips", low ? P(346) : P(318), P(404), tips);
}
}
