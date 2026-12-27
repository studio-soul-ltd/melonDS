#include "OpeningLook.h"

#include <algorithm>

#include "BeforeGameLook.h"

namespace OpeningColours
{
constexpr UiInk Bright = {0xFFFFFFFF, 0};
constexpr QRgb Veil = qRgba(10, 12, 20, 97), Edge = 0xFF101018;
}

namespace
{
using namespace OpeningColours;
// the approved pictures' numbers
constexpr QRect Presents(0, 494, 1920, 90), Based(0, 464, 1920, 90), Small(0, 572, 1920, 44), Logo(480, 60, 960, 210);
constexpr QRect Box(12, 776, 1896, 292), Said(64, 820, 1792, 90), Tips(40, 706, 1100, UiPrompts::High);
constexpr QRect SkipTip(780, 1006, 1100, UiPrompts::High), SkipAt(1576, 964, 296, 76);
constexpr QPoint AnswersEnd(1892, 772);
constexpr QSize Answer(432, 96), Tag(168, 64);
constexpr UiPlace Corner{UiPlace::Right, UiPlace::Foot};
// where the name stands under a figure, of its picture's height: its feet, and the ring's front below them
constexpr qreal FeetDown = 0.90, RingFront = 0.155;

// What stands in the picture behind the page, in the design's coordinates
QRectF OnGrid(const UiPage& page, const QRectF& window)
{
    const QPointF from = page.toWindow(QRect(0, 0, 1, 1)).topLeft();
    return QRectF((window.topLeft() - from) / page.unit(), window.size() / page.unit());
}

void DrawCard(UiPage& page, const Opening::Card& card, const QImage& logo)
{
    page.back(Veil);
    if (card.kind == Opening::CardKind::Logo && !logo.isNull())
    {
        page.piece(Logo, PictureKey("opening.logo") << logo.cacheKey(), [&](UiPainter& ui) { ui.photo(Logo, logo, logo.rect()); }, UiPage::Top);
        return;
    }
    const QRect line = card.small.isEmpty() ? Presents : Based;
    // (its edge reaches over the rectangle)
    page.piece((card.small.isEmpty() ? line : line | Small).adjusted(0, -4, 0, 8), PictureKey("opening.card") << card.line << card.small, [&](UiPainter& ui) {
        BeforeGame::Edged(ui, line, card.line, Bright, UiType::Speech, UiPainter::Centre, {Edge, 4, 8});
        if (!card.small.isEmpty()) BeforeGame::Edged(ui, Small, card.small, Bright, UiType::Body, UiPainter::Centre, {Edge, 3, 6});
    });
}

// The chosen one's name, under the feet of `figure` (the design's coordinates). It walks with them once they are picked
void DrawTag(UiPage& page, const OpeningShown& v, const QRectF& figure)
{
    const QPoint at(qRound(figure.center().x()) - Tag.width() / 2, qRound(figure.top() + figure.height() * (FeetDown + RingFront)) + 6);
    const bool walks = v.says == OpeningShown::Says::Nothing;
    const QRect r(walks ? QPoint() : at, Tag);   // (walking, one picture that is moved)
    page.piece(r, PictureKey("opening.tag") << v.name, [&](UiPainter& ui) {
        ui.pill(r, QString(), UiState::Picked);
        ui.text(r.adjusted(0, 10, 0, -10), v.name, UiInks::White, UiType::Body, UiPainter::Centre);
    }, UiPage::Middle, walks ? QPointF(at) : QPointF());
}

void DrawAnswers(UiPage& page, bool yes)
{
    const std::vector<QRect> at = UiPainter::Stack(AnswersEnd, 2, Answer);
    page.piece(at[0] | at[1], PictureKey("opening.answers") << yes, [&](UiPainter& ui) {
        UiPainter large = ui.at(4);
        large.pill(at[0], "YES", yes ? UiState::Picked : UiState::Plain, UiPainter::Left);
        large.pill(at[1], "NO", yes ? UiState::Plain : UiState::Picked, UiPainter::Left);
    }, UiPage::Foot);
    page.touch(OpeningNames::Yes, at[0], UiPage::Foot);
    page.touch(OpeningNames::No, at[1], UiPage::Foot);
}

void DrawSkip(UiPage& page)
{
    page.piece(SkipAt, PictureKey("opening.skip"), [](UiPainter& ui) {
        ui.pill(SkipAt, QString(), UiState::Plain);
        ui.text(SkipAt.adjusted(0, 16, 0, -16), "SKIP", UiInks::White, UiType::Body, UiPainter::Centre);
    }, Corner);
    page.touch(OpeningNames::Skip, SkipAt, Corner);
}
}

void OpeningLook::Paint(QPainter& p, const QRectF& room, const RomArt& art, const OpeningShown& v, const UiPrompts& tips, UiTargets& targets, bool keep)
{
    using Says = OpeningShown::Says;
    UiPage page(p, room, art, v.chosen == Opening::Role::Girl, targets, keep);
    for (const Opening::Card& card : v.cards)
    {
        if (card.opacity <= 0) continue;
        p.save();
        p.setOpacity(p.opacity() * card.opacity);
        DrawCard(page, card, v.logo);
        p.restore();
    }
    for (const OpeningShown::Figure& f : v.figures)
    {
        const QRectF at = OnGrid(page, f.at);
        // (while one is asked about the question has the name)
        if (f.who == v.chosen && v.says != Says::Ask) DrawTag(page, v, at);
        if (v.says != Says::Nothing) page.touch(f.who == Opening::Role::Girl ? OpeningNames::Girl : OpeningNames::Boy, at.toRect());
    }
    if (v.says != Says::Nothing)
    {
        const QString words = v.says == Says::Pick ? QString("Pick your character.") : QString("Play as %1?").arg(v.name);
        page.piece(Box, PictureKey("opening.says") << words, [&](UiPainter& ui) {
            ui.at(4).speech(Box);
            ui.text(Said, words, UiInks::Speech, UiType::Speech);
        }, UiPage::Foot);
        if (v.says == Says::Ask) DrawAnswers(page, v.yes);
    }
    if (v.skip) DrawSkip(page);
    if (tips.empty()) return;
    const bool choice = v.says != Says::Nothing;
    const QRect at = choice ? Tips : SkipTip;
    page.piece(at, PictureKey("opening.tips") << tips.key() << choice, [&](UiPainter& ui) { tips.draw(ui, at, choice ? UiPainter::Left : UiPainter::Right, true); },
               choice ? UiPage::Foot : Corner);
}
