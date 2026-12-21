/*
    Duotone: the C-Gear in the Duotone look (GPL-3.0, same as melonDS). Screen 90 on the menu
    framework (MenuScreens.h, docs/MENUS.md "The gadgets"), from mock-up B (build/mockups/B/
    cgear.html): the C-Gear's link features (Infrared, DS wireless play, Nintendo WFC / Game Sync)
    are gone, so the page is a door to co-op: the Co-op tile opens Duotone's co-op page (host on
    this Wi-Fi, games nearby, join by address, rooms, VS); the dead ways are greyed with the reason;
    a status card (co-op on / off, the room, the partner, games nearby, the clock); the game's own
    power switch; and "The game's C-Gear" = the real touch screen (its help pages, its panels).

    The C-Gear is not an app: it is the map's bottom screen (the "field subscreen", overlay 36:
    Field +0x24; +0 the screen shown, +8 a change pending; screen 0 = the C-Gear, overlay 79; 5 /
    3 / 11 = the plain screens before the C-Gear is given or where it isn't allowed, 1 = the X
    menu's buttons). So this screen is a LOCAL one (MenuScreens::openLocal, as the route Pokedex's
    and the Town Map's own pages): nothing in the game asks for it. When the player asks for the touch screen on the map (the swap key, the phone's
    TOUCH SCREEN button) while the game's C-Gear is what it would show and no event runs, ours
    opens instead (AppShell::cgearInstead). The game isn't held: every button and touch is ours
    while the page is up, and it closes by itself when an event starts (a trainer's eyes) or the
    bottom screen changes.

    Power: the game's switch is the wireless bit of the options (GameData +0x198 -> u16, bit 10:
    ARM9 0x2008AE8 / 0x2008AF0; the C-Gear keeps its last state in its save, block 32 +0x28: +6
    power last seen, +7 the C-Gear was given). Off = the C-Gear never searches. It is switched the
    game's own way: a tap on the game's own power button (bottom right of its touch screen), which
    starts the game's own event (its question on the touch screen), a tap on its YES and on each
    note after it, while our page stays up; then the bit is read back. Co-op works either way.
*/
#include "MenuGadgets.h"

#include <QJsonArray>
#include <QPainterPath>
#include <QTime>

#include "NDS.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace MenuGadgets;

namespace
{
// the game (US Black 2; docs/MENUS.md)
const u32 kPlayerStateInGameData = 0x114, kGsysBeforeGameData = 0xB0, kGsysGameData = 0x1C, kGsysEvent = 0x18,
          kGsysEventFlag = 0x35, kGsysField = 0x20, kFieldSubscreen = 0x24, kSubScreen = 0, kSubPending = 8;
const u32 kGameDataOptions = 0x198;   // -> the options: u16, bit 10 = wireless on (the C-Gear's power)
const u32 kSubscreenCGear = 0;
// the game's own C-Gear, DS pixels on the touch screen: its power button (bottom left) and the
// Yes of its question (tools/debug/menu_gadgets.py checks them against the game)
struct Tap { int x, y; };
// (the power button starts an event of the game's: its question "Turn on the C-Gear and establish
// communications?" with YES / NO on the touch screen, then a note to tap away)
const Tap kPowerButton = {200, 180}, kPowerYes = {212, 60}, kPowerNext = {128, 150};

struct Facts
{
    bool valid = false;    // the game's structures are where expected
    bool event = false;    // a field event runs
    bool cgear = false;    // the bottom screen is the C-Gear, not changing
    bool power = false;
    bool ok() const { return valid && !event && cgear; }
};
Facts readFacts(NDS* nds, u32 playerState)
{
    Facts f;
    auto rd32 = [&](u32 a) { u32 v = 0; if (MenuReader::ram(a)) std::memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; };
    auto rd8 = [&](u32 a) { return MenuReader::ram(a) ? nds->MainRAM[a & nds->MainRAMMask] : u8(0); };
    if (!MenuReader::ram(playerState)) return f;
    const u32 gd = playerState - kPlayerStateInGameData, gsys = gd - kGsysBeforeGameData;
    if (rd32(gsys + kGsysGameData) != gd) return f;
    const u32 options = rd32(gd + kGameDataOptions);
    if (!MenuReader::ram(options)) return f;
    f.valid = true;
    f.power = (rd32(options) >> 10) & 1;
    f.event = rd32(gsys + kGsysEvent) != 0 || rd8(gsys + kGsysEventFlag) != 0;
    const u32 field = rd32(gsys + kGsysField);
    const u32 sub = MenuReader::ram(field) ? rd32(field + kFieldSubscreen) : 0;
    f.cgear = MenuReader::ram(sub) && rd32(sub + kSubScreen) == kSubscreenCGear && rd32(sub + kSubPending) == 0;
    return f;
}
}  // namespace

