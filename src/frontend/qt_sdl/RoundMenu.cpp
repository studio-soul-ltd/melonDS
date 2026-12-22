/*
    Duotone: the round button and its menu (GPL-3.0, same as melonDS). RoundMenu.h.
*/
#include "RoundMenu.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include "BattlePanel.h"
#include "PanelStyle.h"
#include "TouchControls.h"

using namespace melonDS;
using PanelStyle::PhoneCard;

namespace
{
// the DS buttons (active high here: presses)
constexpr u32 BtnA = 1 << 0, BtnB = 1 << 1, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;

bool PhoneLayout() { return TouchControls::PhoneLayout(); }

// the labels, item for item (on a phone and a PC alike)
void Labels(const char* (&items)[RoundMenu::Items], bool inCoop, bool testBattle, bool inDevRoom)
{
    const char* const all[RoundMenu::Items] = {"Stat training", "Route Pokédex", "Touch screen", "Settings", inCoop ? "Co-op room" : "Co-op",
                                               inDevRoom ? "Leave dev room" : "Dev room",
                                               testBattle ? "End test battle" : "Test battles", "Debug report", "Save battle log", "Capture frames"};
    std::copy(std::begin(all), std::end(all), std::begin(items));
}

// the items' colours, item for item
const QColor& Colour(int i)
{
    static const QColor colors[RoundMenu::Items] = {QColor(240, 150, 60), QColor(72, 136, 232), QColor(96, 104, 128),
                                                    QColor(120, 96, 168), QColor(52, 168, 112), QColor(60, 150, 160), QColor(200, 120, 40),
                                                    QColor(150, 110, 90), QColor(90, 130, 150), QColor(176, 84, 120)};
    return colors[i];
}
}

bool RoundMenu::testBattle() const
{
    return host.game().inBattle && tests.fighting();
}

bool RoundMenu::visible() const
{
    const GameFacts& g = host.game();
    // never over a name screen (the starter's nickname, a gift's, a trade's: on a phone its round
    // button sat on the name card's Done; card ku0k6y6i)
    if (g.naming) return false;
    return g.scene == GameScene::Battle || (g.scene == GameScene::Field && !g.seasonCard && !g.training);
}

bool RoundMenu::xInstead() const
{
    return PhoneLayout() && host.game().scene == GameScene::Field && host.onScreenX();
}

bool RoundMenu::buttonShown() const
{
    return visible() && (host.game().inBattle || (PhoneLayout() && !xInstead()));
}

int RoundMenu::first() const
{
    // in battle only Debug report and Capture frames (the rest needs the map); in a test battle
    // also End test battle
    return testBattle() ? TestItem : host.game().inBattle ? ReportItem : 0;
}

// The player build (IRON_RELEASE, docs/RELEASE.md) shows no developer items: the dev room, test
// battles, frame capture. item(k) = the k-th item shown (-1 past the end), count() = how many.
bool RoundMenu::devItem(int i)
{
#ifdef IRON_RELEASE
    return i == DevRoomItem || i == TestItem || i == CaptureItem;
#else
    (void)i;
    return false;
#endif
}

int RoundMenu::item(int k) const
{
    for (int i = first(); i < Items; i++)
        if (!devItem(i) && k-- == 0) return i;
    return -1;
}

int RoundMenu::count() const
{
    int n = 0;
    for (int i = first(); i < Items; i++) n += devItem(i) ? 0 : 1;
    return n;
}

void RoundMenu::setOpen(bool o)
{
    if (o && !open)
    {
        cursor = 0;
        scroll = 0;
        flingV = 0;
    }
    touch = TestBattles::TestPress();
    open = o;
    ver++;
}

void RoundMenu::pick(int i)
{
    if (activate) activate(i);
    ver++;
}

