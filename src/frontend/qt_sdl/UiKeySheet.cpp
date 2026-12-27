#include "UiKeySheet.h"

#include "TouchControls.h"

bool UiKeySheet::wanted() const { return TouchControls::PhoneLayout() || host.padInUse(); }

void UiKeySheet::open(const RomArt& art, std::function<bool()> owner, Field field)
{
    still = std::move(owner);
    keys.open(art, std::move(field));
}

void UiKeySheet::close()
{
    still = nullptr;
    keys.close();
}

// (over a page: in that page's own room, worked out for the picture this paint is for)
void UiKeySheet::paint(QPainter& p, const AppView& v)
{
    const std::optional<UiRoom>& over = keys.what().over;
    const UiRoom room = !v.phone ? UiRoom(QRectF(0, 0, v.winW, v.winH))
                      : over ? UiRoom::Phone(TouchControls::ContentArea(v.winW, v.winH), over->low)
                             : UiRoom::Phone(TouchControls::ContentArea(v.winW, v.winH, 0));
    keys.paint(p, room, QSizeF(v.winW, v.winH), v.game.rosa, v.keeps());
}
