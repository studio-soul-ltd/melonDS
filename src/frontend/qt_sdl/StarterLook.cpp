#include "StarterLook.h"

#include <algorithm>
#include <cmath>

#include <QLinearGradient>
#include <QPainterPath>

#include "CardParts.h"
#include "MoveButton.h"
#include "UiColours.h"
#include "UiText.h"

// What only this screen has: the bands of a kind's colour, the panels, the window with its tab, the type words
namespace StarterColours
{
struct Band { QRgb edge, inner; };
constexpr Band Bands[] = {{0xFF3CA040, 0xFF2A7A30}, {0xFFE0682A, 0xFFB04A18}, {0xFF3A88E0, 0xFF2A64B0}, {0xFF7A5A50, 0xFF553C36}, {0xFFD8742C, 0xFFA85418}, {0xFFE070B8, 0xFFB04C8C}};   // by Theme
constexpr UiInk Kinds[] = {{0xFF3FA129, 0xFFC6E6BD}, {0xFFE62829, 0xFFF6C4C4}, {0xFF2980EF, 0xFFC0D8F8}, {0xFFC05A18, 0xFFF0D0B8}, {0xFFC05A18, 0xFFF0D0B8}, {0xFFD0489C, 0xFFF6CCE6}};
constexpr UiInk Names[] = {Kinds[0], Kinds[1], Kinds[2], {0xFF8A5A48, 0xFFEAD6CC}, Kinds[4], Kinds[5]};   // in a question
constexpr UiInk Ice = {0xFF22A6CF, 0xFFBDE6F2}, Who = {0xFFA05020, 0xFFE8D0C0}, Head = {0xFF6EA8FF, 0xFFDCE8FF};
constexpr QRgb Black = 0xFF000000, Line = 0xFFFBFBFB, CheckLight = 0xFF26262C, CheckDark = 0xFF1E1E23, Shadow = 0xFF000000;
constexpr QRgb Edge = 0xFF202028, Lit = 0xFF6EA8FF, Under = 0xFFFF7AA8, PaperTop = 0xFFFBFBFB, PaperFoot = 0xFFE4E2EC;
constexpr QRgb Dots = 0xFFD0CCD8, Words = 0xFF484848, BarGround = 0xFFD8D4E0;
}