// (a local screen's read() gets no data of its own: the player state's address, as the framework
// last gave it here, every frame on the map)
static u32 g_playerState = 0;

bool MenuCGearAvailable(NDS* nds, u32 playerState)
{
    g_playerState = playerState;
    return MenuGadgetsWanted() && readFacts(nds, playerState).ok();
}

namespace
{
class MenuCGear : public Menu
{
public:
    enum Item { Coop = 0, Infrared, Wireless, Online, PowerOn, PowerOff, Game, Close, Count };

    bool read(const MenuReader& r) override
    {
        if (!MenuGadgetsWanted()) return false;
        const Facts f = readFacts(r.nds, g_playerState);
        if (!f.valid) return false;
        if (f.power != power) { power = f.power; changed = true; }
        if (switching > 0)
        {
            // the game's own switch: its power button was tapped (activate); its question is an
            // event of the game's. YES, then a tap for each note, until the event is over
            switching++;
            if (f.event)
            {
                if (!eventSeen) { eventSeen = true; eventFrames = 0; }
                eventFrames++;
                if (eventFrames >= 50 && (eventFrames - 50) % 40 == 0) tapWant = ((eventFrames - 50) / 40) % 2 == 0 ? 2 : 3;
            }
            else if (eventSeen && f.cgear)
            {
                switching = 0;
                message = f.power == switchTo ? (switchTo ? "The C-Gear is on." : "The C-Gear is off.") : "The C-Gear stayed as it was.";
                changed = true;
            }
            else if (!eventSeen && switching % 60 == 0 && switching <= 300) tapWant = 1;   // (it missed the tap: starting up, a banner)
            else if (!eventSeen && switching > 360)
            {
                switching = 0;
                message = "The game's C-Gear didn't answer. Try \"The game's C-Gear\".";
                changed = true;
            }
            if (switching > 1200) { switching = 0; giveUp = true; }   // (its question is still up: the game's screen)
            return true;
        }
        if (!f.ok()) return false;
        coop = MenuGadgets::Coop();
        return true;
    }
    void tick(MenuHost& host) override
    {
        const int tap = tapWant.exchange(0);
        if (tap == 1) host.tapGame(kPowerButton.x, kPowerButton.y);
        else if (tap == 2) host.tapGame(kPowerYes.x, kPowerYes.y);
        else if (tap == 3) host.tapGame(kPowerNext.x, kPowerNext.y);
        if (giveUp) { giveUp = false; host.showGameScreen(); leave(host); return; }
        if (changed || ++ticks % 30 == 0) { changed = false; host.redraw(); }   // (the clock, the co-op status)
    }
    void opened() override { focus = Coop; padShown = false; message.clear(); switching = 0; giveUp = false; MenuGadgets::SetWantsFinder(true); }

