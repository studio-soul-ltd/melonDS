#include "MenuGadgetsLook.h"

namespace GadgetsLook
{
void Frame(UiPainter& ui, int high, QRgb ground, bool close)
{
    const QPoint up(0, UiLower::Less(high));
    ui.window(UiLower::Body(Window, high), UiGround::Flat(ground), UiColours::RowOf(UiState::Plain).line);
    ui.at(Dot).promptBar(UiLower::Foot(Foot, high));
    if (close) ui.part(Close.topLeft() - up + QPoint(10, 10), Dot, "sign.close");
    ui.part(Back.topLeft() - up + QPoint(10, 10), Dot, "sign.back");
}

int Write(UiPainter& ui, QPoint at, int wide, const QString& words, UiInk ink, UiType type, bool theirs)
{
    return ui.text(QRect(at, QSize(wide, UiText::High(type))), UiLine{{words, ink, theirs}}, type);
}

int WriteTo(UiPainter& ui, QPoint right, int wide, const QString& words, UiInk ink, UiType type, bool theirs)
{
    return ui.text(QRect(right - QPoint(wide, 0), QSize(wide, UiText::High(type))), UiLine{{words, ink, theirs}}, type, UiPainter::Right);
}

void Prompts(UiPage& page, const char* key, int left, int right, const UiPrompts& tips)
{
    if (tips.empty()) return;
    const QRect r(left, 987 - UiLower::Less(page.high()), right - left, UiPrompts::High);
    page.piece(r, PictureKey(key) << tips.key(), [&](UiPainter& ui) { tips.draw(ui, r, UiPainter::Right); });
}
}
