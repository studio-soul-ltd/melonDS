#include "TouchControlsLook.h"

#include <algorithm>
#include <cmath>

#include "UiPage.h"
#include "UiShape.h"

namespace TouchControlsColours
{
// A button's edge, its ring, its upper and its lower half; how much of the halves hides what is behind
struct Tones { QRgb ring, top, foot; int body = 255, line = 255; };
constexpr Tones SeeThrough = {0xFFCBCBD3, 0xFF303841, 0xFF202830, 120}, Solid = {0xFFCBCBD3, 0xFF303841, 0xFF202830, 235},
                Nate = {0xFFA8D8FF, 0xFF20599A, 0xFF184276}, Rosa = {0xFFFFB8C8, 0xFFBA305C, 0xFF8E2044},
                Lit = {0xFFFBD338, 0xFF8A6010, 0xFF6A4808},                      // fast forward, while it is on
                Knob = {0xFFFBFBFB, 0xFF5A6474, 0xFF3E4856}, KnobAtRest = {0xFFCBCBD3, 0xFF303841, 0xFF202830, 80, 130};
constexpr int EdgeSolid = 230;                                                   // the black edge's alpha
constexpr QRgb MenuBlue = 0xFF61AAFB, MenuPink = 0xFFFB71A2;                     // the ring of the X that opens our menu
constexpr UiInk Words = {0xFFFBFBFB, 0xFF000000};
constexpr QRgb White = 0xFFFBFBFB, Forward = 0xFFFF6A86;                         // the D-pad's arrows; fast forward's
constexpr QRgb StickArrow = 0xFFA0A4B0, RunRing = 0xFF969AA6;                    // on the stick's base
// the stick at rest: dashes, light with a dark edge, over a breath of the body's colour
constexpr QRgb GhostLine = 0xBEFBFBFB, GhostEdge = 0x78000000, GhostBody = 0x2D202830, GhostArrow = 0x96FBFBFB;
}

