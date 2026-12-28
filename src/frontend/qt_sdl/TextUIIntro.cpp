/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).
    The new game's screens: boy / girl, a character alone, Hugh's, Juniper's dream. TextUI.h; TextUI.cpp reads them.
*/

#include <algorithm>
#include <cmath>

#include <QFont>
#include <QFontMetricsF>
#include <QPainterPath>

#include "PanelStyle.h"
#include "MenuScreens.h"
#include "TextUI.h"
#include "TextUIShared.h"

using namespace melonDS;
using namespace TextUIShared;

void TextUI::paintIntro(QPainter& p, int winW, int winH)
{
    dream.standAbove(talkBoxTop(p));
    paintGender(p, winW, winH);   // the boy / girl screen, and the screens with one character, in the game's style
    return;
    syncRomPictures();
    const Intro& in = state.intro;
    const qreal s = panelScale(winH);
    const int unit = std::max(1, int(s + 0.5));
    // a backdrop like the game's: dark, lighter at the top
    QLinearGradient bg(0, 0, 0, winH);
    bg.setColorAt(0, QColor(40, 84, 150));
    bg.setColorAt(0.35, QColor(22, 28, 44));
    bg.setColorAt(1, QColor(14, 16, 24));
    p.fillRect(QRectF(0, 0, winW, winH), bg);

    QFont big = pixelFont(unit), small = pixelFont(std::max(1, unit * 2 / 3));
    // portraits end above the labels, which sit just above the game's message box (DS row 144)
    const qreal top = winH * 0.06, bottom = winH * (144.0 / 192.0) - 34 * panelScale(winH);
    const char* labels[2] = {"Boy", "Girl"};
    // "Your name is ..., right?" shows the player, the rival's "..., right?" shows Hugh
    int single = in.who == 2 ? 2 : in.who == 1 ? in.sel : -1;   // the intro keeps the choice
    for (int i = 0; i < 3; i++)
    {
        bool on = in.pre || (single >= 0 ? i == single : i == in.sel);
        if (single >= 0 ? !on : i == 2) continue;
        if (single < 0 && !in.choosing && !on) continue;   // "You're a boy, right?": only the one picked
        qreal cx = (in.choosing || in.pre) ? winW * (i == 0 ? 0.33 : 0.67) : winW * 0.5;
        qreal h = (bottom - top) * (on ? 1.0 : 0.9);
        const QImage& img = portraits[i];
        QRectF dst;
        if (!img.isNull())
        {
            qreal w = h * img.width() / img.height();
            dst = QRectF(cx - w / 2, bottom - h, w, h);
            if (on && !in.pre)   // a soft light under the one picked
            {
                QRadialGradient glow(QPointF(cx, bottom - h * 0.45), h * 0.55);
                glow.setColorAt(0, QColor(255, 255, 255, 70));
                glow.setColorAt(1, QColor(255, 255, 255, 0));
                p.fillRect(QRectF(cx - h * 0.6, bottom - h * 1.0, h * 1.2, h * 1.05), glow);
            }
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.setOpacity(on ? 1.0 : 0.4);
            p.drawImage(dst, img);
            p.restore();
        }
        else dst = QRectF(cx - h * 0.2, bottom - h, h * 0.4, h);
        if (in.choosing)
        {
            // the label under the figure: highlighted on the one picked
            QFontMetricsF fm(big);
            qreal lw = fm.horizontalAdvance(labels[i]) + 20 * s, lh = fm.height() + 6 * s;
            QRectF lr(cx - lw / 2, bottom + 4 * s, lw, lh);
            QPainterPath path;
            path.addRoundedRect(lr, lh / 2, lh / 2);
            p.fillPath(path, on ? QColor(250, 250, 252) : QColor(255, 255, 255, 40));
            p.setFont(big);
            p.setPen(on ? QColor(40, 104, 224) : QColor(220, 224, 236));
            p.drawText(lr, Qt::AlignCenter, labels[i]);
            introRects.push_back({dst.united(lr), i});
        }
    }
    if (in.choosing)
    {
        p.setFont(small);
        p.setPen(QColor(200, 208, 224));
        p.drawText(QRectF(0, 2 * s, winW, 14 * s), Qt::AlignCenter,
                   QString::fromUtf8("← → or click to choose   ·   A / click again to confirm"));
    }
}

