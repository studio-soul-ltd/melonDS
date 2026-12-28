/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).
    The starter choice and Bianca's support gift: read, their keys, drawn. TextUI.h.
*/

#include <algorithm>
#include <cmath>

#include <QFont>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QAbstractTextDocumentLayout>
#include <QRegularExpression>
#include <QTextDocument>

#include "PanelStyle.h"
#include "IronFx.h"
#include "MenuScreens.h"
#include "TextUI.h"
#include "TextUIShared.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace TextUIShared;

// --- the starter choice (Bianca's gift box, psel) ----------------------------------------------
// Found 2026-11-20 from save states 2-6: the screen's work is a procsys.c block whose +0x14 points
// at the psel_graphic.c block and +0x38 at the psel.c block. +0xC step: 4 choosing (Left / Right
// move, A picks), 5-10 the pick animation, 11 "Is this the Pokemon you want?" (A = Yes, B = No:
// back to 4), 12-15 then 1 after Yes, then it closes. +0x224 cursor: 0 Snivy, 1 Tepig, 2 Oshawott, 4 none
// yet. +8: 1 = the last input was a touch (so it opens). Then the first key only shows a cursor: step 3 again, on Tepig.

namespace
{
const u32 PselTouched = 0x08, PselStep = 0x0C, PselGraphic = 0x14, PselMain = 0x38, PselCursor = 0x224;
const u32 PselShowsCursor = 3;
const u32 PselNo = 12, PselAfterYes = 14;   // No: 12, 13, 3, then 4
struct StarterInfo { const char* file; const char* name; const char* type; QColor band; };
const StarterInfo Starters[3] = {
    {"snivy", "Snivy", "Grass", QColor(64, 158, 72)},
    {"tepig", "Tepig", "Fire", QColor(220, 96, 44)},
    {"oshawott", "Oshawott", "Water", QColor(48, 112, 214)},
};
// the support gift (src/events/support_gift.py): menu rows "Name - Role", in this order
const StarterInfo Partners[3] = {
    {"scraggy", "Scraggy", "Fighter", QColor(112, 78, 72)},          // Dark / Fighting
    {"mienfoo", "Mienfoo", "Speed control", QColor(200, 150, 60)},   // Fighting
    {"cleffa", "Cleffa", "Redirection", QColor(226, 110, 160)},      // Fairy
};
const char* const PartnerExplain[3] = {"you'd like Scraggy", "you'd like Mienfoo", "you'd like Cleffa"};   // support_gift.py EXPLANATIONS

// The description box: what each one is good for, and the moves it knows when it's received
// (Lv. 5, from the built ROM's learnsets a/0/1/8: the last 4 learned by then)
struct DescMove { const char* name; int type; };
struct MonDesc { const char* tag; const char* text; DescMove moves[4]; };
const MonDesc StarterDesc[3] = {
    {"Grass · fast and sturdy", "Outlasts foes and wears them down. Mud Shot hits Fire-types hard and slows the target.",
     {{"Tackle", 0}, {"Leer", 0}, {"Mud Shot", 4}, {nullptr, 0}}},
    {"Fire · hard hitter", "Strong attacks from the start. Thunder Fang hits Water-types; it becomes a Fire / Fighting-type.",
     {{"Tackle", 0}, {"Tail Whip", 0}, {"Thunder Fang", 12}, {nullptr, 0}}},
    {"Water · all-rounder", "Balanced stats. Icy Wind hits Grass-types and slows both foes: great in Double Battles.",
     {{"Tackle", 0}, {"Tail Whip", 0}, {"Icy Wind", 14}, {nullptr, 0}}},
};
const MonDesc PartnerDesc[3] = {
    {"Fighter · Fake Out + Shed Skin", "Fake Out makes a foe flinch on the first turn, and Shed Skin can shake off a status problem each turn. Payback hits Ghost-types hard. At Lv. 39 it becomes Scrafty.",
     {{"Fake Out", 0}, {"Leer", 0}, {"Low Kick", 1}, {"Payback", 16}}},
    {"Speed control · Fake Out", "Fast. Fake Out makes a foe flinch on the first turn, Rock Tomb slows a foe down, and Detect keeps it safe for a turn. At Lv. 50 it becomes Mienshao.",
     {{"Fake Out", 0}, {"Low Kick", 1}, {"Rock Tomb", 5}, {"Detect", 1}}},
    {"Redirection · Friend Guard", "Follow Me draws attacks away from your partner, and Friend Guard softens the hits your partner takes. Helping Hand powers it up; Sing puts a foe to sleep. At Lv. 10 it becomes Clefairy.",
     {{"Disarming Voice", 17}, {"Follow Me", 0}, {"Helping Hand", 0}, {"Sing", 0}}},
};
const QColor MonTypeColors[18] = {
    QColor(0x9F, 0xA1, 0x9F), QColor(0xFF, 0x80, 0x00), QColor(0x81, 0xB9, 0xEF),
    QColor(0x91, 0x41, 0xCB), QColor(0x91, 0x51, 0x21), QColor(0xAF, 0xA9, 0x81),
    QColor(0x91, 0xA1, 0x19), QColor(0x70, 0x41, 0x70), QColor(0x60, 0xA1, 0xB8),
    QColor(0xE6, 0x28, 0x29), QColor(0x29, 0x80, 0xEF), QColor(0x3F, 0xA1, 0x29),
    QColor(0xFA, 0xC0, 0x00), QColor(0xEF, 0x41, 0x79), QColor(0x3D, 0xCE, 0xF3),
    QColor(0x50, 0x60, 0xE1), QColor(0x62, 0x4D, 0x4E), QColor(0xEF, 0x70, 0xEF)};
}


bool TextUI::choosingInLook()
{
    std::lock_guard<std::mutex> lock(mutex);
    return state.starter.valid && UiLook::For(UiLook::Screen::Starter, TouchControls::PhoneLayout());
}

bool TextUI::starterKeeps() const
{
    return state.starter.waits && UiLook::For(UiLook::Screen::Starter, TouchControls::PhoneLayout());
}