namespace
{
using namespace TouchControlsColours;
using Key = TouchControlsView::Key;
constexpr int Dot = 4;                       // grid pixels per pixel of the art
constexpr int PadSize = 81, PadArm = 29, KnobSize = 37;   // the approved sizes, the art's pixels
constexpr std::array<QPoint, 4> Way = {QPoint(0, -1), QPoint(0, 1), QPoint(-1, 0), QPoint(1, 0)};   // by IronStick::Dir

// What is on a button and what it is cut from. nudge, raise: its words from the middle, grid pixels
struct Face { const char* words; int size; int left, right; bool round; int nudge, raise; };
constexpr Face FaceOf(Key k)
{
    switch (k)
    {
    case Key::L: return {"L", 5, 0, 9, false, -12, 3};
    case Key::R: return {"R", 5, 9, 0, false, 12, 3};
    case Key::FastForward: return {"", 0, 6, 6, false, 0, 0};
    case Key::TouchScreen: return {"TOUCH SCREEN", 3, 6, 6, false, 0, 1};
    case Key::Select: return {"SELECT", 3, 6, 6, false, 0, 1};
    case Key::Start: return {"START", 3, 6, 6, false, 0, 1};
    case Key::X: return {"X", 5, 0, 0, true, 0, 3};
    case Key::A: return {"A", 5, 0, 0, true, 0, 3};
    case Key::B: return {"B", 6, 0, 0, true, 0, 2};
    case Key::Y: return {"Y", 5, 0, 0, true, 0, 3};
    }
    return {"", 0, 0, 0, true, 0, 0};
}

constexpr QRgb Faint(QRgb colour, int alpha) { return (colour & 0xFFFFFFu) | (QRgb(alpha) << 24); }

QImage Empty(QSize dots)
{
    QImage img(dots, QImage::Format_ARGB32);
    img.fill(0);
    return img;
}

void Put(QImage& img, int x, int y, QRgb colour)
{
    if (img.valid(x, y)) img.setPixel(x, y, colour);
}

// A shape with its edge, its ring and its two halves, in the art's pixels. menu: the ring from blue to pink
QImage Plate(const UiShape& edge, const Tones& t, bool menu = false)
{
    const int wide = edge.wide(), high = edge.high();
    QImage img = Empty({wide, high});
    auto each = [](const UiShape& s, auto&& colour) {
        for (int y = 0; y < s.high(); y++)
            for (int x = s.rows[y].from; x <= s.rows[y].to; x++) colour(x, y);
    };
    const UiShape ring = edge.smaller(), body = ring.smaller();
    each(edge, [&](int x, int y) { img.setPixel(x, y, Faint(UiColours::Black, std::min(EdgeSolid, t.line))); });
    each(ring, [&](int x, int y) {
        const double across = double(x + y) / (wide + high - 2);
        auto between = [&](int from, int to) { return int(from * (1 - across) + to * across); };
        const QRgb both = qRgb(between(qRed(MenuBlue), qRed(MenuPink)), between(qGreen(MenuBlue), qGreen(MenuPink)), between(qBlue(MenuBlue), qBlue(MenuPink)));
        img.setPixel(x, y, Faint(menu ? both : t.ring, t.line));
    });
    each(body, [&](int x, int y) { img.setPixel(x, y, Faint(2 * y < high ? t.top : t.foot, t.body)); });
    return img;
}

// An arrow `n` pixels long, its point outwards; `middle`: of the picture, `out`: from there to one before its foot
void Arrow(QImage& img, int middle, int out, QPoint way, int n, QRgb colour)
{
    for (int row = 0; row < n; row++)
        for (int side = -row; side <= row; side++)
        {
            const int far = out + n - 1 - row;
            Put(img, middle + way.x() * far + (way.x() ? 0 : side), middle + way.y() * far + (way.y() ? 0 : side), colour);
        }
}

int Part(int size, int of, int whole) { return qRound(double(size) * of / whole); }

QImage PadPicture(int n, const Tones& rest, const Tones& on, const std::array<bool, 4>& held)
{
    const int arm = Part(n, PadArm, PadSize) | 1, from = (n - arm) / 2, long_ = from - 4;   // (n is odd)
    QImage img = Plate(UiShape::Cross(QRect(0, 0, n, n), 1, arm), rest);
    const QRect lit[4] = {{from + 3, 4, arm - 6, long_}, {from + 3, from + arm, arm - 6, long_}, {4, from + 3, long_, arm - 6}, {from + arm, from + 3, long_, arm - 6}};
    for (int d = 0; d < 4; d++)
        for (int y = lit[d].top(); held[d] && y <= lit[d].bottom(); y++)
            for (int x = lit[d].left(); x <= lit[d].right(); x++) Put(img, x, y, 2 * (y - lit[d].top()) < lit[d].height() ? on.top : on.foot);
    for (const QPoint& way : Way) Arrow(img, n / 2, Part(n, 28, PadSize), way, 6, White);
    return img;
}

// The stick's base: where running starts is a ring of dashes, a whole one while running
QImage BasePicture(int n, const Tones& rest, QRgb lit, int toward, bool run, int runRing)
{
    QImage img = Plate(UiShape::Round(QRect(0, 0, n, n), 1), rest);
    const UiShape out = UiShape::Round(QRect(0, 0, runRing, runRing), 1), in = out.smaller();
    const int at = (n - runRing) / 2;
    for (int y = 0; y < runRing; y++)
        for (int x = out.rows[y].from; x <= out.rows[y].to; x++)
            if ((x < in.rows[y].from || x > in.rows[y].to) && (run || (x / 3 + y / 3) % 2 == 0)) Put(img, at + x, at + y, run ? lit : RunRing);
    for (int d = 0; d < 4; d++) Arrow(img, n / 2, Part(n, 27, PadSize), Way[d], 5, d == toward ? lit : StickArrow);
    return img;
}

QImage GhostPicture(int n)
{
    QImage img = Empty({n, n});
    const UiShape edge = UiShape::Round(QRect(0, 0, n, n), 1), ring = edge.smaller(), body = ring.smaller();
    auto in = [](const UiShape& s, int x, int y) { return x >= s.rows[y].from && x <= s.rows[y].to; };
    for (int y = 0; y < n; y++)
        for (int x = edge.rows[y].from; x <= edge.rows[y].to; x++)
        {
            if (in(body, x, y)) img.setPixel(x, y, GhostBody);
            else if ((x / 4 + y / 4) % 2 == 0) img.setPixel(x, y, in(ring, x, y) ? GhostLine : GhostEdge);
        }
    for (const QPoint& way : Way) Arrow(img, n / 2, Part(n, 27, PadSize), way, 5, GhostArrow);
    return img;
}

void DrawButton(UiPainter& ui, const QRect& r, const Face& face, const Tones& t, bool menu, QRgb arrows)
{
    const QRect dots(0, 0, r.width() / Dot, r.height() / Dot);
    ui.picture(r.topLeft(), Dot, Plate(face.round ? UiShape::Round(dots, 1) : UiShape::Pointed(dots, 1, face.left, face.right), t, menu));
    if (!face.size)   // fast forward: two arrows
    {
        static const std::vector<const char*> rows = {".#...#...", ".##..##..", ".###.###.", ".########", ".###.###.", ".##..##..", ".#...#..."};
        ui.pixels(r.topLeft() + QPoint((r.width() - 9 * Dot) / 2, (r.height() - 7 * Dot) / 2), Dot, rows, {{'#', arrows}});
        return;
    }
    // a capital, ten rows high with two empty ones over it, stands in the middle, `raise` higher
    const UiType type{0, face.size};
    const int top = (r.height() - 10 * face.size) / 2 - face.raise - 2 * face.size;
    ui.text(QRect(r.x() + face.nudge, r.y() + top, r.width(), UiText::High(type)), face.words, Words, type, UiPainter::Centre);
}

// From the window to the grid
struct Places
{
    const UiPage& page;
    const QRect all = page.all();
    const QPointF corner = page.toWindow(all).topLeft();
    const qreal unit = page.unit();

