#include "BeforeGameLook.h"

#include <algorithm>

namespace
{
constexpr QRect Window(34, 34, 1852, 1012), Logo(78, 54, 280, 62), Question(392, 86, 440, 30), Tips(760, 68, 1090, UiPrompts::High);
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
    p.setClipRegion(QRegion(behind.window.toAlignedRect()) - QRegion(room.toAlignedRect()), Qt::IntersectClip);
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
    Frame(ui, logo, question);
}

void Frame(UiPainter& ui, const QImage& logo, const QString& question)
{
    ui.window(Window, UiGround::Blueprint().seeThrough(0.6), UiColours::RimViolet);
    if (!logo.isNull()) ui.photo(Logo, logo, logo.rect());
    ui.text(Question, question, UiInks::Title, UiType::Note);
    ui.fill(HeadLine, UiColours::Box);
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

void Say(UiPainter& ui, const QStringList& lines)
{
    std::vector<UiLine> all;
    for (const QString& line : lines) all.push_back({{line, UiInks::Soft}});
    SayLines(ui, all);
}

void SayLines(UiPainter& ui, const std::vector<UiLine>& lines)
{
    ui.message(Note, QString(), UiPainter::BoxKind::Slanted);
    const int step = 36, high = 30, top = Note.y() + (Note.height() - high - step * (int(lines.size()) - 1)) / 2;
    for (int i = 0; i < int(lines.size()); i++) ui.text(QRect(Note.x() + 30, top + i * step, Note.width() - 60, high), lines[i], UiType::Note);
}

void Begin(UiPainter& ui, bool pressed)
{
    ui.pill(Start, pressed ? "STARTING…" : "START", pressed ? UiState::Locked : UiState::Picked);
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
