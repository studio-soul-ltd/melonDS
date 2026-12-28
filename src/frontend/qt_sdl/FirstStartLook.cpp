#include "FirstStartLook.h"

#include <algorithm>
#include <functional>

#include "BeforeGameLook.h"

namespace FirstStartColours
{
constexpr UiInk Said = {0xFFEBEBEB, 0xFF8A8A8A}, Title = {0xFF40A0FF, 0xFF24588C}, Wrong = {0xFFFBD338, 0xFF7A6018}, Failed = {0xFFFF7A6A, 0xFF8A3830};
constexpr QRgb BoxLine = 0xFF696969;
// a row's, picked and not
struct Row { QRgb edge, line, shade, inner, corner, face; };
constexpr Row On = {0xFF088279, 0xFF48FFD0, 0xC8344258, 0xC85A687E, 0xE676868E, 0xC8455469},
              Off = {0xFF696969, 0xFFEFEFEF, 0xC8101010, 0xC8343434, 0xE6525252, 0xC8171717};
// the bar's: its first step and its last
constexpr QRgb Frame = 0xFFEFEFEF, Edge = 0xFF696969, Empty = 0xFF101010, First = 0xFF5696F8, Last = 0xFFF86896;
}

namespace
{
using namespace FirstStartColours;
// the approved pictures' numbers
constexpr int Dot = 4;
constexpr QRect Logo(600, 28, 720, 158), LogoLow(600, 132, 720, 158);          // LogoLow: with the smaller box
constexpr QRect AskBox(240, 208, 1440, 528), Box(240, 352, 1440, 368);
constexpr QRect Choose(240, 764, 1440, 92), Look(240, 860, 1440, 92), Try(240, 752, 1440, 92);
constexpr QRect Tips(760, 986, 916, UiPrompts::High), TryTips(760, 866, 916, UiPrompts::High);
constexpr QRect Bar(288, 608, 1344, 64);
constexpr int Words = 292, WordsWide = 1336, LineHigh = 60;

// `r` in the game's pixels, each in the colour that `colour(x, y)` says; 0: none
void Pixels(UiPainter& ui, const QRect& r, const std::function<QRgb(int, int)>& colour)
{
    const int wide = r.width() / Dot, high = r.height() / Dot;
    for (int y = 0; y < high; y++)
        for (int x = 0, end; x < wide; x = end)
        {
            const QRgb c = colour(x, y);
            for (end = x + 1; end < wide && colour(end, y) == c; end++) {}
            if (c) ui.fill(QRect(r.x() + x * Dot, r.y() + y * Dot, (end - x) * Dot, Dot), c);
        }
}

// After the main menu's Saved Game box: a thin line, its corners round, and grey, darker from row `from` to row `to`
void DrawBox(UiPainter& ui, const QRect& r, int from, int to)
{
    constexpr int Corner[] = {5, 3, 2, 1, 1, 0};
    constexpr int Corners = 5, Soft = 6;                             // rows a corner takes; rows from the one grey to the other
    const int wide = r.width() / Dot, high = r.height() / Dot;
    Pixels(ui, r, [&](int x, int y) -> QRgb {
        const int side = std::min(x, wide - 1 - x), end = std::min(y, high - 1 - y), row = std::min(end, Corners);
        if (side < Corner[row]) return 0;
        if (side == Corner[row] || end == 0 || (end < Corners && side < Corner[row - 1])) return BoxLine;
        const int in = std::clamp(std::min(y - from, to - y) + 3, 0, Soft);   // (the change begins three rows before it)
        const int grey = 26 + 30 * (Soft - in) / Soft;
        return qRgba(grey, grey, grey, 218);
    });
}

// After the main menu's rows: a line between two darker ones, a light corner at the top left and the bottom right
void DrawRow(UiPainter& ui, const QRect& r, const QString& words, bool picked)
{
    const Row& t = picked ? On : Off;
    const int wide = r.width() / Dot, high = r.height() / Dot;
    Pixels(ui, r, [&](int x, int y) {
        const int side = std::min(x, wide - 1 - x), end = std::min(y, high - 1 - y);
        if (side == 0 || end == 0) return t.edge;
        if (side <= 2 || end == 1) return t.line;
        if (side == 3 || end == 2) return t.edge;
        if (side == 4 || end == 3) return t.shade;
        if (x + y - 9 < 6 || wide + high - 11 - x - y < 7) return t.corner;
        return y == 4 || x == wide - 6 ? t.inner : t.face;
    });
    ui.text(QRect(r.x() + 52, r.y() + 20, r.width() - 104, LineHigh), words, Said, UiType::Large);
}

struct Size { UiType type; int step; };   // letters, and from line to line

// `words` from the top of `r`, in the first of `sizes` that they fit in; the last one is cut. They may name a
// file or a folder, so a sign the font lacks isn't our mistake
void Tell(UiPainter& ui, const QRect& r, const QString& words, UiInk ink, const std::vector<Size>& sizes)
{
    for (const Size& s : sizes)
    {
        const QStringList lines = ui.lines(words, r.width(), s.type);
        const int high = UiText::High(s.type), room = (r.height() - high) / s.step + 1;
        if (lines.size() > room && &s != &sizes.back()) continue;
        for (int i = 0; i < std::min(int(lines.size()), room); i++)
        {
            const bool cut = i == room - 1 && lines.size() > room;
            ui.text(QRect(r.x(), r.y() + i * s.step, r.width(), high), UiLine{{cut ? lines[i] + " " + lines[i + 1] : lines[i], ink, true}}, s.type);
        }
        return;
    }
}

void Line(UiPainter& ui, int y, const QString& words, UiInk ink) { ui.text(QRect(Words, y, WordsWide, LineHigh), words, ink, UiType::Large); }

// The folder in one line. Too long, its middle is left out: its start and its end are what tells it from another
void Folder(UiPainter& ui, int y, const QString& folder)
{
    QString shown = folder;
    for (int left = folder.size() - 1; left > 0 && ui.width(shown, UiType::Large) > WordsWide; left--)
        shown = folder.left(left / 2) + QString::fromUtf8("…") + folder.right(left - left / 2);
    ui.text(QRect(Words, y, WordsWide, LineHigh), UiLine{{shown, Title, true}}, UiType::Large);
}

void DrawLogo(UiPainter& ui, const QRect& r, const QImage& logo)
{
    if (!logo.isNull()) ui.photo(r, logo, logo.rect());
    else ui.text(r, "DUOTONE", Said, UiType::Large, UiPainter::Centre);
}

// How far it is: thirty steps from blue to pink, as a whole one is done
constexpr int Steps = 30;
int StepsDone(int progress) { return std::clamp(progress, 0, 100) * Steps / 100; }

void DrawBar(UiPainter& ui, int done)
{
    ui.fill(Bar, Edge);
    ui.fill(Bar.adjusted(4, 4, -4, -4), Frame);
    ui.fill(Bar.adjusted(12, 12, -12, -12), Empty);
    for (int i = 0; i < done; i++)
    {
        auto mix = [&](int a, int b) { return qRound(a + (b - a) * double(i) / (Steps - 1)); };
        auto light = [](int c) { return qRound(c + (255 - c) * 0.28); };
        const int r = mix(qRed(First), qRed(Last)), g = mix(qGreen(First), qGreen(Last)), b = mix(qBlue(First), qBlue(Last));
        const QRect step(Bar.x() + 16 + i * 44, Bar.y() + 16, 40, 32);
        ui.fill(step, qRgb(r, g, b));
        ui.fill(QRect(step.x(), step.y(), step.width(), step.height() / 2), qRgb(light(r), light(g), light(b)));
    }
}

void DrawPage(UiPainter& ui, const FirstStartView& v)
{
    using Page = FirstStartView::Page;
    const bool asks = v.page == Page::Asks;
    DrawLogo(ui, asks ? Logo : LogoLow, v.logo);
    if (asks)
    {
        DrawBox(ui, AskBox, 24, 94);
        Line(ui, 232, QString::fromUtf8("Your Pokémon Black 2 is needed"), Title);
        Line(ui, 324, "Pick the Black 2 (.nds) file you dumped", Said);
        Line(ui, 380, "from your cartridge.", Said);
        Tell(ui, QRect(Words, 448, WordsWide, 140), v.error, Wrong, {{UiType::Large, 56}, {UiType::Body, 42}, {UiType::Note, 30}});
        Line(ui, 600, "Or copy it into this folder, then press Look again:", Said);
        Folder(ui, 656, v.folder);
        DrawRow(ui, Choose, "CHOOSE YOUR BLACK 2 FILE...", !v.onRetry);
        DrawRow(ui, Look, "LOOK AGAIN", v.onRetry);
        return;
    }
    const bool failed = v.page == Page::Failed;
    DrawBox(ui, Box, 24, failed ? 92 : 58);
    Line(ui, 376, failed ? "Something went wrong" : "Setting up Duotone", failed ? Failed : Title);
    if (failed)
    {
        Tell(ui, QRect(Words, 488, WordsWide, 204), v.error, Said, {{UiType::Large, 64}, {UiType::Body, 48}, {UiType::Note, 32}});
        DrawRow(ui, Try, "TRY AGAIN", true);
    }
    else
        Tell(ui, QRect(Words, 488, WordsWide, LineHigh), (v.step.isEmpty() ? "Starting" : v.step) + "...", Said, {{UiType::Large, 64}});
}
}

