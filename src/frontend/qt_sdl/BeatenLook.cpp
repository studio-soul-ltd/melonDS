#include "BeatenLook.h"

#include <cmath>

#include "CardParts.h"

// What only this card has: its night-blue ground with the rays over it, the confetti, the plates' three bars
namespace BeatenColours
{
constexpr QRgb Dim = 0x99000000, RimBlue = 0xFF2868E0, RimPink = 0xFFE03070, Time = 0xFFE0A020, Caught = 0xFF40C060, Badges = 0xFF4080F0;
constexpr int RayRed = 96, RayGreen = 128, RayBlue = 208, RayShine = 51;
constexpr QRgb Confetti[] = {0xFFFFD050, 0xFFFF5A8A, 0xFF3A8CFF, 0xFF40C060, 0xFFF8F8F8};
constexpr UiInk Head = {0xFFF8F8F8, 0xFF181C30}, Title = {0xFF78B8FF, 0xFF181C30}, TitleRosa = {0xFFFF90B0, 0xFF181C30}, Line = {0xFFC8D0E0, 0xFF303030},
                Key = {0xFFA8B0C8, 0xFF303030}, Level = {0xFFD0D8E0, 0xFF303030}, Button = {0xFFF8F8F8, 0xFF102840};
constexpr UiColours::Octagon Plate = {{0xFF000000, 0xFF5A5A66, 0xFF303038, 0xFF24242C}};
UiGround Night() { return {0xFF141A2C, {{8, 0, 0xFF1A2238, false}, {8, 0, 0xFF1A2238, true}}}; }
}

