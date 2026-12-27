#include "MenuCardLook.h"

#include <algorithm>
#include <cmath>

using namespace CardLook;
using Side = CardView::Side;

// What isn't the card's own (that has the ROM's colours, by the player's rank)
namespace CardColours
{
constexpr QRgb Ground = 0xFF303030, GroundLine = 0xFF515151, Rim = 0xFF1041C3;
constexpr UiInk Words = {0xFFFBFBFB, 0xFF92AABA}, InBox = {0xFFFBFBFB, 0xFFA2A2AA}, Faint = {0xFFA8A8A8, 0xFF404040}, Gold = {0xFFFBD338, 0xFF6A5010};
constexpr QRgb Mark = 0xFFFBD338, MarkEdge = 0xFFA27938;                   // what can be changed, what is picked
constexpr QRgb Paper = 0xFFEBF3FB, PaperEdge = 0xFF71AAEB, Ink = 0xFF303038;
constexpr UiInk Button = {0xFFE0E0E0, 0xFF505050}, ButtonOff = {0xFF707070, 0xFF282828};
constexpr QRgb PenUp = 0xFF8A8A92, PenDown = 0xFFE02010;
// the badges' page: beside the case, the emblem's ground and its lines, the facts
constexpr QRgb Case = 0xFF303030, Emblem = 0xFF383838, EmblemLine = 0xFF303030, Edge = 0xFF181818, Facts = 0xFF202020;
}
using namespace CardColours;