// "Is this the Pokemon you want?": the game's own Yes / No cursor isn't in its work, so the
// overlay keeps one: Up / Down move it (taken from the game), A sends A for Yes and B for No.
void TextUI::starterInput(u32& mask)
{
    // Y opens / closes the description card (the round button's key), never seen by the game
    const u32 BtnY = 1u << 11;
    if (state.starter.valid)
    {
        const bool y = !(mask & BtnY);
        if (y && !descYHeld && !state.starter.chosen) { descOpen = !descOpen; stateVersion++; }
        descYHeld = y;
        mask |= BtnY;
    }
    else descYHeld = false;
    const u32 pad = mask;
    if (state.starter.valid && state.starter.set == 1)
    {
        // the gift's menu is a list: Left / Right (the panels' direction) move it too; its
        // Yes / No is the game's own menu, so the buttons go to the game as they are
        starterSwapA = false;
        if (starterKeeps())
        {
            // the game would lose these to her message: they go to the menu when it is there
            for (const u32 b : {BtnLeft, BtnUp, BtnRight, BtnDown, BtnA})
            {
                const bool asked = !presses.empty() && presses.back() == BtnA;
                if (!(pad & b) && (starterLastPad & b) && !asked) presses.push_back(b == BtnLeft ? BtnUp : b == BtnRight ? BtnDown : b);
                mask |= b;
            }
        }
        else if (state.starter.step == (int)PselChoose)
        {
            if (!(pad & BtnLeft)) mask = (mask | BtnLeft) & ~BtnUp;
            if (!(pad & BtnRight)) mask = (mask | BtnRight) & ~BtnDown;
        }
        starterLastPad = pad;
        return;
    }
    const bool asking = state.starter.valid && state.starter.step == (int)PselAsk;
    if (!asking)
    {
        if (starterYesNo) { starterYesNo = 0; stateVersion++; }
        starterSwapA = false;
        starterLastPad = pad;
        return;
    }
    auto pressed = [&](u32 b) { return !(pad & b) && (starterLastPad & b); };
    if (pressed(BtnUp) || pressed(BtnDown)) { starterYesNo ^= 1; stateVersion++; }
    mask |= BtnUp | BtnDown;
    if (pressed(BtnA)) starterSwapA = starterYesNo == 1;
    if (pad & BtnA) starterSwapA = false;   // released
    if (starterSwapA && !(pad & BtnA)) { mask |= BtnA; mask &= ~BtnB; }
    starterLastPad = pad;
}

// Bianca's support gift (Scraggy / Mienfoo / Cleffa) is a script scene: her offer with a
// list menu, her explanation of the pick, a Yes / No window, "No problem!" back to the menu,
// or the "received" fanfare and her reply. It's drawn as the starter screen (set 1): the menu
// gives the choice and its cursor, her messages the step.
bool TextUI::readPartner(State& s)
{
    auto textOf = [](const Message& m) { QString t; for (const Line& l : m.lines) { for (const Run& r : l) t += r.text; t += ' '; } return t; };
    const Message* msg = s.messages.empty() ? nullptr : &s.messages.back();
    const QString t = msg ? textOf(*msg) : QString();
    bool giftMenu = s.menu.valid && s.menu.items.size() == 3;
    for (int i = 0; giftMenu && i < 3; i++) giftMenu = s.menu.items[i].startsWith(QString(Partners[i].name) + " - ");
    const bool yesNo = s.menu.valid && s.menu.items.size() == 2 && s.menu.items[0].compare("Yes", Qt::CaseInsensitive) == 0 && s.menu.items[1].compare("No", Qt::CaseInsensitive) == 0;
    // (a menu that has just opened doesn't take a press yet: the game first listens 20 to 21 frames after
    // the menu is in its memory, measured 2026-12-28)
    const int MenuSettles = 24;
    partnerMenuFor = giftMenu ? std::min(partnerMenuFor + 1, MenuSettles) : 0;
    if (giftMenu) { partnerPhase = 1; partnerSel = std::clamp(s.menu.cursor, 0, 2); }
    else if (partnerPhase)
    {
        int ex = -1, got = -1;
        for (int i = 0; i < 3; i++)
        {
            if (t.contains(PartnerExplain[i])) ex = i;
            if (t.contains(QString("received %1!").arg(Partners[i].name))) got = i;
        }
        // the Yes / No opens under her check ("So you'd like X? Does that sound good?"), so it
        // comes first: tested after the check, the step never got to Yes / No
        if (yesNo && (partnerPhase == 2 || partnerPhase == 3)) partnerPhase = 3;
        else if (ex >= 0) { partnerPhase = 2; partnerSel = ex; }
        else if (t.contains("No problem! Take your time")) partnerPhase = 1;
        // after "received", the game asks for a nickname (support_gift.py, 2026-11-28): the
        // screen steps aside so its question, Yes / No and the name screen show (and the auto
        // A below never answers it)
        else if (t.contains("nickname")) partnerPhase = 0;
        else if (got >= 0) { partnerPhase = 4; partnerSel = got; }
        else if (t.contains("Great pick")) partnerPhase = 0;   // her reply is the game's own dialogue again
        // between two messages nothing is up for a moment: keep the screen
        if (!msg && !s.menu.valid) { if (++partnerIdle > 45) partnerPhase = 0; }
        else partnerIdle = 0;
    }
    // like the starter screen, no game text shows: "<player> received <it>!" is moved on by
    // the overlay (A once printed; the game takes it after the fanfare). After No the menu
    // comes back by itself ("No problem! Take your time." + the menu): nothing to press there
    const bool autoA = msg && msg->more && !s.menu.valid && partnerPhase == 4;
    if (!autoA) partnerAutoA = 0;
    else if (++partnerAutoA >= 8 && presses.empty()) { presses.push_back(BtnA); pressTimer = 0; partnerAutoA = 0; }
    if (!partnerPhase) return false;
    Starter& st = s.starter;
    st = Starter();
    st.valid = true;
    st.set = 1;
    st.sel = partnerSel;
    st.step = partnerPhase == 1 ? (int)PselChoose : partnerPhase == 3 ? (int)PselAsk : (int)PselAsk - 1;
    st.chosen = partnerPhase >= 4;
    // (from her words after No on, all of them: printed to their end they wait for no key, and the menu
    // is only there 8 frames later)
    st.waits = partnerPhase == 1 && partnerMenuFor < MenuSettles;
    if (partnerPhase == 3) st.yesNo = std::clamp(s.menu.cursor, 0, 1);
    return true;
}

void TextUI::loadStarterImages(int set)
{
    syncRomPictures();
    if (starterImgSet == set) return;
    starterImgSet = set;
    for (int i = 0; i < 3; i++)
    {
        starterImg[i] = romMon[set ? 1 : 0][i];   // from the ROM (renderRomPictures)
        const TrainerAnim& a = monAnim[set ? 1 : 0][i];
        starterFrames[i] = a.frames;
        starterDur[i] = a.dur;
        starterTotal[i] = a.total;
        starterSil[i].clear();
        starterDrawn[i].clear();
        for (const QImage& f : a.frames)
        {
            QImage sil = f.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            QPainter sp(&sil);
            sp.setCompositionMode(QPainter::CompositionMode_SourceIn);
            sp.fillRect(sil.rect(), QColor(12, 12, 16));
            sp.end();
            starterSil[i].push_back(sil);
            starterDrawn[i].push_back(PokeSprite::DrawnRect(f));
        }
    }
}

