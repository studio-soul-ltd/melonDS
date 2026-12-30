/*
    Duotone: the round button and its menu (GPL-3.0, same as melonDS). RoundMenu.h; its
    painting: RoundMenuPaint.cpp.
*/
#include "RoundMenu.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>
#include <QPainter>

#include "BattlePanel.h"
#include "RoundMenuLook.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;

namespace
{
// the DS buttons (active high here: presses)
constexpr u32 BtnA = 1 << 0, BtnB = 1 << 1, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;

bool PhoneLayout() { return TouchControls::PhoneLayout(); }

// The items' names for a tap, item for item, and what the new look says of those a battle has
struct Said { const char* key; const char* label; const char* sub; };
constexpr Said Words[RoundMenu::Items] = {{"training", "", ""}, {"dex", "", ""}, {"touch", "", ""}, {"settings", "", ""}, {"coop", "", ""}, {"devroom", "", ""},
                                           {"end", "END TEST BATTLE", "Back to where you were"}, {"save", "SAVE DEBUG REPORT", "Keeps it on this device"},
                                           {"log", "SAVE BATTLE LOG", "This battle, turn by turn"}, {"capture", "CAPTURE FRAMES", "The next 2 seconds"}};
QString NameOf(int item) { return QString("round.") + Words[item].key; }

// Today's round button: its diameter, and its place at the window's top left, clear of a phone's corner and cutout
int Margin(int winH) { return int(winH * 0.03); }
int Diameter(int winW, int winH, bool inBattle)
{
    int d = std::max(28, int(winH * 0.085));
    if (inBattle) d = std::max(24, int(d * 0.75));   // smaller: only Debug report
    return PhoneLayout() && winW > winH ? std::max(d, 40) : d;   // a phone: big enough for a finger (Start ends just left of it)
}
QRect AtTopLeft(int winH, int d)
{
    const TouchControls::ScreenInsets ins = TouchControls::Insets();
    const qreal corner = TouchControls::CornerMargin() * 0.5;
    return QRect(Margin(winH) + int(std::max(corner, ins.left)), Margin(winH) + int(std::max(corner, ins.top)), d, d);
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
        maxScroll = 0;   // (today's phone card says when it has more tiles than fit)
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

QString RoundMenu::nameAt(QPoint at) const
{
    if (newPainted()) return targets.at(at);
    if (buttonRect.contains(at)) return "round.button";
    if (!open) return {};
    const bool phone = PhoneLayout();
    if (phone && closeRect.contains(at)) return "round.close";
    if (!phone || body.contains(at))
        for (int i = 0; i < Items; i++)
            if (itemRects[i].contains(at)) return NameOf(i);
    return phone && card.contains(at) ? "round.card" : "";
}

void RoundMenu::tap(const QString& name)
{
    if (name == "round.button")
    {
        // on the map (a phone without its on-screen X) it's a shortcut to the X
        // menu, which holds what it used to open; in battle its own small menu
        if (host.game().inBattle) setOpen(!open);
        else if (openX) openX();
        return;
    }
    if (name == "round.card") return;
    for (int k = 0, i = 0; (i = item(k)) >= 0; k++)
        if (name == NameOf(i)) { cursor = k; pick(i); return; }
    setOpen(false);   // CLOSE, or beside the menu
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

bool RoundMenu::topLeft() const { return host.game().inBattle || host.game().boxAtFoot; }

// (was the first half of paintButton: the place, then the drawing)
void RoundMenu::layout(const AppView& v)
{
    const int winW = v.winW, winH = v.winH;
    const bool inBattle = host.game().inBattle;
    int d = Diameter(winW, winH, inBattle);
    const int m = Margin(winH);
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
    buttonRect = QRect(winW - d - mx, atTop ? my : winH - d - my, d, d);
    if (topLeft() && winW >= winH)
        // the sideways battle screen (2026-12-01): the foes' HP boxes are top right and the
        // buttons bottom right, so the round button goes top left (clear of a phone's corner / cutout).
        // So too while the new look has a box along the bottom (a talk, a sign, an item, a choice)
        buttonRect = AtTopLeft(winH, d);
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
    if (const RomArt* art = sideways.at(QSizeF(v.winW, v.winH), v.phone, v.keeps())) { paintLook(p, v, *art); return; }
    if (v.keeps()) targets = {};
    p.setRenderHint(QPainter::Antialiasing);
    paintButton(p);
    paintOpen(p, v.winW, v.winH);
}

UiRoom RoundMenu::room(QSizeF window, bool phone)
{
    return phone ? UiRoom::Phone(TouchControls::ContentArea(int(window.width()), int(window.height()), 0), UiPage::Low) : UiRoom(QRectF(QPointF(), window));
}

PixelCanvas RoundMenu::grid(QSizeF window, bool phone, qreal density)
{
    const UiRoom at = room(window, phone);
    return PixelCanvas(at.at, density, at.low);
}

QRect RoundMenu::button(const AppView& v, qreal density) const
{
    if (!host.game().inBattle || v.upright) return buttonRect;
    return battleButton(QSizeF(v.winW, v.winH), v.phone, density).toAlignedRect();
}

QRectF RoundMenu::battleButton(QSizeF window, bool phone, qreal density)
{
    if (UiLook::For(UiLook::Screen::RoundMenu, phone)) return grid(window, phone, density).toWindow(RoundMenuLook::InBattle);
    const int winW = int(window.width()), winH = int(window.height());
    return AtTopLeft(winH, Diameter(winW, winH, true));
}

void RoundMenu::paintLook(QPainter& p, const AppView& v, const RomArt& art)
{
    if (!buttonShown())
    {
        buttonRect = QRect();   // ("Report saved", painted before, sat where it would be)
        if (v.keeps()) targets = {};
        return;
    }
    RoundMenuView view;
    using Stand = RoundMenuView::Stand;
    view.stand = !topLeft() ? Stand::Map : host.game().inBattle ? Stand::Battle : Stand::OverBox;
    view.open = open && host.game().inBattle;
    view.phone = v.phone;
    view.rosa = v.game.rosa;
    view.card.title = "BATTLE MENU";
    view.card.close = v.phone;
    for (int k = 0, i = 0; view.open && (i = item(k)) >= 0; k++)
    {
        const Said& s = Words[i];
        QString press;
        if (i == ReportItem)
            if (const KeyBindings::Hint key = host.controlHint(KeyBindings::Buttons + HK_DebugReport); key.device == KeyBindings::Keyboard) press = key.name;
        if (i == TestItem) press = "B";        // (a developer's two: their keys aren't the player's to change)
        if (i == CaptureItem) press = "F10";
        view.card.rows.push_back({s.key, s.label, s.sub, v.phone ? QString() : press});
    }
    // (a computer's buttons play on under the menu: nothing is picked there)
    const int rows = int(view.card.rows.size());
    view.card.picked = v.phone && cursor < rows ? cursor : -1;
    view.card.closePicked = v.phone && cursor >= rows;
    const UiPrompts tips([this](int action) { return host.controlHint(action); }, {{{KeyBindings::Buttons + HK_DuotoneMenu}, "CLOSE"}});
    UiPage page(p, room(QSizeF(v.winW, v.winH), v.phone), art, view.rosa, targets, v.keeps());
    RoundMenuLook::Paint(page, view, tips);
}

bool RoundMenu::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    const u32 pressed = b.pressed;
    if (!open || !PhoneLayout()) return false;
    // the phone menu: the D-pad walks the tiles (Up from the top row: Close), A picks, B closes;
    // the game gets no buttons meanwhile (the PC's menu leaves them to the game, as before)
    const int n = count();   // tiles 0..n-1, Close = n
    const int across = newPainted() ? 1 : std::max(1, cols);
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
    const QString name = nameAt(at);
    if (name == "round.button")
    {
        tap(name);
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
        targets.press(at);
        return true;
    }
    tap(name);
    ver++;
    return true;
}

// a drag scrolls the phone page's tiles (when they don't fit)
void RoundMenu::drag(QPoint at)
{
    const int y = at.y();   // (only while open and touched)
    if (!open || !touch.on) return;
    targets.drag(at);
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
    if (open && maxScroll > 0 && touch.dragged && touch.samples.size() >= 2)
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
    // (the new look's: lifted on what it went down on, or down and up beside the menu)
    const bool beside = nameAt(touch.start).isEmpty() && nameAt(at).isEmpty();
    const QString name = newPainted() ? targets.lift(at) : nameAt(at);
    targets.lost();
    const bool counts = !newPainted() || !name.isEmpty() || beside;
    touch = TestBattles::TestPress();
    if (isTap && counts) tap(name);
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

void RoundMenu::beginPaint(const AppView& v)
{
    if (v.keeps() && !visible()) targets = {};   // (else paint() fills them again; a finger that is down stays known)
    buttonRect = QRect();
    for (QRect& r : itemRects) r = QRect();
}

QJsonObject RoundMenu::state() const
{
    auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    QJsonArray its;
    const auto place = [&](const QString& name, const QRect& today) { return rect(newPainted() ? targets.rect(name).toRect() : today); };
    for (int i = 0; i < Items; i++) its.append(place(NameOf(i), itemRects[i]));
    return QJsonObject{{"open", open}, {"button", place("round.button", buttonRect)}, {"close", place("round.close", closeRect)}, {"card", place("round.card", card)}, {"new_look", newPainted()},
                       {"cursor", cursor}, {"scroll", scroll}, {"max_scroll", maxScroll}, {"items", its}};
}

// (no acts: tests open it with the control port's menu command and tap it with panel_click.
// The answer names no control command: the player build must hold none of their names, check.py app)
QString RoundMenu::act(const QJsonObject& args)
{
    return QString("the round button's menu has no act '%1'").arg(args["act"].toString());
}
