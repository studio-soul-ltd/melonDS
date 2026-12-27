#include "BeforeGameLook.h"

#include <algorithm>
#include <cmath>

// The ground's: the ball's halves, each on the lighter and the darker row, and what lies around it
namespace BackdropColours
{
struct Half { QRgb face[2], line; };
constexpr Half Top = {{0xFF283E68, 0xFF304A7C}, 0xFF26385C}, Low = {{0xFFB25C78, 0xFFC46886}, 0xFF683046};
constexpr QRgb Dark[2] = {0xFF282828, 0xFF101010};
}

namespace
{
constexpr QRect Logo(78, 54, 280, 62), Question(392, 86, 440, 30), Tips(760, 68, 1090, UiPrompts::High);
constexpr QRect HeadLine(78, 132, 1772, 2);

// Where the white line goes: the control's own shape, moved a little each way
const QPoint Beside[] = {{-BeforeGame::Line, 0}, {BeforeGame::Line, 0}, {0, -BeforeGame::Line}, {0, BeforeGame::Line}};
}

namespace BeforeGame
{
QRectF Behind::at(const QRectF& r) const
{
    if (still.isNull() || window.isEmpty()) return QRectF();
    const qreal scale = std::max(window.width() / still.width(), window.height() / still.height());
    return QRectF((r.topLeft() - window.center()) / scale + QRectF(still.rect()).center(), r.size() / scale) & QRectF(still.rect());
}

void Around(QPainter& p, const UiPage& page, const Behind& behind)
{
    const QRectF room = page.toWindow(page.all());
    if (room.contains(behind.window)) return;
    p.save();
    // (up to a window unit in under the page, which covers it: a unit is more than one pixel on a phone, and none may stay bare at its edge)
    p.setClipRegion(QRegion(behind.window.toAlignedRect()) - QRegion(room.adjusted(1, 1, -1, -1).toAlignedRect()), Qt::IntersectClip);
    p.fillRect(behind.window, QColor::fromRgba(UiColours::Black));
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!behind.still.isNull()) p.drawImage(behind.window, behind.still, behind.at(behind.window));
    p.restore();
}

void Page(UiPainter& ui, const UiPage& page, const Behind& behind, const QImage& logo, const QString& question)
{
    const QRect all = page.all();
    ui.fill(all, UiColours::Black);
    if (!behind.still.isNull()) ui.photo(all, behind.still, behind.at(page.toWindow(all)));
    Frame(ui, page.high(), logo, question);
}

void Frame(UiPainter& ui, int high, const QImage& logo, const QString& question)
{
    ui.window(QRect(34, 34, 1852, high - 68), UiGround::Blueprint().seeThrough(0.6), UiColours::RimViolet);
    if (!logo.isNull()) ui.photo(Logo, logo, logo.rect());
    ui.text(Question, question, UiInks::Title, UiType::Note);
    ui.fill(HeadLine, UiColours::Box);
}

void Backdrop(UiPainter& ui, const QRect& all, bool button)
{
    using namespace BackdropColours;
    constexpr int Dot = 4;
    constexpr double Middle = 172, Size = 1.36;                      // the ball's middle, the ground's rows; the game's ball so much larger
    const int wide = (all.width() + Dot - 1) / Dot, first = -((-all.y() + Dot - 1) / Dot), rows = (all.bottom() + Dot) / Dot;
    for (int y = first; y < rows; y++)
    {
        const double dy = y + 0.5 - Middle, band = std::abs(dy) / Size;
        const Half& half = dy < 0 ? Top : Low;
        const int e = y & 1;
        auto colour = [&](int x) {
            const double r = std::hypot(x + 0.5, dy) / Size;
            if (button && r < 29.5) return r < 19 || (r >= 20.5 && r < 23.5) ? Low.face[e] : Dark[e];
            if (r < 107.5) return band > 5 ? half.face[e] : Dark[e];
            if (r < 109) return Dark[e];
            if (r < 113) return band > 10 ? half.line : Dark[e];
            return band >= 10 && band < 14 ? half.line : Dark[e];
        };
        for (int x = 0, end; x < wide; x = end)
        {
            const QRgb c = colour(x);
            for (end = x + 1; end < wide && colour(end) == c; end++) {}
            ui.fill(QRect(all.x() + x * Dot, y * Dot, (end - x) * Dot, Dot), c);
        }
    }
}

void AddPage(PictureKey& key, const Behind& behind, const QImage& logo)
{
    key << behind.still.cacheKey() << behind.window.width() << behind.window.height() << logo.cacheKey();
}

void Prompts(UiPage& page, const UiPrompts& tips)
{
    if (tips.empty()) return;
    page.piece(Tips, PictureKey("before.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips, UiPainter::Right); });
}

void Say(UiPainter& ui, int high, const QStringList& lines)
{
    std::vector<UiLine> all;
    for (const QString& line : lines) all.push_back({{line, UiInks::Soft}});
    SayLines(ui, high, all);
}

void SayLines(UiPainter& ui, int high, const std::vector<UiLine>& lines)
{
    const QRect box = Note(high);
    ui.message(box, QString(), UiPainter::BoxKind::Slanted);
    const int step = 36, line = 30, top = box.y() + (box.height() - line - step * (int(lines.size()) - 1)) / 2;
    for (int i = 0; i < int(lines.size()); i++) ui.text(QRect(box.x() + 30, top + i * step, box.width() - 60, line), lines[i], UiType::Note);
}

void Begin(UiPainter& ui, int high, bool pressed)
{
    ui.pill(Start(high), pressed ? "STARTING…" : "START", pressed ? UiState::Locked : UiState::Picked);
}

void Edged(UiPainter& ui, const QRect& r, const QString& words, UiInk ink, UiType type, UiPainter::Align align, WordEdge edge)
{
    for (int dy = -edge.wide; dy <= edge.below; dy += edge.wide)
        for (int dx = -edge.wide; dx <= edge.wide; dx += edge.wide)
            if (dx || dy) ui.text(r.translated(dx, dy), words, UiInk{edge.colour, 0}, type, align);
    ui.text(r, words, ink, type, align);
}

void PillLine(UiPainter& ui, const QRect& r)
{
    for (const QPoint& by : Beside)
        ui.part(r.translated(by), "pill", {{"edge", UiColours::Box}, {"rim", UiColours::Box}, {"rim_soft", UiColours::Box}, {"face", UiColours::Box}});
}

void CardLine(UiPainter& ui, const QRect& r)
{
    QRegion line;
    for (const QPoint& by : Beside) line += UiShape::Slanted(r.translated(by), 2).region();
    for (const QRect& part : line) ui.fill(part, UiColours::Box);
}
}