bool TextUI::readStarter(NDS* nds, Starter& st)
{
    st = Starter();
    auto valid = [&](u32 w) {
        return InRAM(w) && HeapBlockUsed(nds, w, "procsys.c") && HeapBlockUsed(nds, Rd32(nds, w + PselGraphic), "psel_graphic.c")
            && HeapBlockUsed(nds, Rd32(nds, w + PselMain), "psel.c");
    };
    if (!(pselWork && valid(pselWork)))
    {
        pselWork = 0;
        for (u32 g : pselGraphics)
        {
            if (!HeapBlockUsed(nds, g, "psel_graphic.c")) continue;
            for (u32 a = 0x02200000; a < 0x023F0000 && !pselWork; a += 4)
                if (Rd32(nds, a + PselGraphic) == g && valid(a)) pselWork = a;
            if (pselWork) break;
        }
        if (!pselWork) { pselChosen = pselBacking = false; pselOpening = false; return false; }
    }
    st.step = (int)Rd32(nds, pselWork + PselStep);
    u32 sel = Rd32(nds, pselWork + PselCursor);
    st.sel = sel <= 2 ? (int)sel : 0;
    // after the question the game goes on through steps 12, 13 and 3 back to 4 (No) or through
    // 14, 15, 16, 0 and 1 (Yes; it shows the chosen one and fades to white in step 1)
    if (st.step == (int)PselNo || st.step == (int)PselNo + 1) pselBacking = true;
    if (st.step >= (int)PselAfterYes && st.step < 0x40) { pselChosen = true; pselBacking = false; }
    if (st.step == (int)PselChoose) pselChosen = pselBacking = false;
    if (st.step == (int)PselChoose && Rd32(nds, pselWork + PselTouched))
    {
        // the game takes the player's first key only to show its cursor, and shows it on Tepig: a press lost, and
        // not the one shown as picked here. So it is told now what that key would tell it, on the one shown
        Wr32(nds, pselWork + PselCursor, (u32)st.sel);
        Wr32(nds, pselWork + PselTouched, 0);
        Wr32(nds, pselWork + PselStep, PselShowsCursor);
        pselBacking = true;   // (step 3 again: still the choice)
    }
    st.chosen = pselChosen;
    pselOpening = st.step < (int)PselChoose && !pselChosen && !pselBacking;
    // steps 0-3 before the first choice are the game's own opening (Bianca holds out the box
    // and opens it, on the bottom screen): those stay the game's. The overlay is the choice
    // (4), the pick (5-10), the question (11), the way back after No (drawn as the choice, so
    // the panels slide straight back) and everything after Yes (the chosen one alone, faded
    // to white with the game's own fade, so the map fades in from white after it)
    if (pselBacking) st.step = (int)PselChoose;
    else if (pselChosen) st.step = (int)PselAsk - 1;
    else if (st.step < (int)PselChoose || st.step > (int)PselAsk) return false;
    // the game's fade (master brightness of the top screen's engine: mode 1 = to white, 2 = to black)
    const IronFx::Fade fade = IronFx::TopFade(nds);
    st.white = fade.white;
    st.black = fade.black;
    st.valid = true;
    return true;
}

// Confirmed (Yes): the picked one hops and wiggles for a moment (HappySecs), happy to come along. Seconds since then
double TextUI::starterHappyFor(long long now)
{
    if (!state.starter.chosen) happyStartMs = 0;
    else if (!happyStartMs) happyStartMs = now;
    return happyStartMs ? (now - happyStartMs) / 1000.0 : 1e9;
}

// The idle loops' clock (1/60 s steps from when the screen opened): each Pokemon's frame, a little out
// of step with the others, so the three don't bob together. starterNextMs = the next frame
// change of any of them (version() asks for a redraw then, not every frame)
std::array<int, 3> TextUI::starterFramesAt(long long now, bool first)
{
    if (first || starterLoopMs == 0) starterLoopMs = now;
    const long long loopT = (now - starterLoopMs) * 60 / 1000;
    std::array<int, 3> loopFrame{};
    long long nextStep = LLONG_MAX;
    for (int i = 0; i < 3; i++)
    {
        if (starterFrames[i].size() < 2 || starterTotal[i] <= 0) continue;
        long long r = (loopT + i * 23) % starterTotal[i];
        int f = int(starterDur[i].size()) - 1;
        long long left = 1;
        for (size_t j = 0; j < starterDur[i].size(); j++)
        {
            if (r < starterDur[i][j]) { f = int(j); left = starterDur[i][j] - r; break; }
            r -= starterDur[i][j];
        }
        loopFrame[i] = std::clamp(f, 0, int(starterFrames[i].size()) - 1);
        nextStep = std::min(nextStep, loopT + left);
    }
    starterNextMs = nextStep == LLONG_MAX ? 0 : starterLoopMs + (nextStep * 1000 + 59) / 60;
    return loopFrame;
}