// The boy / girl screen like the game's own (save state of 2026-11-19 22:16): dark, a blue band
// at the top, a white chevron frame each side pointing at the middle, a grey line behind, and
// the two characters as large busts. Here the busts are their battle sprites from the ROM; the one
// picked fades up to full and the other fades down (out, once it's confirmed).
bool TextUI::introYesNo() const
{
    const Menu& m = state.menu;
    return state.intro.valid && m.valid && m.items.size() == 2 && m.items[0].compare("Yes", Qt::CaseInsensitive) == 0
           && m.items[1].compare("No", Qt::CaseInsensitive) == 0;
}

// A touch on the boy / girl screen (or its Yes / No). Picking a side moves the game's choice with
// Left / Right, OK presses A; a tap while the game isn't taking keys (mid-slide) is kept and sent
// when it is (the game drops presses then).
void TextUI::introTap(int code)
{
    const Intro& in = state.intro;
    if (code == 3 || code == 4) { if (introYesNo()) choose(code - 3); return; }
    if (!in.choosing) return;
    int want = code == 2 ? 2 : (code == in.sel ? -1 : code);   // the side already picked: nothing to move
    if (want < 0) return;
    if (in.input && presses.empty())
    {
        presses.push_back(want == 0 ? BtnLeft : want == 1 ? BtnRight : BtnA);
        pressTimer = 0;
    }
    else introPending = want;
    stateVersion++;
}

// Large buttons for touch, in the safe area (clear of the on-screen controls): Boy / Girl / OK
// while choosing; Yes / No instead of the game's small menu whenever the intro asks.
void TextUI::paintIntroButtons(QPainter& p, int winW, int winH)
{
    const Intro& in = state.intro;
    const bool yesNo = introYesNo();
    if (!in.choosing && !yesNo) return;
    const qreal s = panelScale(winH);
    const int unit = std::max(1, int(s + 0.5));
    QFont f = pixelFont(unit);
    const qreal bh = 34 * s, gap = 10 * s;
    // above the game's message box (its bottom 6 tile rows)
    qreal y = winH * (1 - 52.0 / 192) - bh - 6 * s;
    for (const QRectF& mr : messageRects)   // (a message box grown taller: above it)
        if (mr.bottom() > winH * 0.5) y = std::min(y, mr.top() - bh - 6 * s);
    // the player (Rosa once the girl is picked, and on every later Yes / No), Nate before
    const bool youRosa = !in.pre && in.sel == 1;
    // the highlighted button in a player's colours (2026-12-03, the lead: "pink for Rosa"): the
    // menus' MenuStyle::ForPlayer, its primary fill and bright rim; Boy / Girl each their own,
    // Yes / No the player's once picked (Nate's before)
    auto button = [&](const QRectF& r, const QString& label, bool on, bool rosa, int code) {
        const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
        // the Duo look (2026-12-03, the lead picked it from three): a dark game button, the
        // highlighted one tinted in the player's colour with the menus' animated selection rim
        const QRectF rr = r.translated(0, -2 * s);
        const qreal rad = 10 * s;
        if (on) PanelStyle::GameButton(p, rr.toRect(), t.you, rad);
        else PanelStyle::GameButton(p, rr.toRect(), PanelStyle::Duo::Line, rad, false);
        if (on)
        {
            QPainterPath sel;
            sel.addRoundedRect(rr.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), rad + 3 * s, rad + 3 * s);
            MenuStyle::DrawSelection(p, sel, std::max<qreal>(2, 1.4 * s), t, true);
        }
        p.setFont(f);
        PanelStyle::OutlinedText(p, rr.toRect(), Qt::AlignCenter, label, on ? QColor(Qt::white) : PanelStyle::Duo::Dim, PanelStyle::Duo::Edge);
        introButtons.push_back({r, code});
    };
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (yesNo)
    {
        const qreal bw = 150 * s;
        // (in.sel: the picked one on the boy / girl screen, the player's sex after it, also on Hugh's)
        const bool rosa = youRosa;
        qreal x = winW - 12 * s - 2 * bw - gap;
        button(QRectF(x, y, bw, bh), "Yes", state.menu.cursor == 0, rosa, 3);
        button(QRectF(x + bw + gap, y, bw, bh), in.who == 0 ? "No, go back" : "No", state.menu.cursor == 1, rosa, 4);
    }
    else
    {
        const qreal bw = 120 * s, okW = 100 * s;
        qreal total = 2 * bw + okW + 2 * gap, x = (winW - total) / 2;
        int sel = in.pre ? -1 : (introPending == 0 || introPending == 1) ? introPending : in.sel;
        button(QRectF(x, y, bw, bh), QString::fromUtf8("♂ Boy"), sel == 0, false, 0);
        button(QRectF(x + bw + gap, y, bw, bh), QString::fromUtf8("♀ Girl"), sel == 1, true, 1);
        button(QRectF(x + 2 * (bw + gap), y, okW, bh), "OK", introPending == 2, sel == 1, 2);
    }
    p.restore();
}