namespace
{
constexpr int Dot = 4, Wide = 460, Left = 40, BarHigh = 24, High = 250;   // the page is approved at the game's pixels x4, 460 x 250 of them
constexpr int CardX = 6, CardWide = 448;                                  // the card on it
constexpr int LettersIn = 10;                                             // a line's rectangle begins so many grid pixels over its letters' place

// Where things are, in dots
struct Front
{
    int first, step, greeting, greetingHigh, boxTop, boxEnd;
    static constexpr int Rows = 8, Picked[] = {1, 2, 5}, BoxLeft = 300, BoxRight = 440, Right = 284;
};
int CardTop(const Places& at) { return at.low ? 2 : 3; }
int CardHigh(const Places& at) { return at.bar - 2 * CardTop(at); }
Front FrontOf(const Places& at)
{
    if (!at.low) return {36, 16, 172, 34, 16, 164};
    const int first = CardTop(at) + 26, step = std::min(16, (CardHigh(at) - 56) / 8), end = first + 8 * step;
    return {first, step, end + 1, 18, CardTop(at) + 9, end - 4};
}
QRect ListPanel(const Places& at) { return at.low ? QRect(16, CardTop(at) + 9, 222, at.bar - 2 * CardTop(at) - 19) : QRect(16, 15, 222, 195); }
int SignTop(const Places& at) { return at.low ? (at.bar - SignHigh) / 2 : 80; }
constexpr int SignLeft = 246;
int PadTop(const Places& at) { return at.low ? 20 : 30; }
constexpr int PadLeft = 38;

// The game's pixels -> the page's grid
struct Sheet
{
    UiPainter& ui;
    const Places& at;
    QRect rect(int x, int y, int w, int h) const { return QRect(Left + x * Dot, at.top + y * Dot, w * Dot, h * Dot); }
    void fill(int x, int y, int w, int h, QRgb colour) const { ui.fill(rect(x, y, w, h), colour); }
    void frame(int x, int y, int w, int h, QRgb colour) const
    {
        fill(x, y, w, 1, colour);
        fill(x, y + h - 1, w, 1, colour);
        fill(x, y, 1, h, colour);
        fill(x + w - 1, y, 1, h, colour);
    }
    // words whose letters begin at (x, y), or end at x
    void words(int x, int y, const UiLine& line, int right, UiPainter::Align align = UiPainter::Left) const
    {
        const QRect r = rect(x, y, right - x, 15);
        ui.text(r.translated(0, -LettersIn), line, UiType::Large, align);
    }
    void words(int x, int y, const QString& w, UiInk ink, int right = Wide) const { words(x, y, UiLine{{w, ink}}, right); }
    void right(int x, int y, const QString& w, UiInk ink, int from, bool theirs = false) const { words(from, y, UiLine{{w, ink, theirs}}, x, UiPainter::Right); }
    void picture(int x, int y, const QImage& img, const QRect& from = QRect()) const { ui.picture(rect(x, y, 0, 0).topLeft(), Dot, img, from); }
    void part(int x, int y, const char* name) const { ui.part(rect(x, y, 0, 0).topLeft(), Dot, name); }
};

// ---- the card -------------------------------------------------------------------------------------------
// The ROM's card of one rank and the colours on it, each looked up where the game has it: eight steps of its shine, the
// same for what lies on it, the mark before a row, the ball on it (the picture's box has that too), the box's top and foot
struct Card
{
    QImage rom;
    QRgb shine[8], panel[8], mark, ball, boxEdge;
    Card(const RomArt& art, int rank)
    {
        constexpr const char* Names[] = {"card.front.0", "card.front.1", "card.front.2", "card.front.3", "card.front.4", "card.front.5", "card.front.6"};
        constexpr QPoint Shine[] = {{61, 96}, {52, 1}, {43, 1}, {35, 1}, {27, 1}, {18, 1}, {11, 1}, {9, 1}},
                         Panel[] = {{52, 49}, {18, 1}, {11, 1}, {9, 1}, {15, 49}, {227, 121}, {231, 128}, {231, 144}};
        rom = art.part(Names[std::clamp(rank, 0, 6)]);
        const auto at = [&](QPoint p) { return rom.valid(p) ? rom.pixel(p) : QRgb(Rim); };
        for (int i = 0; i < 8; i++) { shine[i] = at(Shine[i]); panel[i] = at(Panel[i]); }
        mark = at({75, 1});
        ball = at({200, 55});
        boxEdge = at({161, 17});
    }
};

// How light the card is at a place of it: the game's bands, 8 a step, at two of its corners
int ShineAt(int x, int y, int w, int h)
{
    const double a = x + y / 2.0, b = (w - x) + (h - y) / 2.0;
    return std::clamp(std::max(int(std::floor((80 - a) / 8)) + 1, int(std::floor((65 - b) / 8)) + 1), 0, 7);
}

// The ball on the card: three rings, its belt cut slantwise
bool OnBall(int x, int y)
{
    constexpr double Slant = -38 * M_PI / 180;
    const double out = std::hypot(x, y), across = std::abs(-x * std::sin(Slant) + y * std::cos(Slant));
    return (out >= 36 && out < 41) || (out >= 90 && out < 95) || (out >= 68 && out < 73 && across > 11) || (out >= 41 && out < 70 && across >= 10 && across < 14);
}

QImage Ground(const Places& at)
{
    QImage img(Wide, at.bar, QImage::Format_ARGB32);
    for (int y = 0; y < at.bar; y++)
        for (int x = 0; x < Wide; x++) img.setPixel(x, y, x % 8 == 0 || y % 8 == 4 ? GroundLine : CardColours::Ground);
    return img;
}

// The card on its ground, nothing on it. The rim is the game's, its sides stretched between the corners
QImage CardAlone(const Card& card, const Places& at, bool ball)
{
    constexpr int Corner = 14, Side = 8;
    QImage img = Ground(at);
    const int top = CardTop(at), high = CardHigh(at), middle = top + high * 121 / 220;
    for (int y = 0; y < high; y++)
        for (int x = 0; x < CardWide; x++)
        {
            const bool corner = (x < Corner || x >= CardWide - Corner) && (y < Corner || y >= high - Corner);
            const bool rim = x < Side || x >= CardWide - Side || y < Side || y >= high - Side;
            const int step = ShineAt(x, y, CardWide, high);
            QRgb colour = ball && step == 0 && OnBall(CardX + x - 176, top + y - middle) ? card.ball : card.shine[step];
            // (inside the first corner the game's front has its title)
            if (rim || (corner && !(x >= Side && y >= Side && x + y >= 20 && x < Corner && y < Corner)))
            {
                const int fromX = x < 124 ? x : x >= CardWide - 124 ? 247 - (CardWide - 1 - x) : 124, fromY = y < 84 ? y : y >= high - 83 ? 167 - (high - 1 - y) : 84;
                colour = card.rom.valid(fromX, fromY) ? card.rom.pixel(fromX, fromY) : colour;
                if (!qAlpha(colour)) continue;
            }
            img.setPixel(CardX + x, top + y, colour);
        }
    return img;
}

// A lighter field on the card, its corners taken off
void Panel(QImage& img, const Card& card, const Places& at, const QRect& r)
{
    for (int y = 0; y < r.height(); y++)
        for (int x = 0; x < r.width(); x++)
            if (!((x == 0 || x == r.width() - 1) && (y == 0 || y == r.height() - 1)))
                img.setPixel(r.x() + x, r.y() + y, card.panel[ShineAt(r.x() + x - CardX, r.y() + y - CardTop(at), CardWide, CardHigh(at))]);
}

void Window(UiPainter& ui, const Places& at) { ui.window(at.window, UiGround::Flat(CardColours::Ground), Rim); }

// ---- the front ------------------------------------------------------------------------------------------
void DrawFront(const Sheet& s, const RomArt& art, const CardView& v)
{
    const Card card(art, v.rank);
    const Front f = FrontOf(s.at);
    QImage img = CardAlone(card, s.at, true);
    const auto row = [&](int k) { return f.first + k * f.step; };
    if (v.changes) for (int k : {1, 2}) Panel(img, card, s.at, QRect(19, row(k) - 1, 273, f.step - 1));
    Panel(img, card, s.at, QRect(19, f.greeting, 421, f.greetingHigh));
    s.picture(0, 0, img);
    s.picture(CardX + 8, CardTop(s.at) + 9, card.rom, QRect(8, 9, 144, 15));   // TRAINER CARD
    for (int k = 0; k < Front::Rows; k++)
    {
        const bool gold = v.changes && (k == 1 || k == 2);
        const int top = row(k) + (gold ? 0 : 3), high = gold ? f.step - 3 : 8;
        s.fill(16, top, 3, high, gold ? MarkEdge : card.mark);
        s.fill(16, top + 1, 3, high - 2, gold ? Mark : card.mark);
        if (v.picked >= 0 && k == Front::Picked[v.picked]) s.frame(19, row(k) - 1, 273, f.step - 1, Mark);
    }
    s.fill(16, f.greeting + 4, 3, f.greetingHigh - 8, card.mark);

    UiLine stars;
    for (int k = 0; k < 5; k++) stars.push_back({"★", k < v.rank ? UiInk{Mark, card.boxEdge} : UiInk{card.mark, card.shine[2]}});
    s.words(216, CardTop(s.at) + 12, stars, Front::BoxLeft);
    const std::pair<const char*, QString> facts[Front::Rows] = {{"NAME", v.name}, {"", v.kind}, {"NATURE", v.nature}, {"POKÉDEX", v.dex}, {"BADGES", v.badges}, {"LEVEL CAP", v.cap}, {"MONEY", v.money}, {"TIME", v.time}};
    for (int k = 0; k < Front::Rows; k++)
    {
        s.words(24, row(k) + 2, facts[k].first, Words, 150);
        s.right(Front::Right, row(k) + 2, facts[k].second, Words, 100, k == 0);
    }
    if (s.at.low) s.words(24, f.greeting + 3, v.greeting.join(' '), Words, 440);
    else for (int k = 0; k < int(v.greeting.size()); k++) s.words(24, f.greeting + 3 + 16 * k, v.greeting[k], Words, 440);

    // the picture's box, darker at its top and foot, and who plays
    const int wide = Front::BoxRight - Front::BoxLeft, high = f.boxEnd - f.boxTop;
    for (int y = 0; y < high; y++)
    {
        const int end = std::min(y, high - 1 - y), in = std::max(0, 2 - end);
        s.fill(Front::BoxLeft + in, f.boxTop + y, wide - 2 * in, 1, end < 6 ? card.boxEdge : card.ball);
    }
    if (v.player.isNull()) return;
    const int shown = std::min(v.player.height(), high - 8);
    s.picture(Front::BoxLeft + (wide - v.player.width()) / 2, f.boxTop + high - shown, v.player, QRect(0, 0, v.player.width(), shown));
}

// ---- the back -------------------------------------------------------------------------------------------
void DrawBack(const Sheet& s, const RomArt& art, const CardView& v)
{
    const Card card(art, v.rank);
    QImage img = CardAlone(card, s.at, false);
    Panel(img, card, s.at, ListPanel(s.at));
    s.picture(0, 0, img);
}

void DrawRows(const Sheet& s, const CardView& v, bool sign)
{
    const QRect panel = ListPanel(s.at);
    constexpr int Step = 16;
    const int first = int(std::floor(v.at)), pushed = qRound((v.at - first) * Step * Dot), end = panel.x() + panel.width() - 16;
    for (int k = 0; k <= s.at.rows && first + k < int(v.facts.size()); k++)
    {
        const auto& [label, value] = v.facts[first + k];
        const QRect r = s.rect(22, panel.y() + 4 + Step * k, end - 22, 15).translated(0, -LettersIn - pushed);
        s.ui.text(r, UiLine{{label, Words}}, UiType::Large);
        s.ui.text(r, UiLine{{value, Words}}, UiType::Large, UiPainter::Right);
    }
    if (sign) return;   // (a phone's own stands there)
    s.ui.moreArrow(s.rect(229, panel.y() + 4, 0, 0).topLeft(), false, v.at > 0.01);
    s.ui.moreArrow(s.rect(229, panel.y() + panel.height() - 11, 0, 0).topLeft(), true, v.at + s.at.rows < int(v.facts.size()) - 0.01);
}

void DrawPaper(const Sheet& s, const CardView& v, QRect r, int scale)
{
    s.fill(r.x() - 1, r.y() - 1, r.width() + 2, r.height() + 2, PaperEdge);
    s.fill(r.x(), r.y(), r.width(), r.height(), Paper);
    if (!v.signature.isNull() && v.columns > 0) s.ui.picture(s.rect(r.x(), r.y(), 0, 0).topLeft(), scale, v.signature, QRect(0, 0, std::min(v.columns, SignWide), SignHigh));
}

// ---- the badges ----------------------------------------------------------------------------------------
// The game's case on its rows: all of them, or on a low page without the empty ones, the pictures less high and
// their ends behind the badges: the leader's box needs three lines of letters
struct CaseRows
{
    struct Strip { int from, high, at; };
    std::vector<Strip> strips;
    int end, bandFrom;   // where the case ends; the gold band over it begins at this row of the game's
    explicit CaseRows(bool low)
    {
        constexpr int All[][2] = {{7, 163}}, Fewer[][2] = {{12, 73}, {79, 82}, {88, 92}, {95, 158}, {161, 163}};
        bandFrom = low ? 2 : 0;
        end = 7 - bandFrom;
        const auto add = [&](const int (&r)[2]) { strips.push_back({r[0], r[1] - r[0], end}); end += r[1] - r[0]; };
        if (low) for (const auto& r : Fewer) add(r);
        else add(All[0]);
    }
    // where a row of the game's stands
    int at(int row) const
    {
        for (const Strip& s : strips)
            if (row < s.from + s.high) return s.at + std::max(0, row - s.from);
        return end;
    }
};
constexpr int CaseWide = 256, Face = 32, BandFoot = 4;

void DrawCase(const Sheet& s, const RomArt& art, const CardView& v)
{
    const CaseRows rows(s.at.low);
    const QImage lit = art.part("card.case"), dim = art.part("card.case.dim");
    const int foot = s.at.bar - BandFoot;
    s.fill(0, 0, CaseWide, s.at.bar, Case);
    for (const CaseRows::Strip& r : rows.strips)
        for (int k = 0; k < 8; k++) s.picture(k * Face, r.at, v.earned >> k & 1 ? lit : dim, QRect(k * Face, r.from, Face, r.high));
    constexpr const char* Badges[] = {"badge.0", "badge.1", "badge.2", "badge.3", "badge.4", "badge.5", "badge.6", "badge.7"};
    for (int k = 0; k < 8; k++)
        if (v.earned >> k & 1) s.part(k * Face, rows.at(96), Badges[k]);
    s.frame(v.badge * Face, rows.at(13), Face, rows.at(80) + 1 - rows.at(13), Mark);
    s.frame(v.badge * Face + 1, rows.at(90), Face - 3, rows.at(157) + 3 - rows.at(90), Mark);

    // whose they are: the game's box, as high as there is room
    const QImage box = art.part("card.leader");
    const int top = rows.end + 1, high = foot - top - (s.at.low ? 0 : 2);
    QImage shown(CaseWide, high, QImage::Format_ARGB32);
    shown.fill(0);
    for (int y = 0; y < high; y++)
        for (int x = 0; x < CaseWide; x++)
        {
            const QPoint from(x < 4 || x > 251 ? x : 245, y < 14 ? y : y > high - 11 ? 87 - (high - 1 - y) : 16);
            if (box.valid(from)) shown.setPixel(x, y, box.pixel(from));
        }
    s.picture(0, top, shown);
    const int first = top + (s.at.low ? 7 : 8), motto = first + (s.at.low ? 13 : 16), step = s.at.low ? 13 : 14;
    s.words(9, first, v.gym, InBox, 200);
    s.right(246, first, v.leader, InBox, 180);
    for (int k = 0; k < int(v.motto.size()); k++) s.words(9, motto + step * k, v.motto[k], InBox, 250);
}

void DrawBadge(const Sheet& s, const RomArt& art, const CardView& v)
{
    constexpr int From = CaseWide + 1, FactStep = 14;
    const CaseRows rows(s.at.low);
    const int top = 7 - rows.bandFrom, foot = s.at.bar - BandFoot, end = s.at.low ? foot - 4 * FactStep - 3 : 163, high = end - top;
    s.fill(CaseWide, top, 1, foot - top, Edge);
    // the ground of the game's upper screen with its emblem, the badge and its leader before it
    s.fill(From, top, Wide - From, high, Emblem);
    for (int x = From; x < Wide; x++) if (x % 8 == 5) s.fill(x, top, 1, high, EmblemLine);
    for (int y = top; y < end; y++) if (y % 8 == 0) s.fill(From, y, Wide - From, 1, EmblemLine);
    const QImage emblem = art.part("card.emblem");
    const int cut = std::max(0, (emblem.height() + 10 - high) / 2);   // (a low page shows its middle)
    s.picture(From + 36, top + std::max(0, (high - emblem.height()) / 2 + 5), emblem, QRect(0, cut, emblem.width(), std::min(emblem.height() - cut, high)));
    constexpr const char* Badges[] = {"badge.0", "badge.1", "badge.2", "badge.3", "badge.4", "badge.5", "badge.6", "badge.7"};
    constexpr const char* Models[] = {"badge.big.0", "badge.big.1", "badge.big.2", "badge.big.3", "badge.big.4", "badge.big.5", "badge.big.6", "badge.big.7"};
    if (v.earned >> v.badge & 1)
    {
        // the game's own 3D badge at 3/4 of its size there; none to be had: the case's small one, twice its size
        const bool model = art.has(Models[v.badge]);
        const int dot = s.at.low ? 3 : Dot;
        s.ui.icon(s.rect(From + 52, top + high / 2, 0, 0).topLeft(), model ? dot : 2 * dot, art.part((model ? Models : Badges)[v.badge]));
    }
    if (!v.figure.isNull())
    {
        const int wide = v.figure.width(), middle = std::min(From + 156, Wide - 6 - wide / 2);
        s.ui.standing(s.rect(middle, std::min(end - 4, top + high / 2 + 39), 0, 0).topLeft(), Dot, v.figure);
    }
    s.fill(From, end, Wide - From, foot - end, Facts);
    s.fill(From, end, Wide - From, 1, Edge);
    const auto row = [&](int k) { return end + 3 + FactStep * k; };
    const bool his = v.earned >> v.badge & 1;
    s.words(264, row(0), v.badgeName, his ? Gold : Faint, 410);
    s.right(452, row(0), v.badges, InBox, 400);
    const std::pair<const char*, QString> facts[] = {{"Received", v.received}, {"Level cap", v.badgeCap}, {"Traded Pokémon obey", v.obey}};
    for (int k = 0; k < 3; k++)
    {
        s.words(264, row(k + 1), facts[k].first, Faint, 400);
        s.right(452, row(k + 1), facts[k].second, InBox, 340);
    }
}

// The gold bands over all of the page and under it, as wide as the page
void DrawBands(const Sheet& s, const RomArt& art)
{
    const CaseRows rows(s.at.low);
    const QImage lit = art.part("card.case");
    if (!lit.valid(CaseWide - 1, 167)) return;
    QImage band(Wide, 7 - rows.bandFrom + BandFoot, QImage::Format_ARGB32);
    const int over = 7 - rows.bandFrom;
    for (int y = 0; y < band.height(); y++)
        for (int x = 0; x < Wide; x++) band.setPixel(x, y, lit.pixel(x * CaseWide / Wide, y < over ? y + rows.bandFrom : 164 + y - over));
    s.picture(0, 0, band, QRect(0, 0, Wide, over));
    s.picture(0, s.at.bar - BandFoot, band, QRect(0, over, Wide, BandFoot));
}

// ---- the signature being drawn --------------------------------------------------------------------------
QRect ButtonAt(const Places& at, int k) { return QRect(122 + 75 * k, at.low ? (PadTop(at) + 2 * SignHigh + 1 + at.bar) / 2 - 10 : 178, 66, 20); }

void DrawSign(const Sheet& s, const RomArt& art, const CardView& v)
{
    const Card card(art, v.rank);
    const int head = s.at.low ? 18 : 20;
    QImage img(Wide, s.at.bar, QImage::Format_ARGB32);
    for (int y = 0; y < s.at.bar; y++)
        for (int x = 0; x < Wide; x++) img.setPixel(x, y, (y < head ? card.panel : card.shine)[ShineAt(x, y, Wide, s.at.bar)]);
    s.picture(0, 0, img);
    s.words(14, s.at.low ? 4 : 6, "Draw your signature.", Words);
    constexpr const char* Names[] = {"UNDO", "CLEAR", "SAVE"};
    for (int k = 0; k < 3; k++)
    {
        const QRect r = ButtonAt(s.at, k);
        s.picture(r.x(), r.y(), art.part("card.button", r.size()));
        s.words(r.x(), r.y() + 5, UiLine{{Names[k], k == 2 ? Gold : k == 0 && !v.undo ? ButtonOff : CardColours::Button}}, r.x() + r.width(), UiPainter::Centre);
        if (v.button == k) s.frame(r.x() - 2, r.y() - 2, r.width() + 4, r.height() + 4, Mark);
    }
}

void DrawPad(const Sheet& s, const CardView& v)
{
    DrawPaper(s, v, QRect(PadLeft, PadTop(s.at), 2 * SignWide, 2 * SignHigh), 2 * Dot);
    if (!v.cursor) return;
    // the controller's pen: what it would draw or rub out, in a frame, two of the signature's pixels away from it
    const int from = v.eraser ? -4 : -2, wide = v.eraser ? 9 : 6;
    const QRect all(PadLeft, PadTop(s.at), 2 * SignWide, 2 * SignHigh);
    const QRect r = QRect(all.x() + 2 * (v.pen.x() + from), all.y() + 2 * (v.pen.y() + from), 2 * wide, 2 * wide);
    const QRgb colour = v.down ? PenDown : PenUp;
    for (const QRect& side : {QRect(r.x(), r.y(), r.width(), 1), QRect(r.x(), r.bottom(), r.width(), 1), QRect(r.x(), r.y(), 1, r.height()), QRect(r.right(), r.y(), 1, r.height())})
        if (const QRect in = side & all; !in.isEmpty()) s.fill(in.x(), in.y(), in.width(), in.height(), colour);
}

// ---- the command bar -------------------------------------------------------------------------------------
// What stands on it, from the left: the ROM's sign, the name it is tapped by, where its picture begins, the target (grid pixels)
struct Tool { const char* part; const char* name; int x, from, wide; };
std::vector<Tool> ToolsOf(const CardView& v)
{
    constexpr int One = 100;
    switch (v.side)
    {
    case Side::Front: return {{"card.sign.badges", "card.badges", 6, 58, One}, {"card.sign.flip", "card.flip", 38, 194, 252}};
    case Side::Back: return {{"card.sign.play", "card.play", 6, 58, One}, {"card.sign.pencil", "card.sign", 34, 174, One}, {"card.sign.flip", "card.flip", 62, 290, 252}};
    case Side::Badges: return {{"card.sign.card", "card.card", 6, 58, One}};
    case Side::Sign: break;
    }
    return {{"card.sign.play", "card.play", 6, 58, One}, {"card.sign.pencil", "card.pen", 34, 174, One}, {"card.sign.eraser", "card.eraser", 62, 286, One}};
}
int ToolsEnd(const CardView& v)
{
    const Tool last = ToolsOf(v).back();
    return last.from + last.wide + 24;
}
constexpr int CloseLeft = 1662;
QRect BarPart(const Places& at, int x, int wide) { return QRect(x, at.top + at.bar * Dot + 4, wide, 88); }

void DrawBar(const Sheet& s, const CardView& v)
{
    UiPainter ui = s.ui.at(Dot);
    const int top = s.at.bar;
    ui.promptBar(s.rect(0, top, Wide, BarHigh));
    for (const Tool& tool : ToolsOf(v))
    {
        s.part(tool.x, top, tool.part);
        const bool held = v.side == Side::Sign && QLatin1String(tool.name) == QLatin1String(v.eraser ? "card.eraser" : "card.pen");
        if (held) s.fill(tool.x - 1, top + 22, 25, 2, Mark);   // the tool in hand
        if (v.side == Side::Sign && v.button >= 0 && QLatin1String(Buttons[v.button]) == QLatin1String(tool.name)) s.frame(tool.x - 1, top, 25, BarHigh, Mark);
    }
    ui.text(QRect(ToolsEnd(v), s.at.top + top * Dot + 22, CloseLeft - 20 - ToolsEnd(v), 60), v.said, UiInks::Tab(false), UiType::Large);
    s.ui.part(QPoint(1684, s.at.top + top * Dot + 16), Dot, "sign.close");
    s.ui.part(QPoint(1780, s.at.top + top * Dot + 16), Dot, "sign.back");
}
}