namespace StarterLook
{
namespace
{
namespace C = StarterColours;

constexpr int Dot = 4, Line = 15;                         // Line: the dialogue's letters, the game's pixels
constexpr int BandHigh = 72, BandLine = 8, PanelFrom = 96, Lean = 70, Rim = 8, Check = 32, AboveMiddle = 90;
constexpr qreal PickedZoom = 13, OtherZoom = 9.1, ShadowLight = 0.5;
constexpr int PanelFrames = 12, OpenFrames = 10, ShutFrames = 8;
constexpr int BoxHigh = 73;                               // the window without its tab, the game's pixels
constexpr int PlateWide = 196, PlateHigh = 35, PlateAcross = 412, PlateDown = 78;
constexpr int GoodStat = 60;                              // from here on a bar is pink
constexpr int HintDown = 55, HintWide = 700;              // a phone's TAP TO CHOOSE, over the picked one

// ---- how the window and its words are laid out: a computer's and a phone's (grid pixels unless said) ----
struct Sizes
{
    int wide, column, tabFrom, tabTo, tab, rise;          // the window's shape, the game's pixels; the three from its right edge
    int foot;                                             // the box's top above the page's foot
    int wordsX, wordsY, wordsStep, words, roleGap;        // words: the letters' size
    int divider, dividerY, dividerHigh, plates, platesY;  // from the window's right edge; from the box's top
    int body, bodyWide, bodyY;                            // bodyY: below the window's top
    int feet, names, types, how, arrow;                   // the evolution, from the body's top
    qreal pictures;
    int abilities, abilityRow, abilityStep, small;        // small: the letters of the abilities and the numbers
    int stats, statRow, statStep, statColumns, statGap, statName, statValue, barY, barHigh, barEdge;
    int answersX, answersY, answerDot, answerGap;         // YES and NO: from the window's right edge, from the box's top
};
constexpr Sizes Computer = {474, 240, 76, 8, 15, 170, 302, 56, 54, 88, 5, 36, 964, 60, 168, 904, 72, 908, 840, 20,
                            208, 216, 288, 181, 240, 1, 332, 394, 50, 3, 492, 554, 47, 2, 40, 150, 44, 7, 18, 3, 474, 214, 4, 12};
constexpr Sizes Phone = {527, 307, 107, 12, 22, 149, 292, 50, 70, 102, 6, 44, 922, 92, 148, 872, 92, 1184, 1140, 14,
                         168, 183, 249, 146, 205, 0.82, 289, 350, 61, 4, 465, 522, 58, 3, 28, 196, 52, 9, 22, 4, 590, 276, 5, 16};

// ---- the panels ----
struct Range { qreal left, right; };
using Ranges = std::array<Range, 3>;
constexpr Ranges Choosing[2][3] = {
    {{{{-80, 1120}, {1144, 1520}, {1544, 2000}}}, {{{-80, 410}, {434, 1490}, {1514, 2000}}}, {{{-80, 380}, {404, 780}, {804, 2000}}}},
    {{{{-90, 1420}, {1444, 1900}, {1924, 2500}}}, {{{-90, 500}, {524, 1816}, {1840, 2500}}}, {{{-90, 480}, {504, 940}, {964, 2500}}}}};
constexpr Ranges Opened[2][3] = {
    {{{{-36, 880}, {904, 1500}, {1524, 2000}}}, {{{-400, -60}, {-36, 880}, {904, 2000}}}, {{{-800, -480}, {-456, -60}, {-36, 880}}}},
    {{{{-60, 1090}, {1114, 1800}, {1824, 2500}}}, {{{-900, -90}, {-60, 1090}, {1114, 2500}}}, {{{-1600, -900}, {-800, -90}, {-60, 1090}}}}};
constexpr qreal StageWide[2] = {1920, 2340};

Range Asked(int i, int picked, bool phone)
{
    const qreal end = StageWide[phone];
    if (i == picked) return {phone ? -60. : -36., end + (phone ? 160 : 80)};
    if (i < picked) return {-900. + 400 * i, -560. + 400 * i};
    return {end + 180 + 400 * (i - picked - 1), end + 480 + 400 * (i - picked - 1)};
}

Moment Rest(const Goal& g, bool phone)
{
    Moment m;
    m.open = g.open ? 1 : 0;
    m.shown = g.picked;
    for (int i = 0; i < 3; i++)
    {
        const bool on = i == g.picked;
        const Range r = g.asking ? Asked(i, g.picked, phone) : (g.open ? Opened : Choosing)[phone][g.picked][i];
        Panel& at = m.panels[i];
        at = {r.left, r.right, on ? PickedZoom : OtherZoom, on ? 1. : 0., 0, 0};
        // (clear of the camera and of the phone's menu button)
        if (phone && on) (g.open ? at.across : at.down) = g.open ? 90 : 8;
        if (phone && !on && i == 0) at.across = 85;
    }
    return m;
}

qreal Part(qint64 since, qint64 now, int frames)
{
    const qreal t = std::clamp(qreal(now - since) * 60 / 1000 / frames, qreal(0), qreal(1));
    return 1 - (1 - t) * (1 - t) * (1 - t);
}
qreal Between(qreal a, qreal b, qreal k) { return a + (b - a) * k; }

struct Scene
{
    QRectF glass;         // the window, in its own units
    qreal unit, across;   // a grid pixel; one of the approved picture's across
    qreal x(qreal at) const { return glass.x() + at * across; }
};

QPolygonF Slanted(const Scene& s, const Panel& at)
{
    const qreal top = s.glass.top() + PanelFrom * s.unit, foot = s.glass.bottom() - PanelFrom * s.unit, lean = Lean * s.unit;
    return QPolygonF({{s.x(at.left) + lean, top}, {s.x(at.right) + lean, top}, {s.x(at.right) - lean, foot}, {s.x(at.left) - lean, foot}});
}

void Bands(QPainter& p, const Scene& s, const C::Band& band)
{
    p.fillRect(s.glass, QColor::fromRgb(C::Black));
    const qreal high = BandHigh * s.unit, line = BandLine * s.unit;
    for (const bool foot : {false, true})
    {
        const QRectF r(s.glass.x(), foot ? s.glass.bottom() - high : s.glass.top(), s.glass.width(), high);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(foot ? 1 : 0, QColor::fromRgb(band.edge));
        g.setColorAt(foot ? 0 : 1, QColor::fromRgb(band.inner));
        p.fillRect(r, g);
        p.fillRect(QRectF(r.x(), foot ? r.top() - line : r.bottom(), r.width(), line), QColor::fromRgb(C::Line));
    }
}

QImage Shade(const QImage& picture)
{
    QImage shade = picture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&shade);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(shade.rect(), QColor::fromRgb(C::Shadow));
    return shade;
}

// It stands with the middle of its still self on the panel's: a loop that leaps has a box far higher than
// that, and centred by the box its feet would be behind the window
void Figure(QPainter& p, const Scene& s, const Panel& at, const QImage& picture, const View::Stance& stance, qreal hop, qreal tilt)
{
    if (picture.isNull()) return;
    const QRect still = stance.still.isEmpty() ? picture.rect() : stance.still, now = stance.now.isEmpty() ? still : stance.now;
    const qreal panel = s.glass.height() / s.unit - 2 * PanelFrom, zoom = std::min(at.zoom, panel / still.height()) * s.unit;
    const QSizeF size = QSizeF(still.size()) * zoom;
    const QPointF middle(s.x((at.left + at.right) / 2) + at.across * s.unit, s.glass.center().y() + (at.down - AboveMiddle) * s.unit);
    p.save();
    // (a leap ends under the panel's border: its head isn't cut off)
    const qreal feet = middle.y() + size.height() / 2, head = feet - (still.bottom() + 1 - now.top()) * zoom;
    const qreal lower = std::max(qreal(0), s.glass.top() + (PanelFrom + Rim) * s.unit - head);
    p.translate(middle.x(), feet + lower - hop * size.height());   // (it turns about its feet)
    p.rotate(tilt);
    const QRectF on(QPointF(-(still.x() + still.width() / 2.) * zoom, -(still.bottom() + 1) * zoom), QSizeF(picture.size()) * zoom);
    if (at.light < 1)
    {
        p.setOpacity(ShadowLight * (1 - at.light));
        p.drawImage(on, Shade(picture));
    }
    p.setOpacity(at.light);
    if (at.light > 0) p.drawImage(on, picture);
    p.restore();
}

void PaintPanels(QPainter& p, const Scene& s, const View& v)
{
    QImage tile(2, 2, QImage::Format_RGB32);
    for (int i = 0; i < 4; i++) tile.setPixel(i % 2, i / 2, i == 0 || i == 3 ? C::CheckLight : C::CheckDark);
    QBrush check(tile);
    check.setTransform(QTransform::fromTranslate(s.glass.x(), s.glass.y() + PanelFrom * s.unit).scale(Check * s.unit, Check * s.unit));
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    Bands(p, s, C::Bands[int(v.mons[v.moment.shown].theme)]);
    for (int i = 0; i < 3; i++)
    {
        const Panel& at = v.moment.panels[i];
        const QPolygonF shape = Slanted(s, at);
        if (!shape.boundingRect().intersects(s.glass)) continue;
        QPainterPath path;
        path.addPolygon(shape);
        path.closeSubpath();
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.fillPath(path, check);
        p.setClipPath(path, Qt::IntersectClip);
        p.setRenderHint(QPainter::Antialiasing, false);
        const bool chosen = i == v.goal.picked;
        Figure(p, s, at, v.pictures[i], v.stances[i], chosen ? v.hop : 0, chosen ? v.tilt : 0);
        p.setRenderHint(QPainter::Antialiasing);
        p.strokePath(path, QPen(QColor::fromRgb(C::Line), 2 * Rim * s.unit, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));   // (its outer half is clipped away)
        p.restore();
    }
    p.restore();
}

// ---- the window ----
// One outline from shut to open: the box, the part that rises at its right, the tab on that. No tab: the box alone
class Outline
{
public:
    static constexpr int Joint = 4;   // the slant between the box and the part that rises, left of that
    Outline(const Sizes& z, int wide, int rise, bool tab) : wide(wide), column(wide - z.column), from(wide - z.tabFrom), to(wide - z.tabTo), tab(tab ? z.tab : 0), rise(rise), box(this->tab + rise), high(box + BoxHigh) {}

