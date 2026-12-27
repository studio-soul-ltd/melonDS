#include "CharacterPickerLook.h"

#include <algorithm>

#include "CharacterPicker.h"

// The one that isn't picked is fainter: its name as 60% of the ink lies on a plain card
namespace PickerColours
{
constexpr double Faint = 0.6;
constexpr QRgb Over(QRgb ink, QRgb ground)
{
    auto one = [&](int shift) { return QRgb(Faint * (ink >> shift & 0xFF) + (1 - Faint) * (ground >> shift & 0xFF) + 0.5) << shift; };
    return 0xFF000000 | one(16) | one(8) | one(0);
}
constexpr QRgb Ground = UiColours::CardOf(UiState::Plain, false).top;
constexpr UiInk FaintName = {Over(UiInks::Violet.letter, Ground), Over(UiInks::Violet.shadow, Ground)};
}

namespace
{
// On `high` rows. On fewer the cards are lower and all on them is as large as ever: the two are cut at their legs
QRect CardAt(int who, int high) { return QRect(who ? 978 : 78, BeforeGame::Content, 872, BeforeGame::Foot(high) - BeforeGame::Content); }
QRect RunnerAt(int who, int high)
{
    const QRect card = CardAt(who, high);
    return QRect(card.x() + 544, card.y() + std::max(290, card.height() - 282), 192, 192);   // (under the name)
}

QImage Faint(const QImage& img)
{
    if (img.isNull()) return img;
    QImage out(img.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(0);
    QPainter p(&out);
    p.setOpacity(PickerColours::Faint);
    p.drawImage(0, 0, img);
    return out;
}

void DrawCard(UiPainter& ui, const PickerView& v, int who, int high)
{
    constexpr int Dot = 3, Foot = 738;   // the figure's pixels; where it stands, from the top of a whole card
    const QRect r = CardAt(who, high);
    const bool picked = who == int(v.rosa);
    ui.tabCard(r, 472, 184, picked ? UiState::Picked : UiState::Plain, who ? UiPainter::Stripes::Rosa : UiPainter::Stripes::Nate);
    auto shown = [&](const QImage& img) { return picked ? img : Faint(img); };
    if (v.art && !v.art->whole[who].isNull())
    {
        const QImage figure = shown(v.art->whole[who]);
        const int top = Foot - figure.height() * Dot, rows = (std::min(Foot, r.height() - 8) - top) / Dot;   // (8: the card's edge)
        ui.picture(r.topLeft() + QPoint(who ? 80 : 60, top), Dot, figure, QRect(0, 0, figure.width(), rows));
    }
    ui.text(QRect(r.x() + 440, r.y() + 220, 400, 60), who ? "Rosa" : "Nate", picked ? UiInks::White : PickerColours::FaintName, UiType::Large, UiPainter::Centre);
    if (!picked && v.art && !v.art->standing(who).isNull()) ui.picture(RunnerAt(who, high).topLeft(), 6, shown(v.art->standing(who)));
}
}

void PickerLook::Paint(UiPage& page, const PickerView& v, const UiPrompts& tips)
{
    PictureKey key("picker.page");
    BeforeGame::AddPage(key, v.behind, v.logo);
    key << v.starting;
    for (int who = 0; who < 2; who++) key << (v.art ? v.art->whole[who].cacheKey() : 0) << (v.art ? v.art->standing(who).cacheKey() : 0);
    page.piece(page.all(), key, [&](UiPainter& ui) {
        BeforeGame::Page(ui, page, v.behind, v.logo, "Who are you?");
        for (int who = 0; who < 2; who++) DrawCard(ui, v, who, page.high());
        BeforeGame::Say(ui, page.high(), {"Professor Juniper is about to meet you.", "You can’t change this after you start."});
        BeforeGame::Begin(ui, page.high(), v.starting);
    });
    BeforeGame::Prompts(page, tips);
    // the picked one runs
    const int who = v.rosa;
    if (v.art && !v.art->runs[who].empty())
    {
        const QImage& step = v.art->runs[who][size_t(v.step) % v.art->runs[who].size()];
        page.piece(RunnerAt(who, page.high()), PictureKey("picker.runner") << step.cacheKey(), [&](UiPainter& ui) { ui.picture(RunnerAt(who, page.high()).topLeft(), 6, step); });
    }
    page.touch(CharacterPicker::Nate, CardAt(0, page.high()));
    page.touch(CharacterPicker::Rosa, CardAt(1, page.high()));
    page.touch(CharacterPicker::Start, BeforeGame::Start(page.high()));
}