CardLook::Places::Places(int high) : low(high < PixelCanvas::High)
{
    // (in eights: the window's middle and the game's pixels stay whole)
    const int less = (PixelCanvas::High - high) / 8 * 8, out = std::min(28, less / 2);
    window = QRect(34, 34 - out, 1852, 1012 - less + 2 * out);
    top = window.y() + 6;
    bar = High - (less - 2 * out) / Dot - BarHigh;
    rows = (ListPanel(*this).height() - 3) / 16;
}
QRect CardLook::Places::list() const
{
    const QRect r = ListPanel(*this);
    return QRect(Left + r.x() * Dot, top + (r.y() + 2) * Dot, r.width() * Dot, (16 * rows + 1) * Dot);
}
QRect CardLook::Places::pad() const { return QRect(Left + PadLeft * Dot, top + PadTop(*this) * Dot, 2 * SignWide * Dot, 2 * SignHigh * Dot); }

QImage CardLook::Signature(const unsigned char* bits)
{
    QImage img(SignWide, SignHigh, QImage::Format_ARGB32);
    for (int y = 0; y < SignHigh; y++)
        for (int x = 0; x < SignWide; x++) img.setPixel(x, y, bits[y * SignWide + x] ? Ink : 0);
    return img;
}

void CardLook::Paint(UiPage& page, const RomArt& art, const CardView& v, const UiPrompts& tips)
{
    const Places at(page.high());
    const auto rect = [&](int x, int y, int w, int h) { return QRect(Left + x * Dot, at.top + y * Dot, w * Dot, h * Dot); };
    const QRect inside(at.window.x(), at.window.y(), at.window.width(), at.top + at.bar * Dot - at.window.y());
    page.back(UiColours::Shade);
    page.touch("card.window", at.window);
    const auto sheet = [&](UiPainter& ui, const std::function<void(const Sheet&)>& draw) {
        Window(ui, at);
        UiPainter big = ui.at(Dot);
        draw({big, at});
    };
    if (v.side == Side::Front)
    {
        PictureKey key("card.front");
        key << v.rank << v.name << v.kind << v.nature << v.dex << v.badges << v.cap << v.money << v.time << v.changes << v.picked << v.greeting.join('\n') << v.player.cacheKey();
        page.piece(inside, key, [&](UiPainter& ui) { sheet(ui, [&](const Sheet& s) { DrawFront(s, art, v); }); });
        page.touch("card.face", rect(CardX, CardTop(at), CardWide, CardHigh(at)));
        const Front f = FrontOf(at);
        // (each with half of the row on its other side: a finger is surer of them)
        const int half = f.step / 2;
        if (v.changes)
        {
            page.touch("card.kind", rect(16, f.first + f.step - 1 - half, 276, f.step + half));
            page.touch("card.nature", rect(16, f.first + 2 * f.step - 1, 276, f.step + half));
        }
        page.touch("card.cap", rect(16, f.first + Front::Picked[2] * f.step - 1 - half, 276, f.step + 2 * half));
    }
    else if (v.side == Side::Back)
    {
        page.piece(inside, PictureKey("card.back") << v.rank, [&](UiPainter& ui) { sheet(ui, [&](const Sheet& s) { DrawBack(s, art, v); }); });
        const UiScroll::Length length{qreal(v.facts.size()), qreal(at.rows), v.at};
        const bool sign = UiScroll::shows(page, length);
        PictureKey key("card.rows");
        for (const auto& [label, value] : v.facts) key << label << value;
        page.piece(at.list(), key << v.at << sign, [&](UiPainter& ui) { UiPainter big = ui.at(Dot); DrawRows({big, at}, v, sign); });
        const QRect paper = rect(SignLeft - 1, SignTop(at) - 1, SignWide + 2, SignHigh + 2);
        page.piece(paper, PictureKey("card.paper") << v.signature.cacheKey() << v.columns, [&](UiPainter& ui) { UiPainter big = ui.at(Dot); DrawPaper({big, at}, v, QRect(SignLeft, SignTop(at), SignWide, SignHigh), Dot); });
        page.touch("card.face", rect(CardX, CardTop(at), CardWide, CardHigh(at)));
    }
    else if (v.side == Side::Badges)
    {
        const int split = Left + CaseWide * Dot;
        const QRect left(inside.x(), inside.y(), split - inside.x(), inside.height()), right(split, inside.y(), inside.x() + inside.width() - split, inside.height());
        page.piece(left, PictureKey("card.case") << v.earned << v.badge << v.gym << v.leader << v.motto.join('\n'),
                   [&](UiPainter& ui) { sheet(ui, [&](const Sheet& s) { DrawCase(s, art, v); DrawBands(s, art); }); });
        page.piece(right, PictureKey("card.badge") << v.earned << v.badge << v.badgeName << v.badges << v.received << v.badgeCap << v.obey << v.figure.cacheKey(),
                   [&](UiPainter& ui) { sheet(ui, [&](const Sheet& s) { DrawBadge(s, art, v); DrawBands(s, art); }); });
        const CaseRows rows(at.low);
        for (int k = 0; k < 8; k++) page.touch(QString("card.badge.%1").arg(k), rect(k * Face, rows.at(13), Face, rows.end - rows.at(13)));
    }
    else
    {
        page.piece(inside, PictureKey("card.sign") << v.rank << v.undo << v.button, [&](UiPainter& ui) { sheet(ui, [&](const Sheet& s) { DrawSign(s, art, v); }); });
        page.piece(at.pad().adjusted(-Dot, -Dot, Dot, Dot), PictureKey("card.pad") << v.signature.cacheKey() << v.columns << v.cursor << v.down << v.eraser << v.pen.x() << v.pen.y(),
                   [&](UiPainter& ui) { UiPainter big = ui.at(Dot); DrawPad({big, at}, v); });
        page.touch("card.pad", at.pad());
        for (int k = 0; k < 3; k++)
        {
            const QRect r = ButtonAt(at, k);
            page.touch(Buttons[k], rect(r.x(), r.y(), r.width(), r.height()));
        }
    }

    const QRect foot(at.window.x(), inside.y() + inside.height(), at.window.width(), at.window.height() - inside.height());
    page.piece(foot, PictureKey("card.bar") << v.side << v.eraser << v.button << v.said, [&](UiPainter& ui) { sheet(ui, [&](const Sheet& s) { DrawBar(s, v); }); });
    if (v.said.isEmpty() && !tips.empty())
    {
        const QRect r(ToolsEnd(v), at.top + at.bar * Dot + 24, CloseLeft - 10 - ToolsEnd(v), UiPrompts::High);
        page.piece(r, PictureKey("card.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, r); });
    }
    for (const Tool& tool : ToolsOf(v)) page.touch(tool.name, BarPart(at, tool.from, tool.wide));
    page.touch("card.close", BarPart(at, CloseLeft, 88));
    page.touch("card.back", BarPart(at, 1754, 128));
}