    // Its rows from `first` up to `end`
    QImage picture(int first, int end) const
    {
        QImage img(wide, end - first, QImage::Format_ARGB32_Premultiplied);
        img.fill(0);
        for (int y = first; y < end; y++)
        {
            const qreal t = qreal(std::max(0, y - tab)) / (high - tab - 1);
            const auto mix = [t](int a, int b) { return qRound(a + (b - a) * t); };
            const QRgb face = qRgb(mix(qRed(C::PaperTop), qRed(C::PaperFoot)), mix(qGreen(C::PaperTop), qGreen(C::PaperFoot)), mix(qBlue(C::PaperTop), qBlue(C::PaperFoot)));
            QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y - first));
            for (int x = 0; x < wide; x++)
                if (inside(x, y)) row[x] = edge(x, y) ? C::Edge : below(x, y) ? C::Under : above(x, y) ? C::Lit : face;
        }
        return img;
    }

private:
    bool inside(int x, int y) const
    {
        if (x < 0 || y < 0 || x >= wide || y >= high || (wide - 1 - x) + (high - 1 - y) < Cut) return false;
        if (y >= box) return x + (y - box) >= Cut;
        if (y >= tab && x >= column) return rise < Cut || (x - column) + (y - tab) >= Cut;
        if (y < tab && x >= from && x <= to) return (x - from) + y >= 4 && (to - x) + y >= 4;
        const int inner = std::min(Joint, rise);
        if (y >= box - inner && x >= column - inner && x < column) return (column - x) + (box - y) <= inner;
        if (y < tab - 2 || y >= tab) return false;
        return (x < from && (from - x) + (tab - y) <= 2) || (x > to && (x - to) + (tab - y) <= 2);
    }
    bool edge(int x, int y) const
    {
        for (int by = -1; by <= 1; by++)
            for (int bx = -1; bx <= 1; bx++)
                if (!inside(x + bx, y + by)) return true;
        return false;
    }
    bool above(int x, int y) const { return !inside(x, y - 2) || !inside(x - 2, y) || !inside(x - 1, y - 1); }
    bool below(int x, int y) const { return !inside(x, y + 2) || !inside(x + 2, y) || !inside(x + 1, y + 1); }

    static constexpr int Cut = 8;
    const int wide, column, from, to, tab, rise, box, high;
};

