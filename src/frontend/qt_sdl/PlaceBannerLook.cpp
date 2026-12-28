// Duotone: the place banners in the new look: what there is to tell now, and how far it has faded in
// (PlaceLook.h paints it; Duotone docs/UI_LOOK_BUILD.md). GPL-3.0, same as melonDS.
#include "PlaceBanner.h"

#include <QElapsedTimer>

#include "MenuScreens.h"
#include "PlaceBannerParts.h"
#include "PlaceLook.h"
#include "UiLook.h"

bool PlaceBanner::dungeonTitleUp() const
{
    return on && ((cur.valid && cur.kind == KDungeon) || held.zone >= 0 || awaited > 0) && UiLook::For(UiLook::Screen::Places, phone);
}

void PlaceBanner::paintLook(QPainter& p, int winW, int winH, const RomArt& art)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone);
    UiPage page(p, c.room(UiPage::Low), art, rosa);
    const PlaceLook::Sky sky{cur.season, cur.weather ? WeatherWord(cur.weather) : QString()};
    const qreal e = elapsed();
    QElapsedTimer time;
    time.start();
    if (cur.valid && cur.kind == KDungeon)
    {
        PlaceLook::Dungeon v{cur.name, DungeonAccent(cur.zone) == Duo::Pink, sky, cur.levels, cur.fresh, {}};
        if (!cur.partner.isEmpty()) v.partner = cur.partner + " is here";
        p.setOpacity(EaseOut(e / CardIn) * (1 - Clamp01((e - CardOutAt) / CardOut)));
        bandRect = PlaceLook::PaintDungeon(page, v, rosa).band;
        notePaint(PaintedDungeon, time.nsecsElapsed() / 1e6);
    }
    else if (cur.valid)
    {
        const bool sea = SeaRoute(cur.name);
        PlaceLook::Place v{cur.name, sea ? QString("Sea route") : cur.kindWord, sea ? PlaceLook::Tone::Sea : cur.kind == KTown ? PlaceLook::Tone::Town : PlaceLook::Tone::Land, sky, cur.fresh, {}};
        if (cur.kinds > 0 && cur.dexRead) v.stats = QStringList{QString("Seen %1 of %2").arg(cur.seenN).arg(cur.kinds), QString("Caught %1").arg(cur.caughtN)};
        else if (cur.kinds > 0) v.stats = QStringList{QString("%1 kinds of Pokémon here").arg(cur.kinds)};
        p.setOpacity(EaseOut(e / LetterIn) * (1 - EaseIn((e - outAt) / LetterOut)));
        const PlaceLook::Drawn drawn = PlaceLook::PaintPlace(page, art, v, controlHint, rosa);
        bandRect = drawn.band;
        seasonBandRect = drawn.sky;
        tierRect = drawn.dex;
        notePaint(PaintedLettering, time.nsecsElapsed() / 1e6);
    }
    if (toastClock.isValid())
    {
        const qreal t = toastClock.elapsed() / 1000.0, in = EaseOut(t / ToastIn);
        p.setOpacity(in * (1 - Clamp01((t - ToastOutAt) / ToastOut)));
        PlaceLook::PaintPartner(page, toastName, toastPlace, rosa, cur.valid, QPointF(0, -24 * (1 - in)));
    }
    if (seasonShown)
    {
        time.restart();
        const qreal t = seasonClock.elapsed() / 1000.0;
        p.setOpacity(EaseOut(t / SeasonIn) * (1 - Clamp01((t - seasonOutAt) / SeasonOut)));
        seasonParticles = PlaceLook::PaintSeason(p, page, {seasonCardSeason, t, QRectF(0, 0, winW, winH)}, controlHint, QPointF(0, 36 * (1 - EaseOut(t / 0.6)))).bits;
        notePaint(PaintedSeason, time.nsecsElapsed() / 1e6);
    }
}