// a tap on the phone page (lifted without dragging): Close, a tile; outside the card closes it
void RoundMenu::tap(int x, int y)
{
    if (closeRect.contains(x, y)) { setOpen(false); return; }
    if (body.contains(x, y))
        for (int k = 0, i = 0; (i = item(k)) >= 0; k++)
            if (itemRects[i].contains(x, y)) { cursor = k; pick(i); return; }
    if (!card.contains(x, y)) setOpen(false);
}

void RoundMenu::stepFling()
{
    if (flingV == 0) return;
    auto now = std::chrono::steady_clock::now();
    qreal dt = std::min<qreal>(0.05, std::chrono::duration<qreal>(now - flingAt).count());
    flingAt = now;
    scroll += flingV * dt;
    flingV *= std::exp(-2.6 * dt);
    if (scroll <= 0 || scroll >= maxScroll || std::abs(flingV) < 30) flingV = 0;
    scroll = std::clamp<qreal>(scroll, 0, maxScroll);
}

// The menu on a phone: the window dimmed, a centred card (PhoneCard of the window less the
// cutout), MENU and a Close button along the top, the items as tiles in a grid (3 across held
// sideways, 2 upright), each at least 44 units tall; when they don't fit (a small window) the
// tiles scroll by dragging, with a thin bar at the right.
void RoundMenu::paintPhone(QPainter& p, int winW, int winH)
{
    const char* items[Items];
    Labels(items, host.game().coop, testBattle(), host.game().devRoom);
    stepFling();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, winW, winH), QColor(12, 13, 19, 205));
    card = PhoneCard(TouchControls::FullArea(winW, winH).toRect());
    PanelStyle::DuoCard(p, card, std::min(card.width(), card.height()) * 0.06);
    const int unit = std::max(12, std::min(card.width() / 16, winH / 22));
    QFont font = p.font();

    // header: MENU, Close
    const int hh = std::max(44, int(unit * 2.4));
    QRect head(card.x() + unit * 0.7, card.y() + unit * 0.6, card.width() - unit * 1.4, hh);
    closeRect = QRect(head.right() - unit * 5.2, head.y(), unit * 5.2, hh);
    PanelStyle::GameButton(p, closeRect, QColor(96, 104, 128), hh * 0.3);
    PanelStyle::SetGameFont(font, std::max(16, int(hh * 0.45)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, closeRect, Qt::AlignCenter, "Close");
    PanelStyle::SetGameFont(font, std::max(16, int(unit * 1.2)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(head.x() + unit * 0.2, head.y(), closeRect.x() - head.x(), hh), Qt::AlignLeft | Qt::AlignVCenter,
                             host.game().inBattle ? "BATTLE MENU" : "MENU");
    const int n = count();
    if (cursor > n) cursor = n;
    if (cursor == n) PanelStyle::DuoHighlight(p, QRectF(closeRect).adjusted(-4, -4, 4, 4), hh * 0.3 + 4, 4);

    // the tiles
    body = QRect(head.x(), head.bottom() + 1 + unit * 0.7, head.width(), card.bottom() - head.bottom() - unit * 1.4);
    cols = winH > winW ? 2 : 3;
    const int rows = (n + cols - 1) / cols, gap = std::max(6, unit / 2);
    const int tw = (body.width() - (cols - 1) * gap) / cols;
    const int th = std::clamp((body.height() - (rows - 1) * gap) / std::max(1, rows), 44, int(unit * 5));
    pitch = th + gap;
    maxScroll = std::max<qreal>(0, rows * pitch - gap - body.height());
    scroll = std::clamp<qreal>(scroll, 0, maxScroll);
    // (a single short row, in battle: in the middle of the body)
    const int used = rows * th + (rows - 1) * gap;
    const int y0 = body.y() + (maxScroll > 0 ? 0 : std::max(0, (body.height() - used) / 2)) - int(scroll);
    for (QRect& r : itemRects) r = QRect();
    p.save();
    p.setClipRect(body.adjusted(-6, -6, 6, 6));   // (room for the highlight)
    for (int k = 0; k < n; k++)
    {
        const int i = item(k);
        QRect r(body.x() + (k % cols) * (tw + gap), y0 + (k / cols) * (th + gap), tw, th);
        if (cols > 1 && rows == 1 && n < cols)   // fewer than a row: centred
            r.translate((cols - n) * (tw + gap) / 2, 0);
        itemRects[i] = r;
        if (!r.intersects(body)) continue;
        PanelStyle::GameButton(p, r, Colour(i), std::min(th, tw) * 0.22);
        PanelStyle::SetGameFont(font, std::clamp(int(th * 0.3), 12, int(unit * 1.15)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, r.adjusted(unit / 2, 0, -unit / 2, 0), Qt::AlignCenter | Qt::TextWordWrap, QString::fromUtf8(items[i]));
        if (k == cursor) PanelStyle::DuoHighlight(p, QRectF(r).adjusted(-4, -4, 4, 4), std::min(th, tw) * 0.22 + 4, 4);
    }
    p.restore();
    if (maxScroll > 0)   // the scroll bar: where the tiles are
    {
        const qreal total = maxScroll + body.height();
        const qreal bh = std::max<qreal>(unit, body.height() * body.height() / total);
        const qreal by = body.y() + (body.height() - bh) * (scroll / maxScroll);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(230, 234, 246, 170));
        p.drawRoundedRect(QRectF(card.right() - unit * 0.55, by, unit * 0.25, bh), unit * 0.12, unit * 0.12);
    }
    p.restore();
}

// (was the first half of paintButton: the place, then the drawing)
void RoundMenu::layout(const AppView& v)
{
    const int winW = v.winW, winH = v.winH;
    const bool inBattle = host.game().inBattle;
    int d = std::max(28, int(winH * 0.085)), m = int(winH * 0.03);
    // clear of a phone's rounded corner and cutout (TouchControls::Insets; nothing on a PC)
    const TouchControls::ScreenInsets ins = TouchControls::Insets();
    const int mx = m + int(std::max(TouchControls::CornerMargin() * 0.5, ins.right)), my = m + int(std::max(TouchControls::CornerMargin() * 0.5, ins.bottom));
    // in battle the battle UI sits at the bottom of the screen on PC (on a phone it's in the safe
    // area, clear of the controls column the button sits in): the button goes top-right there
#ifdef __ANDROID__
    atTop = false;
#else
    atTop = inBattle;
#endif
    if (inBattle) d = std::max(24, int(d * 0.75));   // smaller: only Debug report
    if (PhoneLayout() && winW > winH) d = std::max(d, 40);   // a phone: big enough for a finger (Start ends just left of it)
    buttonRect = QRect(winW - d - mx, atTop ? my : winH - d - my, d, d);
    if (inBattle && winW >= winH)
    {
        // the sideways battle screen (2026-12-01): the foes' HP boxes are top right and the
        // buttons bottom right, so the round button goes top left (clear of a phone's corner / cutout)
        const int lx = m + int(std::max(TouchControls::CornerMargin() * 0.5, ins.left));
        const int ty = m + int(std::max(TouchControls::CornerMargin() * 0.5, ins.top));
        buttonRect = QRect(lx, ty, d, d);
    }
    if (winH > winW)
    {
        // upright: on the map right of fast forward (on the Touch screen button's line); in battle
        // just above the battle panel's left end (its right end has the problems notch)
        const qreal panelTop = inBattle ? battle.panelTop(v) : -1;
        if (panelTop > 0)
        {
            d = std::max(28, int(winW * 0.1));
            buttonRect = QRect(int(winW * 0.03), int(panelTop) - d - int(winW * 0.02), d, d);
        }
        else
        {
            QRectF spot = TouchControls::PortraitMenuSpot(winW, winH);
            d = int(spot.width());
            buttonRect = spot.toRect();
        }
    }
    buttonD = d;
}

void RoundMenu::paint(QPainter& p, const AppView& v)
{
    p.setRenderHint(QPainter::Antialiasing);
    paintButton(p);
    paintOpen(p, v.winW, v.winH);
}

void RoundMenu::paintButton(QPainter& p)
{
    for (QRect& r : itemRects) r = QRect();   // (paintOpen sets them again)
    // The fold (2026-12-02, docs/MENUS.md): on the map the feature menu lives in the X menu's
    // Duotone row, so a PC (X key / button) has no round button there, nor a phone whose
    // on-screen X is up; else a phone keeps it as a shortcut that opens the X menu.
    if (!buttonShown()) { buttonRect = QRect(); return; }   // ("Report saved", painted before, sat where it would be)
    const int d = buttonD;
    QPainterPath circle;
    circle.addEllipse(buttonRect);
    // the Duotone look: a dark disc, a blue-to-pink ring, soft white lines
    p.fillPath(circle, QColor(31, 36, 48, open ? 250 : 220));
    p.setPen(QPen(PanelStyle::Duo::Edge, std::max(2, d / 16) + 2));
    p.drawPath(circle);
    p.setPen(QPen(QBrush(PanelStyle::DuoGradient(buttonRect)), std::max(2, d / 16)));
    p.drawPath(circle);
    // three lines: "menu"
    p.setPen(QPen(PanelStyle::Duo::Pastel, std::max(2, d / 12), Qt::SolidLine, Qt::RoundCap));
    for (int k = -1; k <= 1; k++)
    {
        int y = buttonRect.center().y() + k * d / 5;
        p.drawLine(buttonRect.x() + d * 0.3, y, buttonRect.right() - d * 0.3, y);
    }
}

void RoundMenu::paintOpen(QPainter& p, int winW, int winH)
{
    if (open && PhoneLayout()) paintPhone(p, winW, winH);   // a phone: a card of big tiles
    else if (open)
    {
        const char* items[Items];
        Labels(items, host.game().coop, testBattle(), host.game().devRoom);
        const char* keys[Items] = {"T", "P", "Shift", "", "", "", "B", "F11", "", "F10"};
        int ih = std::max(30, int(winH * 0.085)), gap = ih / 5;
        // in battle only Debug report, Save battle log and Capture frames (the rest needs the map)
        // (in a test battle also End test battle)
        const int shownItems = count();
        // (rows smaller when they wouldn't fit between the button and the window's edge)
        const int room = atTop ? winH - buttonRect.bottom() - 4 : buttonRect.y() - 4;
        if (shownItems * (ih + gap) > room)
        {
            ih = std::max(18, room * 5 / (shownItems * 6));
            gap = ih / 5;
        }
        // the rows' width: 24% of the window, or wider when the longest label and its key letter
        // wouldn't both fit (an upright PC window: "End test battle" ran into "B", card b7wvfpev)
        QFont font = p.font();
        PanelStyle::SetGameFont(font, std::max(10, int(ih * 0.42)));
        const QFontMetrics labelFm(font);
        PanelStyle::SetGameFont(font, std::max(8, int(ih * 0.3)));
        const QFontMetrics keyFm(font);
        int textW = 0;
        for (int k = 0, i = 0; (i = item(k)) >= 0; k++)
            textW = std::max(textW, labelFm.horizontalAdvance(QString::fromUtf8(items[i])) + int(ih * 0.4)
                                        + keyFm.horizontalAdvance(keys[i]));
        const int iw = std::min(winW, std::max({160, int(winW * 0.24), textW + int(ih * 0.65) + 4}));
        // the rows as one block: below the button (above it at the window's foot), right-aligned to
        // it, or hanging right from it when that would cross the window's left edge (card 78kqnj0d);
        // then kept inside the window (when even 18 px rows don't fit, this moves them over the button)
        const int blockH = shownItems * ih + (shownItems - 1) * gap;
        const int rightAligned = buttonRect.right() + 1 - iw;
        QRect block(rightAligned < 0 ? buttonRect.x() : rightAligned,
                    atTop ? buttonRect.bottom() + 1 + gap : buttonRect.y() - gap - blockH, iw, blockH);
        block.moveTo(std::clamp(block.x(), 0, winW - iw), std::clamp(block.y(), 0, std::max(0, winH - blockH)));
        for (int k = 0, i = 0; (i = item(k)) >= 0; k++)
        {
            QRect r(block.x(), block.y() + k * (ih + gap), iw, ih);
            itemRects[i] = r;
            PanelStyle::GameButton(p, r, Colour(i), ih * 0.3);
            PanelStyle::SetGameFont(font, std::max(10, int(ih * 0.42)));
            p.setFont(font);
            PanelStyle::OutlinedText(p, r.adjusted(ih * 0.35, 0, -ih * 0.3, 0), Qt::AlignLeft | Qt::AlignVCenter,
                                     QString::fromUtf8(items[i]));
            PanelStyle::SetGameFont(font, std::max(8, int(ih * 0.3)));
            p.setFont(font);
            PanelStyle::OutlinedText(p, r.adjusted(ih * 0.35, 0, -ih * 0.3, 0), Qt::AlignRight | Qt::AlignVCenter,
                                     keys[i], QColor(230, 230, 240));
        }
    }
}

bool RoundMenu::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    const u32 pressed = b.pressed;
    if (!open || !PhoneLayout()) return false;
    // the phone menu: the D-pad walks the tiles (Up from the top row: Close), A picks, B closes;
    // the game gets no buttons meanwhile (the PC's menu leaves them to the game, as before)
    const int n = count();   // tiles 0..n-1, Close = n
    const int across = std::max(1, cols);
    int c = std::clamp(cursor, 0, n);
    if (pressed & Left) c = c == n ? n : (c % across == 0 ? std::min(n - 1, c + across - 1) : c - 1);
    if (pressed & Right) c = c == n ? n : (c % across == across - 1 || c == n - 1 ? c - c % across : c + 1);
    if (pressed & Up) c = c == n ? ((n - 1) / across) * across : c < across ? n : c - across;
    if (pressed & Down) c = c == n ? 0 : c + across < n ? c + across : (c / across < (n - 1) / across ? n - 1 : n);
    if (c != cursor)
    {
        cursor = c;
        if (c < n)   // keep its row in view
        {
            const qreal top = (c / across) * pitch, bottom = top + pitch;
            if (top < scroll) scroll = top;
            else if (bottom > scroll + body.height()) scroll = std::min(maxScroll, bottom - body.height());
            flingV = 0;
        }
    }
    if (pressed & BtnA) { if (c >= n) setOpen(false); else pick(item(c)); }
    else if (pressed & BtnB) setOpen(false);
    if (pressed) ver++;
    return true;
}