// Where things are on this page
struct Places
{
    const Sizes& z;
    int wide;             // the window's, the game's pixels
    int x, right, box;    // its left and right edge; the box's top
};

Places PlacesOn(const UiPage& page)
{
    const Sizes& z = page.onPhone() ? Phone : Computer;
    const QRect all = page.all();
    const int wide = std::min(z.wide, all.width() / Dot), x = page.onPhone() ? all.x() : all.x() + (all.width() - wide * Dot) / 2;
    return {z, wide, x, x + wide * Dot, all.y() + all.height() - z.foot};
}

QRect LineAt(int x, int y, int wide, int scale) { return QRect(x, y, wide, Line * scale); }

// A sentence with the types it names in their colours
UiLine Coloured(const QString& words)
{
    static const std::pair<const char*, UiInk> named[] = {{"Grass", C::Kinds[0]}, {"Fire", C::Kinds[1]}, {"Water", C::Kinds[2]}, {"Ice", C::Ice}};
    UiLine line;
    QString plain;
    const auto flush = [&] { if (!plain.isEmpty()) line.push_back({plain, UiInks::Speech}); plain.clear(); };
    const QStringList all = words.split(' ');
    for (int i = 0; i < all.size(); i++)
    {
        const auto at = std::find_if(std::begin(named), std::end(named), [&](const auto& n) { return all[i] == n.first; });
        if (at != std::end(named)) { flush(); line.push_back({all[i], at->second}); }
        else plain += all[i];
        if (i + 1 < all.size()) plain += ' ';
    }
    flush();
    return line;
}

// A sentence with the Pokémon it names in its colour
UiLine Naming(const QString& words, const Mon& mon)
{
    const int at = words.indexOf(mon.name);
    if (at < 0) return {{words, UiInks::Speech}};
    return {{words.left(at), UiInks::Speech}, {mon.name, C::Names[int(mon.theme)]}, {words.mid(at + mon.name.size()), UiInks::Speech}};
}

void Arrow(UiPainter& ui, QPoint at, bool down) { ui.pixels(at, Dot, down ? std::vector<const char*>{"#####", " ### ", "  #  "} : std::vector<const char*>{"  #  ", " ### ", "#####"}, {{'#', C::Under}}); }

