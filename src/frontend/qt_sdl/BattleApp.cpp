/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): the battle panel as an App screen
    (AppScreen.h; Refactor 6b branch 2, card bw2l5rzc; design
    docs/handover/2026-12-08-refactor-6b-design.md section 6). Entry 7 of the shell's list
    (AppShell::screens): what the shell's old paint and input chains did with the battle panel's
    parts, moved here whole. The rest of the class: BattlePanel.h (BattleRead.cpp reads the battle, BattlePanel*.cpp
    draw it and take its taps).
*/

#include <algorithm>

#include <QPainter>

#include "BattlePanel.h"
#include "SpriteCredits.h"
#include "TouchControls.h"

BattlePanel::BattlePanel(AppShellHost& host, MenuHost& menus, std::vector<BattleSide*> sides)
    : host(host), menus(menus), sides(std::move(sides))
{
    // the level-up card's names: as the battle shows them
    levelUp.name = [this](melonDS::u16 species, const melonDS::u16* nick) { return displayName(species, nick); };
    levelUp.nickname = [this](melonDS::NDS* n, melonDS::u32 bm, melonDS::u16 out[11]) { readNickname(n, bm, out); };
}

// The intro shows the battle's message (and, sideways, an ability tab between messages): the
// battle code runs but its menu doesn't exist yet (GameScene::BattleIntro). battleUpright is the
// running paint's (beginPaint), else the last one's.
bool BattlePanel::introShown() const
{
    return state.showMessage || (!abilityTabs.empty() && !battleUpright);
}

bool BattlePanel::visible() const
{
    const GameFacts& g = host.game();
    return g.inBattle || (g.battleLoaded && g.scene != GameScene::StarterScene && introShown());
}

qreal BattlePanel::panelTop(const AppView& v) const
{
    return v.winH > v.winW && !gameScreenUp() ? TouchControls::BattleTop(v.winW, v.winH) : -1;
}

bool BattlePanel::foeFainted(int species) const
{
    for (int k : {0, 1, int(FoeCentre)})
        if (state.targets[k].valid && int(state.targets[k].species) == species && state.targets[k].hp == 0) return true;
    return false;
}

