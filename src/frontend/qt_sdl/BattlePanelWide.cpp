/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): the battle screen held sideways.
    Members of BattlePanel (BattlePanel.h).
*/

#include <algorithm>
#include <cmath>

#include <QFont>
#include <QLinearGradient>
#include <QPainterPath>

#include "BattlePanel.h"
#include "GameData.h"
#include "MenuScreens.h"
#include "NewGameSetup.h"
#include "PanelStyle.h"
#include "BattlePanelParts.h"
#include "BattlePanelDraw.h"
#include "BattleDraw.h"
#include "UiLook.h"

// --- the battle screen held sideways (the user's design, 2026-12-01) ---------------------------
//
// Every PC window and a phone held sideways (the phone's on-screen controls are hidden in
// battle: hidesControls). Laid out as the user's mock-ups on a 1024 x 576 canvas (Dock::k):
//   choosing (V3Menu): the foes' HP boxes top right with their six party balls under them, ours
//     bottom left with ours; bottom right a big red Fight circle, the Pokemon (green) and Bag
//     (orange) bars tucked under it, a small blue Run circle above it on the same right edge; no
//     message box.
//   a message (V3Message): a big text box across the lower middle fades in, the buttons dim.
//   Fight (V3Moves): four rounded pills curving round the big circle (a round type badge with the
//     game's type icon, the name, PP); the big circle is Mega (a toggle; else it shows who is
//     choosing), the small one Back (a triple's side Pokemon: Shift beside it).
//   a move described (V3Held; describedMove: held, the mouse over it, the highlight): its details in
//     the text box: type, category, power, accuracy, PP, what it does to each Pokemon it reaches,
//     the description.
//   targets (V3TargetsBoxes, the default): the HP boxes that can be picked glow and are tapped;
//     each shows the move's effectiveness and damage range, the range flashing red on its HP bar;
//     the user can't be picked. Settings, Game "Targets next to the circle" (V3TargetsArc): the
//     targets as pills in the moves' four rows instead (not in a triple: six don't fit four rows).
// Text is the pixel font placed in device pixels (PanelStyle::DeviceScale, as the summary).

using namespace BattleDraw;

namespace
{
// the player's theme while the battle screen paints (paintBattleWide sets it: STYLE.md "Player
// theme": the accents and the highlight follow the player, the buttons' own colours don't)
const PlayerTheme* WTheme = nullptr;
// the controller's highlight: the shared selection (MenuStyle::DrawSelection: the player's colours
// running round the edge, or Classic steel blue; was the mock-ups' blue + pink pair)
void WSelected(QPainter& p, const QPainterPath& path, qreal k)
{
    const PlayerTheme& t = WTheme ? *WTheme : ThemeFor(0);
    MenuStyle::DrawSelection(p, path, 6 * k, t.menu, true);
}
}

// The >> toggle: a small disc like Run's in the screen's neutral grey, lit in the player's colour
// (deep fill, light rim, a soft glow) when the game runs fast, with the speed under the arrows.
// Greyed with a dashed rim for a co-op guest (the room's host decides).
void BattlePanel::paintFF(QPainter& p, QPointF c, qreal r, qreal k, qreal alpha)
{
    const PanelStyle::PlayerTheme& t = theme();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(p.opacity() * alpha);
    QPainterPath disc;
    disc.addEllipse(c, r, r);
    const bool on = ffOn && !ffLocked;
    if (on)
    {
        QColor g = t.you;
        g.setAlpha(150);
        for (int i = 4; i >= 1; i--) { QColor h = g; h.setAlphaF(g.alphaF() * 0.22); p.setPen(QPen(h, 10 * k * i / 2.0)); p.drawPath(disc); }
    }
    // the dark ring, the fill, the rim (as the round buttons: WShape)
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(18, 20, 28), 3 * k + 6 * k));
    p.drawPath(disc);
    QRadialGradient fill(c, r, QPointF(c.x() - 0.2 * r, c.y() - 0.3 * r));
    fill.setColorAt(0, on ? t.you : PanelStyle::Duo::Card2);
    fill.setColorAt(0.7, on ? t.deep : PanelStyle::Duo::Panel);
    fill.setColorAt(1, on ? t.deep.darker(110) : PanelStyle::Duo::Panel.darker(110));
    p.fillPath(disc, fill);
    p.setPen(QPen(on ? t.light : PanelStyle::Duo::Line, 3 * k, ffLocked ? Qt::DashLine : Qt::SolidLine));
    p.drawPath(disc);
    // the two arrows (drawn: the pixel font has no good >>), the speed under them
    const QColor ink = on ? t.onYou : ffLocked ? PanelStyle::Duo::Line : PanelStyle::Duo::Dim;
    const qreal a = r * 0.36, cy = c.y() - r * (ffLocked ? 0 : 0.14);
    for (int i = 0; i < 2; i++)
    {
        const qreal x0 = c.x() - a + i * a * 0.95;
        QPainterPath tri;
        tri.moveTo(x0, cy - a * 0.62);
        tri.lineTo(x0 + a, cy);
        tri.lineTo(x0, cy + a * 0.62);
        tri.closeSubpath();
        p.fillPath(tri, ink);
    }
    if (!ffLocked)
    {
        const QString sp = ffSpeed > 0 ? QString::fromUtf8("×%1").arg(ffSpeed) : QString("Max");
        const qreal d = PanelStyle::DeviceScale(p);
        const QFont f = PanelStyle::DeviceGameFont(p, std::max<qreal>(9, r * 0.5), d);
        p.save();
        p.scale(1 / d, 1 / d);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF((c.x() - r) * d, (c.y() + r * 0.12) * d, 2 * r * d, r * 0.7 * d), Qt::AlignCenter, sp);
        p.restore();
    }
    p.restore();
    if (ffLocked && host.clock().nowMs() < ffHintUntil)   // a tap on it: why it doesn't
    {
        const QString hint = "The room's host decides";
        const qreal d = PanelStyle::DeviceScale(p);
        const QFont f = PanelStyle::DeviceGameFont(p, 12 * std::max<qreal>(k, 0.8), d);
        const qreal w = QFontMetricsF(f).horizontalAdvance(hint) / d + 16 * k, h = 22 * std::max<qreal>(k, 0.8);
        QRectF b(c.x() + r - w, c.y() - r - 8 * k - h, w, h);
        if (b.left() < 4) b.moveLeft(4);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath pp;
        pp.addRoundedRect(b, 8 * k, 8 * k);
        QColor bgc = PanelStyle::Duo::Card;
        bgc.setAlpha(245);
        p.fillPath(pp, bgc);
        p.setPen(QPen(PanelStyle::Duo::Line, 2 * k));
        p.drawPath(pp);
        p.scale(1 / d, 1 / d);
        p.setFont(f);
        p.setPen(PanelStyle::Duo::Text);
        p.drawText(QRectF(b.x() * d, b.y() * d, b.width() * d, b.height() * d), Qt::AlignCenter, hint);
        p.restore();
        drawnPart("ff_hint", b);
    }
}
BattlePanel::Dock BattlePanel::dockWide(int winW, int winH) const
{
    Dock d;
    d.wide = true;
    d.W = winW;
    d.H = winH;
    d.k = std::max<qreal>(0.3, std::min(winW / 1024.0, winH / 576.0));
    // the old units (the affix pop-up, the field strip): about the same sizes as before
    d.s = std::max<qreal>(1, 1.5 * d.k);
    d.unit = std::max(1, int(d.s + 0.5));
    d.gap = int(6 * d.s);
    const bool tri = state.triple;
    const qreal bw = tri ? 170 : 200, bg = tri ? 10 : 20;
    const int n = tri ? 3 : 2;
    // The HP boxes' size (the user, 2026-12-01: today's layout, only scaled): the setting's, then
    // shrunk just enough for this moment that nothing overlaps. Our row (bottom left, its bottom
    // with the balls at 552) ends 30 canvas pixels before the move pills, the Bag / Pokemon bars
    // and panels (440 from the right edge), and stays under the text box (bottom 454: a message, "give up?",
    // the held move's details 456) and the target hint (446) by 6. Foes' row (top right) has room.
    const qreal rowW = n * bw + (n - 1) * bg, canvasW = winW / d.k;
    qreal hs = std::min(hpScaleWanted(), (canvasW - 440 - 30 - 20) / rowW);
    const bool held = describedMove() >= 0;
    if (state.mode == Hidden || state.mode == GiveUp || msgAlpha > 0.01 || held) hs = std::min(hs, (552 - 456 - 6) / qreal(HpRowTall));
    if (state.mode == Targets && !(targetsByCircle && !tri)) hs = std::min(hs, (552 - 446 - 6) / qreal(HpRowTall));
    d.hs = std::clamp<qreal>(hs, 0.7, 1.6);
    d.foeHp = d.rt(1004 - rowW * d.hs, 20, rowW * d.hs, HpBoxTall * d.hs);
    d.ourHp = d.lb(20, 552 - HpRowTall * d.hs, rowW * d.hs, HpBoxTall * d.hs);
    d.hp = d.ourHp.toRect();
    d.msg = d.lb(20, 364, 800, 90).toRect();
    return d;
}

