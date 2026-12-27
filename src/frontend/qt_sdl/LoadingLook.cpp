#include "LoadingLook.h"

#include <cmath>

#include "BeforeGameLook.h"
#include "UiPage.h"

namespace LoadingColours
{
constexpr UiInk Said = {0xFFEBEBEB, 0xFF8A8A8A};
constexpr QRgb Blue = 0xFF6EA8FF, Pink = 0xFFFF7AA8, DotEdge = 0xFF000000;   // the ring's dots
}

namespace
{
using namespace LoadingColours;
// the approved picture's numbers
constexpr QRect Logo(480, 236, 960, 210), Words(240, 904, 1440, 64), Runner(864, 610, 192, 192), RingAt(732, 676, 456, 204);
constexpr QRect RunnerAndRing(732, 610, 456, 270);
constexpr int Dot = 6;                                               // the ring's and the runner's pixels

// Fourteen dots on an oval, blue on the left and pink on the right, fading one after the other. The far half
// lies behind the runner, the near half before them
void Ring(UiPainter& ui, bool front)
{
    constexpr int Dots = 14;
    for (int i = 0; i < Dots; i++)
    {
        const double turn = 2 * M_PI * i / Dots, x = 38 + 33 * std::cos(turn), y = 17 + 12 * std::sin(turn);
        if ((y > 17) != front) continue;
        const double age = double((i + 5) % Dots) / Dots, full = age > 0.3 ? 1 - 0.75 * age : 1;
        const QRgb own = x < 38 ? Blue : Pink;
        auto faded = [&](int v) { return int(v * full + 40 * (1 - full)); };
        const QRgb colour = qRgb(faded(qRed(own)), faded(qGreen(own)), faded(qBlue(own)));
        for (int dy = -3; dy <= 3; dy++)
            for (int dx = -3; dx <= 3; dx++)
                if (const int far = dx * dx + dy * dy; far <= 10)
                    ui.fill(QRect(RingAt.x() + (int(x) + dx) * Dot, RingAt.y() + (int(y) + dy) * Dot, Dot, Dot), far > 5 ? DotEdge : colour);
    }
}

void DrawRunner(UiPainter& ui, const LoadingView& v)
{
    Ring(ui, false);
    if (!v.runs.empty())
    {
        const QImage& step = v.runs[v.step % v.runs.size()];
        ui.picture(QPoint(Runner.center().x() + 1 - step.width() * Dot / 2, Runner.bottom() + 1 - step.height() * Dot), Dot, step);
    }
    Ring(ui, true);
}

void DrawGround(UiPainter& ui, const QRect& all, const LoadingView& v)
{
    BeforeGame::Backdrop(ui, all, true);
    if (!v.logo.isNull()) ui.photo(Logo, v.logo, v.logo.rect());
    ui.text(Words, "Continuing...", Said, UiType::Large, UiPainter::Centre);
}
}

void LoadingLook::Paint(QPainter& p, const QRectF& window, const RomArt& art, const LoadingView& v)
{
    UiPage page(p, window, art, v.rosa);
    const QRect all = page.all();
    const int step = v.runs.empty() ? 0 : v.step % int(v.runs.size());
    const PictureKey ground = PictureKey("loading.ground") << all.width() << all.height() << v.logo.cacheKey();
    if (v.fading)
    {
        page.piece(all, PictureKey(ground) << 1 << step << !v.runs.empty(), [&](UiPainter& ui) { DrawGround(ui, all, v); DrawRunner(ui, v); });
        return;
    }
    page.back(UiColours::Black);
    page.piece(all, ground, [&](UiPainter& ui) { DrawGround(ui, all, v); });
    page.piece(RunnerAndRing, PictureKey("loading.runner") << step << !v.runs.empty(), [&](UiPainter& ui) { DrawRunner(ui, v); });
}