// The battle intro's message (sideways the wide battle screen with nothing to tap yet; upright
// the message in the battle's area under the DS's view), or the battle itself: upright a panel
// across the lower part with >> and the level-up card above it, sideways the user's battle screen
// over the window less a phone's cutout; then a held sprite's credits beside it.
void BattlePanel::paint(QPainter& p, const AppView& v)
{
    const int winW = v.winW, winH = v.winH;
    if (!host.game().inBattle)
    {
        if (!battleUpright)   // sideways: the battle screen's message box (and an ability tab, also between messages)
        {
            const qreal cm = TouchControls::CornerMargin() * 0.4;
            const QRectF area = TouchControls::FullArea(winW, winH).adjusted(cm, cm, -cm, -cm);
            battleOff = area.topLeft().toPoint();
            p.save();
            p.translate(battleOff);
            paintBattleWide(p, int(area.width()), int(area.height()));
            p.restore();
            if (picture != AppPicture::Recording) for (auto& pr : drawnParts) pr.second.translate(battleOff);   // (window pixels, as in battle)
            for (auto& r : buttonRects) r = QRect();   // (nothing to tap yet)
            for (auto& sh : buttonShapes) sh = QPainterPath();
            return;
        }
        // upright: the message in the battle's area under the DS's view, as in battle
        const QRectF full = TouchControls::FullArea(winW, winH);
        const qreal top = TouchControls::BattleTop(winW, winH);
        const QRectF area(full.x(), top, full.width(), full.bottom() - top);
        paintBattleBackdrop(p, area);
        p.save();
        p.translate(area.topLeft());
        const Dock d = dock(int(area.width()), int(area.height()));
        paintMessage(p, d.msg, d);
        p.restore();
        return;
    }
    if (gameScreenUp()) return;   // the game's own Bag / Pokemon screen is up (GameScene::BattleGameScreen)
    if (winH > winW)
    {
        // upright (portrait): no on-screen controls in battle (hidesControls); the lower part of
        // the screen, under the DS's view, is the battle's: a C-Gear-style panel with big HP boxes,
        // the message and the buttons; the rest, above, shows the battle
        const QRectF full = TouchControls::FullArea(winW, winH);
        const qreal top = TouchControls::BattleTop(winW, winH);
        const QRectF region(full.x(), top, full.width(), full.bottom() - top);
        paintBattleBackdrop(p, region);
        battleOff = region.topLeft().toPoint();
        p.save();
        p.translate(battleOff);
        paintBattle(p, (int)region.width(), (int)region.height());
        {
            // upright: >> beside the round button (just above the battle panel's left end, the
            // same size), the level-up card above that row, over the bottom of the game's view
            const qreal bd = std::max(28.0, winW * 0.1), gapX = winW * 0.03;
            const qreal by = -bd - winW * 0.02;   // (the round button's row: RoundMenu::layout)
            const QPointF c(winW * 0.03 - region.x() + bd + gapX + bd / 2, by + bd / 2);
            const qreal ku = bd / 44.0;
            paintFF(p, c, bd / 2, ku, state.mode == Hidden ? 0.6 : 1.0);
            const QRectF fr(c.x() - bd / 2, c.y() - bd / 2, bd, bd);
            if (picture == AppPicture::Window) ffRect = fr;
            drawnPart("ff", fr);
            drawnPart("menu_row", QRectF(winW * 0.03 - region.x(), by, bd, bd));
            const Dock du = dock(int(region.width()), int(region.height()));   // (tests: the panel's own parts)
            drawnPart("hp_rows", du.hp);
            if (state.mode == Hidden) { if (state.showMessage) drawnPart("text_box", du.msg); }
            else { drawnPart("desc", du.desc); drawnPart("grid", du.grid); }
            const qreal kc = std::min<qreal>(region.width() * 0.94 / 452, bd / 34.0);
            paintLevelUp(p, QRectF(region.width() * 0.03, 0, region.width() * 0.94, by - winW * 0.02), kc);
        }
        p.restore();
    }
    else
    {
        // sideways: the user's battle screen over the whole window less a phone's cutout (the
        // phone's on-screen controls are hidden in battle: hidesControls), clear of a phone's
        // rounded corners
        const qreal cm = TouchControls::CornerMargin() * 0.4;
        const QRectF area = TouchControls::FullArea(winW, winH).adjusted(cm, cm, -cm, -cm);
        battleOff = area.topLeft().toPoint();
        p.save();
        p.translate(battleOff);
        paintBattleWide(p, (int)area.width(), (int)area.height());
        p.restore();
    }
    partsToWindow();   // the tap areas and parts just painted at battleOff -> window pixels
    if (spriteHold.shown && v.topScreenShown)   // a held battle sprite's credits (SpriteCredits.h): beside it
    {
        const CreditSprite& c = spriteHold.who;
        const qreal k = std::min(winW / 1024.0, winH / 576.0);
        SpriteCredits::PaintCard(p, v.topScreen.mapRect(c.ds), QRectF(16 * k, 16 * k, winW - 32 * k, winH - 32 * k),
                                 SpriteCredits::CardFor(c.species, c.form, c.ours, c.shiny, false), k, host.game().rosa);
    }
}