void TextUI::paintGender(QPainter& p, int winW, int winH)
{
    syncRomPictures();
    const Intro& in = state.intro;
    const qreal W = winW, H = winH, sy = H / 192.0;
    // one character alone (after the choice; "Your name is ..., right?"; the rival's "..., right?")
    const int alone = in.who == 2 ? 2 : in.who == 1 ? in.sel : -1;

    // the one picked grows and brightens, the other shrinks back and dims (out once confirmed).
    // Eased out (fast start, settles in ~0.15 s) so it answers the key at once.
    long long now = clock.nowMs();
    double targetA[2], targetS[2];
    for (int i = 0; i < 2; i++)
    {
        bool picked = !in.pre && i == in.sel;
        targetA[i] = alone >= 0 ? 0.0 : in.pre ? 1.0 : picked ? 1.0 : in.choosing ? 0.3 : 0.0;
        targetS[i] = in.pre ? 1.0 : picked ? 1.22 : 0.9;
    }
    // the picked side takes more of the screen: the two sides meet at 62% / 38%
    // ...and once it's picked ("You're a girl, right?") its panel slides out to fill the screen, the
    // other one off the edge, and the picked character into the middle
    bool confirmed = !in.pre && !in.choosing;
    double targetSplit = in.pre ? 0.5 : confirmed ? (in.sel == 0 ? 1.15 : -0.15) : in.sel == 0 ? 0.62 : 0.38;
    // Nothing is redrawn while it stands still, so the first frame of a switch can come long after
    // the last one: count that gap as one frame (or it would jump straight to the end). Only the
    // screen's first frame jumps (genderLastMs = 0: reset when the screen isn't shown).
    bool first = genderLastMs == 0;
    long long dt = first ? 0 : std::min<long long>(now - genderLastMs, 33);
    genderLastMs = now;
    bool moving = false;
    double k = first ? 1.0 : 1.0 - std::exp(-dt / 40.0);
    for (int i = 0; i < 2; i++)
    {
        genderAlpha[i] += (targetA[i] - genderAlpha[i]) * k;
        if (std::fabs(targetA[i] - genderAlpha[i]) < 0.004) genderAlpha[i] = targetA[i];
        moving |= genderAlpha[i] != targetA[i];
        // the sizes: a timed tween from where it is now (see genderSFrom); the screen's first frame jumps
        if (first) genderSFrom[i] = genderSTo[i] = genderSNow[i] = targetS[i];
        else if (targetS[i] != genderSTo[i]) { genderSFrom[i] = genderSNow[i]; genderSTo[i] = targetS[i]; genderSStartMs[i] = now; }
        if (now - genderSStartMs[i] < GenderTweenMs && genderSFrom[i] != genderSTo[i]) moving = true;
    }
    genderSplit += (targetSplit - genderSplit) * k;
    if (std::fabs(targetSplit - genderSplit) < 0.0005) genderSplit = targetSplit;
    moving |= genderSplit != targetSplit;
    // the bands: blue while the boy is picked (or nobody yet, and for Hugh), pink for the girl;
    // the colour eases across a little slower than the panels move
    const double targetTint = (in.who == 2 || (in.who == 0 && in.pre)) ? 0.0 : in.sel == 1 ? 1.0 : 0.0;
    double kt = first ? 1.0 : 1.0 - std::exp(-dt / 90.0);
    genderTint += (targetTint - genderTint) * kt;
    if (std::fabs(targetTint - genderTint) < 0.003) genderTint = targetTint;
    moving |= genderTint != targetTint;
    genderAnimating = moving;
    auto tint = [&](QColor blue, QColor pink) {
        const double t = genderTint;
        return QColor(int(blue.red() + (pink.red() - blue.red()) * t), int(blue.green() + (pink.green() - blue.green()) * t),
                      int(blue.blue() + (pink.blue() - blue.blue()) * t));
    };
    const QColor bandHi = tint(QColor(34, 88, 170), QColor(206, 74, 140)), bandMid = tint(QColor(30, 70, 140), QColor(168, 58, 116));

    // backdrop: dark grey, the game's blue band (pink for the girl) fading into it at the top
    p.fillRect(QRectF(0, 0, W, H), QColor(26, 26, 28));
    QLinearGradient band(0, 0, 0, H * 0.16);
    band.setColorAt(0, bandHi);
    band.setColorAt(0.45, bandMid);
    band.setColorAt(1, QColor(26, 26, 28));
    p.fillRect(QRectF(0, 0, W, H * 0.16), band);
    // the bottom mirrors the top: a white line, then the band fading in to the bottom edge
    QLinearGradient band2(0, H * 0.84, 0, H);
    band2.setColorAt(0, QColor(26, 26, 28));
    band2.setColorAt(0.55, bandMid);
    band2.setColorAt(1, bandHi);
    p.fillRect(QRectF(0, H * 0.84, W, H * 0.16), band2);

    // the game's checkered panel: 8 DS-pixel squares in two dark greys, shaded darker downward
    const qreal cell = 8 * sy;
    const qreal lineY = H * 0.6;   // the grey line: checkered above it, solid black below (like the game)
    // blackBelow: the one-character screens are solid black under the grey line; the boy / girl
    // panels stay checkered all the way down
    auto checker = [&](const QPainterPath& fullArea, bool blackBelow) {
        QPainterPath area = fullArea;
        if (blackBelow)
        {
            QPainterPath above, below;
            above.addRect(QRectF(0, 0, W, lineY));
            below.addRect(QRectF(0, lineY, W, H - lineY));
            p.fillPath(fullArea.intersected(below), QColor(14, 14, 16));
            area = fullArea.intersected(above);
        }
        // the pattern and its shading are drawn once per window size into an image (the panels
        // are then filled from it, which is much cheaper than a scaled pattern every frame)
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
            shade.setColorAt(0, QColor(40, 60, 110, 70));    // a hint of the blue band at the top
            shade.setColorAt(0.25, QColor(0, 0, 0, 0));
            shade.setColorAt(1, QColor(0, 0, 0, 40));
            cp.fillRect(QRectF(0, 0, W, H), shade);
        }
        p.save();
        p.fillPath(area, QBrush(checkerCache));
        p.restore();
    };
    const QPen borderPen(QColor(248, 248, 248), std::max(2.0, 2.4 * sy), Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
    // the panel runs from the top white line to a matching bottom one; the characters stand in
    // it at full length (the message box covers their legs when it's up, as in the game)
    const qreal topY = H * 0.075, bottomY = H * 0.925, tipY = (topY + bottomY) / 2, panelBottom = bottomY;
    (void)lineY;
    if (alone == 2) { paintRival(p, winW, winH); return; }   // Hugh: our own red screen
    if (in.who == 3) { paintDream(p, winW, winH); return; }   // Juniper's own talk: the dream
    if (alone >= 0)
    {
        // one character, in the middle of Juniper's dream (2026-12-10, card ub0etf90) when the ROM
        // has the choice cut; an uncut ROM keeps the full-width checkered panel between white lines
        if (dreamScene()) paintDreamBackdrop(p, winW, winH);
        else
        {
            QPainterPath panel;
            panel.addRect(QRectF(0, topY, W, bottomY - topY));
            checker(panel, false);
            p.setPen(borderPen);
            p.drawLine(QPointF(0, topY), QPointF(W, topY));
            p.drawLine(QPointF(0, bottomY), QPointF(W, bottomY));
        }
        // Nate / Rosa: their battle sprite standing whole as Hugh's does (Playwright, 2026-12-10:
        // their intro art moved to the name card), its battle intro once as it slides in, on the
        // dream's light and shadow (IntroDream::paintFigure)
        const long long ms = playAlone.elapsed(alone, now);
        playerRect = QRectF();
        playerScale = 0;
        if (const QImage* img = trainerFrame(alone, ms, now))
            playerRect = dream.paintFigure(p, winW, winH, *img, trainerAnim[alone].originX, ms, playerScale);
        return;
    }
    // the two panels and their chevron frames (mirrored), the grey line behind the busts
    const qreal split = genderSplit;
    // x of a point `f` in from the left (side 0) or the right (side 1), the frame shapes measured
    // from where the sides meet (the game's: corner 14.5%, tip 2.3%, lower end 9.5% of the width)
    auto sideX = [&](int side, qreal fromMiddle) { return side == 0 ? W * (split - fromMiddle) : W * (split + fromMiddle); };
    QPainterPath panelPath[2];
    for (int side = 0; side < 2; side++)
    {
        auto X = [&](qreal f) { return f == 0 ? (side == 0 ? 0.0 : W) : sideX(side, 0.5 - f); };
        QPolygonF panel;
        panel << QPointF(X(0), topY) << QPointF(X(0.355), topY) << QPointF(X(0.477), tipY)
              << QPointF(X(0.355), panelBottom) << QPointF(X(0), panelBottom);
        QPainterPath area;
        area.addPolygon(panel);
        area.closeSubpath();
        panelPath[side] = area;
        checker(area, false);
    }
    for (int side = 0; side < 2; side++)
    {
        auto X = [&](qreal f) { return f == 0 ? (side == 0 ? 0.0 : W) : sideX(side, 0.5 - f); };
        // a full border: along the top, in to the tip, back out and along the bottom
        QPolygonF frame;
        frame << QPointF(X(0), topY) << QPointF(X(0.355), topY) << QPointF(X(0.477), tipY)
              << QPointF(X(0.355), bottomY) << QPointF(X(0), bottomY);
        QPen pen = borderPen;
        // (the picked side's frame in its player's colour: the Duo look the lead picked)
        const bool pickedSide = !in.pre && side == in.sel;
        if (pickedSide) pen.setColor(MenuStyle::ForPlayer(side == 1).you);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(frame);
    }

    // the characters: their battle sprites, pixel-sharp at whole device pixels per DS pixel at
    // rest; the grow / shrink is a timed tween drawn smoothly at fractional sizes (2026-12-03:
    // stepping by whole pixels made it snap on a phone, where a step is a third bigger)
    qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    auto easeOut = [](double t) { t = std::clamp(t, 0.0, 1.0); return 1 - (1 - t) * (1 - t) * (1 - t); };
    // a size in device pixels per picture pixel within 6% of a whole number is drawn at that
    // number (pixel-sharp); applied to both ends of the tween, so it lands with no jump
    auto snapK = [](double k) { const double n = std::max(1.0, std::round(k)); return std::fabs(n - k) <= 0.06 * k ? n : k; };
    // the picked one plays its battle intro once (on a switch, or when the screen shows), then
    // stands on its last frame; the other stands (2026-12-02)
    const long long pickedMs = playGender.elapsed(in.pre ? -1 : in.sel, now);
    for (int i = 0; i < 2; i++)
    {
        // the battle sprite playing its intro (Playwright, 2026-12-10: their intro art is the
        // name card's portrait now)
        const QImage* img = trainerFrame(i, !in.pre && i == in.sel ? pickedMs : -1, now);
        if (!img || genderAlpha[i] <= 0.001) continue;
        // the whole figure (the ROM's battle sprite, 2026-12-02: was a bust of official art), 58%
        // of the height (71% once picked) from just under the top line
        const qreal perPx = H * 0.58 / img->height(), top = H * 0.11;
        const qreal h = H * 0.58, w = img->width() * perPx;
        qreal cx = i == 0 ? W * std::min(0.5, split * 0.5) : W * std::max(0.5, split + (1 - split) * 0.5);   // the middle of its side (at most the screen's)
        QRectF base(cx - w / 2, top, w, h);
        // its size now in device pixels per picture pixel: the tween between its two ends
        const double unit = perPx * dpr;
        const double kA = snapK(genderSFrom[i] * unit), kB = snapK(genderSTo[i] * unit);
        const double e = easeOut(double(now - genderSStartMs[i]) / GenderTweenMs);
        const double kf = e >= 1 ? kB : kA + (kB - kA) * e;
        genderSNow[i] = kf / unit;
        genderK[i] = kf;
        const double kRest = snapK(unit);
        const qreal dw = img->width() * kf / dpr, dh = img->height() * kf / dpr;
        // grow around its middle; shrink toward its feet, so it stays standing on the edge of its
        // panel (measured from its resting picture, so the two meet with no jump at rest size)
        const qreal restH = img->height() * kRest / dpr, restMid = base.center().y();
        qreal dy = kf < kRest ? restMid + restH / 2 - dh : restMid - dh / 2;
        p.save();
        // each stays on its own side: the upper half a little past the middle (the game's busts
        // overlap the frames there), the lower half inside its panel
        qreal over = W * 0.05;
        QPainterPath clip;
        clip.addRect(i == 0 ? QRectF(0, 0, std::min(W, W * split + over), tipY) : QRectF(std::max(0.0, W * split - over), 0, W, tipY));
        clip = clip.united(panelPath[i]);
        p.setRenderHint(QPainter::Antialiasing, false);   // the white border covers the clip's edge; much faster
        p.setClipPath(clip);
        p.setOpacity(genderAlpha[i]);
        if (kf == std::floor(kf))
            DrawSprite(p, *img, QPointF(cx - dw / 2, dy), int(kf), dpr);   // at rest: pixel-sharp
        else
        {
            // mid-tween: the picture blown up by whole pixels to the next size up (kept while the
            // frame and size stay), drawn smoothly down to the exact size: every frame a new size
            const int kc = int(std::ceil(kf));
            if (genderBigKey[i] != img->cacheKey() || genderBigK[i] != kc || genderBig[i].isNull())
            {
                genderBig[i] = img->scaled(img->width() * kc, img->height() * kc, Qt::IgnoreAspectRatio, Qt::FastTransformation);
                genderBigKey[i] = img->cacheKey(); genderBigK[i] = kc;
            }
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawImage(QRectF(cx - dw / 2, dy, dw, dh), genderBig[i]);
        }
        p.restore();
        if (in.input) introRects.push_back({base, i});
    }
    genderLog.push_back({double(now), genderK[0], genderK[1]});
    if (genderLog.size() > 120) genderLog.pop_front();
}