void FirstStartLook::Paint(QPainter& p, const QRectF& window, const FirstStartView& v, const UiPrompts& tips, UiTargets& targets, bool keep)
{
    using Page = FirstStartView::Page;
    UiPage page(p, window, RomArt::StandIn(), false, targets, keep);
    const QRect all = page.all();
    page.back(UiColours::Black);
    // one piece: the box and the rows let the ground show through
    page.piece(all, PictureKey("first.page") << all.width() << all.height() << int(v.page) << v.step << v.error << v.folder << v.onRetry << v.logo.cacheKey(),
               [&](UiPainter& ui) {
                   BeforeGame::Backdrop(ui, all, false);
                   DrawPage(ui, v);
               });
    if (v.page == Page::Works)
    {
        const int done = StepsDone(v.progress);
        page.piece(Bar, PictureKey("first.bar") << done, [&](UiPainter& ui) { DrawBar(ui, done); });
        return;
    }
    const bool asks = v.page == Page::Asks;
    if (asks) page.touch(FirstStartNames::Choose, Choose);
    page.touch(FirstStartNames::Retry, asks ? Look : Try);
    if (tips.empty()) return;
    const QRect at = asks ? Tips : TryTips;
    page.piece(at, PictureKey("first.tips") << tips.key() << asks, [&](UiPainter& ui) { tips.draw(ui, at, UiPainter::Right); });
}