void PaintWords(UiPainter& ui, const Places& at, const View& v)
{
    const Sizes& z = at.z;
    const int x = at.x + z.wordsX, wide = at.right - z.divider - x - 16;
    const UiType type{0, z.words};
    if (v.answer != Answer::None)
    {
        const Mon& asked = v.mons[v.moment.shown];
        const QString one = v.question.join(' ');
        const QStringList lines = ui.width(one, type) <= wide ? QStringList{one} : v.question;
        // (a narrow phone hasn't the room for the longer half: both a size down)
        const bool fit = std::all_of(lines.begin(), lines.end(), [&](const QString& line) { return ui.width(line, type) <= wide; });
        const UiType letters{0, fit ? z.words : z.words - 1};
        for (int i = 0; i < lines.size(); i++) ui.text(LineAt(x, at.box + z.wordsY + i * z.wordsStep, wide, letters.scale), Naming(lines[i], asked), letters);
        return;
    }
    const Mon& mon = v.mons[v.moment.shown];
    ui.text(LineAt(x, at.box + z.wordsY, wide, z.words), UiLine{{"The ", UiInks::Speech}, {mon.kind, C::Kinds[int(mon.theme)]}, {mon.after, UiInks::Speech}}, type);
    const QRect second = LineAt(x, at.box + z.wordsY + z.wordsStep, wide, z.words);
    const int name = ui.text(second, mon.name, UiInks::Speech, type);
    ui.text(second.adjusted(name + z.roleGap - z.words, 0, 0, 0), mon.role, C::Who, type);
}

void PaintMoves(UiPainter& ui, const Places& at, const Mon& mon)
{
    for (int y = 0; y < at.z.dividerHigh; y += 16) ui.fill(QRect(at.right - at.z.divider, at.box + at.z.dividerY + y, 8, std::min(8, at.z.dividerHigh - y)), C::Dots);
    for (int i = 0; i < 4; i++)
    {
        const Move& m = mon.moves[i];
        const QPoint corner(at.right - at.z.plates + PlateAcross * (i % 2), at.box + at.z.platesY + PlateDown * (i / 2));
        const QImage plate = MoveButton::Picture(m.type, MoveButton::Ground::Plain, QSize(PlateWide, PlateHigh));
        ui.picture(corner, 2, plate);
        const QString name = m.name.isEmpty() ? QString("-") : m.name;
        ui.text(QRect(corner, plate.size() * 2).adjusted(28, 0, -28, 0), UiLine{{name, UiInks::White, true}}, UiType{0, name.size() > 13 ? 3 : 4}, UiPainter::Centre);
    }
}

int Heading(UiPainter& ui, int x, int y, int wide, const QString& words)
{
    Arrow(ui, QPoint(x, y + 24), true);
    const int end = x + 32 + ui.text(LineAt(x + 32, y, wide - 32, 4), words, C::Head, UiType::Large) + 20;
    for (int at = end; at < x + wide; at += 16) ui.fill(QRect(at, y + 26, std::min(8, x + wide - at), 4), C::Dots);
    return end;
}

void PaintStages(UiPainter& ui, const Sizes& z, QPoint body, const std::vector<Stage>& stages)
{
    constexpr int Pad = 10, TwoGap = 70, StepWide = 170, SignGap = 6;
    const int count = int(stages.size());
    if (!count) return;
    std::vector<QSize> size;
    std::vector<int> wide;
    int all = 0;
    for (const Stage& s : stages)
    {
        const qreal zoom = s.picture.isNull() ? 1 : std::min(2., 146. / s.picture.height()) * z.pictures;
        size.push_back((QSizeF(s.picture.size()) * zoom).toSize());
        const int signs = int(s.types.size()) * (64 + SignGap) - SignGap;
        wide.push_back(std::max({size.back().width(), ui.width(s.name, UiType::Large), signs}));
        all += wide.back();
    }
    all += StepWide * (count - 1);
    // three stand from edge to edge, two in the middle
    const int spare = std::max(0, z.bodyWide - 2 * Pad - all), gap = count > 2 ? spare / (2 * (count - 1)) : std::min(TwoGap, spare / 2);
    int x = body.x() + Pad + (count > 2 ? 0 : (spare - 2 * gap * (count - 1)) / 2);
    for (int i = 0; i < count; i++)
    {
        const Stage& s = stages[i];
        if (i)
        {
            x += gap;
            const UiType how{0, ui.width(s.how, UiType::Large) > StepWide ? 3 : 4};
            ui.text(LineAt(x, body.y() + z.how + (4 - how.scale) * Line / 2, StepWide, how.scale), s.how, C::Who, how, UiPainter::Centre);
            ui.pixels(QPoint(x + StepWide / 2 - 22, body.y() + z.arrow), Dot, {"       #   ", "       ##  ", "########## ", "###########", "########## ", "       ##  ", "       #   "}, {{'#', C::Words}});
            x += StepWide + gap;
        }
        const int middle = x + wide[i] / 2;
        if (!s.picture.isNull()) ui.photo(QRect(QPoint(middle - size[i].width() / 2, body.y() + z.feet - size[i].height()), size[i]), s.picture, s.picture.rect());
        ui.text(LineAt(x - 20, body.y() + z.names, wide[i] + 40, 4), s.name, UiInks::Speech, UiType::Large, UiPainter::Centre);
        int sign = middle - (int(s.types.size()) * (64 + SignGap) - SignGap) / 2;
        for (const QImage& t : s.types) { ui.picture(QPoint(sign, body.y() + z.types), 2, t); sign += 64 + SignGap; }
        x += wide[i];
    }
}

