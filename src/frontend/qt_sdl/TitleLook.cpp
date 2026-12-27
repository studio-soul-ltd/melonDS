#include "TitleLook.h"

#include "BeforeGameLook.h"
#include "UiPage.h"

namespace
{
// the approved picture's numbers
constexpr QRect Logo(16, 184, 960, 210), Press(248, 448, 528, 90), Start(832, 434, 120, UiPrompts::High), Maker(16, 1028, 576, 44);
constexpr QRect Remixed(800, 960, 1100, 48), Fan(800, 1008, 1100, 62);
constexpr UiPlace LeftFoot{UiPlace::Left, UiPlace::Foot}, RightFoot{UiPlace::Right, UiPlace::Foot};
constexpr QRgb None = 0;
constexpr UiInk Bright = {0xFFFFFFFF, None}, Quiet = {0xFFE4E4E4, None}, Edge = {0xFF000000, None};

// Words with a black edge `n` wide all round, to be read on his ice
void Edged(UiPainter& ui, const QRect& r, const QString& words, UiInk ink, UiType type, int n)
{
    for (int dy = -n; dy <= n; dy += n)
        for (int dx = -n; dx <= n; dx += n)
            if (dx || dy) ui.text(r.translated(dx, dy), words, Edge, type, UiPainter::Right);
    ui.text(r, words, ink, type, UiPainter::Right);
}
}

void TitleLook::Paint(QPainter& p, const QRectF& window, const QRectF& room, const RomArt& art, const TitleView& v, const UiPrompts& start)
{
    if (v.ours)
    {
        p.fillRect(window, QColor::fromRgba(UiColours::Black));
        if (!v.kyurem.isNull())
        {
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(window, v.kyurem, BeforeGame::Behind{v.kyurem, window}.at(window));
            p.restore();
        }
    }
    UiPage page(p, room, art, false);
    page.piece(Logo, PictureKey("title.logo") << v.logo.cacheKey(), [&](UiPainter& ui) { if (!v.logo.isNull()) ui.photo(Logo, v.logo, v.logo.rect()); }, UiPage::Left);
    page.piece(Maker, PictureKey("title.maker"), [](UiPainter& ui) { ui.part(Maker.topLeft(), 4, "title.dev"); }, LeftFoot);
    // (one piece for both: the words' edges reach over each other's rows)
    const QRect remix = Remixed.united(Fan).adjusted(0, -4, 4, 4);
    page.piece(remix, PictureKey("title.remix"), [](UiPainter& ui) {
        // the Credits page's line (MenuCredits.cpp, FanLine), in two
        const QRect line(Fan.x(), Fan.y(), Fan.width(), 32);
        Edged(ui, Remixed, "Remixed by Studio Soul Ltd.", Bright, UiType::Body, 3);
        Edged(ui, line, "A free fan project. Not affiliated with or endorsed by", Quiet, UiType::Note, 2);
        Edged(ui, line.translated(0, 30), QString::fromUtf8("Nintendo, Game Freak, Creatures or The Pokémon Company."), Quiet, UiType::Note, 2);
    }, RightFoot);
    p.save();
    p.setOpacity(p.opacity() * v.pressed);
    page.piece(Press, PictureKey("title.press"), [](UiPainter& ui) { ui.part(Press.topLeft(), 6, "title.press"); }, UiPage::Left);
    if (!start.empty()) page.piece(Start, PictureKey("title.start") << start.key(), [&](UiPainter& ui) { start.draw(ui, Start, UiPainter::Left, true); }, UiPage::Left);
    p.restore();
}
