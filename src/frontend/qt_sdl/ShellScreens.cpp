/*
    Duotone's App shell for melonDS (GPL-3.0, same as melonDS): the App screens over objects that
    are not App screens themselves. ShellScreens.h.
*/
#include "ShellScreens.h"

#include "AffixScreens.h"
#include "BattlePanel.h"
#include "BiancaLesson.h"
#include "CaughtScreen.h"
#include "IronCoop.h"
#include "MenuScreens.h"
#include "NewGameSetup.h"
#include "PlaceBanner.h"
#include "RouteDex.h"
#include "StatTraining.h"
#include "TeamPreview.h"
#include "TextUI.h"
#include "TouchControls.h"

using namespace melonDS;

// --- the text box ------------------------------------------------------------------------------

bool TextBoxScreen::hidesControls(const AppView&) const
{
    return !host.game().training && text.selectionScreen();
}

void TextBoxScreen::paint(QPainter& p, const AppView& v)
{
    if (!host.overField()) return;   // (taps still come: the battle's intro, Bianca's starter scene)
    const int winW = v.winW, winH = v.winH;
    // on a phone the text stays clear of the on-screen controls
#ifdef __ANDROID__
    // (a choice screen hides the controls: it has the whole window)
    // (the new game's start: one area on every screen, controls or not: TouchControls::IntroArea)
    const QRectF safe = text.introStage() ? TouchControls::IntroArea(winW, winH)
                        : text.selectionScreen() ? TouchControls::FullArea(winW, winH) : TouchControls::SafeArea(winW, winH);
#else
    // (a phone's layout on a PC, IRON_PHONE_LAYOUT: the start's area as on the phone, for tests)
    const QRectF safe = v.phone && text.introStage() ? TouchControls::IntroArea(winW, winH) : QRectF(0, 0, winW, winH);
#endif
    naming.willPaint(v);
    text.paint(p, winW, winH, safe, v.keeps());
}

bool TextBoxScreen::wantsPoint(QPoint at) const { return text.wantsPoint(at.x(), at.y()); }
bool TextBoxScreen::press(QPoint at)
{
    if (naming.on()) { naming.press(at); return true; }
    const bool message = text.messageAt(at.x(), at.y());
    if (!text.click(at.x(), at.y())) return false;
    if (message) host.messageTaps().tapped();
    return true;
}

void TextBoxScreen::drag(QPoint at)
{
    if (naming.on()) naming.drag(at);
    else text.drag(at.x(), at.y());
}
void TextBoxScreen::release(QPoint at, bool lost)
{
    if (naming.on()) naming.release(at, lost);
    else text.release(at.x(), at.y());   // (lost: -1, -1)
}
bool TextBoxScreen::wheel(int steps) { text.wheel(steps); return false; }
bool TextBoxScreen::typing() const { return text.typing(); }
bool TextBoxScreen::key(int qtKey, const QString& typed) { return naming.on() ? naming.key(qtKey, typed) : text.typeKey(typed, qtKey); }
bool TextBoxScreen::numberKey(int digit) { return text.key(digit); }

bool TextBoxScreen::buttons(const AppFrame&, u32& mask, const AppButtons& b)
{
    if (naming.on()) naming.buttons(mask, b);
    text.gamepad(mask);   // presses for clicks / number keys on the text overlay
    return false;
}

u32 TextBoxScreen::keepsButtons() const { return visible() ? text.keepsButtons() : 0; }

bool TextBoxScreen::tapAnywhere()
{
    // (the battle's opening messages, "A wild Patrat appeared!", come while the battle code is
    // loaded but before the menu is found: inBattle is still false then, and the tap went to the
    // map's text overlay, which has no message, so nothing happened: Kanban 9m4tietj, 2026-12-02)
    if (battle.tapsFirst()) return false;
    return text.tapAnywhere();
}

// --- the place banner --------------------------------------------------------------------------

bool PlaceBannerScreen::visible() const { return host.overField() && banner.enabled(); }
void PlaceBannerScreen::paint(QPainter& p, const AppView& v) { banner.paint(p, v.winW, v.winH, v.keeps()); }

