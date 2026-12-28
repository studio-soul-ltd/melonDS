#include "LevelUpLook.h"

#include <algorithm>

#include "UiText.h"

// What only this card has: the bar, the ruled paper, a stat's plate
namespace LevelUpColours
{
constexpr QRgb Rim = 0xFFA8B0B8, BarHigh = 0xFF303030, BarLow = 0xFF202020, Paper = 0xFFD7DFE7, Rule = 0xFFDFE7EF,
               Edge = 0xFFFFFFFF, PlateHigh = 0xFFFBFBFB, PlateLow = 0xFFF0F0F0;
constexpr UiInk Before = {0xFFA8A8A8, 0xFF181818}, Gain = {0xFFE83020, 0xFFF8C0B8}, Same = {0xFFA0A0A0, 0xFFE0E0E0},
                Chip = {0xFFF8F8F8, 0xFF102040};
constexpr QRgb LevelShadow = 0xFF181818;
}

namespace LevelUpLook
{
namespace
{
constexpr int Dot = 3;
constexpr UiType Words = UiType::Body, Little = UiType::Note;

// A place on the card, in the game's pixels from its corner
constexpr QRect On(int x, int y, int w, int h) { return QRect(Card.x() + x * Dot, Card.y() + y * Dot, w * Dot, h * Dot); }
constexpr QRect Inset(const QRect& r, int by) { return r.adjusted(by * Dot, by * Dot, -by * Dot, -by * Dot); }

constexpr int Wide = Card.width() / Dot, High = Card.height() / Dot, BarFoot = 24;
constexpr const char* Labels[6] = {"HP", "ATK", "DEF", "SPA", "SPD", "SPE"};
constexpr QRect Cell(int n) { return On(6 + 93 * (n % 3), 31 + 28 * (n / 3), 87, 24); }

void Halves(UiPainter& ui, const QRect& r, QRgb high, QRgb low)
{
    const int half = r.height() / Dot / 2 * Dot;
    ui.fill(QRect(r.x(), r.y(), r.width(), half), high);
    ui.fill(QRect(r.x(), r.y() + half, r.width(), r.height() - half), low);
}

// What the page tells, at the bar's right end; gives back where it begins
int Chip(UiPainter& ui, const QString& words, const UiColours::Octagon& you)
{
    const int wide = (ui.width(words, Words) + 14 * Dot + Dot - 1) / Dot;
    const QRect r = On(Wide - 7 - wide, 4, wide, 19);
    ui.fill(r, you.layers[0]);
    ui.fill(Inset(r, 1), you.layers[1]);
    Halves(ui, Inset(r, 2), you.layers[2], you.layers[3]);
    ui.text(Inset(r, 2), words, LevelUpColours::Chip, Words, UiPainter::Centre);
    return r.x();
}

void Bar(UiPainter& ui, const View& v, bool rosa)
{
    const UiColours::Stripe you = UiColours::StripeOf(rosa, true);
    Halves(ui, On(2, 2, Wide - 4, 22), LevelUpColours::BarHigh, LevelUpColours::BarLow);
    ui.fill(On(2, 2, Wide - 4, 1), you.light);
    ui.fill(On(2, 3, Wide - 4, 1), you.dark);
    ui.fill(On(2, BarFoot, Wide - 4, 1), UiColours::Black);
    if (!v.icon.isNull()) ui.picture(On(0, -9, 1, 1).topLeft(), Dot, v.icon, QRect(0, 0, 32, 32));

    const int end = Chip(ui, v.totals ? "NEW STATS" : "STAT GAINS", UiColours::OctagonOf(UiState::Picked, rosa));
    const QString from = QString::fromUtf8("Lv. %1 → ").arg(v.from), to = QString::number(v.to);
    const int levels = ui.width(from, Words) + ui.width(to, Words);
    QRect at = On(30, 4, 1, 20);
    at.setWidth(end - at.x() - levels - 4 * Dot);   // (a long name is cut, never its levels)
    at.setX(at.x() + ui.text(at, UiLine{{v.name, UiInks::White, true}}, Words) + 2 * Dot);
    at.setWidth(levels + Dot);
    ui.text(at, UiLine{{from, LevelUpColours::Before}, {to, {you.light, LevelUpColours::LevelShadow}}}, Words);
}

void Stat(UiPainter& ui, int n, const View& v, bool rosa)
{
    const UiColours::Stripe you = UiColours::StripeOf(rosa, true);
    const int gain = v.after[n] - v.before[n];
    const QRect r = Cell(n), in = r.adjusted(7 * Dot, 0, -7 * Dot, 0);
    ui.fill(r, UiColours::Black);
    ui.fill(Inset(r, 1), gain > 0 && !v.totals ? you.light : LevelUpColours::Edge);
    Halves(ui, Inset(r, 2), LevelUpColours::PlateHigh, LevelUpColours::PlateLow);
    ui.fill(QRect(in.x(), r.y() + 10 * Dot, 3 * Dot, 3 * Dot), you.dark);
    ui.text(in.adjusted(6 * Dot, 0, 0, 0), Labels[n], UiInks::Ink, Words);

    const QString gained = (gain < 0 ? "" : "+") + QString::number(gain);
    const UiInk ink = gain > 0 ? LevelUpColours::Gain : LevelUpColours::Same;
    const int wide = ui.text(in, gained, ink, v.totals ? Little : Words, UiPainter::Right);
    if (v.totals) ui.text(in.adjusted(0, 0, -wide - 3 * Dot, 0), QString::number(v.after[n]), UiInks::Ink, Words, UiPainter::Right);
}
}

QRectF Room(QPointF foot, qreal wide, qreal unit)
{
    const qreal u = std::min(unit, wide / Card.width());
    return QRectF(foot - QPointF(Card.x(), Card.y() + Card.height()) * u, QSizeF(PixelCanvas::Wide, PixelCanvas::High) * u);
}

void Paint(UiPage& page, const View& v, bool rosa, QPointF shift)
{
    PictureKey key("levelup");
    key << v.name << v.species << v.from << v.to << v.totals;
    for (int n = 0; n < 6; n++) key << v.before[n] << v.after[n];
    page.piece(Card.adjusted(0, -Over, 0, 0), key, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        ui.fill(Card, UiColours::Black);
        ui.fill(Inset(Card, 1), LevelUpColours::Rim);
        ui.fill(On(2, BarFoot + 1, Wide - 4, High - BarFoot - 3), LevelUpColours::Paper);
        for (int y = BarFoot + 14; y < High - 2; y += 14) ui.fill(On(2, y, Wide - 4, 1), LevelUpColours::Rule);
        Bar(ui, v, rosa);
        for (int n = 0; n < 6; n++) Stat(ui, n, v, rosa);
    }, UiPage::Middle, shift);
}
}