bool RoundMenu::press(QPoint at)
{
    if (buttonRect.contains(at))
    {
        // on the map (a phone without its on-screen X) it's a shortcut to the X
        // menu, which holds what it used to open; in battle its own small menu
        if (!host.game().inBattle) { if (openX) openX(); }
        else setOpen(!open);
        host.redraw();
        return true;
    }
    // the open menu: a phone's decided when lifted, a PC row now
    const int x = at.x(), y = at.y();
    if (!open) return false;
    if (PhoneLayout())
    {
        // the phone page: decided when lifted (release: a tap acts, a drag scrolls the tiles)
        touch = TestBattles::TestPress();
        touch.on = true;
        touch.at = std::chrono::steady_clock::now();
        touch.start = QPoint(x, y);
        touch.startScroll = scroll;
        touch.stoppedFling = flingV != 0;   // a touch stops a roll (and isn't a tap)
        flingV = 0;
        touch.samples.push_back({touch.at, qreal(y)});
        return true;
    }
    for (int i = 0; i < Items; i++)
    {
        if (!itemRects[i].contains(x, y)) continue;
        pick(i);
        return true;
    }
    open = false;   // a tap anywhere else closes it
    ver++;
    return true;
}

// a drag scrolls the phone page's tiles (when they don't fit)
void RoundMenu::drag(QPoint at)
{
    const int y = at.y();   // (only while open and touched)
    if (!open || !touch.on) return;
    int dy = y - touch.start.y();
    if (!touch.dragged && std::abs(dy) < std::max<qreal>(10, pitch * 0.2)) return;
    touch.dragged = true;
    qreal sc = std::clamp<qreal>(touch.startScroll - dy, 0, maxScroll);
    if (sc != scroll) { scroll = sc; ver++; }
    auto now = std::chrono::steady_clock::now();
    touch.samples.push_back({now, qreal(y)});
    while (touch.samples.size() > 2 && now - touch.samples.front().first > std::chrono::milliseconds(120))
        touch.samples.erase(touch.samples.begin());
}