// A press, after everything drawn over the battle had its turn (the round button and its menu,
// the quick bar, D3 / D4 / D10): the Bag / Pokemon panel, the affix card, an HP box's
// pop-up, a sprite's credits, then the battle's own taps. true = taken (drag / release come here).
bool BattlePanel::press(QPoint at)
{
    const int x = at.x(), y = at.y();
    if (!host.game().inBattle) return false;   // (the intro's message: a tap anywhere moves it on, tapAnywhere)
    if (driveHidden) return true;   // the game's screen is being driven: wait
    if (sideUp()) return pressSidePanel(x, y);   // the Bag / Pokemon panel: its parts; any other tap closes it (the affix card isn't drawn then)
    barsHover.waiting = false;   // (a click while the mouse rests is an answer: nothing opens or closes after it)
    // an affix of ours: its numbers while held, a tap keeps them
    if (affixAsked.press(at, AffixLines::NowMs()))
    {
        if (detailsHovered) openAffixPopup(affixPopup);
        host.redraw();
        return true;
    }
    if (affixPopup >= 0 && affixPopupBig && !detailsHovered) { openAffixPopup(-1); host.redraw(); return true; }   // the phone's middle card: any tap closes it
    // Engine 9: a tap on an HP box with a rarity opens / closes its affix pop-up, except while a
    // target is chosen by tapping the glowing HP boxes: then the box is the target (2026-12-01: a
    // Trained foe's box opened the pop-up and the move never went, so the battle waited for ever)
    const bool boxIsTarget = (lookShown ? onBoxes() : state.mode == Targets && !targetsByCircle) && !battleUpright;
    if (!boxIsTarget && pressHpBox(x, y)) return true;
    if (detailsHovered) openAffixPopup(-1);
    // Sprite credits (SpriteCredits.h): a press on a battle sprite while choosing is held
    // (the new look names them in the details)
    if (!lookShown && SpriteCredits::HoldEnabled() && topScreenShown && pressSprite(x, y)) return true;
    return pressBattle(x, y);   // >>, A through messages, its buttons
}

// The finger moved: a move pill held slides to another move's details (once they show), or
// off before they showed (then no move)
void BattlePanel::drag(QPoint at)
{
    const int x = at.x(), y = at.y();
    if (!host.game().inBattle || movePress < 0) return;
    holdTick();
    const int nearBtn = battleUpright ? -1 : nearBattleButton(x, y);
    if (hitButton(movePress, x, y) || nearBtn == movePress) return;
    for (int i = 0; i < 4; i++)
        if (moveInfoShown && (hitButton(i, x, y) || nearBtn == i)) { movePress = i; host.redraw(); return; }   // slide to another move's details
    if (!moveInfoShown) movePress = -1;   // slid off before it showed: no move
}

// Lifted: a held sprite's credits go; a move pill lifted before its details showed is picked
// (a lost finger is at (-1, -1): on no button)
void BattlePanel::release(QPoint at, bool lost)
{
    if (spriteHold.on) { spriteHold = SpriteHold(); host.redraw(); return; }
    if (affixAsked.release(lost, AffixLines::NowMs())) { host.redraw(); return; }
    const int x = at.x(), y = at.y();
    if (!host.game().inBattle || movePress < 0) return;
    holdTick();   // (held long enough by now: its details, never picked)
    if (!moveInfoShown && state.mode == Moves && (hitButton(movePress, x, y) || (!battleUpright && nearBattleButton(x, y) == movePress)))
        pickMove(movePress);
    if (moveInfoShown) host.redraw();
    const int seen = moveInfoShown && state.noTargets ? movePress : -1;
    movePress = -1;
    moveInfoShown = false;
    if (seen >= 0) describeMove(seen);   // (its details were seen: the next tap uses it)
}

// A touch here belongs to the battle, not the phone's on-screen buttons: the Bag / Pokemon panel
// (every touch), >>, an HP box with a rarity, a battle button
bool BattlePanel::wantsPoint(QPoint at) const
{
    const int x = at.x(), y = at.y();
    if (!host.game().inBattle) return false;
    if (sideUp() || driveHidden) return true;   // the Bag / Pokemon panel takes every touch
    if (onFast(x, y)) return true;   // >> (also while a message is up)
    if (affixAsked.at(at) >= 0) return true;
    for (const auto& [r, id, ours] : hpBoxRects)   // Engine 9: an HP box with a rarity (its affix pop-up)
        if (r.contains(x, y) && hasDetails(id)) return true;
    if (state.mode == Hidden || overlayVisible || faintShown || state.subMenu) return false;
    for (int i = 0; i < 6; i++) if (hitButton(i, x, y)) return true;
    return hitBack(x, y) || hitShift(x, y) || hitMega(x, y) || nearBattleButton(x, y) >= 0;
}

// The battle's message scene: in battle, or its intro's message up (a tap nothing took is the
// battle's to answer, tapAnywhere)
bool BattlePanel::holdsTaps() const
{
    return host.game().inBattle || (host.game().battleLoaded && state.showMessage);
}