void PaintAbilities(UiPainter& ui, const Sizes& z, QPoint body, const Mon& mon)
{
    const UiType type{0, z.small};
    const int column = std::max(ui.width(mon.ability.name, type), ui.width(mon.hidden.name, type)) + 30;
    int y = body.y() + z.abilityRow;
    for (const Ability* a : {&mon.ability, &mon.hidden})
    {
        ui.text(LineAt(body.x(), y, column, z.small), a->name, a == &mon.hidden ? C::Who : UiInks::Speech, type);
        ui.text(LineAt(body.x() + column, y, z.bodyWide - column, z.small), Coloured(a->words), type);
        y += z.abilityStep;
    }
}

void PaintStats(UiPainter& ui, const Sizes& z, QPoint body, const std::array<int, 6>& base)
{
    static const char* const names[] = {"HP", "ATTACK", "DEFENSE", "SP. ATK", "SP. DEF", "SPEED"};
    const UiType type{0, z.small};
    const int wide = (z.bodyWide - z.statGap * (z.statColumns - 1)) / z.statColumns;
    for (int i = 0; i < 6; i++)
    {
        const int x = body.x() + (wide + z.statGap) * (i % z.statColumns), y = body.y() + z.statRow + z.statStep * (i / z.statColumns);
        ui.text(LineAt(x, y, z.statName, z.small), names[i], UiInks::Speech, type);
        ui.text(LineAt(x + z.statName - 20, y, z.statValue + 20, z.small), QString::number(base[i]), UiInks::Speech, type, UiPainter::Right);
        const int from = x + z.statName + z.statValue + 12;
        const QRect bar(from, y + 2 * z.small + z.barY, x + wide - from, z.barHigh), in = bar.adjusted(z.barEdge, z.barEdge, -z.barEdge, -z.barEdge);
        ui.fill(bar, C::Words);
        ui.fill(in, C::BarGround);
        ui.fill(QRect(in.topLeft(), QSize(std::min(in.width(), qRound(in.width() * base[i] / 120.)), in.height())), base[i] >= GoodStat ? C::Under : C::Lit);
    }
}

PictureKey& operator<<(PictureKey& key, const Mon& m)
{
    key << m.name << m.role << m.kind << m.after << m.theme << m.ability.name << m.ability.words << m.hidden.name << m.hidden.words;
    for (const Move& move : m.moves) key << move.name << move.type;
    for (const Stage& s : m.stages) { key << s.name << s.how << s.picture.cacheKey(); for (const QImage& t : s.types) key << t.cacheKey(); }
    for (int b : m.base) key << b;
    return key;
}

void PaintBody(UiPage& page, const Places& at, const Mon& mon)
{
    const Sizes& z = at.z;
    const QPoint body(at.right - z.body, at.box - Dot * z.rise + z.bodyY);
    PictureKey key("starter.body");
    key << mon;
    const int rows = (6 + z.statColumns - 1) / z.statColumns, high = z.statRow + z.statStep * (rows - 1) + Line * z.small;
    page.piece(QRect(body.x() - 10, body.y() - 8, z.bodyWide + 20, high + 16), key, [&](UiPainter& ui) {
        Heading(ui, body.x(), body.y(), z.bodyWide, "EVOLUTION");
        PaintStages(ui, z, body, mon.stages);
        Heading(ui, body.x(), body.y() + z.abilities, z.bodyWide, "ABILITY");
        PaintAbilities(ui, z, body, mon);
        Heading(ui, body.x(), body.y() + z.stats, z.bodyWide, "BASE STATS");
        PaintStats(ui, z, body, mon.base);
    });
}

