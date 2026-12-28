#include "VsPromptLook.h"

#include "UiText.h"

// What only this window has: the game's, as it says what was found on the map
namespace VsColours
{
constexpr QRgb Line = 0xFFFBFBFB, Grey = 0xFFC3C3C3, Dark = 0xFF515151, Ground = 0xBF000000;
constexpr UiInk Head = {0xFFFBD338, 0xFF6A5010}, Words = {0xFFFBFBFB, 0xFF717171};
}

namespace VsPromptLook
{
namespace
{
constexpr int Dot = 4;
constexpr QRect Title(284, 54, 1352, 30), First(284, 102, 1352, 60), Second(284, 162, 1352, 60);

// A white line all round; inside it, over and under, two grey rows and a dark one, and a dark line at the sides
void Frame(UiPainter& ui, const QRect& r)
{
    const auto rows = [&](const QRect& in, int high, QRgb colour) {
        ui.fill(QRect(in.x(), in.y(), in.width(), high * Dot), colour);
        ui.fill(QRect(in.x(), in.y() + in.height() - high * Dot, in.width(), high * Dot), colour);
    };
    const auto sides = [&](const QRect& in, QRgb colour) {
        ui.fill(QRect(in.x(), in.y(), Dot, in.height()), colour);
        ui.fill(QRect(in.x() + in.width() - Dot, in.y(), Dot, in.height()), colour);
    };
    const QRect grey = r.adjusted(Dot, Dot, -Dot, -Dot), dark = grey.adjusted(0, 2 * Dot, 0, -2 * Dot);
    ui.fill(dark.adjusted(Dot, Dot, -Dot, -Dot), VsColours::Ground);   // (see-through: nothing lies under it)
    rows(r, 1, VsColours::Line);
    sides(r, VsColours::Line);
    rows(grey, 2, VsColours::Grey);
    rows(dark, 1, VsColours::Dark);
    sides(dark, VsColours::Dark);
}
}

void Paint(UiPage& page, const RomArt& art, const View& v)
{
    page.piece(Window, PictureKey("vs.window") << v.name << v.level50, [&](UiPainter& ui) {
        Frame(ui, Window);
        ui.text(Title, "VS BATTLE", VsColours::Head, UiType::Note);
        // (a long name is cut, never what it wants)
        const QString wants = " wants to battle you!";
        UiLine line = UiText::Fit(art, {{v.name, VsColours::Words, true}}, First.width() - ui.width(wants, UiType::Large), UiType::Large);
        line.push_back({wants, VsColours::Words});
        ui.text(First, line, UiType::Large);
        ui.text(Second, v.level50 ? "Everyone at Lv. 50." : "At your own levels.", VsColours::Words, UiType::Large);
    }, UiPage::Top);
    static constexpr struct { const char* name; const char* words; } Answers[] = {{"vs.accept", "ACCEPT"}, {"vs.decline", "DECLINE"}};
    for (int n = 0; n < 2; n++)
    {
        const bool picked = v.picked == n;
        page.piece(Answer(n), PictureKey(Answers[n].name) << picked, [&](UiPainter& ui) {
            ui.at(Dot).pill(Answer(n), Answers[n].words, picked ? UiState::Picked : UiState::Plain, UiPainter::Left);
        }, UiPage::Top);
        page.touch(Answers[n].name, Answer(n), UiPage::Top);
    }
}
}