bool PlaceBannerScreen::wantsPoint(QPoint at) const
{
    const bool field = host.game().field;
    return (field && banner.hitTier(at.x(), at.y())) || banner.seasonCardUp();
}

bool PlaceBannerScreen::press(QPoint at)
{
    const bool field = host.game().field;
    // the season card: a tap anywhere moves on (A on a phone sits under it)
    if (banner.seasonCardUp()) { banner.dismissSeason(); host.redraw(); return true; }
    if (field && banner.hitTier(at.x(), at.y())) { routeDex.requestToggle(); return true; }   // the NEW tier
    return false;
}

bool PlaceBannerScreen::buttons(const AppFrame&, u32& mask, const AppButtons&)
{
    // the season card (after a quick start): A moves on, every other button waits
    if (!banner.takeButtons(mask)) return false;
    host.redraw();
    return true;
}

// --- the affix screens -------------------------------------------------------------------------

void AffixPlatesScreen::paint(QPainter& p, const AppView& v)
{
    if (v.asWindow()) affix.paintPlates(p);   // tier words on the party plates / the PC's box grid (touch screen)
}

void AffixPlatesScreen::paintTouchPicture(QPainter& p, const QRectF& touch) { affix.paintPlates(p, touch); }

void AffixBoxScreen::paint(QPainter& p, const AppView& v)
{
    // the PC: the shown Pokemon's tier over the top screen (a Recording: its own picture's)
    if (v.asWindow()) affix.paintBoxTop(p);
    else affix.paintBoxTop(p, QRectF(0, 0, v.winW, v.winH));
}

bool AffixSummaryScreen::visible() const { return affix.shown() && !host.game().inBattle; }
bool AffixSummaryScreen::hidesControls(const AppView&) const { return affix.phoneSummary(); }
u32 AffixSummaryScreen::version() const { return affix.version(); }
void AffixSummaryScreen::paint(QPainter& p, const AppView& v) { affix.paint(p, v.winW, v.winH, v.asWindow()); }
bool AffixSummaryScreen::wantsPoint(QPoint at) const { return affix.covers(at.x(), at.y()); }

bool AffixSummaryScreen::press(QPoint at)
{
    if (!affix.covers(at.x(), at.y())) return false;   // (beside the card: the game's, D9)
    affix.press(at.x(), at.y());
    return true;
}

void AffixSummaryScreen::drag(QPoint at)
{
    if (affix.drag(at.x(), at.y())) host.redraw();   // a move held and dragged onto another (SummaryExtras.cpp)
}

void AffixSummaryScreen::release(QPoint at, bool)
{
    if (affix.release(at.x(), at.y())) host.redraw();   // the sprite: a tap flips it, a hold's credits go
}

bool AffixSummaryScreen::buttons(const AppFrame&, u32& mask, const AppButtons&)
{
    mask = affix.pad(mask);   // on the summary L / R switch its tabs (the game never sees them)
    return false;
}

u32 AffixSummaryScreen::keepsButtons() const { return affix.onTheWay() ? DsButton::All : 0; }

bool AffixSummaryScreen::scrollStick(float y) { return visible() && affix.scrollStick(y); }

void AffixSummaryScreen::dsLayout(const AppDsLayout& l) { affix.setTopOnly(l.topAlone(), l.top, l.touch); }

// --- Bianca's demo -----------------------------------------------------------------------------

bool ChampionScreen::visible() const { return demo.showing(); }

void ChampionScreen::paint(QPainter& p, const AppView& v)
{
    if (front) demo.paintFront(p, v.topScreen, v.winW, v.winH, v.phone);
    else demo.paintBack(p, v.topScreen, v.winW, v.winH);
}

// --- stat training -----------------------------------------------------------------------------

bool TrainingScreen::visible() const { return training.active(); }
void TrainingScreen::paint(QPainter& p, const AppView& v) { training.paint(p, v.winW, v.winH); }
void TrainingScreen::fingers(const std::vector<std::pair<int, QPointF>>& down) { training.touch(down); }

bool TrainingScreen::buttons(const AppFrame& f, u32& mask, const AppButtons&)
{
    const bool was = training.active();
    const bool up = training.update(f.nds, mask, f.game.inBattle, {routeDex.playerState(f.nds), coop.partyStamp(f.nds)},
                                    !(f.game.gameSettings & NewGameSetup::NoAffixes));
    if (up || was) host.redraw();   // animated: redraw every frame (and once as it closes)
    return up;
}