// --- Hugh's screens (2026-12-03) ----------------------------------------------------------------
// The professor asking his name, his name card and "Hugh? Did I get that right?". The game's own
// screen there is a red checkered strip across the middle with Hugh's 2D sprite, black below:
// stretched to the window it looked awful (the lead, on the phone, 2026-12-03). Ours keeps its
// idea, red and checkered, but fills the window and moves: a deep red gradient with a vignette
// (drawn once per window size), the checker drifting slowly on the diagonal (one small tile,
// offset by whole device pixels), two soft light bands gliding across and a brighter sweep every
// few seconds, the intro's white lines top and bottom over red bands. Hugh (his battle front from
// the ROM, PokeSprite::renderTrainer) stands whole in the middle on a soft shadow, a light behind
// him, his battle intro played once as he slides up and fades in.

namespace
{
// the reds (a rich red under the Duotone pink): top, middle, bottom of the gradient; the bands
const QColor RivalTop(84, 12, 28), RivalMid(158, 28, 44), RivalLow(44, 6, 16);
const QColor RivalBand(196, 40, 58), RivalBandDeep(120, 18, 34);
double EaseOut(double t) { t = std::clamp(t, 0.0, 1.0); return 1 - (1 - t) * (1 - t) * (1 - t); }
}

void TextUI::paintRivalBackdrop(QPainter& p, int winW, int winH, long long now)
{
    const qreal W = winW, H = winH, sy = H / 192.0;
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const double t = double(now % 3600000) / 1000.0;   // seconds (wraps hourly: no float drift)
    const QSize need(int(std::ceil(W * dpr)), int(std::ceil(H * dpr)));
    if (rivalBase.size() != need || rivalTileDpr != dpr)
    {
        rivalBase = QImage(need, QImage::Format_ARGB32_Premultiplied);
        rivalBase.setDevicePixelRatio(dpr);
        QPainter c(&rivalBase);
        QLinearGradient g(0, 0, 0, H);
        g.setColorAt(0, RivalTop);
        g.setColorAt(0.42, RivalMid);
        g.setColorAt(0.7, QColor(126, 20, 38));
        g.setColorAt(1, RivalLow);
        c.fillRect(QRectF(0, 0, W, H), g);
        QRadialGradient v(QPointF(W / 2, H * 0.46), std::hypot(W, H) * 0.62);
        v.setColorAt(0, QColor(0, 0, 0, 0));
        v.setColorAt(0.55, QColor(0, 0, 0, 0));
        v.setColorAt(1, QColor(16, 0, 6, 190));
        c.fillRect(QRectF(0, 0, W, H), v);
        c.end();
        // the checker: 8 DS-pixel squares (whole device pixels), every other one a little lighter
        const int cell = std::max(2, int(std::lround(8 * sy * dpr)));
        rivalTile = QImage(2 * cell, 2 * cell, QImage::Format_ARGB32_Premultiplied);
        rivalTile.fill(Qt::transparent);
        const QRgb lite = qPremultiply(qRgba(255, 214, 220, 22)), dark = qPremultiply(qRgba(40, 0, 10, 26));
        for (int y = 0; y < 2 * cell; y++)
        {
            QRgb* row = (QRgb*)rivalTile.scanLine(y);
            for (int x = 0; x < 2 * cell; x++) row[x] = ((x < cell) == (y < cell)) ? lite : dark;
        }
        rivalTileDpr = dpr;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.drawImage(QRectF(0, 0, W, H), rivalBase);

    // the checker drifting down-left at ~10 DS pixels a second (whole device pixels: stays crisp)
    {
        const int span = rivalTile.width();
        const int off = int(std::fmod(t * 10 * sy * dpr, double(span)));
        QBrush b(rivalTile);
        QTransform tr;
        tr.scale(1 / dpr, 1 / dpr);
        tr.translate(-off, off);
        b.setTransform(tr);
        p.fillRect(QRectF(0, 0, W, H), b);
    }
    // soft light bands on the diagonal, gliding slowly, and a brighter sweep every 6 s
    {
        const qreal len = std::max(W, H) * 0.9;
        const qreal shift = std::fmod(t * 0.045, 1.0) * len;
        QLinearGradient bands(QPointF(-shift, 0), QPointF(-shift + len * 0.8, len * 0.45));
        bands.setSpread(QGradient::RepeatSpread);
        bands.setColorAt(0, QColor(255, 150, 170, 0));
        bands.setColorAt(0.22, QColor(255, 150, 170, 26));
        bands.setColorAt(0.38, QColor(255, 150, 170, 0));
        bands.setColorAt(0.62, QColor(255, 150, 170, 0));
        bands.setColorAt(0.74, QColor(255, 180, 196, 16));
        bands.setColorAt(0.86, QColor(255, 150, 170, 0));
        bands.setColorAt(1, QColor(255, 150, 170, 0));
        p.fillRect(QRectF(0, 0, W, H), bands);
        const double ph = std::fmod(t, 6.0) / 1.6;   // the sweep crosses in 1.6 s, then rests
        if (ph < 1)
        {
            const qreal x = -W * 0.3 + W * 1.6 * EaseOut(ph);
            QLinearGradient sw(QPointF(x - H * 0.5, 0), QPointF(x + H * 0.15, H * 0.35));
            const int a = int(46 * std::sin(ph * 3.14159265));
            sw.setColorAt(0, QColor(255, 210, 220, 0));
            sw.setColorAt(0.5, QColor(255, 220, 228, a));
            sw.setColorAt(1, QColor(255, 210, 220, 0));
            p.fillRect(QRectF(0, 0, W, H), sw);
        }
    }
    // the bands top and bottom (the intro's look, red here) and the white lines
    const qreal topY = H * 0.075, bottomY = H * 0.925;
    {
        QLinearGradient top(0, 0, 0, topY + H * 0.05);
        top.setColorAt(0, RivalBand);
        top.setColorAt(topY / (topY + H * 0.05), RivalBandDeep);
        top.setColorAt(1, QColor(RivalBandDeep.red(), RivalBandDeep.green(), RivalBandDeep.blue(), 0));
        p.fillRect(QRectF(0, 0, W, topY + H * 0.05), top);
        QLinearGradient bot(0, bottomY - H * 0.05, 0, H);
        bot.setColorAt(0, QColor(RivalBandDeep.red(), RivalBandDeep.green(), RivalBandDeep.blue(), 0));
        bot.setColorAt(H * 0.05 / (H - bottomY + H * 0.05), RivalBandDeep);
        bot.setColorAt(1, RivalBand);
        p.fillRect(QRectF(0, bottomY - H * 0.05, W, H - bottomY + H * 0.05), bot);
        const qreal lw = std::max(2.0, 2.4 * sy);
        p.setPen(QPen(QColor(255, 122, 168, 70), lw * 2.6));   // a pink glow under each line (Duo::Pink)
        p.drawLine(QPointF(0, topY), QPointF(W, topY));
        p.drawLine(QPointF(0, bottomY), QPointF(W, bottomY));
        p.setPen(QPen(QColor(248, 248, 248), lw, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(QPointF(0, topY), QPointF(W, topY));
        p.drawLine(QPointF(0, bottomY), QPointF(W, bottomY));
    }
    p.restore();
}

void TextUI::paintDreamBackdrop(QPainter& p, int winW, int winH)
{
    syncRomPictures();
    const long long now = clock.nowMs();
    // the bloom only as the dream first comes (not between its own screens)
    dream.paintBackdrop(p, winW, winH, dreamUp.elapsed(0, now), now);
}

void TextUI::paintDream(QPainter& p, int winW, int winH)
{
    paintDreamBackdrop(p, winW, winH);
    const long long now = clock.nowMs();
    // her Pokemon from where the intro's own commands are (IntroDream::follow); her entrance from
    // when her talk shows (again after a gap: back from a name screen)
    IntroDream::Talk talk = dream.follow(state.intro.cmd, now);
    talk.shownMs = playDream.elapsed(3, now);
    juniperRect = dream.paintProfessor(p, winW, winH, talk, juniperScale);
    pokemonRect = dream.paintPokemon(p, winW, winH, talk, pokemonScale);
}

void TextUI::paintRival(QPainter& p, int winW, int winH)
{
    const long long now = clock.nowMs();
    const qreal W = winW;
    paintRivalBackdrop(p, winW, winH, now);
    // his battle intro from when the screen shows (again after a gap: the name card, the confirm)
    const long long ms = playAlone.elapsed(2, now);
    const QImage* img = trainerFrame(2, ms, now);
    rivalSprite = QRectF();
    rivalScale = 0;
    if (!img) return;
    const TrainerAnim& a = trainerAnim[2];
    // standing whole as Juniper and the player do (IntroDream::place: whole device pixels, at most
    // 55 % of the height, feet on DS row 133 above the message box, where his shadow shows),
    // rising into place and fading in over 0.45 s
    const IntroDream::Placement at = dream.place(p, winH, img->height(), ms, IntroDream::Slide::Up);
    const qreal dpr = at.dpr, feetY = at.feetY;
    const int k = at.k;
    const double e = at.opacity;
    const qreal w = at.size(img->width()), h = at.size(img->height());
    const qreal footX = W / 2;
    const qreal left = footX - at.size(a.originX), top = feetY - h + at.dy;
    // a light behind him, and his shadow on the floor (a soft dark ellipse, breathing slowly)
    {
        p.save();
        p.setOpacity(e);
        const QPointF mid(footX, feetY - h * 0.5);
        QRadialGradient glow(mid, h * 0.75);
        glow.setColorAt(0, QColor(255, 196, 206, 70));
        glow.setColorAt(0.5, QColor(255, 140, 160, 26));
        glow.setColorAt(1, QColor(255, 140, 160, 0));
        p.fillRect(QRectF(mid.x() - h, mid.y() - h, 2 * h, 2 * h), glow);
        const double breathe = 1 + 0.04 * std::sin(now / 700.0);
        const qreal sw = std::max(w, h * 0.55) * 0.62 * breathe, sh = h * IntroDream::ShadowBelow;
        QRadialGradient sh_(QPointF(footX, feetY), sw);
        sh_.setColorAt(0, QColor(20, 0, 6, 150));
        sh_.setColorAt(0.6, QColor(20, 0, 6, 70));
        sh_.setColorAt(1, QColor(20, 0, 6, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(sh_);
        p.save();
        p.translate(footX, feetY);
        p.scale(1, sh / sw);
        p.translate(-footX, -feetY);
        p.drawEllipse(QPointF(footX, feetY), sw, sw);
        p.restore();
        p.restore();
    }
    p.save();
    p.setOpacity(e);
    DrawSprite(p, *img, QPointF(left, top), k, dpr);
    p.restore();
    rivalSprite = QRectF(std::round(left * dpr) / dpr, std::round(top * dpr) / dpr, w, h);
    rivalScale = k;
}