void TextUI::paintStarter(QPainter& p, int winW, int winH)
{
    const Starter& st = state.starter;
    const qreal W = winW, H = winH, sy = H / 192.0;
    if (!fontTried && !fontDir.empty())
    {
        fontTried = true;
        PanelStyle::LoadGameFont(QString::fromStdString(fontDir));
        fontFamily = PanelStyle::GameFontFamily();
    }
    p.setRenderHint(QPainter::TextAntialiasing, fontFamily.isEmpty());
    // the pictures: their battle sprites, rendered from the ROM (renderRomPictures)
    loadStarterImages(st.set);
    if (const RomArt* art = UiLook::For(UiLook::Screen::Starter, TouchControls::PhoneLayout())) return paintStarterLook(p, winW, winH, *art);
    const StarterInfo* set = st.set ? Partners : Starters;

    const bool pre = st.step < (int)PselChoose && !st.chosen;
    const bool choosing = st.step == (int)PselChoose;
    const bool confirming = !pre && !choosing;   // the pick animation, the question, after Yes
    // the description card (below): its button shows while choosing and asking, the card while open
    const bool cardBtnOn = !pre && !st.chosen && st.msg.empty();
    const bool cardOn = cardBtnOn && descOpen;

    // targets: while choosing the picked one's panel widens and it grows, the others shrink to
    // silhouettes; once picked its panel fills the screen and the others slide off
    double tW[3], tS[3], tA[3];
    for (int i = 0; i < 3; i++)
    {
        bool on = i == st.sel;
        tW[i] = pre ? 1.0 : choosing ? (on ? 1.8 : 0.6) : (on ? 1.0 : 0.0);
        tS[i] = pre ? 1.0 : choosing ? (on ? 1.12 : 0.86) : (on ? 1.2 : 0.8);
        tA[i] = pre ? 1.0 : choosing ? (on ? 1.0 : 0.0) : (on ? 1.0 : 0.0);   // 0 = silhouette while choosing
    }
    const QColor tc = pre ? QColor(34, 88, 170) : set[st.sel].band;
    const double tT[3] = {double(tc.red()), double(tc.green()), double(tc.blue())};
    long long now = clock.nowMs();
    bool first = starterLastMs == 0;
    long long dt = first ? 0 : std::min<long long>(now - starterLastMs, 33);
    starterLastMs = now;
    double k = first ? 1.0 : 1.0 - std::exp(-dt / 45.0), kt = first ? 1.0 : 1.0 - std::exp(-dt / 90.0);
    bool moving = false;
    auto ease = [&](double& v, double t, double kk, double eps) { v += (t - v) * kk; if (std::fabs(t - v) < eps) v = t; moving |= v != t; };
    for (int i = 0; i < 3; i++)
    {
        ease(starterW[i], tW[i], k, 0.0005);
        ease(starterScale[i], tS[i], k, 0.0008);
        ease(starterAlpha[i], tA[i], k, 0.004);
        ease(starterTint[i], tT[i], kt, 0.4);
    }
    ease(descRoom, cardOn ? 1.0 : 0.0, k, 0.002);
    const double happyT = starterHappyFor(now);
    const bool happy = happyT < HappySecs;
    starterAnimating = moving || happy;
    const std::array<int, 3> loopFrame = starterFramesAt(now, first);
    const QColor bandHi = QColor((int)starterTint[0], (int)starterTint[1], (int)starterTint[2]);
    const QColor bandMid = bandHi.darker(122);

    // backdrop and the bands (the type's colour), as on the boy / girl screen
    p.fillRect(QRectF(0, 0, W, H), QColor(26, 26, 28));
    QLinearGradient band(0, 0, 0, H * 0.16);
    band.setColorAt(0, bandHi); band.setColorAt(0.45, bandMid); band.setColorAt(1, QColor(26, 26, 28));
    p.fillRect(QRectF(0, 0, W, H * 0.16), band);
    QLinearGradient band2(0, H * 0.84, 0, H);
    band2.setColorAt(0, QColor(26, 26, 28)); band2.setColorAt(0.55, bandMid); band2.setColorAt(1, bandHi);
    p.fillRect(QRectF(0, H * 0.84, W, H * 0.16), band2);

    // the checkered pattern, drawn once per window size (shared with the boy / girl screen)
    const qreal cell = 8 * sy;
    qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    QSize need(int(W * dpr), int(H * dpr));
    if (checkerCache.size() != need)
    {
        checkerCache = QImage(need, QImage::Format_ARGB32_Premultiplied);
        checkerCache.setDevicePixelRatio(dpr);
        QPainter cp(&checkerCache);
        QImage tile(2, 2, QImage::Format_RGB32);
        tile.setPixel(0, 0, qRgb(37, 37, 40)); tile.setPixel(1, 1, qRgb(37, 37, 40));
        tile.setPixel(1, 0, qRgb(31, 31, 34)); tile.setPixel(0, 1, qRgb(31, 31, 34));
        QBrush b(tile);
        b.setTransform(QTransform::fromScale(cell, cell));
        cp.fillRect(QRectF(0, 0, W, H), b);
        QLinearGradient shade(0, H * 0.075, 0, H * 0.925);
        shade.setColorAt(0, QColor(40, 60, 110, 70));
        shade.setColorAt(0.25, QColor(0, 0, 0, 0));
        shade.setColorAt(1, QColor(0, 0, 0, 40));
        cp.fillRect(QRectF(0, 0, W, H), shade);
    }

    // the pictures: each loop's current frame at 1x and its dark silhouette (the game shows the
    // ones not picked as silhouettes), scaled as they're drawn with sharp pixels
    const qreal topY = H * 0.075, bottomY = H * 0.925, panelH = bottomY - topY;

    // three slanted panels across the screen; the widths follow starterW
    const qreal lean = H * 0.10, gap = std::max<qreal>(4, W * 0.012);
    const double sumW = starterW[0] + starterW[1] + starterW[2];
    // laid out in the safe area (on a phone the on-screen controls cover the window's sides, so
    // the outer panels would be out of reach); the outer ones still reach the window's edges
    const QRectF safeArea = safeRect.isEmpty() ? QRectF(0, 0, W, H) : safeRect;
    // (the open description card takes the left of the safe area, the panels the rest)
    const qreal cardW = safeArea.width() * 0.42 * descRoom;
    const qreal span = safeArea.width() - cardW + lean;   // the slant needs a little more than the width
    qreal x = safeArea.left() + cardW - lean * 0.5;
    const QPen borderPen(QColor(248, 248, 248), std::max(2.0, 2.4 * sy), Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
    for (int i = 0; i < 3; i++)
    {
        qreal w = span * starterW[i] / sumW;
        qreal l = x, r = x + w;
        x = r;
        if (i > 0) l += gap / 2;
        if (i < 2) r -= gap / 2;
        const qreal tapL = l, tapR = r;   // the tap area: the panel's middle strip within the safe area
        if (i == 0) l = std::min(l, qreal(0)) - lean * 2;
        if (i == 2) r = std::max(r, W) + lean * 2;
        if (r - l < 3) continue;
        QPainterPath panel;
        panel.moveTo(l + lean, topY);
        panel.lineTo(r + lean, topY);
        panel.lineTo(r, bottomY);
        panel.lineTo(l, bottomY);
        panel.closeSubpath();
        p.fillPath(panel, QBrush(checkerCache));
        // the Pokemon, centred in its panel
        static const QImage none;
        const QImage& img = starterFrames[i].empty() ? none : starterFrames[i][loopFrame[i]];
        const QImage& sil = starterSil[i].empty() ? none : starterSil[i][loopFrame[i]];
        if (!img.isNull())
        {
            // (the ROM's battle sprite, cropped tight: 60% of the panel; the official art it replaced
            // had a margin and took 74%)
            qreal h = panelH * 0.60 * starterScale[i], iw = h * img.width() / img.height();
            // (with the card open the left panel reaches behind the card to the window's edge, so it's
            // centred on the part beside the card, eased with the card)
            const qreal cl = (i == 0 && cardW > 0) ? l + (tapL - l) * descRoom : l;
            qreal cx = (cl + r) / 2 + lean * 0.45, cy = topY + panelH * 0.46;
            p.save();
            p.setClipPath(panel);
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);   // pixel art: sharp pixels
            // a silhouette fades into the colour picture as it's picked
            const qreal a = starterAlpha[i];
            QRectF dst(cx - iw / 2, cy - h / 2, iw, h);
            if (happy && i == st.sel)
            {
                // three quick hops with a side-to-side wiggle, dying away
                const double fade = 1.0 - happyT / HappySecs;
                const double hop = std::fabs(std::sin(happyT * M_PI * 3.0 / HappySecs)) * h * 0.07 * fade;
                const double tilt = std::sin(happyT * 2 * M_PI * 5.0) * 7.0 * fade;
                p.translate(cx, cy + h / 2 - hop);   // tilt about its feet
                p.rotate(tilt);
                p.translate(-cx, -(cy + h / 2));
            }
            if (pre || a >= 0.999) p.drawImage(dst, img);
            else
            {
                p.setOpacity(0.85);
                p.drawImage(dst, sil);
                p.setOpacity(a);
                p.drawImage(dst, img);
            }
            p.restore();
        }
        p.setPen(borderPen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(panel);
        // tap area: the panel's middle strip (its slanted edges' midpoints), so the wide picked
        // panel's bounding box doesn't cover its neighbours
        starterRects.push_back({QRectF(tapL + lean * 0.5, topY, tapR - tapL, panelH).intersected(QRectF(safeArea.left(), topY, safeArea.width(), panelH)), i});
    }

    // the caption bar (as the game's: "The Grass-type Pokemon / Snivy"), kept clear of the
    // on-screen controls; then the question with Yes / No
    const QRectF sr = safeRect.isEmpty() ? QRectF(0, 0, W, H) : safeRect;
    const qreal s = panelScale(int(sr.height()));
    const int unit = std::max(1, int(s + 0.5));
    QFont big = pixelFont(unit), small = pixelFont(std::max(1, unit * 3 / 4));
    const qreal barH = 34 * s, barY = std::min(bottomY, sr.bottom()) - barH - 6 * s;
    QRectF bar(sr.left() + 8 * s, barY, sr.width() - 16 * s, barH);
    auto shadowText = [&](const QRectF& r, int align, const QString& t, const QColor& c = QColor(248, 248, 248)) {
        p.setPen(QColor(0, 0, 0, 160));
        p.drawText(r.translated(std::max(1.0, s * 0.8), std::max(1.0, s * 0.8)), align, t);
        p.setPen(c);
        p.drawText(r, align, t);
    };
    QPainterPath bp;
    bp.addRoundedRect(bar, 7 * s, 7 * s);
    p.fillPath(bp, QColor(10, 10, 14, 190));
    const StarterInfo& info = set[st.sel];
    // the gift: Bianca's message in a speech box above the bar
    if (st.set == 1 && !st.msg.empty() && st.step != (int)PselAsk)
    {
        QFontMetricsF mfm(big);
        const qreal lineH = 16 * s, boxH = lineH * 2 + 12 * s;
        QRectF box(bar.left(), bar.top() - 6 * s - boxH, bar.width(), boxH);
        QPainterPath mp;
        mp.addRoundedRect(box, 7 * s, 7 * s);
        p.fillPath(mp, QColor(250, 250, 252, 245));
        p.setPen(QPen(info.band, std::max(1.5, 1.4 * s)));
        p.drawPath(mp);
        p.setFont(big);
        qreal y = box.top() + 6 * s;
        for (size_t li = 0; li < st.msg.size() && li < 2; li++, y += lineH)
            paintLine(p, st.msg[li], QPointF(box.left() + 12 * s, y + (lineH + mfm.ascent() - mfm.descent()) / 2));
        if (st.more)
        {
            const qreal a = 5 * s;
            QPointF c(box.right() - 14 * s, box.bottom() - 9 * s);
            QPainterPath tri;
            tri.moveTo(c + QPointF(-a, -a * 0.6)); tri.lineTo(c + QPointF(a, -a * 0.6)); tri.lineTo(c + QPointF(0, a * 0.6)); tri.closeSubpath();
            p.fillPath(tri, info.band);
        }
    }
    // The description card (2026-12-05: the lead picked "B" of three in-game mock-ups, then asked
    // for it folded behind a round button). A round button top left with a little monster on it
    // (tap it, or Y) opens it: the card grows out of the button as an opening circle, a dark sheet
    // from off the left edge to a slant parallel to the panels', and the panels move right to make
    // room (cardW above), so nothing ever covers the Pokemon. The button stays where it is (it
    // closes the card again). The card: what it's good for, its evolutions (pictures from the ROM,
    // how each is reached), the moves it knows at Lv. 5 and the next ones it learns (the ROM's
    // learnset; renderRomPictures). When the pick changes the old contents fade out (FadeOut ms),
    // then the new in (FadeIn ms), by the clock, so it looks the same whatever the paint rate (a
    // headless test window paints only for its pictures). Not once it's been received.
    const int want = cardBtnOn ? (st.set ? 4 : 0) + st.sel : -1;
    const long long nowMs = clock.nowMs();
    if (want != descShown)
    {
        // (the first card of a screen, or back from Yes / No: no fade out, it just fades in)
        descPrev = (descShown >= 0 && want >= 0) ? descShown : -1;
        descShown = want;
        descChangeMs = nowMs;
    }
    const qreal FadeOut = 110, FadeIn = 170;
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    const bool phoneUi = true;
#else
    static const bool phoneUi = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
#endif
    const qreal br = 15 * s;   // the button's radius
    const QPointF btnC(safeArea.left() + 14 * s + br, topY + 12 * s + br);
    const qreal cardLeftX = safeArea.left() + safeArea.width() * 0.42 - lean * 0.5 - gap / 2;   // the sheet's slanted edge, bottom
    const QRectF cardBox(safeArea.left() + 14 * s, topY + 12 * s, cardLeftX - safeArea.left() - 26 * s, bar.top() - 8 * s - (topY + 12 * s));
    // the circle the card opens in: from the button to the sheet's farthest corner
    QPainterPath reveal;
    {
        qreal farthest = 0;   // (not "far": a macro in Windows' headers)
        for (const QPointF& c : {QPointF(cardLeftX + lean, topY), QPointF(cardLeftX, bottomY), QPointF(-lean * 2, bottomY), QPointF(-lean * 2, topY)})
            farthest = std::max(farthest, std::hypot(c.x() - btnC.x(), c.y() - btnC.y()));
        const qreal rr = std::max<qreal>(br, farthest * descRoom);
        reveal.addEllipse(btnC, rr, rr);
    }
    const int shownNow = descShown >= 0 ? descShown : descPrev;
    const QColor cardBand = shownNow >= 0 ? (shownNow / 4 ? Partners : Starters)[shownNow % 4].band : info.band;
    auto drawCardBack = [&]()
    {
        if (descRoom <= 0.01) return;
        p.save();
        p.setClipPath(reveal);
        QPainterPath sheet;
        sheet.moveTo(-lean * 2, topY);
        sheet.lineTo(cardLeftX + lean, topY);
        sheet.lineTo(cardLeftX, bottomY);
        sheet.lineTo(-lean * 2, bottomY);
        sheet.closeSubpath();
        QLinearGradient g(0, topY, 0, bottomY);
        g.setColorAt(0, QColor(18, 20, 28, 246));
        g.setColorAt(1, QColor(10, 11, 16, 246));
        p.fillPath(sheet, g);
        // a stripe in the type's colour inside the slanted edge, then the panels' white border
        const qreal sw = 4 * s;
        QPainterPath stripe;
        stripe.moveTo(cardLeftX + lean - sw * 2.2, topY);
        stripe.lineTo(cardLeftX + lean - sw * 1.2, topY);
        stripe.lineTo(cardLeftX - sw * 1.2, bottomY);
        stripe.lineTo(cardLeftX - sw * 2.2, bottomY);
        stripe.closeSubpath();
        p.fillPath(stripe, cardBand);
        p.setPen(borderPen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(sheet);
        p.restore();
    };
    // how a stage is reached (the game's evolution methods; tools/species/evolutions.py)
    auto howText = [&](int method, int param) -> QString {
        if (method == 4) return QString("Lv. %1").arg(param);
        if (method >= 1 && method <= 3) return "Friendship";
        if (method == 8 || method == 19 || method == 20)
        {
            const std::optional<Item> it = itemOf(param);
            return it ? it->name : QString("An item");
        }
        if (method == 5 || method == 6) return "Trade";
        return "Special";
    };
    auto moveOf = [&](int id) -> std::pair<QString, int> {
        GameData::MoveInfo mi;
        return GameData::Move(id, mi) ? std::pair<QString, int>{mi.name, mi.type} : std::pair<QString, int>{QString("Move %1").arg(id), 0};
    };
    auto drawCard = [&](int which, qreal alpha)
    {
        if (which < 0 || alpha <= 0.01 || descRoom <= 0.01) return;
        const MonDesc& d = (which / 4 ? PartnerDesc : StarterDesc)[which % 4];
        const StarterInfo& in = (which / 4 ? Partners : Starters)[which % 4];
        const MonMore& more = monMore[which / 4][which % 4];
        p.save();
        p.setClipPath(reveal);
        p.setOpacity(alpha * std::min<qreal>(1, descRoom * 1.6));
        const qreal pad = 6 * s;
        const QRectF R = cardBox.adjusted(pad, 0, -pad, -pad);
        const QFont titleF = pixelFont(unit), textF = pixelFont(std::max(1, int(s * 0.66)));
        QFontMetricsF tfm(titleF), sfm(textF);
        const QString tag = QString::fromUtf8(d.tag);
        const QString title = tag.section(QString::fromUtf8(" · "), 0, 0), sub = tag.section(QString::fromUtf8(" · "), 1);
        // the title and its line beside the button
        const qreal hx = btnC.x() + br + 8 * s;
        const QRectF head(hx, btnC.y() - br, R.right() - hx, 2 * br);
        const qreal headH = tfm.height() + (sub.isEmpty() ? 0 : sfm.height());
        qreal y = head.center().y() - headH / 2;
        p.setFont(titleF);
        shadowText(QRectF(head.left(), y, head.width(), tfm.height()), Qt::AlignLeft | Qt::AlignVCenter, title, in.band.lighter(165));
        y += tfm.height();
        if (!sub.isEmpty())
        {
            p.setFont(textF);
            shadowText(QRectF(head.left(), y, head.width(), sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, sub, QColor(170, 176, 196));
        }
        y = std::max(head.bottom(), y + sfm.height()) + 6 * s;
        p.setPen(QPen(QColor(255, 255, 255, 40), std::max(1.0, s * 0.7)));
        p.drawLine(QPointF(R.left(), y), QPointF(R.right(), y));
        y += 6 * s;
        // the moves: the 4 known at Lv. 5 (the last 4 learned by then; the hand-written list
        // without a ROM) and the next ones it learns
        std::vector<std::pair<QString, int>> nowMoves;
        std::vector<std::tuple<int, QString, int>> later;
        if (!more.learn.empty())
        {
            std::vector<int> ids;
            for (const auto& [lv, mv] : more.learn)
                if (lv <= 5) { ids.erase(std::remove(ids.begin(), ids.end(), mv), ids.end()); ids.push_back(mv); }
                else if (std::find(ids.begin(), ids.end(), mv) == ids.end()) { auto [n, t] = moveOf(mv); later.push_back({lv, n, t}); }
            if (ids.size() > 4) ids.erase(ids.begin(), ids.end() - 4);
            for (int mv : ids) nowMoves.push_back(moveOf(mv));
        }
        else
            for (const DescMove& m : d.moves) if (m.name) nowMoves.push_back({QString::fromUtf8(m.name), m.type});
        // the text (the evolution sentence goes: the row below shows it), every move it names
        // in that move's type colour
        QString plain = QString::fromUtf8(d.text);
        plain.remove(QRegularExpression("\\s*At Lv\\. \\d+ it becomes [^.]+\\."));
        std::vector<std::pair<QString, int>> named = nowMoves;
        for (const DescMove& m : d.moves) if (m.name) named.push_back({QString::fromUtf8(m.name), m.type});
        QString html = plain.toHtmlEscaped();
        for (const auto& nm : named)
            html.replace(QRegularExpression("\\b" + QRegularExpression::escape(nm.first) + "\\b(?![^<]*</span>)"),
                         QString("<span style=\"color:%1\">%2</span>").arg((nm.second == 0 ? QColor(214, 204, 140) : MonTypeColors[nm.second % 18].lighter(135)).name()).arg(nm.first));   // Normal: khaki (its grey reads as white)
        QTextDocument doc, shade;
        for (QTextDocument* dd : {&doc, &shade}) { dd->setDefaultFont(textF); dd->setDocumentMargin(0); dd->setTextWidth(R.width()); }
        doc.setHtml(html);
        shade.setPlainText(plain);
        auto drawDoc = [&](QTextDocument& dd, const QColor& c, qreal off) {
            p.save();
            p.translate(R.left() + off, y + off);
            QAbstractTextDocumentLayout::PaintContext ctx;
            ctx.palette.setColor(QPalette::Text, c);
            dd.documentLayout()->draw(&p, ctx);
            p.restore();
        };
        drawDoc(shade, QColor(0, 0, 0, 160), std::max(1.0, s * 0.8));
        drawDoc(doc, QColor(232, 234, 240), 0);
        y += doc.size().height() + 8 * s;
        // what's left: the evolution row's pictures get what the move lists don't need
        const qreal labelH = sfm.height() + 3 * s, rowGap = 2.5 * s, rowH = sfm.height() + 2.5 * s;
        const int moveRows = 4;
        const qreal movesNeed = labelH + moveRows * rowH + (moveRows - 1) * rowGap;
        const bool evoRow = more.evo.size() > 1;
        qreal picH = 0;
        if (evoRow) picH = std::clamp<qreal>(R.bottom() - y - movesNeed - labelH - sfm.height() - 10 * s, 0, 44 * s);
        if (evoRow && picH >= 12 * s)
        {
            p.setFont(textF);
            shadowText(QRectF(R.left(), y, R.width(), sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, "Evolves", QColor(150, 156, 176));
            y += labelH;
            const int n = int(more.evo.size());
            const qreal cw = R.width() / n;
            for (int k = 0; k < n; k++)
            {
                const MonStage& stg = more.evo[k];
                const QRectF cell(R.left() + k * cw, y, cw, picH);
                if (!stg.pic.isNull())
                {
                    // whole pixels when it fits, else scaled down to the row
                    const qreal f = std::min<qreal>({picH / stg.pic.height(), (cw - 28 * s) / stg.pic.width(), qreal(std::max(1, int(picH / stg.pic.height())))});
                    const QSizeF sz(stg.pic.width() * f, stg.pic.height() * f);
                    p.save();
                    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
                    if (k > 0) p.setOpacity(p.opacity() * 0.85);
                    p.drawImage(QRectF(cell.center().x() - sz.width() / 2, cell.bottom() - sz.height(), sz.width(), sz.height()), stg.pic);
                    p.restore();
                }
                const QString nm = SpeciesOr(stg.species, QString("#%1").arg(stg.species));
                shadowText(QRectF(cell.left(), cell.bottom() + 2 * s, cw, sfm.height()), Qt::AlignHCenter | Qt::AlignVCenter,
                           sfm.elidedText(nm, Qt::ElideRight, cw - 4 * s), k == 0 ? QColor(248, 248, 250) : QColor(200, 204, 216));
                if (k > 0)
                {
                    // the arrow between two stages, how it's reached above it
                    const QPointF a(cell.left(), cell.center().y() + 4 * s);
                    const qreal aw = 4 * s;
                    QPainterPath tri;
                    tri.moveTo(a + QPointF(-aw * 0.6, -aw)); tri.lineTo(a + QPointF(aw * 0.8, 0)); tri.lineTo(a + QPointF(-aw * 0.6, aw)); tri.closeSubpath();
                    p.fillPath(tri, in.band.lighter(140));
                    shadowText(QRectF(a.x() - cw * 0.5, a.y() - aw - 2 * s - sfm.height(), cw, sfm.height()), Qt::AlignHCenter | Qt::AlignVCenter,
                               howText(stg.method, stg.param), in.band.lighter(165));
                }
            }
            y += picH + sfm.height() + 8 * s;
        }
        // two columns: what it knows now, what it learns next (the level on the right)
        const qreal colGap = 6 * s, colW = (R.width() - colGap) / 2;
        p.setFont(textF);
        shadowText(QRectF(R.left(), y, colW, sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, "Knows at Lv. 5", QColor(150, 156, 176));
        if (!later.empty())
            shadowText(QRectF(R.left() + colW + colGap, y, colW, sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, "Learns next", QColor(150, 156, 176));
        y += labelH;
        const int fit = std::clamp(int((R.bottom() - y + rowGap) / (rowH + rowGap)), 0, moveRows);
        auto pill = [&](const QRectF& row, const QString& name, int type, const QString& right)
        {
            QPainterPath rp;
            rp.addRoundedRect(row, 4 * s, 4 * s);
            const QColor col = name.isEmpty() ? QColor(70, 70, 78) : MonTypeColors[type % 18];
            p.fillPath(rp, QColor(255, 255, 255, 14));
            p.save();
            p.setClipPath(rp);
            QLinearGradient g(row.left(), 0, row.left() + row.width() * 0.7, 0);
            g.setColorAt(0, QColor(col.red(), col.green(), col.blue(), 120));
            g.setColorAt(1, QColor(col.red(), col.green(), col.blue(), 0));
            p.fillRect(row, g);
            p.fillRect(QRectF(row.left(), row.top(), 3 * s, row.height()), col.lighter(115));
            p.restore();
            p.setPen(QPen(QColor(col.red(), col.green(), col.blue(), 150), std::max(1.0, s * 0.8)));
            p.setBrush(Qt::NoBrush);
            p.drawPath(rp);
            const QRectF tr = row.adjusted(8 * s, 0, -5 * s, 0);
            const qreal rw = right.isEmpty() ? 0 : sfm.horizontalAdvance(right) + 4 * s;
            shadowText(tr.adjusted(0, 0, -rw, 0), Qt::AlignLeft | Qt::AlignVCenter,
                       name.isEmpty() ? QString::fromUtf8("—") : sfm.elidedText(name, Qt::ElideRight, tr.width() - rw), QColor(248, 248, 250));
            if (!right.isEmpty()) shadowText(tr, Qt::AlignRight | Qt::AlignVCenter, right, QColor(170, 176, 196));
        };
        for (int r = 0; r < fit; r++)
        {
            const qreal ry = y + r * (rowH + rowGap);
            if (r < int(nowMoves.size())) pill(QRectF(R.left(), ry, colW, rowH), nowMoves[r].first, nowMoves[r].second, QString());
            else pill(QRectF(R.left(), ry, colW, rowH), QString(), 0, QString());
            if (r < int(later.size()))
                pill(QRectF(R.left() + colW + colGap, ry, colW, rowH), std::get<1>(later[r]), std::get<2>(later[r]), QString("Lv. %1").arg(std::get<0>(later[r])));
        }
        p.restore();
    };
    // the button: dark, a ring in the type's colour, a little monster (drawn here: a round body,
    // two pointed ears, big eyes, cheeks, a smile, feet) in that colour; closed, a soft ring
    // pulses out of it now and then so it's found; Y beside it on a computer
    auto drawButton = [&]()
    {
        if (!cardBtnOn) return;
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor band = info.band;
        if (!descOpen)
        {
            const qreal ph = (nowMs % 2400) / 2400.0;
            if (ph < 0.6)
            {
                const qreal q = ph / 0.6;
                p.setPen(QPen(QColor(band.red(), band.green(), band.blue(), int(150 * (1 - q))), std::max(1.5, 1.6 * s)));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(btnC, br * (1 + 0.45 * q), br * (1 + 0.45 * q));
            }
        }
        QRadialGradient bg(btnC - QPointF(br * 0.3, br * 0.4), br * 1.4);
        bg.setColorAt(0, QColor(40, 44, 58, 245));
        bg.setColorAt(1, QColor(14, 15, 21, 245));
        p.setBrush(bg);
        p.setPen(QPen(descOpen ? QColor(248, 248, 248) : band.lighter(130), std::max(1.5, 1.8 * s)));
        p.drawEllipse(btnC, br, br);
        const qreal u = br / 10.0;
        const QPointF c = btnC + QPointF(0, 0.6 * u);
        const QColor body = band.lighter(150), edge = band.darker(170);
        QPainterPath ears;
        ears.moveTo(c + QPointF(-5.6 * u, -1.5 * u)); ears.lineTo(c + QPointF(-5.2 * u, -7.6 * u)); ears.lineTo(c + QPointF(-1.2 * u, -4.2 * u)); ears.closeSubpath();
        ears.moveTo(c + QPointF(5.6 * u, -1.5 * u)); ears.lineTo(c + QPointF(5.2 * u, -7.6 * u)); ears.lineTo(c + QPointF(1.2 * u, -4.2 * u)); ears.closeSubpath();
        QPainterPath mon;
        mon.addRoundedRect(QRectF(c.x() - 6.2 * u, c.y() - 5 * u, 12.4 * u, 10.4 * u), 5.2 * u, 5.2 * u);
        mon.addEllipse(c + QPointF(-3.2 * u, 5.4 * u), 2 * u, 1.3 * u);   // feet
        mon.addEllipse(c + QPointF(3.2 * u, 5.4 * u), 2 * u, 1.3 * u);
        mon = mon.united(ears);
        p.setPen(QPen(edge, std::max(1.0, 0.9 * u)));
        p.setBrush(body);
        p.drawPath(mon);
        p.setPen(Qt::NoPen);
        for (int side : {-1, 1})
        {
            const QPointF e = c + QPointF(side * 2.4 * u, -0.8 * u);
            p.setBrush(QColor(255, 255, 255));
            p.drawEllipse(e, 1.7 * u, 2.0 * u);
            p.setBrush(QColor(28, 30, 40));
            p.drawEllipse(e + QPointF(side * 0.2 * u, 0.4 * u), 1.0 * u, 1.25 * u);
            p.setBrush(QColor(255, 255, 255));
            p.drawEllipse(e + QPointF(side * 0.2 * u - 0.4 * u, -0.2 * u), 0.4 * u, 0.4 * u);
            p.setBrush(QColor(255, 140, 170, 170));
            p.drawEllipse(c + QPointF(side * 4.2 * u, 1.8 * u), 1.1 * u, 0.7 * u);   // cheeks
        }
        QPainterPath smile;
        smile.moveTo(c + QPointF(-1.4 * u, 2.0 * u));
        smile.quadTo(c + QPointF(0, 3.4 * u), c + QPointF(1.4 * u, 2.0 * u));
        p.setPen(QPen(QColor(28, 30, 40), std::max(1.0, 0.7 * u), Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(smile);
        if (!phoneUi && !descOpen)
        {
            // the key, as a small badge on its lower right
            const QPointF kc = btnC + QPointF(br * 0.78, br * 0.78);
            const qreal kr = 6 * s;
            p.setBrush(QColor(248, 248, 248));
            p.setPen(Qt::NoPen);
            p.drawEllipse(kc, kr, kr);
            p.setFont(pixelFont(std::max(1, int(s * 0.66))));
            p.setPen(QColor(20, 22, 30));
            p.drawText(QRectF(kc.x() - kr, kc.y() - kr, 2 * kr, 2 * kr), Qt::AlignCenter, "Y");
        }
        p.restore();
        const qreal hit = br + 6 * s;
        starterRects.push_back({QRectF(btnC.x() - hit, btnC.y() - hit, 2 * hit, 2 * hit), 20});
    };
    drawCardBack();
    {
        const qreal t = qreal(nowMs - descChangeMs);
        const qreal inStart = descPrev >= 0 ? FadeOut : 0;
        if (descPrev >= 0 && t < FadeOut) drawCard(descPrev, 1 - t / FadeOut);
        const qreal kk = std::clamp((t - inStart) / FadeIn, qreal(0), qreal(1));
        drawCard(descShown, kk * kk * (3 - 2 * kk));   // smoothstep
        if ((descShown >= 0 && t < inStart + FadeIn) || (descRoom > 0 && descRoom < 1) || (cardBtnOn && !descOpen))
            starterAnimating = true;   // keep redrawing while it fades, opens or pulses
    }
    drawButton();
    if (st.step == (int)PselAsk)
    {
        p.setFont(big);
        shadowText(bar.adjusted(12 * s, 0, -12 * s, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   st.set ? "Does that sound good to you?" : "Is this the Pokémon you want?");
        // Yes / No above the bar, right
        const qreal bw = 64 * s, bh = 22 * s;
        const MenuStyle::Theme you = MenuStyle::ForPlayer(st.rosa);
        for (int k2 = 0; k2 < 2; k2++)
        {
            QRectF b(bar.right() - bw, bar.top() - (2 - k2) * (bh + 5 * s), bw, bh);
            QPainterPath pp;
            pp.addRoundedRect(b, bh / 2, bh / 2);
            const bool on = k2 == (st.set ? st.yesNo : starterYesNo);
            // the highlighted one in the player's colours (2026-12-03, the lead: "pink for Rosa";
            // MenuStyle::ForPlayer, as the menus and the field's Yes / No): their colour down to a
            // darker tone, the selection ring, text on the accent
            if (on)
            {
                QLinearGradient fill(b.topLeft(), b.bottomLeft());
                fill.setColorAt(0, you.you);
                fill.setColorAt(1, QColor::fromRgbF(you.you.redF() * 0.6, you.you.greenF() * 0.6, you.you.blueF() * 0.6));
                p.fillPath(pp, fill);
                MenuStyle::DrawSelection(p, pp, std::max<qreal>(2.0, 2.0 * s), you, true);
            }
            else
            {
                p.fillPath(pp, QColor(250, 250, 252));
                p.setPen(QPen(QColor(248, 248, 248), std::max(1.5, 1.2 * s)));
                p.drawPath(pp);
            }
            p.setFont(big);
            p.setPen(on ? you.onAccent : TextColor);
            p.drawText(b, Qt::AlignCenter, k2 == 0 ? "Yes" : "No");
            starterRects.push_back({b, 10 + k2});
        }
    }
    else if (pre)
    {
        p.setFont(big);
        shadowText(bar, Qt::AlignCenter, "Choose a Pokémon.");
    }
    else
    {
        // the type in its colour, then the name
        QRectF in = bar.adjusted(12 * s, 2 * s, -12 * s, -2 * s);
        p.setFont(small);
        QFontMetricsF sfm(small);
        QString pre1 = "The ", typeWord = st.set ? QString(info.type) : QString("%1-type").arg(info.type), post = QString::fromUtf8(" Pokémon");
        qreal tw = sfm.horizontalAdvance(pre1 + typeWord + post);
        qreal tx = in.center().x() - tw / 2, ty = in.top(), th = in.height() / 2;
        shadowText(QRectF(tx, ty, tw, th), Qt::AlignLeft | Qt::AlignVCenter, pre1);
        tx += sfm.horizontalAdvance(pre1);
        shadowText(QRectF(tx, ty, tw, th), Qt::AlignLeft | Qt::AlignVCenter, typeWord, info.band.lighter(150));
        tx += sfm.horizontalAdvance(typeWord);
        shadowText(QRectF(tx, ty, tw, th), Qt::AlignLeft | Qt::AlignVCenter, post);
        p.setFont(big);
        shadowText(QRectF(in.left(), in.top() + th, in.width(), th), Qt::AlignCenter, info.name);
        if (choosing)
        {
            p.setFont(small);
            shadowText(in, Qt::AlignRight | Qt::AlignVCenter, "A: choose");   // (Y: the card, on its button)
        }
    }
}