// The battle message as plain text (names filled in by the game; MessageTextOf, GameData::Plain).
// A message said while a thrown Poke Ball is on the field (msgTop): "Nate used the Poke Ball."
// (the throw: the ball flies, swallows the Pokemon, lands and shakes under it) and "Gotcha! X was
// caught!" (it lies there with its stars). The game's line breaks are spaces here.
bool BattlePanel::ballMessage(const QString& text) const
{
    const QString t = QString(text).replace('\n', ' ').simplified();
    if (t.startsWith("Gotcha!")) return true;
    if (!t.contains(" used ") || !t.endsWith('.')) return false;
    for (int32_t item : GameData::List(DUO_LIST_ITEMS))   // the Poke Balls (battle pocket bit 0)
    {
        DuoItemFacts f;
        if (duo_data_item(u16(item), &f) && (f.pockets & 1) && t.endsWith(" " + GameData::ItemName(item) + ".")) return true;
    }
    return false;
}

QString BattlePanel::MessageTextOf(const State& state, bool whole)
{
    return GameData::Plain(state.message, state.messageLen, '\n', whole ? -1 : state.messagePrinted);
}

int BattlePanel::slotOf(u16 move) const
{
    int slot = -1;
    for (int s = 0; s < 4; s++) if (move && state.moves[s].id == move) slot = s;
    return slot;
}