// A tap nothing took: A through the engine's closing, or through a battle message (its
// opening's too: "A wild Patrat appeared!" comes before the battle's menu exists)
bool BattlePanel::tapAnywhere()
{
    if (state.engineEnding && !overlayVisible) { pressTapA(false); return true; }   // the closing's last wait
    if (!holdsTaps()) return false;
    if (state.mode != Hidden || overlayVisible || faintShown || state.subMenu || !state.showMessage) return false;
    pressTapA(true);
    return true;
}

// The mouse over a move: its details, which stay when it leaves (the highlight is there). Over a
// Pokemon's bars (the new look): hoverTick
bool BattlePanel::hover(QPoint at)
{
    barsHover.at = at;
    barsHover.here = true;
    hoverBars(barsAt(at));
    if (!menuUp() || state.mode != Moves || state.subMenu || sideUp() || driveHidden || movePress >= 0) return false;
    for (int i = 0; i < 4; i++)
        if (state.moves[i].id && hitButton(i, at.x(), at.y())) { describeMove(i); return true; }
    return false;
}

bool BattlePanel::numberKey(int digit)
{
    return host.game().inBattle && keyBattle(digit);
}

bool BattlePanel::buttons(const AppFrame&, melonDS::u32& mask, const AppButtons& b)
{
    padAffixWalk(mask);
    padTapA(mask);
    battleButtons(b.pressed, mask);
    return false;
}

// The phone's affix card in the middle (its own buttons), and the sideways battle screen played by
// touch (the user's design, 2026-12-01: a controller still walks its buttons; the game's own Bag /
// Pokemon screens keep the controls)
bool BattlePanel::hidesControls(const AppView& v) const
{
    if (host.game().inBattle && affixPopup >= 0 && affixPopupBig) return true;
    return v.phone && holdsTaps() && !overlayVisible && !faintShown && (!state.subMenu || driveHidden);
}

// Moves by itself: the message box fading, a damage range flashing, the Bag / Pokemon panel
// sliding, an ability tab moving, the move description's ticker
bool BattlePanel::animating()
{
    return msgFading || (flashOn && host.game().inBattle && (state.mode == Targets || state.mode == Moves || (lookShown && state.mode == Actions))) || sideSliding || wideAnim
        || (tickerRunning && host.game().inBattle && state.mode == Moves);
}

// What a picture of another size must not change (AppShell::paintAs / paintShot): the tap areas, where
// the battle was painted, the fades. A test's panel_shot keeps its own parts (shotPartsKept).
void BattlePanel::saveHits()
{
    Kept& k = kept;
    for (int i = 0; i < 6; i++) { k.buttons[i] = buttonRects[i]; k.shapes[i] = buttonShapes[i]; }
    k.back = backRect; k.shift = shiftRect; k.mega = megaRect;
    k.backS = backShape; k.shiftS = shiftShape; k.megaS = megaShape;
    k.off = battleOff; k.hp = hpBoxRects; k.affixPlaces = affixAsked.places();
    k.popupBig = affixPopupBig; k.popup = affixPopupRect; k.upright = battleUpright;
    k.sliding = sideSliding; k.fading = msgFading; k.msgA = msgAlpha; k.btnA = btnAlpha;
    k.parts = drawnParts;
    k.win = paintWin;
}

void BattlePanel::restoreHits()
{
    const Kept& k = kept;
    if (picture == AppPicture::Shot) shotPartsKept = drawnParts;   // (control panel_shot answers these)
    picture = AppPicture::Window;
    paintWin = k.win;
    drawnParts = k.parts;
    for (int i = 0; i < 6; i++) { buttonRects[i] = k.buttons[i]; buttonShapes[i] = k.shapes[i]; }
    backRect = k.back; shiftRect = k.shift; megaRect = k.mega;
    backShape = k.backS; shiftShape = k.shiftS; megaShape = k.megaS;
    battleOff = k.off; hpBoxRects = k.hp; affixAsked.setPlaces(k.affixPlaces);
    affixPopupBig = k.popupBig; affixPopupRect = k.popup; battleUpright = k.upright;
    sideSliding = k.sliding; msgFading = k.fading; msgAlpha = k.msgA; btnAlpha = k.btnA;
}