    int dots(qreal wide) const { return std::max(8, qRound(wide / unit / Dot)); }
    // so many of the art's pixels round the middle of `at`; on every second grid pixel, as the approved pictures
    QRect round(const QRectF& at, QSize dots) const
    {
        const QPointF middle = (at.center() - corner) / unit + QPointF(all.topLeft());
        return QRect(2 * qRound((middle.x() - dots.width() * Dot / 2.0) / 2), 2 * qRound((middle.y() - dots.height() * Dot / 2.0) / 2), dots.width() * Dot, dots.height() * Dot);
    }
};
}

void TouchControlsLook::Paint(QPainter& p, const QRectF& window, const RomArt& art, const TouchControlsView& v)
{
    UiPage page(p, window, art, v.rosa);
    const Places places{page};
    const Tones& rest = v.solid ? Solid : SeeThrough;
    const Tones& yours = v.rosa ? Rosa : Nate;

    if (v.pad)
    {
        const int n = places.dots(v.pad->at.width()) | 1;
        const QRect r = places.round(v.pad->at, {n, n});
        const std::array<bool, 4>& held = v.pad->held;
        page.piece(r, PictureKey("touch.pad") << n << v.solid << held[0] << held[1] << held[2] << held[3],
                   [&](UiPainter& ui) { ui.picture(r.topLeft(), Dot, PadPicture(n, rest, yours, held)); });
    }
    if (v.stick)
    {
        const TouchControlsView::Stick& s = *v.stick;
        const int n = places.dots(s.home.width()) | 1, knob = Part(n, KnobSize, PadSize) | 1, runRing = std::clamp(qRound(n * s.runAt), 9, n - 4) | 1;
        const QRect base = places.round(s.home, {n, n}), top = places.round(s.home, {knob, knob});
        const bool ghost = s.ghost && !s.held;
        const int toward = s.held ? s.toward : int(IronStick::None);
        const bool run = s.held && s.run;
        const QPointF moved = s.held ? s.moved / places.unit : QPointF(), pushed = s.held ? s.knob / places.unit : QPointF();
        page.piece(base, PictureKey("touch.base") << n << ghost << v.solid << toward << run << runRing,
                   [&](UiPainter& ui) { ui.picture(base.topLeft(), Dot, ghost ? GhostPicture(n) : BasePicture(n, rest, yours.ring, toward, run, runRing)); }, UiPage::Middle, moved);
        page.piece(top, PictureKey("touch.knob") << knob << ghost,
                   [&](UiPainter& ui) { ui.picture(top.topLeft(), Dot, Plate(UiShape::Round(QRect(0, 0, knob, knob), 1), ghost ? KnobAtRest : Knob)); }, UiPage::Middle, moved + pushed);
    }
    for (const TouchControlsView::Button& b : v.buttons)
    {
        const Face face = FaceOf(b.key);
        const int wide = places.dots(b.at.width()), high = face.round ? wide : places.dots(b.at.height());
        const QRect r = places.round(b.at, {wide, high});
        const bool lit = b.key == Key::FastForward && v.fastForward, menu = b.key == Key::X && v.menuX && !b.held;
        page.piece(r, PictureKey("touch.button") << b.key << wide << high << v.solid << b.held << lit << menu,
                   [&](UiPainter& ui) { DrawButton(ui, r, face, lit ? Lit : b.held ? yours : rest, menu, lit || b.held ? White : Forward); });
    }
}