void RoundMenu::release(QPoint at, bool)
{
    if (!touch.on) return;   // a phone page: a tap acts, a flick rolls
    const int x = at.x(), y = at.y();   // ((-1, -1): lost)
    const bool isTap = open && !touch.dragged && !touch.stoppedFling && x >= 0 && y >= 0;   // (x < 0: lost)
    if (open && touch.dragged && touch.samples.size() >= 2)
    {
        // a flick: keep rolling at the finger's speed over its last ~0.1 s (as the test list)
        auto& a = touch.samples.front();
        auto& b = touch.samples.back();
        qreal dt = std::chrono::duration<qreal>(b.first - a.first).count();
        bool recent = std::chrono::steady_clock::now() - b.first < std::chrono::milliseconds(80);
        if (dt > 0.01 && recent)
        {
            qreal v = -(b.second - a.second) / dt;
            if (std::abs(v) > 200) { flingV = std::clamp<qreal>(v, -12000, 12000); flingAt = std::chrono::steady_clock::now(); }
        }
    }
    touch = TestBattles::TestPress();
    if (isTap) tap(x, y);
    ver++;
}

bool RoundMenu::wheel(int steps)
{
    if (!open || !PhoneLayout()) return false;   // (the PC's rows don't scroll)
    scroll = std::clamp<qreal>(scroll + steps * pitch, 0, maxScroll);
    ver++;
    return true;
}

