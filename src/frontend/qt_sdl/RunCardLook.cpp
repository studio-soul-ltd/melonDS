// Duotone: the run card and its badge in the new look: what there is to show now, and where it can be tapped
// (RunLook.h paints it; Duotone docs/UI_LOOK_CARDS.md). GPL-3.0, same as melonDS.
#include "RunCard.h"

#include "MenuScreens.h"
#include "RoundMenu.h"
#include "RoundMenuLook.h"
#include "UiPage.h"
#include "UiPrompts.h"

void RunCard::paintLook(QPainter& p, const AppView& v, const RomArt& art)
{
    const bool rosa = host.game().rosa;
    // (in battle the badge stands in the menu button's column, so on its page: a phone's reaches nearer to the edges)
    const bool inColumn = !cardUp() && host.game().scene == GameScene::Battle;
    static_assert(RunLook::BadgeTop >= RoundMenuLook::UnderInBattle);
    UiPage page(p, inColumn ? RoundMenu::room(QSizeF(v.winW, v.winH), v.phone) : MenuStyle::MakeCanvas(v.winW, v.winH, v.phone).room(UiPage::Low), art, rosa, targets, v.keeps());
    if (!cardUp())
    {
        if (badgeShows())
        {
            RunLook::PaintBadge(page, art, effects, badgeWord);
            if (v.keeps()) hits.badge = targets.rect(RunLook::BadgeTarget).toRect();
        }
        if (toastShows())
        {
            p.save();
            p.setOpacity(p.opacity() * toastAlpha);
            const QRectF at = RunLook::PaintToast(page, art, toast.lines());
            p.restore();
            if (v.keeps()) hits.toast = at.toRect();
        }
        return;
    }
    const RunLook::View view{title, note, more, okWord, heads, effects, sections, picked};
    const UiPrompts close([&](int a) { return host.controlHint(a); }, {{{UiButton::A}, QString()}});
    const QRectF card = RunLook::Paint(page, art, view, close, rosa);
    fit = 1;
    nameLines.assign(effects.size(), 1);
    textLines.clear();
    for (int i = 0; i < int(effects.size()); i++) textLines.push_back(RunLook::TextLines(art, view, v.phone, i));
    if (v.keeps()) { hits.ok = targets.rect(RunLook::OkTarget).toRect(); hits.card = card.toRect(); }
}
