#include "CameraBarLook.h"

#include <algorithm>
#include <cmath>

namespace CameraBarLook
{
namespace
{
// The approved picture's numbers: a band of 144, on 1080 rows. A narrower one has all of it a size smaller
constexpr int Edge = 9, Line = 3;                 // the edge to the game: black, Duotone's colour, the rim
constexpr int Large = 117, Least = 75;            // the narrowest band for each size: CO-OP's sign fits
constexpr int ClockY = 168, BatteryY = 252, PercentY = 330, CoopY = 690, WithY = 720, ArrowsY = 822, SpeedY = 864, Row = 45;
constexpr UiInk Words = {0xFFD8DCE4, 0xFF101014}, Low = {0xFFFB6141, 0xFF101014};
constexpr QRgb Inside = 0xFF26262A, Bolt = 0xFF61FB61, Arrows = 0xFFFF4A6E;
constexpr QRgb Light = 0xFF61FB61, Word = 0xFFFBFBFB, WordSoft = 0xFF898989;   // CO-OP's, as on the X menu
const std::vector<const char*> BoltRows = {"..##", ".##.", "####", ".##.", "##..", "#..."},
                               ArrowRows = {"#...#...", "##..##..", "###.###.", "########", "###.###.", "##..##..", "#...#..."};

struct Band
{
    int x, wide;     // the design's pixels, without the edge
    bool large;
    QRect row(int y, int high = Row) const { return QRect(x, y, wide, high); }
    int middle(int width) const { return x + (wide - width) / 2; }
};

// The DS menu's own battery: both bars over half, one from there to 20 %, a red one below; a bolt while it charges
void DrawBattery(UiPainter& ui, const Band& b, const CameraBarView& v)
{
    const int k = b.large ? 6 : 4;
    const QPoint at(b.middle(8 * k), BatteryY + 60 - 10 * k);
    ui.part(at, k, v.low() ? "bar.battery.low" : "bar.battery", v.low() ? RomArt::Tones{{"ink", Low.letter}} : RomArt::Tones{});
    if (v.charging)
    {
        ui.fill(QRect(at.x() + k, at.y() + 2 * k, 6 * k, 7 * k), Inside);
        ui.pixels(at + QPoint(2 * k, 5 * k / 2), k, BoltRows, {{'#', Bolt}});
    }
    else if (!v.low() && v.battery <= 50) ui.fill(QRect(at.x() + k, at.y() + 2 * k, 6 * k, 3 * k), Inside);
}

void DrawCoop(UiPainter& ui, const Band& b)
{
    const int k = b.large ? 3 : 2;
    const QPoint at(b.middle(33 * k), CoopY);
    ui.part(at + QPoint(0, k), k, "bar.light", {{"ink", Light}});
    ui.part(at + QPoint(6 * k, 0), k, "bar.coop", {{"ink", Word}, {"soft", WordSoft}});
}
}

std::optional<Place> PlaceOf(QSizeF window, qreal left, qreal right)
{
    if (window.height() >= window.width()) return std::nullopt;
    const qreal wide = std::max(left, right), pixel = std::min(window.width() / PixelCanvas::Wide, window.height() / PixelCanvas::High);
    if (wide < Least * pixel) return std::nullopt;
    return Place{right > left, wide};
}

QRectF Paint(UiPage& page, const CameraBarView& v, const Place& at)
{
    const int wide = int(std::ceil(at.wide / page.unit() - 0.01));
    const UiPlace place = at.right ? UiPage::Right : UiPage::Left;
    const QRect bar(at.right ? PixelCanvas::Wide - wide : 0, page.all().y(), wide, page.all().height());
    const Band b{bar.x() + (at.right ? Edge : 0), wide - Edge, wide >= Large};

    page.piece(bar, PictureKey("camera.bar") << at.right << wide << bar.height(), [&](UiPainter& ui) {
        ui.at(3).fill(bar, UiGround::Charcoal());
        const auto line = [&](int from, int y, int high, QRgb colour) {
            ui.fill(QRect(at.right ? bar.x() + from : bar.x() + wide - from - Line, y, Line, high), colour);
        };
        const int half = bar.height() / 2;
        line(0, bar.y(), bar.height(), UiColours::Black);
        line(Line, bar.y(), half, UiColours::RingBlue);
        line(Line, bar.y() + half, bar.height() - half, UiColours::RingPink);
        line(2 * Line, bar.y(), bar.height(), UiColours::Rim);
    }, place);

    // a line of words in the band's middle; what is too wide for it in smaller letters
    const auto words = [&](int y, const QString& said, UiInk ink) {
        page.piece(b.row(y), PictureKey("camera.words") << at.right << wide << said << ink.letter, [&](UiPainter& ui) {
            const bool fits = b.large && ui.width(said, UiType::Body) <= b.wide;
            ui.text(b.row(y), UiLine{{said, ink, true}}, fits ? UiType::Body : UiType::Note, UiPainter::Centre);
        }, place);
    };
    words(ClockY, v.clock, Words);
    if (v.battery >= 0)
    {
        page.piece(b.row(BatteryY, 60), PictureKey("camera.battery") << at.right << wide << v.charging << v.low() << (v.battery > 50), [&](UiPainter& ui) { DrawBattery(ui, b, v); }, place);
        words(PercentY, QString("%1%").arg(v.battery), v.low() ? Low : Words);
    }
    if (v.coop)
    {
        page.piece(b.row(CoopY, 15), PictureKey("camera.coop") << at.right << wide, [&](UiPainter& ui) { DrawCoop(ui, b); }, place);
        words(WithY, v.with, Words);
    }
    if (!v.speed.isEmpty())
    {
        const int k = b.large ? 4 : 3;
        page.piece(b.row(ArrowsY, 7 * k), PictureKey("camera.arrows") << at.right << wide, [&](UiPainter& ui) {
            ui.pixels(QPoint(b.middle(8 * k), ArrowsY), k, ArrowRows, {{'#', Arrows}});
        }, place);
        words(SpeedY, v.speed, Words);
    }
    return page.toWindow(bar, place);
}
}