void PaintTab(UiPage& page, const Places& at, int top, bool open, const std::function<KeyBindings::Hint(int)>& hint)
{
    const Sizes& z = at.z;
    const QRect tab(at.right - z.tabFrom * Dot, 0, (z.tabFrom - z.tabTo + 1) * Dot, z.tab * Dot);
    const UiPrompts key = page.onPhone() ? UiPrompts(hint, {}) : UiPrompts(hint, {{{UiButton::Y}, ""}});
    page.piece(tab, PictureKey("starter.tab") << open << key.key(), [&](UiPainter& ui) {
        const UiType type{0, page.onPhone() ? 5 : 4};
        const QString word = open ? "LESS" : "MORE";
        const int gap = 16, keyWide = key.empty() ? 0 : key.width(ui) + gap, wide = keyWide + ui.width(word, type) + gap - type.scale + 20;
        int x = tab.x() + (tab.width() - wide) / 2;
        if (keyWide) key.draw(ui, QRect(x, tab.y() + 6, keyWide, UiPrompts::High));
        x += keyWide;
        x += ui.text(QRect(x, tab.y() + 4, tab.right() - x, tab.height() - 4), word, UiInks::Speech, type) + gap - type.scale;
        Arrow(ui, QPoint(x, tab.y() + tab.height() / 2), open);
    }, UiPage::Middle, QPointF(0, top));
    // (a finger's place reaches above the tab, never down onto the moves)
    const int high = std::max(tab.height(), page.finger());
    page.touch(MoreTarget, QRect(tab.x(), top + tab.height() - high, tab.width(), high));
}

void PaintAnswers(UiPage& page, const Places& at, Answer lit, bool rosa, const std::function<KeyBindings::Hint(int)>& hint)
{
    const Sizes& z = at.z;
    const int dot = z.answerDot;
    QRect r(at.right - z.answersX, at.box - z.answersY, 112 * dot, 24 * dot);
    for (const bool yes : {true, false})
    {
        const bool on = lit == (yes ? Answer::Yes : Answer::No);
        const UiPrompts key = page.onPhone() ? UiPrompts(hint, {}) : UiPrompts(hint, {{{yes ? int(UiButton::A) : int(UiButton::B)}, ""}});
        const QString word = yes ? "YES" : "NO";
        page.piece(r, PictureKey("starter.answer") << yes << on << key.key(), [&](UiPainter& ui) {
            const UiState state = on ? UiState::Picked : UiState::Plain;
            ui.at(dot).pill(r, key.empty() ? word : QString(), state);
            if (key.empty()) return;
            const int x = r.x() + 11 * dot, wide = key.width(ui) + 20;
            key.draw(ui, QRect(x, r.y() + (r.height() - UiPrompts::High) / 2, wide, UiPrompts::High));
            ui.text(r.adjusted(11 * dot + wide, 0, -11 * dot, 0), word, UiInks::Button(state, true), UiType::Large);
        });
        page.touch(yes ? YesTarget : NoTarget, r);
        if (on) CardParts::Cursor(page, "starter.cursor", r, dot, rosa);
        r.translate(0, r.height() + z.answerGap);
    }
}
}

void Motion::aim(const Goal& next, bool onPhone, qint64 now)
{
    if (begun && next == goal && onPhone == phone) return;
    const Moment rest = Rest(next, onPhone);
    if (!begun || onPhone != phone)
    {
        from = rest;
        panelsFrom = windowFrom = now - 1000;   // (long over)
    }
    else
    {
        const Moment here = at(now);
        from.panels = here.panels;
        from.shown = here.shown;
        panelsFrom = now;
        if (next.open != goal.open)
        {
            from.open = here.open;
            windowFrom = now;
        }
    }
    to = rest;
    begun = true;
    phone = onPhone;
    goal = next;
}

Moment Motion::at(qint64 now) const
{
    Moment m = to;
    const qreal k = Part(panelsFrom, now, PanelFrames);
    for (int i = 0; i < 3; i++)
    {
        const Panel &a = from.panels[i], &b = to.panels[i];
        m.panels[i] = {Between(a.left, b.left, k), Between(a.right, b.right, k), Between(a.zoom, b.zoom, k), Between(a.light, b.light, k), Between(a.across, b.across, k), Between(a.down, b.down, k)};
    }
    if (k < 0.5) m.shown = from.shown;
    m.open = Between(from.open, to.open, Part(windowFrom, now, goal.open ? OpenFrames : ShutFrames));
    return m;
}

