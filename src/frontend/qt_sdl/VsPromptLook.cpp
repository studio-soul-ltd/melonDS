#include "VsPromptLook.h"

#include "UiText.h"

namespace VsPromptLook
{
namespace
{
constexpr QRect Title(284, 54, 1352, 30), First(284, 102, 1352, 60), Second(284, 162, 1352, 60);
}

void Paint(UiPage& page, const RomArt& art, const View& v)
{
    page.piece(Window, PictureKey("vs.window") << v.name << v.level50, [&](UiPainter& ui) {
        ui.mapWindow(Window);
        ui.text(Title, "VS BATTLE", UiInks::FoundHead, UiType::Note);
        // (a long name is cut, never what it wants)
        const QString wants = " wants to battle you!";
        UiLine line = UiText::Fit(art, {{v.name, UiInks::Found, true}}, First.width() - ui.width(wants, UiType::Large), UiType::Large);
        line.push_back({wants, UiInks::Found});
        ui.text(First, line, UiType::Large);
        ui.text(Second, v.level50 ? "Everyone at Lv. 50." : "At your own levels.", UiInks::Found, UiType::Large);
    }, UiPage::Top);
    static constexpr struct { const char* name; const char* words; } Answers[] = {{"vs.accept", "ACCEPT"}, {"vs.decline", "DECLINE"}};
    for (int n = 0; n < 2; n++)
    {
        const bool picked = v.picked == n;
        page.piece(Answer(n), PictureKey(Answers[n].name) << picked, [&](UiPainter& ui) {
            ui.at(4).pill(Answer(n), Answers[n].words, picked ? UiState::Picked : UiState::Plain, UiPainter::Left);
        }, UiPage::Top);
        page.touch(Answers[n].name, Answer(n), UiPage::Top);
    }
}
}