RoundMenu::Hits RoundMenu::hits() const
{
    Hits h;
    h.button = buttonRect;
    std::copy(std::begin(itemRects), std::end(itemRects), std::begin(h.items));
    h.card = card;
    h.body = body;
    h.close = closeRect;
    return h;
}

void RoundMenu::setHits(const Hits& h)
{
    buttonRect = h.button;
    std::copy(std::begin(h.items), std::end(h.items), std::begin(itemRects));
    card = h.card;
    body = h.body;
    closeRect = h.close;
}

void RoundMenu::beginPaint(const AppView&)
{
    buttonRect = QRect();
    for (QRect& r : itemRects) r = QRect();
}

QJsonObject RoundMenu::state() const
{
    auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    QJsonArray its;
    for (const QRect& r : itemRects) its.append(rect(r));
    return QJsonObject{{"open", open}, {"button", rect(buttonRect)}, {"close", rect(closeRect)}, {"card", rect(card)},
                       {"cursor", cursor}, {"scroll", scroll}, {"max_scroll", maxScroll}, {"items", its}};
}

// (no acts: tests open it with the control port's menu command and tap it with panel_click.
// The answer names no control command: the player build must hold none of their names, check.py app)
QString RoundMenu::act(const QJsonObject& args)
{
    return QString("the round button's menu has no act '%1'").arg(args["act"].toString());
}