bool Motion::moving(qint64 now) const { return begun && (now - panelsFrom < PanelFrames * 1000 / 60 || now - windowFrom < (goal.open ? OpenFrames : ShutFrames) * 1000 / 60); }

int Low() { return Dot * (Phone.tab + Phone.rise + BoxHigh) + 1; }

void Paint(QPainter& p, UiPage& page, const View& v, bool rosa, QSizeF glass, const std::function<KeyBindings::Hint(int)>& hint)
{
    const bool phone = page.onPhone();
    const Scene scene{QRectF(QPointF(), glass), page.unit(), glass.width() / StageWide[phone]};
    PaintPanels(p, scene, v);
    const QRectF shown = page.toWindow(page.all());
    const bool choosing = !v.goal.asking;
    if (choosing)
        for (int i = 0; i < 3; i++)
        {
            // the panel's middle strip, on the part of the glass a finger can reach
            const Panel to = Rest(v.goal, phone).panels[i];
            const QRectF at = QRectF(QPointF(scene.x(to.left), glass.height() * 0.1), QPointF(scene.x(to.right), glass.height() * 0.9)).intersected(shown);
            if (at.width() < UiTargets::Least * scene.unit) continue;
            const QPointF corner = (at.topLeft() - shown.topLeft()) / scene.unit;
            page.touch(MonTarget + QString::number(i), QRect(page.all().topLeft() + corner.toPoint(), (at.size() / scene.unit).toSize()));
        }

    const Places at = PlacesOn(page);
    const bool words = v.received.isEmpty(), tab = words && choosing;
    const int rise = tab ? qRound(v.moment.open * at.z.rise) : 0, top = at.box - Dot * ((tab ? at.z.tab : 0) + rise);
    const QRect window(at.x, top, at.wide * Dot, at.box - top + BoxHigh * Dot);
    const QRect box(at.x, at.box, at.wide * Dot, BoxHigh * Dot);
    // (in two pieces: beside the part that rises there is nothing to keep)
    const Outline shape(at.z, at.wide, rise, tab);
    const int over = (at.box - top) / Dot, beside = (at.wide - at.z.column - Outline::Joint) * Dot;
    page.piece(box, PictureKey("starter.box") << at.wide << rise << tab, [&](UiPainter& ui) { ui.picture(box.topLeft(), Dot, shape.picture(over, over + BoxHigh)); });
    if (over) page.piece(QRect(window.topLeft(), box.topRight()).adjusted(beside, 0, 0, -1), PictureKey("starter.raised") << at.wide << rise, [&](UiPainter& ui) { ui.picture(window.topLeft(), Dot, shape.picture(0, over)); });
    page.touch(PaperTarget, window);
    if (!words)
    {
        page.piece(box, PictureKey("starter.received") << v.received, [&](UiPainter& ui) {
            ui.text(LineAt(at.x + at.z.wordsX, at.box + at.z.wordsY, box.width() - 2 * at.z.wordsX, 6), UiLine{{v.received, UiInks::Speech, true}}, UiType::Speech);
            ui.pixels(QPoint(at.right - 84, at.box + BoxHigh * Dot - 60), Dot, {"#########", " ####### ", "  #####  ", "   ###   ", "    #    "}, {{'#', C::Words}});
        });
        return;
    }
    const Mon& mon = v.mons[v.moment.shown];
    PictureKey key("starter.words");
    key << mon << v.answer << v.question.join('\n');
    page.piece(box, key, [&](UiPainter& ui) { PaintWords(ui, at, v); PaintMoves(ui, at, mon); });
    if (tab) PaintTab(page, at, top, v.goal.open, hint);
    if (tab && v.moment.open >= 1) PaintBody(page, at, mon);
    if (v.answer != Answer::None) PaintAnswers(page, at, v.answer, rosa, hint);
    if (phone && choosing)
    {
        const Panel& on = v.moment.panels[v.goal.picked];
        const qreal middle = (scene.x((on.left + on.right) / 2) + on.across * scene.unit - shown.x()) / scene.unit;
        const QRect hintAt(0, page.all().y() + HintDown, HintWide, Line * Dot);
        page.piece(hintAt, PictureKey("starter.hint"), [&](UiPainter& ui) { ui.text(hintAt, "TAP TO CHOOSE", UiInks::White, UiType::Large, UiPainter::Centre); }, UiPage::Middle, QPointF(page.all().x() + middle - HintWide / 2, 0));
    }
}
}