    void pad(MenuHost& host, const MenuPad& pd) override
    {
        if (switching) return;   // (the game's switch is being worked)
        if (pd.b || pd.x || pd.start) { leave(host); return; }
        if (pd.dx || pd.dy)
        {
            if (!padShown) padShown = true;
            else focus = Navigate(rects(lastCanvas), focus, pd.dx, pd.dy);
            host.redraw();
        }
        if (pd.a) { padShown = true; activate(host, focus); }
    }

    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override
    {
        const Theme& t = host.theme();
        const Frame f = MakeFrame(c);
        const std::vector<QRectF> R = rects(c);
        const bool on = coop.phase == 2;
        const bool showPrivate = !c.viewers;   // the room and the addresses: the player's alone (AppAudience)
        PaintFrame(p, c, t, f, "C-Gear", t.title, "the bottom screen's link tool", hint(), c.phone ? QString() : "A open · ↑↓←→ choose · B close",
                   padShown && focus == Close);
        auto sel = [&](int i) { return padShown && focus == i; };
        // the four ways: Co-op is ours; the game's three are gone
        TitleTile(p, c, R[Coop], t, "Co-op", on ? QString("Playing%1 · open the co-op page").arg(coop.room.isEmpty() || !showPrivate ? QString() : " in room " + coop.room)
                                                 : QString("Play with a friend · room or Wi-Fi"), true, sel(Coop) || !padShown);
        TitleTile(p, c, R[Infrared], t, "Infrared", "Black 2's IR: not used", false, false);
        TitleTile(p, c, R[Wireless], t, "Wireless", "Black 2's local play: not used", false, false);
        TitleTile(p, c, R[Online], t, "Online", "Nintendo WFC / Game Sync: gone", false, false);
        for (int i : {Infrared, Wireless, Online}) if (sel(i)) MenuStyle::Focus(p, c, R[i], c.u(14), t);
        // power
        const QRectF powerBox = R[PowerOn].united(R[PowerOff]).adjusted(-c.u(96), -c.u(12), 0, c.u(12));
        QRectF powerCard(f.body.left(), powerBox.top(), R[Infrared].right() - f.body.left(), powerBox.height());
        Card(p, c, powerCard, t);
        Caption(p, c, QRectF(powerCard.left() + c.u(18), powerCard.top(), c.u(80), powerCard.height()), t, "POWER");
        Button(p, c, R[PowerOn], t, "On", true, sel(PowerOn), false, 16, power ? t.primary : QColor());
        Button(p, c, R[PowerOff], t, "Off", true, sel(PowerOff), false, 16, !power ? t.primary : QColor());
        Font(p, c, 12);
        Text(p, QRectF(R[PowerOff].right() + c.u(14), powerCard.top(), powerCard.right() - R[PowerOff].right() - c.u(28), powerCard.height()),
             Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
             switching ? QString("Switching the game's C-Gear…") : QString("The game's C-Gear power: off = it never searches. Co-op works either way."), t.textDim);
        // the skin: only the game's own (new ones came from the Global Link, which is gone)
        QRectF skin(powerCard.left(), powerCard.bottom() + c.u(12), powerCard.width(), c.u(c.phone ? 56 : 60));
        if (skin.bottom() <= f.body.bottom() + 1)
        {
            Card(p, c, skin, t);
            Caption(p, c, QRectF(skin.left() + c.u(18), skin.top(), c.u(80), skin.height()), t, "SKIN");
            Chip(p, c, QRectF(skin.left() + c.u(96), skin.center().y() - c.u(13), c.u(90), c.u(26)), "DEFAULT", t.surfaceHigh, t.text);
            Font(p, c, 12);
            Text(p, QRectF(skin.left() + c.u(200), skin.top(), skin.width() - c.u(214), skin.height()), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                 "Other skins came from the Global Link, which has closed.", t.textDim);
        }
        // status
        const QRectF st(R[Game].left() - c.u(16), f.body.top(), R[Game].width() + c.u(32), f.body.height());
        Card(p, c, st, t);
        const qreal sx = st.left() + c.u(16), sw = st.width() - c.u(32), rh = c.u(c.phone ? 34 : 30);
        qreal y = st.top() + c.u(12);
        Caption(p, c, QRectF(sx, y, sw, c.u(18)), t, "STATUS");
        y += c.u(24);
        Row(p, c, QRectF(sx, y, sw, rh), t, "Co-op", QString());
        const QString chip = coop.phase == 2 ? (coop.reconnecting ? "RECONNECTING" : "ON") : coop.phase == 1 ? "JOINING" : coop.phase == 3 ? "FAILED" : "OFF";
        const qreal cw = c.u(chip.size() > 3 ? 110 : 52);
        Chip(p, c, QRectF(sx + sw - cw, y + rh / 2 - c.u(11), cw, c.u(22)), chip, on ? t.accent(AccentOptions) : t.surfaceHigh, on ? t.edge : t.textDim);
        y += rh;
        if (on && showPrivate && !coop.room.isEmpty()) { Row(p, c, QRectF(sx, y, sw, rh), t, coop.host ? "Room (yours)" : "Room", coop.room); y += rh; }
        Row(p, c, QRectF(sx, y, sw, rh), t, "Partner", coop.peers.isEmpty() ? QString("—") : coop.peers.join(", "));
        y += rh;
        Row(p, c, QRectF(sx, y, sw, rh), t, "Games nearby", coop.nearby < 0 ? QString("—") : QString::number(coop.nearby));
        y += rh;
        // a host: the addresses a friend types, with the port (the co-op page's Host lines)
        const QString port = coop.hostPort > 0 ? ":" + QString::number(coop.hostPort) : QString();
        if (showPrivate && coop.lanHost && !coop.lanAddress.isEmpty()) { Row(p, c, QRectF(sx, y, sw, rh), t, "Your address", coop.lanAddress + port); y += rh; }
        if (showPrivate && coop.lanHost && !coop.tailAddress.isEmpty()) { Row(p, c, QRectF(sx, y, sw, rh), t, "Tailscale", coop.tailAddress + port); y += rh; }
        Row(p, c, QRectF(sx, y, sw, rh), t, "Clock", QTime::currentTime().toString("HH:mm"));
        y += rh + c.u(6);
        const QRectF note(sx, y, sw, R[Game].top() - c.u(10) - y);
        if (note.height() > c.u(40))
        {
            Font(p, c, 12);
            Text(p, note, Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap,
                 "The game's own C-Gear (its ? help pages, its panels) is still on the touch screen.", t.textDim);
        }
        Button(p, c, R[Game], t, "The game's C-Gear", true, sel(Game), false, 15);
        if (keep) { lastCanvas = c; kept = R; }
    }