void BattlePanel::paintBattleWide(QPainter& p, int winW, int winH)
{
    const Dock d = dockWide(winW, winH);
    const qreal k = d.k;
    WTheme = &theme();
    flashOn = false;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const bool tri = state.triple;
    const Mode mode = state.mode;
    // targets: next to the circle (the setting; never a triple) or on the HP boxes
    const bool boxTargets = onBoxes(), arcTargets = mode == Targets && !boxTargets;
    const int chosenSlot = slotOf(chosenMove);
    // the Pokemon choosing now (its HP box glows a little)
    const int chooserSlot = this->chooserSlot();

    // --- the fades: the message box in while a message is up, out while choosing; the buttons dim to 0.25 meanwhile. In 120 ms, out 200 ms, a gap of up to
    // 150 ms between two messages keeps the box up (no blink); smoothstep.
    QString text;
    if (mode == Hidden && state.showMessage) text = messageText();
    // (Ramps on the overlay clock: every paint, the recorder's too, shows where they are now, and
    // a window that paints seldom (hidden, Windows' services session) still finishes on time)
    {
        const qint64 now = host.clock().nowMs();
        bool want = !text.trimmed().isEmpty();
        if (want) { msgText = text; msgWhole = messageText(true); msgSeen = now; }
        else if (msgFade.value(now) > 0 && mode == Hidden && now - msgSeen < 150) want = true;
        const bool boxWasDown = msgFade.value(now) <= 0;
        msgFade.aim(want ? 1 : 0, want ? 1 / 0.12 : 1 / 0.20, now);
        msgAlpha = msgFade.value(now);
        const qreal btnWant = mode == Hidden ? 0.25 : 1.0;
        btnFade.aim(btnWant, btnFade.value(now) < btnWant ? 0.75 / 0.2 : 0.75 / 0.12, now);
        btnAlpha = btnFade.value(now);
        // (a Poke Ball out: the box slides to the top left in 0.15 s and back, msgTop)
        // (judged on the whole message (State::ballOut), so a box printing the throw's line goes up at once)
        // (want, not only msgAlpha: a box's first paint has alpha 0 and must still start at the top: review N1)
        const qreal topWant = (want || msgAlpha > 0) && (!text.trimmed().isEmpty() ? state.ballOut : ballMessage(msgText)) ? 1 : 0;
        if (boxWasDown) topSlide.jump(topWant, now);   // (a box coming up starts where it belongs)
        else topSlide.aim(topWant, 1 / 0.15, now);
        msgTop = topSlide.value(now);
        msgFading = msgAlpha != msgFade.target() || btnAlpha != btnWant || (want && text.trimmed().isEmpty()) || msgTop != topWant;
    }
    auto ease = [](qreal t) { return t * t * (3 - 2 * t); };
    if (picture == AppPicture::Window) wideAnim = false;   // (an ability tab moving sets it again: paintAbilityTabs)
    if (const RomArt* look = UiLook::For(UiLook::Screen::Battle, onPhone))
    {
        paintLook(p, *look, d);
        p.restore();
        WTheme = nullptr;
        return;
    }
    // The move pills (and the targets by the circle) in their rows: 50 tall, 62 apart (12 clear
    // between two: they touched before, 2026-12-03, the lead), the middle two nearer the circle
    auto pillRow = [&](int i) {
        static const qreal rowX[4] = {580, 594, 594, 580};
        return d.rb(rowX[i & 3], 308 + 62 * (i & 3), 230, 50);
    };
    // The message box's place (2026-12-02, the lead: the text box never overlaps another part):
    // bottom left, its bottom where it always was (454: over our HP boxes, which shrink to stay
    // under it: dockWide), as wide as the room left of the move pills / the Pokemon and Bag bars
    // (14 canvas pixels clear of them; up to 800), two lines tall and growing upward for more.
    auto msgBoxRect = [&](const QString& t) {
        const qreal left = d.lb(20, 0, 0, 0).x(), right = std::min(d.rb(584, 0, 0, 0).x() - 14 * k, left + 800 * k);
        const qreal w = right - left;
        const QRectF in(0, 0, w - 68 * k, 1000 * k);
        const qreal dv = DeviceScale(p);
        const QFontMetricsF fm(DeviceGameFont(p, 23 * k, dv));
        const qreal textH = fm.boundingRect(QRectF(0, 0, in.width() * dv, in.height() * dv), Qt::TextWordWrap, t).height() / dv;
        const qreal h = std::clamp(textH + 22 * k, 90 * k, 160 * k);
        const qreal bottom = d.lb(0, 454, 0, 0).y();
        // a Poke Ball out (msgTop): at the top left instead, under the round menu button
        const qreal top = d.lt(0, 74, 0, 0).y(), y = (bottom - h) + (top - (bottom - h)) * ease(msgTop);
        return QRectF(left, y, w, h);
    };

    // --- HP boxes and party balls
    const int n = tri ? 3 : 2;
    // the HP boxes' size (Settings, Game "HP box size"; dockWide fits it to this moment): a message
    // or the held move's details coming up shrinks them at once, then they ease back (~0.15 s)
    // (aimed by the window's paint only: a recording's or a shot's size has its own d.hs; every
    // paint shows where it is now, from the overlay clock)
    {
        const qint64 now = host.clock().nowMs();
        auto hsAtNow = [&] {   // (eases out, time constant 80 ms; within 0.004 = there)
            const qreal v = hsTo + (hsFrom - hsTo) * std::exp(-qreal(std::max<qint64>(0, now - hsAt)) / 80.0);
            return std::abs(v - hsTo) < 0.004 ? hsTo : v;
        };
        if (picture == AppPicture::Window)
        {
            // (shrinking is at once, so a text box coming up never covers them; growing back eases)
            const qreal cur = hsAtNow();
            if (hsTo <= 0 || d.hs < cur) { hsFrom = hsTo = d.hs; hsAt = now; }
            else if (d.hs != hsTo) { hsFrom = cur; hsTo = d.hs; hsAt = now; }
        }
        hsShown = hsAtNow();
        if (picture == AppPicture::Window && hsShown != hsTo) msgFading = true;   // (keep redrawing)
    }
    const qreal hs = hsShown > 0 ? hsShown : d.hs;
    Dock dh = d;
    dh.hs = hs;
    dh = dh.scaled();
    const qreal bw = (tri ? 170 : 200) * hs, bg = (tri ? 10 : 20) * hs, bh = (boxTargets ? 74 : HpBoxTall) * hs;
    const std::vector<int> foeOrder = tri ? std::vector<int>{0, FoeCentre, 1} : std::vector<int>{0, 1};
    const std::vector<int> ourOrder = tri ? std::vector<int>{2, AllyCentre, 3} : std::vector<int>{2, 3};
    const qreal foeX = 1004 - n * bw - (n - 1) * bg, ourY = 552 - HpRowTall * hs;
    for (int i = 0; i < n; i++)
    {
        const QRectF fr = d.rt(foeX + i * (bw + bg), 20, bw, bh);
        const QRectF orr = d.lb(20 + i * (bw + bg), ourY, bw, bh);
        const int f = foeOrder[i], o = ourOrder[i];
        auto boxMode = [&](int t) {
            if (!boxTargets) return (mode == Actions || mode == Moves) && t == chooserSlot ? 3 : 0;
            return state.allowed[t] && state.targets[t].valid ? 1 : t == chooserSlot ? 4 : 2;
        };
        paintWideBox(p, dh, fr, f, false, boxMode(f));
        paintWideBox(p, dh, orr, o, true, boxMode(o));
        if (boxTargets)
        {
            for (int t : {f, o})
                if (state.allowed[t] && state.targets[t].valid)
                {
                    const QRectF r = t == f ? fr : orr;
                    buttonRects[t] = r.toRect();
                    buttonShapes[t] = RoundBox(r, 12 * dh.k);
                }
        }
    }
    if (!boxTargets)
    {
        paintBalls(p, dh, d.rt(1004 - 126 * hs, 20 + (HpBoxTall + 8) * hs, 6 * 22 * hs, 16 * hs), 1);
        paintBalls(p, dh, d.lb(20, 552 - 16 * hs, 6 * 22 * hs, 16 * hs), 0);
    }
    if (sideUp() || driveHidden)   // the Bag / Pokemon panel: the battle dims, our HP boxes stay on top
    {
        // (the whole window, a phone's cutout band and rounded corners included: the battle screen
        // is laid out in the window less those (battleOff), the dim isn't; 2026-12-03, the lead's
        // phone showed a bright strip left, top and bottom)
        p.fillRect(paintNow.isEmpty() ? QRectF(0, 0, d.W, d.H) : QRectF(-QPointF(battleOff), QSizeF(paintNow)), QColor(10, 12, 18, 115));
        for (int i = 0; i < n; i++) paintWideBox(p, dh, d.lb(20 + i * (bw + bg), ourY, bw, bh), ourOrder[i], true, 0);
        paintBalls(p, dh, d.lb(20, 552 - 16 * hs, 6 * 22 * hs, 16 * hs), 0);
        paintSidePanel(p, d);
        p.restore();
        return;
    }
    if (state.engine)   // Engine 7: weather, Trick Room, each side's effects: under the foes' balls
    {
        const QString all = QString::fromUtf8(state.fieldAll), ours = QString::fromUtf8(state.fieldOurs), theirs = QString::fromUtf8(state.fieldTheirs);
        qreal x = d.rt(1004, 0, 0, 0).x();
        const qreal y = d.rt(0, 20 + (boxTargets ? 84 : HpBoxTall + 34) * hs, 0, 0).y(), h = 22 * k;
        for (const auto& [t, col] : {std::pair<QString, QColor>{theirs, Duo::Pink}, {all, Duo::Text}, {ours, Duo::Green}})
        {
            if (t.isEmpty()) continue;
            const qreal w = std::min(WTextWidth(p, t, 13 * k) + 16 * k, 260 * k);
            const QRectF r(x - w, y, w, h);
            QColor f = Duo::Panel;
            f.setAlpha(225);
            WShape(p, Pill(r), f, col, 1.5 * k, 0);
            WText(p, r.adjusted(8 * k, 0, -8 * k, 0), Qt::AlignCenter, t, 13 * k, Duo::Text);
            drawnPart("field", r);
            x = r.left() - 6 * k;
        }
    }

    // --- the buttons
    const QPointF bigC = d.rb(922, 470, 0, 0).topLeft(), smallC = d.rb(976, 344, 0, 0).topLeft();
    const qreal bigR = 82 * k, smallR = 28 * k;
    // (q: the painter it draws with: the window's, or the dimmed buttons' layer below)
    auto smallDisc = [&](QPainter& q, QPointF c, const QString& label, const QColor& hi, const QColor& lo, const QColor& border, QPainterPath& shape, QRect& rect) {
        QPainterPath dp = Disc(c, smallR);
        WShape(q, dp, DiscFill(c, smallR, hi, lo), border, 3 * k, 3 * k);
        WText(q, QRectF(c.x() - smallR, c.y() - smallR, 2 * smallR, 2 * smallR), Qt::AlignCenter, label, 14 * k, Qt::white);
        drawnPart(label == "Shift" ? "shift" : "run_back", dp.boundingRect());
        shape = dp;
        rect = dp.boundingRect().toRect();
    };
    auto typeBadge = [&](QPointF c, qreal r, int type) {
        if (TypeSymbols())   // our own type symbol (PanelStyle::TypeBadge: a white symbol in a circle of the type's colour)
        {
            TypeBadge(p, c, r, type);
            return;
        }
        // the game's type icon (32 x 16) in a round badge of its own colours, at whole device pixels
        const QImage ic = GameData::TypeIcon(type);
        const QColor col = ic.isNull() ? TypeColors[type % TypeCount] : QColor::fromRgba(ic.pixel(3, 8));
        p.save();
        p.setPen(QPen(QColor(255, 255, 255, 180), 2 * k));
        p.setBrush(col);
        p.drawEllipse(c, r, r);
        if (!ic.isNull())
        {
            const qreal dv = DeviceScale(p);
            const int sc = std::max(1, int(2 * r * dv * 0.92 / 32));
            const QRectF dst(std::round(c.x() * dv - 16 * sc) / dv, std::round(c.y() * dv - 8 * sc) / dv, 32.0 * sc / dv, 16.0 * sc / dv);
            p.setClipPath(Disc(c, r - 1.5 * k));
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.drawImage(dst, ic);
        }
        p.restore();
    };
    // the move details / a hint in the text box's place
    auto textBox = [&](const QRectF& r, const QColor& border) {
        if (picture == AppPicture::Window) wideTextRect = r;
        QPainterPath tb = RoundBox(r, 16 * k);
        p.fillPath(tb.translated(0, 6 * k), QColor(0, 0, 0, 70));
        WShape(p, tb, QColor(18, 20, 28, 242), border, 2 * k, 0);
    };

    if (mode == Actions || mode == Hidden)
    {
        // The buttons overlap (the bars tuck under Fight, Run sits by it). Dimmed (a message is up),
        // each drawn at its own opacity would show through the others (the Pokemon bar's outline
        // through Fight, Bag inside it): so they're drawn at full strength into one layer of their
        // own (device pixels, only the buttons' corner of the window) and that layer is put on
        // at the dim opacity, with the message box's shape cut out (no buttons seen through it).
        const qreal e0 = ease(msgAlpha);
        const bool boxUp = e0 > 0.001 && !msgText.trimmed().isEmpty();
        const QRectF msgRect = msgBoxRect(msgText);
        auto paintButtons = [&](QPainter& q) {
            // Pokemon and Bag: rounded bars tucked under Fight; Run above it on the same right edge
            static const char* labels[4] = {"Fight", "Bag", "Pokémon", "Run"};
            const QRectF bars[2] = {d.rb(600, 484, 300, 54), d.rb(600, 418, 300, 54)};   // Bag, Pokemon
            const QColor barHi[2] = {QColor(74, 58, 24), QColor(38, 64, 47)}, barLo[2] = {QColor(110, 86, 38), QColor(53, 107, 70)};
            const QColor barLine[2] = {Duo::Amber, Duo::Green};
            for (int b = 0; b < 2; b++)
            {
                const int i = b == 0 ? 1 : 2;
                const bool off = actionOff(i);   // a VS battle: no Bag; direct controls: the game's verdict
                QLinearGradient g(bars[b].topLeft(), bars[b].topRight());
                g.setColorAt(0, off ? Duo::Card : barHi[b]);
                g.setColorAt(1, off ? Duo::Card2 : barLo[b]);
                QPainterPath bp = Pill(bars[b]);
                WShape(q, bp, g, off ? Duo::Line : barLine[b], 3 * k, 3 * k);
                drawnPart(b == 0 ? "bar_bag" : "bar_pokemon", bars[b]);
                WText(q, bars[b].adjusted(30 * k, 0, -bigR, 0), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(labels[i]), 21 * k, off ? Duo::Dim : Duo::Text);
                if (!off && mode == Actions)
                {
                    // (the part under Fight's circle is Fight's)
                    QPainterPath hit = bp.subtracted(Disc(bigC, bigR + 4 * k));
                    buttonShapes[i] = hit;
                    buttonRects[i] = hit.boundingRect().toRect();
                }
            }
            QPainterPath fight = Disc(bigC, bigR);
            drawnPart("circle", fight.boundingRect());
            WGlow(q, fight, QColor(255, 107, 107, 110), 14 * k);
            WShape(q, fight, DiscFill(bigC, bigR, QColor(255, 138, 154), QColor(224, 69, 92)), QColor(255, 179, 200), 4 * k, 4 * k);
            WText(q, QRectF(bigC.x() - bigR, bigC.y() - bigR, 2 * bigR, 2 * bigR), Qt::AlignCenter, "Fight", 30 * k, Qt::white);
            QPainterPath runShape;
            QRect runRect;
            if (state.canBack)   // a later Pokemon: Back in Run's place (as the game's own menu), like the move list's Back
            {
                QPainterPath bs;
                QRect br;
                smallDisc(q, smallC, "Back", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), bs, br);
                if (mode == Actions)
                {
                    backShape = bs; backRect = br;
                    if (state.cursor == CursorBack) WSelected(q, bs, k);
                }
            }
            else if (actionOff(3))   // (direct controls: no running here: greyed, not a button)
                smallDisc(q, smallC, "Run", QColor(96, 102, 118), QColor(60, 64, 76), QColor(110, 116, 130), runShape, runRect);
            else smallDisc(q, smallC, "Run", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), runShape, runRect);
            if (mode == Actions)
            {
                buttonShapes[0] = fight;
                buttonRects[0] = fight.boundingRect().toRect();
                if (!actionOff(3)) { buttonShapes[3] = runShape; buttonRects[3] = runRect; }
                const QPainterPath* sel = state.cursor >= 0 && state.cursor < 4 && !buttonShapes[state.cursor].isEmpty()
                                          ? (state.cursor == 1 || state.cursor == 2 ? nullptr : &buttonShapes[state.cursor]) : nullptr;
                if (state.cursor == 1 || state.cursor == 2) { QPainterPath bp = Pill(bars[state.cursor == 1 ? 0 : 1]); WSelected(q, bp, k); }
                else if (sel) WSelected(q, *sel, k);
            }
        };
        if (btnAlpha >= 0.999) paintButtons(p);
        else
        {
            // the buttons' corner (bars, Fight, Run) with room for glows and shadows
            const QRectF area = d.rb(560, 300, 464, 276).adjusted(-24 * k, -24 * k, 24 * k, 24 * k);
            const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
            const QRect dev = p.worldTransform().mapRect(area).toAlignedRect();   // (in the device's logical pixels)
            const QSize px(std::max(1, int(std::ceil(dev.width() * dpr))), std::max(1, int(std::ceil(dev.height() * dpr))));
            QImage layer(px, QImage::Format_ARGB32_Premultiplied);
            layer.setDevicePixelRatio(dpr);
            layer.fill(Qt::transparent);
            {
                QPainter q(&layer);
                q.setRenderHints(p.renderHints());
                q.setFont(p.font());
                q.setWorldTransform(p.worldTransform() * QTransform::fromTranslate(-dev.x(), -dev.y()));
                paintButtons(q);
                if (boxUp)   // the message box's place: nothing of the buttons under it
                {
                    q.setCompositionMode(QPainter::CompositionMode_Clear);
                    q.fillPath(RoundBox(msgRect, 16 * k), Qt::transparent);
                }
            }
            p.save();
            p.setWorldTransform(QTransform::fromTranslate(dev.x(), dev.y()));
            p.setOpacity(p.opacity() * btnAlpha);
            p.drawImage(QPointF(0, 0), layer);
            p.restore();
        }
        // the message box (V3Message), faded in and out
        const qreal e = ease(msgAlpha);
        if (e > 0.001 && !msgText.trimmed().isEmpty())
        {
            p.save();
            p.setOpacity(p.opacity() * e);
            const QRectF r = msgRect;
            textBox(r, Duo::Line);
            drawnPart("text_box", r);
            WText(p, r.adjusted(28 * k, 10 * k, -40 * k, -10 * k), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, msgText, 23 * k, Duo::Text);
            WText(p, QRectF(r.right() - 34 * k, r.bottom() - 28 * k, 20 * k, 20 * k), Qt::AlignCenter, QString::fromUtf8("▼"), 16 * k, theme().you, false);
            p.restore();
        }
    }
    else if (mode == Moves)
    {
        const int held = describedMove();
        for (int i = 0; i < 4; i++)
        {
            const QRectF r = pillRow(i);
            const Move& m = state.moves[i];
            QPainterPath pp = Pill(r);
            drawnPart("move", r);
            p.save();
            if (held >= 0 && held != i) p.setOpacity(p.opacity() * 0.45);
            if (!m.id)
            {
                QColor f = Duo::Panel;
                f.setAlpha(130);
                p.fillPath(pp, f);
                p.setPen(QPen(Duo::Line, 2 * k, Qt::DashLine));
                p.drawPath(pp);
                WText(p, r, Qt::AlignCenter, QString::fromUtf8("—"), 18 * k, Duo::Dim);
                p.restore();
                continue;
            }
            const std::optional<MoveInfo> info = moveOf(m.id);
            const int type = info ? info->type : 0;
            const bool usable = m.pp > 0 && !m.locked;
            const QColor tc = usable ? TypeColors[type % TypeCount] : QColor(90, 90, 98);
            QLinearGradient g(r.topLeft(), r.topRight());
            g.setColorAt(0, Mix(Duo::Edge, tc, held == i ? 0.45 : 0.28));
            g.setColorAt(1, Mix(Duo::Edge, tc, held == i ? 0.85 : 0.6));
            if (held == i) WGlow(p, pp, QColor(tc.red(), tc.green(), tc.blue(), 180), 12 * k);
            WShape(p, pp, g, tc.lighter(140), 3 * k, 3 * k);
            typeBadge(QPointF(r.x() + 27 * k, r.center().y()), 14 * k, type);
            const QString pp2 = QString("%1/%2").arg(m.pp).arg(m.maxPP);
            const qreal ppW = WTextWidth(p, pp2, 14 * k);
            const QColor ppCol = m.pp == 0 ? QColor(255, 120, 100) : (m.maxPP && m.pp * 4 <= m.maxPP ? Duo::Amber : QColor(233, 236, 243, 205));
            WText(p, QRectF(r.right() - 14 * k - ppW, r.y(), ppW + 1, r.height()), Qt::AlignRight | Qt::AlignVCenter, pp2, 14 * k, ppCol);
            const QString name = info ? QString::fromStdString(info->name) : QString("Move %1").arg(m.id);
            WText(p, QRectF(r.x() + 51 * k, r.y(), r.width() - 51 * k - 24 * k - ppW, r.height()), Qt::AlignLeft | Qt::AlignVCenter, name, 18 * k,
                  usable ? Duo::Text : Duo::Dim);
            buttonShapes[i] = pp;
            buttonRects[i] = r.toRect();
            if (state.cursor == i) WSelected(p, pp, k);
            p.restore();
        }
        // the big circle: Mega (a toggle) when this Pokemon can; else who is choosing
        p.save();
        if (held >= 0) p.setOpacity(p.opacity() * 0.45);
        QPainterPath big = Disc(bigC, bigR);
        drawnPart("circle", big.boundingRect());
        if (state.canMega)
        {
            if (state.megaOn) WGlow(p, big, QColor(255, 122, 220, 200), 16 * k);
            WShape(p, big, DiscFill(bigC, bigR, QColor(224, 112, 216), QColor(154, 58, 154)), QColor(255, 179, 230), 4 * k, 4 * k);
            WText(p, QRectF(bigC.x() - bigR, bigC.y() - bigR, 2 * bigR, state.megaOn ? 1.6 * bigR : 2 * bigR), Qt::AlignCenter, "Mega", 26 * k, Qt::white);
            if (state.megaOn) WText(p, QRectF(bigC.x() - bigR, bigC.y() + 0.15 * bigR, 2 * bigR, 0.6 * bigR), Qt::AlignCenter, QString::fromUtf8("ON ✓"), 14 * k, QColor(255, 214, 245));
            megaShape = big;
            megaRect = big.boundingRect().toRect();
            if (state.cursor == CursorMega) WSelected(p, big, k);
        }
        else
        {
            WShape(p, big, DiscFill(bigC, bigR, Duo::Card2, Duo::Panel), Duo::Line, 4 * k, 4 * k);
            const QString who = state.species ? displayName(state.species, state.nick) : QString();
            WText(p, QRectF(bigC.x() - bigR + 10 * k, bigC.y() - bigR, 2 * bigR - 20 * k, 2 * bigR), Qt::AlignCenter, who, 16 * k, Duo::Dim);
        }
        smallDisc(p, smallC, "Back", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), backShape, backRect);
        if (state.cursor == CursorBack) WSelected(p, backShape, k);
        if (state.canShift)   // a triple's side Pokemon: Shift (to the centre) beside Back
        {
            smallDisc(p, smallC - QPointF(66 * k, 0), "Shift", QColor(255, 214, 120), QColor(200, 140, 40), QColor(255, 226, 170), shiftShape, shiftRect);
            if (state.cursor == CursorShift) WSelected(p, shiftShape, k);
        }
        p.restore();
        // the held move's details (V3Held): in the text box's place
        if (held >= 0)
        {
            const Move& m = state.moves[held];
            const std::optional<MoveInfo> info = moveOf(m.id);
            const MoveInfo* mi = info ? &*info : nullptr;
            const int type = mi ? mi->type : 0;
            const QColor tc = TypeColors[type % TypeCount];
            const QRectF r = d.lb(20, 330, 556, 126);
            textBox(r, tc.lighter(140));
            drawnPart("held_box", r);
            const QRectF in = r.adjusted(20 * k, 12 * k, -20 * k, -10 * k);
            typeBadge(QPointF(in.x() + 14 * k, in.y() + 14 * k), 14 * k, type);
            const QString name = mi ? QString::fromStdString(mi->name) : QString();
            const qreal nameW = WTextWidth(p, name, 21 * k);
            WText(p, QRectF(in.x() + 38 * k, in.y(), nameW + 2, 28 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 21 * k, Duo::Text);
            qreal x = in.x() + 38 * k + nameW + 10 * k;
            const QImage cat = GameData::CategoryIcon(mi ? QString::fromStdString(mi->category) : QString("status"));
            if (!cat.isNull())   // the game's category icon (32 x 16), whole device pixels
            {
                const qreal dv = DeviceScale(p);
                const int sc = std::max(1, int(16 * k * dv / 16));
                const QRectF dst(std::round(x * dv) / dv, std::round((in.y() + 14 * k) * dv - 8 * sc) / dv, 32.0 * sc / dv, 16.0 * sc / dv);
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform, false);
                p.drawImage(dst, cat);
                p.restore();
                x = dst.right() + 8 * k;
            }
            QStringList bits;
            if (mi && mi->power > 1) bits << QString("Pow %1").arg(mi->power);
            if (mi) bits << (mi->accuracy > 100 || mi->accuracy == 0 ? QString::fromUtf8("Acc —") : QString("Acc %1").arg(mi->accuracy));
            bits << QString("PP %1/%2").arg(m.pp).arg(m.maxPP ? m.maxPP : mi ? mi->pp : 0);
            if (mi && mi->priority) bits << QString("Priority %1%2").arg(mi->priority > 0 ? "+" : "").arg(mi->priority);
            WText(p, QRectF(x, in.y(), in.right() - x, 28 * k), Qt::AlignRight | Qt::AlignVCenter, bits.join(QString::fromUtf8(" · ")), 14 * k, Duo::Dim);
            // what it does to each Pokemon it reaches (the engine's numbers, else the type guess)
            State t = state;
            const u16 keep = chosenMove;
            chosenMove = m.id;
            allowTargets(t);
            chosenMove = keep;
            qreal lx = in.x();
            const qreal ly = in.y() + 34 * k, lh = 20 * k;
            bool first = true;
            for (int i : {0, FoeCentre, 1, 2, AllyCentre, 3})
            {
                if (!state.targets[i].valid || !t.allowed[i]) continue;
                const HitInfo h = hitInfo(held, i);
                if (!h.shown) continue;
                QString who = displayName(state.targets[i].species, state.targets[i].nick);
                auto piece = [&](const QString& s, const QColor& c) {
                    const qreal w = WTextWidth(p, s, 15 * k);
                    if (lx + w > in.right()) return false;
                    WText(p, QRectF(lx, ly, w + 1, lh), Qt::AlignLeft | Qt::AlignVCenter, s, 15 * k, c);
                    lx += w;
                    return true;
                };
                if (!first && !piece(QString::fromUtf8(" · "), Duo::Dim)) break;
                first = false;
                if (!piece(who + " ", Duo::Text)) break;
                if (!h.eff.isEmpty() && !piece(h.eff + (h.pct.isEmpty() ? "" : " "), h.effCol)) break;
                if (!h.pct.isEmpty() && !piece(h.pct, Duo::Text)) break;
            }
            const QString desc = mi ? QString::fromStdString(mi->desc) : QString();
            WText(p, QRectF(in.x(), ly + lh + 4 * k, in.width(), in.bottom() - ly - lh - 4 * k), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, desc, 14 * k, Duo::Dim);
        }
    }
    else if (mode == GiveUp)
    {
        // the question in the message box's place, Yes and No in the move pills', Run in the circle
        const QRectF r = msgBoxRect(giveUpQuestion);
        textBox(r, Duo::Line);
        drawnPart("text_box", r);
        WText(p, r.adjusted(28 * k, 10 * k, -28 * k, -10 * k), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, giveUpQuestion, 23 * k, Duo::Text);
        const QPainterPath big = Disc(bigC, bigR);
        drawnPart("circle", big.boundingRect());
        WShape(p, big, DiscFill(bigC, bigR, Duo::Card2, Duo::Panel), Duo::Line, 4 * k, 4 * k);
        WText(p, big.boundingRect(), Qt::AlignCenter, "Run", 26 * k, Duo::Dim);
        for (int i = 0; i < 2; i++)
        {
            const QRectF b = pillRow(i + 1);
            const QPainterPath pill = Pill(b);
            drawnPart("answer", b);
            QLinearGradient g(b.topLeft(), b.topRight());
            g.setColorAt(0, Mix(Duo::Edge, GiveUpColour[i], 0.28));
            g.setColorAt(1, Mix(Duo::Edge, GiveUpColour[i], 0.6));
            WShape(p, pill, g, GiveUpColour[i], 3 * k, 3 * k);
            WText(p, b, Qt::AlignCenter, GiveUpLabel[i], 20 * k, Duo::Text);
            buttonShapes[i] = pill;
            buttonRects[i] = b.toRect();
            if (state.cursor == i) WSelected(p, pill, k);
        }
    }
    else   // Targets
    {
        // (a Poke Ball's foe: the ball's name where the move's would be, no type)
        const bool ballPick = ballPicked();
        const std::optional<MoveInfo> info = ballPick ? std::nullopt : moveOf(chosenMove);
        const int type = info ? info->type : 0;
        const QColor tc = TypeColors[type % TypeCount];
        const QString mname = ballPick ? GameData::ItemName(state.dbag[directBallItem].item)
                              : info        ? QString::fromStdString(info->name)
                                            : QString();
        // the big circle shows the chosen move (or ball)
        QPainterPath big = Disc(bigC, bigR);
        drawnPart("circle", big.boundingRect());
        WShape(p, big, DiscFill(bigC, bigR, tc, tc.darker(190)), tc.lighter(140), 4 * k, 4 * k);
        if (!ballPick) typeBadge(QPointF(bigC.x(), bigC.y() - 22 * k), 16 * k, type);
        WText(p, QRectF(bigC.x() - bigR + 8 * k, bigC.y() + 2 * k, 2 * bigR - 16 * k, 24 * k), Qt::AlignCenter, mname, 18 * k, Qt::white);
        if (arcTargets)
            WText(p, QRectF(bigC.x() - bigR, bigC.y() + 26 * k, 2 * bigR, 18 * k), Qt::AlignCenter, "choose a target", 12 * k, QColor(200, 192, 240));
        smallDisc(p, smallC, "Back", QColor(143, 188, 255), QColor(74, 134, 224), QColor(184, 212, 255), backShape, backRect);
        if (state.cursor == CursorBack) WSelected(p, backShape, k);
        if (boxTargets)
        {
            const QRectF r = d.lb(20, 386, 556, 60);
            textBox(r, Duo::Line);
            drawnPart("hint_box", r);
            WText(p, r.adjusted(22 * k, 0, -22 * k, 0), Qt::AlignLeft | Qt::AlignVCenter,
                  mname.isEmpty() ? QString("Tap a glowing Pokémon") : mname + QString(": tap a glowing Pokémon"), 20 * k, Duo::Text);
            const int c = state.cursor;
            if (c >= 0 && c < Targets6 && !buttonShapes[c].isEmpty()) WSelected(p, buttonShapes[c], k);
        }
        else
        {
            // the targets as pills in the moves' rows: the foes, the ally, then the user (not pickable)
            std::vector<int> rows;
            for (int i : {0, 1, 2, 3}) if (state.targets[i].valid && i != chooserSlot) rows.push_back(i);
            if (state.targets[chooserSlot].valid) rows.push_back(chooserSlot);
            static const char* where[4] = {"foe left", "foe right", "ally", "ally"};
            for (size_t row = 0; row < rows.size() && row < 4; row++)
            {
                const int t = rows[row];
                const Mon& m = state.targets[t];
                const QRectF r = pillRow(int(row));
                QPainterPath pp = Pill(r);
                drawnPart("target_pill", r);
                const QString name = displayName(m.species, m.nick);
                if (t == chooserSlot || !state.allowed[t])
                {
                    QColor f = Duo::Panel;
                    f.setAlpha(128);
                    p.fillPath(pp, f);
                    p.setPen(QPen(QColor(74, 82, 104), 2 * k, Qt::DashLine));
                    p.drawPath(pp);
                    WText(p, r.adjusted(18 * k, 0, -14 * k, 0), Qt::AlignLeft | Qt::AlignVCenter,
                          t == chooserSlot ? name + " (the user)" : name, 15 * k, Duo::Dim);
                    continue;
                }
                const bool foe = t < 2;
                QColor f = Duo::Panel;
                f.setAlpha(245);
                WShape(p, pp, f, foe ? Duo::Pink : Duo::Green, 3 * k, 3 * k);
                const QRectF in = r.adjusted(18 * k, 6 * k, -18 * k, -6 * k);
                const HitInfo h = hitInfo(chosenSlot, t);
                const QString pct = (h.eff.isEmpty() ? QString() : h.eff + " ") + h.pct;
                const qreal pw = WTextWidth(p, pct, 13 * k);
                const qreal nameW = std::min(WTextWidth(p, name, 15 * k), in.width() - pw - 8 * k);
                WText(p, QRectF(in.x(), in.y(), nameW + 1, 20 * k), Qt::AlignLeft | Qt::AlignVCenter, name, 15 * k, Duo::Text);
                WText(p, QRectF(in.x() + nameW + 5 * k, in.y(), std::max<qreal>(0, in.width() - nameW - pw - 10 * k), 20 * k),
                      Qt::AlignLeft | Qt::AlignVCenter, where[t], 11 * k, Duo::Dim);
                if (!h.eff.isEmpty())
                {
                    const qreal ew = WTextWidth(p, h.eff, 13 * k);
                    WText(p, QRectF(in.right() - pw, in.y(), ew + 1, 20 * k), Qt::AlignLeft | Qt::AlignVCenter, h.eff, 13 * k, h.effCol);
                }
                WText(p, QRectF(in.right() - pw, in.y(), pw + 1, 20 * k), Qt::AlignRight | Qt::AlignVCenter, h.pct, 13 * k, Duo::Text);
                const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 0.f;
                const QRectF bar(in.x(), in.y() + 24 * k, in.width(), 7 * k);
                p.fillPath(RoundBox(bar, 3.5 * k), QColor(39, 45, 59));
                if (frac > 0) p.fillPath(RoundBox(QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 3.5 * k), HpColour(frac));
                if (h.range && frac > 0)
                {
                    const qreal a = 0.575 + 0.425 * std::cos(std::fmod(host.clock().nowMs() / 900.0, 1.0) * 2 * Pi);
                    const qreal lo = std::max<qreal>(0, frac - h.hi);
                    p.save();
                    p.setClipPath(RoundBox(bar, 3.5 * k));
                    p.setOpacity(p.opacity() * a);
                    p.fillRect(QRectF(bar.x() + bar.width() * lo, bar.y(), bar.width() * (frac - lo), bar.height()), QColor(255, 79, 106));
                    p.restore();
                    flashOn = true;
                }
                buttonShapes[t] = pp;
                buttonRects[t] = r.toRect();
                if (state.cursor == t) WSelected(p, pp, k);
            }
        }
    }
    // the level-up card: on the text box's top edge (left), out of the way of everything else
    {
        const QRectF tb = msgBoxRect(msgText);
        paintLevelUp(p, QRectF(tb.left(), 0, tb.width(), tb.top() - 10 * k), k);
    }
    // >> : above Run / Back on the right edge, clear of the foes' row (top) and Run (316); dimmed
    // with the buttons while a message is up, still tappable. Not on the battle's opening (no
    // buttons yet) or a test's picture of another window.
    if (state.inBattle)
    {
        const QPointF c = d.rb(976, 262, 0, 0).topLeft();
        const qreal r = 22 * k;
        paintFF(p, c, r, k, mode == Hidden ? std::max<qreal>(btnAlpha, 0.45) : 1.0);
        const QRectF fr(c.x() - r, c.y() - r, 2 * r, 2 * r);
        if (picture == AppPicture::Window) ffRect = fr;
        drawnPart("ff", fr);
    }
    // the ability pop-ups (over the buttons, under the affix pop-up): ours above the text box (as
    // it is now, else its two-line place)
    // (a Poke Ball's box at the top left doesn't count: its place at the bottom does)
    // the foe's: under their boxes (20 + 60), balls (+8 + 16) and the field strip (+10 + 22)
    const bool strip = state.engine && (state.fieldAll[0] || state.fieldOurs[0] || state.fieldTheirs[0]);
    paintAbilityTabs(p, d, 20 + (HpBoxTall + 24) * hs + (strip ? 36 : 4) + 12, d.lb(0, 454, 0, 0).y() - msgBoxRect(msgAlpha > 0 ? msgText : QString()).height());
    p.restore();
    WTheme = nullptr;
    // the affix pop-up last (over the boxes and the text box)
    paintAffixPopup(p, d);
}