namespace BeatenLook
{
namespace
{
// Everything here is laid out in the game's pixels, `Dot` of the grid's each
constexpr int Dot = 3;
constexpr UiType Words = UiType::Body;
constexpr UiType Sized(int dot) { return {UiType::Body.face, dot}; }
constexpr int Line = 15, TextLine = 14, Closer = (TextLine - Line) * Dot;   // Closer: a paragraph's lines, on the grid
constexpr int Rim = 2, Most = 6;

constexpr QRect Grid(const QRect& r) { return QRect(r.x() * Dot, r.y() * Dot, r.width() * Dot, r.height() * Dot); }

// The rows of the card, from inside its rim. A phone has fewer: the gaps are smaller, nothing else is
struct Rows { int top, high, logo, head, title, line, plates, team, places, box, right, button; };
constexpr Rows Computer = {38, 284, 6, 44, 70, 106, 135, 171, 186, 227, 168, 228};
constexpr Rows Phone = {6, 268, 3, 37, 61, 97, 125, 161, 175, 214, 158, 216};

// Ten degrees of light, ten without, from the middle of the picture on
QImage Rays(QSize size, QPoint middle)
{
    QImage rays(size, QImage::Format_ARGB32_Premultiplied);
    const QRgb light = qPremultiply(qRgba(BeatenColours::RayRed, BeatenColours::RayGreen, BeatenColours::RayBlue, BeatenColours::RayShine));
    for (int y = 0; y < size.height(); y++)
    {
        QRgb* to = reinterpret_cast<QRgb*>(rays.scanLine(y));
        for (int x = 0; x < size.width(); x++)
        {
            const double round = std::atan2(x + 0.5 - middle.x(), middle.y() - y - 0.5) * 180 / 3.14159265358979 + 360;
            to[x] = int(round / 10) % 2 ? 0 : light;
        }
    }
    return rays;
}

// The confetti `tick` pixels into its fall, inside `field`; it keeps clear of the logo and the headline
constexpr QRect Field(6, 6, 482, 94);
void PaintConfetti(UiPainter& ui, QPoint corner, int tick)
{
    constexpr int Pieces = 46, Across = 480, Down = 90;
    qint64 seed = 7;
    const auto next = [&](int of) { seed = seed * 16807 % 2147483647; return int(double(seed) / 2147483647 * of); };
    for (int i = 0; i < Pieces; i++)
    {
        const int x = 6 + next(Across), y = 6 + (next(Down) + tick * (1 + i % 2)) % Down;
        if (x < 270 && (y > 34 || x < 170)) continue;
        ui.fill(Grid(QRect(x, y, i % 3 ? 3 : 2, i % 2 ? 2 : 4)).translated(corner), BeatenColours::Confetti[i % std::size(BeatenColours::Confetti)]);
    }
}
}

void Paint(UiPage& page, const View& v, bool rosa)
{
    page.back(BeatenColours::Dim);
    const Rows& row = page.onPhone() ? Phone : Computer;
    constexpr int Wide = 496, Middle = 388, RightX = 290, RightWide = 196;
    const QRect card = Grid(QRect((640 - Wide) / 2, row.top, Wide, row.high));
    const QPoint corner = card.topLeft() + QPoint(Rim, Rim) * Dot;
    const auto on = [&](int x, int y, int wide, int high) { return Grid(QRect(x, y, wide, high)).translated(corner); };
    const UiInk yours = rosa ? BeatenColours::TitleRosa : BeatenColours::Title;

    PictureKey key("beaten.card");
    key << v.head << v.title << v.line << v.next << v.explore << v.time << v.caught << v.badges << v.team << !v.logo.isNull();
    for (const Mon& m : v.party) key << QString::number(m.icon.cacheKey()) << m.level;
    page.piece(card, key, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        ui.fill(card, UiColours::Black);
        const QRect rim = CardParts::Inset(card, 1, Dot), inside = CardParts::Inset(card, Rim, Dot);
        ui.fill(rim, BeatenColours::RimPink);
        ui.fill(QRect(rim.topLeft(), QSize(card.width() / 2 - Dot, rim.height())), BeatenColours::RimBlue);
        ui.fill(inside, BeatenColours::Night());
        ui.picture(corner, Dot, Rays(inside.size() / Dot, {Middle, 101}));

        if (!v.logo.isNull())
        {
            constexpr int High = 26;
            ui.photo(on(14, row.logo, High * v.logo.width() / v.logo.height(), High), v.logo, v.logo.rect());
        }
        ui.text(on(16, row.head, 256, 5 * Line / Dot + 1), v.head, BeatenColours::Head, Sized(5));
        ui.text(on(16, row.title, 290, 7 * Line / Dot + 1), v.title, yours, Sized(7));
        ui.paragraph(on(16, row.line, 256, 2 * TextLine + 1), v.line, BeatenColours::Line, Words, Closer);

        const auto plate = [&](int n, const QString& what, const QString& value, QRgb bar) {
            const int x = 16 + n * 86;
            CardParts::CutPlate(ui, on(x, row.plates, 82, 35), Dot, 4, BeatenColours::Plate);
            ui.fill(on(x + 6, row.plates + 3, 70, 3), bar);
            ui.text(on(x, row.plates + 5, 82, Line), what, BeatenColours::Key, Words, UiPainter::Centre);
            ui.text(on(x, row.plates + 18, 82, Line), value, UiInks::White, Words, UiPainter::Centre);
        };
        plate(0, "Play time", v.time, BeatenColours::Time);
        plate(1, "Caught", v.caught, BeatenColours::Caught);
        plate(2, "Badges", v.badges, BeatenColours::Badges);

        ui.text(on(16, row.team, 254, Line), v.team, yours, Words);
        for (int i = 0; i < std::min(Most, int(v.party.size())); i++)
        {
            const int x = 16 + i * 43;
            CardParts::CutPlate(ui, on(x, row.places, 39, 38), Dot, 4, BeatenColours::Plate);
            ui.picture(on(x + 3, row.places - 5, 32, 32).topLeft(), Dot, v.party[i].icon);
            ui.text(on(x, row.places + 24, 39, 11), v.party[i].level, BeatenColours::Level, Sized(2), UiPainter::Centre);
        }

        const QRect box = on(16, row.box, 254, 47);
        CardParts::Paper(ui, box, Dot);
        const int lines = int(ui.lines(v.next, 240 * Dot, Words).size());
        ui.paragraph(on(23, row.box + (47 - lines * TextLine) / 2, 240, lines * TextLine + 1), v.next, UiInks::Soft, Words, Closer);

        const QStringList said = ui.lines(v.explore, RightWide * Dot, Words);
        for (int i = 0; i < said.size(); i++) ui.text(on(RightX, row.right + i * TextLine, RightWide, Line), said[i], BeatenColours::Line, Words, UiPainter::Centre);
    });
    page.touch(Card, card);

    const QRect field = Grid(Field).translated(corner);
    page.moves(field);
    page.piece(field, PictureKey("beaten.confetti") << v.tick, [&](UiPainter& ui) { PaintConfetti(ui, corner, v.tick); });

    if (!v.champion.isNull())
    {
        const QSize size = v.champion.size();
        const QRect stands = on(Middle - size.width() / 2, row.right - 8 - size.height(), size.width(), size.height());
        page.piece(stands, PictureKey(Champion), [&](UiPainter& ui) { ui.picture(stands.topLeft(), Dot, v.champion); });
    }

    const QRect button = on(300, row.button, 176, 38);
    page.piece(button, PictureKey(Button) << v.button, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        CardParts::PointedPlate(ui, button, Dot, 8, UiColours::OctagonOf(UiState::Picked, rosa));
        ui.text(button, v.button, BeatenColours::Button, Sized(4), UiPainter::Centre);
    });
    page.touch(Button, button);
    if (!page.onPhone()) CardParts::Cursor(page, "beaten.cursor", button, Dot, rosa);
}
}