// --- the catch card ----------------------------------------------------------------------------

bool CatchCardScreen::visible() const { return caught.shown(); }
bool CatchCardScreen::wantsTurbo() const { return caught.turbo(); }
u32 CatchCardScreen::version() const { return caught.version(); }
bool CatchCardScreen::animating() { return caught.animating(); }

void CatchCardScreen::paint(QPainter& p, const AppView& v) { caught.paint(p, v, text); }
void CatchCardScreen::saveHits() { caught.saveHits(text); }
void CatchCardScreen::restoreHits() { caught.restoreHits(text); }

void CatchCardScreen::paintTouchPicture(QPainter& p, const QRectF& touch) { caught.paintBackdrop(p, touch); }

bool CatchCardScreen::press(QPoint at) { return caught.click(at.x(), at.y(), text); }   // (its keys: typed when lifted)
void CatchCardScreen::drag(QPoint at) { caught.drag(at.x(), at.y(), text); }
void CatchCardScreen::release(QPoint at, bool lost) { caught.release(at.x(), at.y(), lost, text); }
bool CatchCardScreen::scrollStick(float y) { return caught.scrollStick(y); }
bool CatchCardScreen::typing() const { return caught.typing(); }
bool CatchCardScreen::key(int qtKey, const QString& typed) { return caught.typeKey(typed, qtKey, text); }   // the nickname

bool CatchCardScreen::buttons(const AppFrame&, u32& mask, const AppButtons&)
{
    caught.pad(mask, text);   // (the nickname step: the text overlay's keyboard)
    return false;   // (a cover: nobody behind is asked; the mask as left goes to the game)
}

// --- Pick four ---------------------------------------------------------------------------------

void TeamPreviewScreen::paint(QPainter& p, const AppView& v) { page.paint(p, v.winW, v.winH, v.asWindow(), v.game.rosa); }
bool TeamPreviewScreen::animating() { return page.moving(); }

// --- the new-game page ---------------------------------------------------------------------------

void NewGameScreen::drag(QPoint at) { page.drag(at.x(), at.y()); }
bool NewGameScreen::scrollStick(float y) { return page.stick(y); }
bool NewGameScreen::animating() { return page.moving(); }

// --- the Menus ---------------------------------------------------------------------------------

bool MenusScreen::visible() const { return menus.shown(); }
u32 MenusScreen::version() const { return menus.version(); }
bool MenusScreen::animating() { return menus.animating(); }
bool MenusScreen::showsUnderCovers() const { return menus.placeShown(); }
// (under a cover it keeps no tap areas: the cover in front has the input)
void MenusScreen::paint(QPainter& p, const AppView& v) { menus.paint(p, v.winW, v.winH, v.live(), v.forViewers()); }
bool MenusScreen::press(QPoint at) { menus.press(at.x(), at.y()); return true; }   // decided when lifted
void MenusScreen::drag(QPoint at) { menus.drag(at.x(), at.y()); }   // (a list of ours dragged along)
void MenusScreen::release(QPoint at, bool) { menus.lift(at.x(), at.y()); }
bool MenusScreen::wheel(int steps) { menus.wheel(steps); return true; }
bool MenusScreen::typing() const { return menus.typing(); }
bool MenusScreen::key(int qtKey, const QString& typed) { return menus.typeKey(typed, qtKey); }   // Esc, typed text
bool MenusScreen::numberKey(int digit) { return menus.numberKey(digit); }

bool MenusScreen::buttons(const AppFrame&, u32& mask, const AppButtons&)
{
    menus.pad(mask);   // (also while hidden)
    return menus.shown();
}

bool MenusScreen::stick(float x, float y) { return menus.stick(x, y); }
bool MenusScreen::scrollStick(float y) { return menus.scrollStick(y); }

bool MenusGhostScreen::visible() const { return menus.ghostShown() && !menus.shown(); }
void MenusGhostScreen::paint(QPainter& p, const AppView& v) { menus.paint(p, v.winW, v.winH, false, v.forViewers()); }