    void lift(MenuHost& host, QPointF from, QPointF to) override
    {
        auto hit = [&](QPointF pt) { for (int i = 0; i < int(kept.size()); i++) if (kept[i].contains(pt)) return i; return -1; };
        const int a = hit(from);
        if (a < 0 || a != hit(to) || switching) return;
        padShown = false;
        focus = a;
        activate(host, a);
    }
    bool key(MenuHost& host, int qtKey, const QString&) override
    {
        if (qtKey == Qt::Key_Escape) { leave(host); return true; }
        return false;
    }
    QJsonObject state() const override
    {
        static const char* keys[Count] = {"coop", "infrared", "wireless", "online", "power_on", "power_off", "game", "close"};
        QJsonObject items;
        for (int i = 0; i < Count && i < int(kept.size()); i++) items[keys[i]] = RectJson(kept[i]);
        return QJsonObject{{"power", power}, {"switching", switching > 0}, {"focus", keys[focus]}, {"pad_shown", padShown},
                           {"message", message}, {"items", items}, {"coop_phase", coop.phase}, {"room", coop.room},
                           {"peers", QJsonArray::fromStringList(coop.peers)}, {"nearby", coop.nearby}};
    }
    // menu_act: {"act": "press", "item": "coop" | "power_on" | "power_off" | "game" | "close"}
    QString act(MenuHost& host, const QJsonObject& a) override
    {
        static const char* keys[Count] = {"coop", "infrared", "wireless", "online", "power_on", "power_off", "game", "close"};
        if (a["act"].toString() != "press") return "unknown act (press)";
        for (int i = 0; i < Count; i++)
            if (a["item"].toString() == keys[i]) { focus = i; activate(host, i); return {}; }
        return "no such item";
    }

private:
    // every rect of the page (canvas -> window pixels): the same for painting, touch and the pad
    std::vector<QRectF> rects(const Canvas& c) const
    {
        std::vector<QRectF> R(Count);
        const Frame f = MakeFrame(c);
        const qreal gap = c.u(12), rightW = f.body.width() * (c.phone ? 0.30 : 0.31), leftW = f.body.width() - rightW - c.u(28);
        const qreal tileH = std::min(c.u(c.phone ? 92 : 96), (f.body.height() - c.u(170)) / 2), tw = (leftW - gap) / 2;
        const qreal x = f.body.left(), y = f.body.top();
        R[Coop] = QRectF(x, y, tw, tileH);
        R[Infrared] = QRectF(x + tw + gap, y, tw, tileH);
        R[Wireless] = QRectF(x, y + tileH + gap, tw, tileH);
        R[Online] = QRectF(x + tw + gap, y + tileH + gap, tw, tileH);
        const qreal py = y + 2 * (tileH + gap) + c.u(12), bh = c.u(c.phone ? 46 : 40);
        R[PowerOn] = QRectF(x + c.u(96), py, c.u(84), bh);
        R[PowerOff] = QRectF(x + c.u(96 + 84 + 10), py, c.u(84), bh);
        const qreal sx = f.body.right() - rightW + c.u(16);
        R[Game] = QRectF(sx, f.body.bottom() - c.u(14) - c.u(c.phone ? 50 : 46), rightW - c.u(32), c.u(c.phone ? 50 : 46));
        R[Close] = f.close;
        return R;
    }
    QString hint() const
    {
        if (!message.isEmpty()) return message;
        switch (padShown ? focus : int(Coop))
        {
        case Coop: return coop.available ? "Co-op: host on this Wi-Fi, join a game nearby, or use a room code."
                                         : "Co-op isn't in this build.";
        case Infrared: return "Infrared trades and battles needed two DS systems face to face: not used in Duotone.";
        case Wireless: return "The Union Room, Entralink and Xtransceiver chats used DS wireless: not used. Co-op takes their place.";
        case Online: return "Nintendo Wi-Fi Connection and Game Sync closed in 2014.";
        case PowerOn: return "Turn the game's C-Gear on (the game's own switch).";
        case PowerOff: return "Turn the game's C-Gear off (the game's own switch).";
        case Game: return "Show the game's own C-Gear on the touch screen.";
        default: return "Back to the map.";
        }
    }
    void leave(MenuHost& host) { MenuGadgets::SetWantsFinder(false); host.close(); }
    void activate(MenuHost& host, int i)
    {
        message.clear();
        if (i == Coop) { if (coop.available) { host.openDuotonePage(ShellPage::Coop); leave(host); } else message = "Co-op isn't in this build."; }
        else if (i == PowerOn || i == PowerOff)
        {
            const bool want = i == PowerOn;
            if (want == power) message = want ? "The C-Gear is already on." : "The C-Gear is already off.";
            else if (!switching) { switching = 1; switchTo = want; eventSeen = false; eventFrames = 0; tapWant = 1; }
        }
        else if (i == Game) { host.showGameScreen(); leave(host); }
        else if (i == Close) leave(host);
        host.redraw();
    }

    bool power = false, padShown = false, changed = false, switchTo = false, eventSeen = false, giveUp = false;
    int focus = Coop, switching = 0, ticks = 0, eventFrames = 0;
    std::atomic<int> tapWant{0};
    QString message;
    CoopFacts coop;
    Canvas lastCanvas = MakeCanvas(1024, 576, false);
    std::vector<QRectF> kept;
};
}  // namespace

DUO_MENU_SCREEN(90, "cgear", MenuCGear);
