/*
    Duotone: the Trainer Card in the Duotone look (GPL-3.0, same as melonDS). A screen on the menu
    framework (MenuScreens.h, docs/MENUS.md "The Trainer Card"), from mock-up B
    (build/mockups/B/trainer-card.html): the card's front (name, ID No., Pokedex, money, play time,
    adventure started, badges, the player's picture), its back (every row the game's card keeps +
    the signature), a badge case (8 badges, the date each was earned, the level cap with it) and a
    signature editor (mouse / finger / D-pad), in the Trainer Card's yellow (its X menu icon).

    X -> Trainer Card in our X menu opens this instead of the game's card (overlay 186): the field
    menu keeps holding the field and the game's side (src/code/menu/card_screen.h) changes the
    mailbox's screen to 60. What's shown comes from the game's own card code: the module builds the
    card's data block exactly as the card's proc does before drawing (TrainerCard_FillData /
    TrainerCard_FillPlayData) and we read it in place:

      +0x03 u8 rank (stars), +0x04 flags (bit 3: a signature), +0x08 u16 badges (bit per badge),
      +0x0A name (8 x u16), +0x20 u32 money, +0x24 u32 Pokedex (the game's count), +0x28 u16 ID No.,
      +0x2C u16 Hall of Fame hour, +0x2F / 30 / 31 adventure started (year - 2000, month, day),
      +0x32 / 33 / 34 / 35 Hall of Fame (year - 2000, month, day, minute; 0 = not yet),
      records: +0x38 times linked, +0x3C link battles, +0x40 wins, +0x44 losses, +0x4C link
      trades, +0x50 wild encounters, +0x54 trainers battled, +0x58 people passed by, u16 +0x5C
      feeling checks, +0x5E usable Pass Powers, +0x60 musicals, +0x62 Poke Transfer high score,
      +0x64 Battle Test high score, u32 +0x684 Funfest missions, u16 +0x688 movie shoots,
      u16 +0x68A customers recommended to, u32 +0x68C PWT wins (labels: system text 379, in the
      order the card's back draws them, overlay 186 0x21AA38C),
      +0x74 the signature (0x600 bytes: 24 x 8 tiles of 8 x 8, a byte per pixel row, bit n =
      pixel n from the left; the save block holds the same).
    The card's save block (SaveControl block 33): +0x604 + 4 x badge = year - 2000, month, day the
    badge was earned. The play time: card data +0x1C -> the game's live play time (u16 hours, u8 minutes, u8 seconds).
    The level cap per badge: battle_data.tsv L lines (src/level_cap.json). The level cap now is the
    game's own (CardData.levelCap = IronLevelCap(): the Champion beaten or the new-game setting off =
    none, 100), with capOff = the save has no cap at all (then no badge brings one); a game too old to
    write it (levelCap 0) falls back to the L line for the badges earned.

    The signature is written the game's way: the new picture into the card data's copy (+0x74,
    MenuHost::writeRam), then command 62: the game's side copies it over the save block's 0x600
    bytes as the game's card does when it closes; the next save keeps it (its checksum is the
    game's). Places where the game's card can't be edited (the Union Room, link rooms) refuse it.

    The game's data (the mailbox's +0x40 block for screen 60, card_screen.h CardData):
      +0x00 the card data, +0x04 the card's save block, +0x08 money / badges block, +0x0C the
      player's info, +0x10 GameData, +0x14 u8 editable, +0x15 u8 sex, +0x16 u16 result, +0x18 u32
      results, +0x1C party, +0x20 u16 zone, +0x22 u8 levelCap (1-100, 100 = none; 0 = not written),
      +0x23 u8 capOff.
*/
#include "MenuScreens.h"

#include <QDateTime>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>

#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "MenuScroll.h"
#include "PokeSprite.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

namespace
{
const u32 CardSize = 0x6C4, CardSignature = 0x74, SignatureSize = 0x600, BadgeDates = 0x604;
const int SigW = 192, SigH = 64;

bool g_cardWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_CARD");

// the rows of the card's back (system text 379 lines 5-25, the order the game draws them)
struct Record { const char* label; u32 off; int bytes; bool always; };
const Record Records[] = {
    {"Times linked", 0x38, 4, true}, {"Link battles", 0x3C, 4, true}, {"Link battle wins", 0x40, 4, true},
    {"Link battle losses", 0x44, 4, true}, {"Link trades", 0x4C, 4, true}, {"Wild Pokémon encounters", 0x50, 4, true},
    {"Trainers battled", 0x54, 4, true}, {"People passed by", 0x58, 4, false}, {"Feeling Checks", 0x5C, 2, false},
    {"Usable Pass Powers", 0x5E, 2, false}, {"Musical performances", 0x60, 2, false}, {"Poké Transfer high score", 0x62, 2, false},
    {"Battle Test high score", 0x64, 2, false}, {"Cleared Funfest Missions", 0x684, 4, false}, {"Movie shoots", 0x688, 2, false},
    {"Wins at the PWT", 0x68C, 4, false}, {"Customers recommended to", 0x68A, 2, false}};

// the badges (system text 379 lines 65-112)
struct BadgeInfo { const char* name; const char* leader; const char* gym; QRgb colour; int obey; };
const BadgeInfo Badges[8] = {
    {"Basic Badge", "Cheren", "Aspertia City Gym", 0xc9ccd6, 20}, {"Toxic Badge", "Roxie", "Virbank City Gym", 0xb65cd8, 30},
    {"Insect Badge", "Burgh", "Castelia City Gym", 0x84cc5c, 40}, {"Bolt Badge", "Elesa", "Nimbasa City Gym", 0xffd23c, 50},
    {"Quake Badge", "Clay", "Driftveil City Gym", 0xc8935c, 60}, {"Jet Badge", "Skyla", "Mistralton City Gym", 0x72c8ff, 70},
    {"Legend Badge", "Drayden", "Opelucid City Gym", 0xe85c5c, 80}, {"Wave Badge", "Marlon", "Humilau City Gym", 0x3c8cff, 0}};

QString Date(int y, int m, int d) { return m && d ? QString("%1/%2/%3").arg(m).arg(d).arg(2000 + y) : QString("—"); }
QString Clock(int h, int m) { return QString("%1:%2").arg(h).arg(m, 2, 10, QChar('0')); }
QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t, a.blueF() + (b.blueF() - a.blueF()) * t);
}
}

bool MenuCardWanted() { return g_cardWanted; }
void MenuCardSetWanted(bool on) { g_cardWanted = on; }

// A button in a screen's accent colour (STYLE.md "Button": the colour tinted into the card, a
// lighter rim, a dark edge); `solid` = the primary (Save signature); focused = the selection rim
void MenuAccentButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, const QColor& colour,
                      bool solid, bool focused, bool centre, bool enabled)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (!enabled) p.setOpacity(p.opacity() * 0.4);
    const qreal rad = c.u(12);
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    QPainterPath edge;
    edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3), rad + c.u(3));
    p.fillPath(edge, t.edge);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor rim = colour, text = t.text;
    if (!colour.isValid()) { g.setColorAt(0, t.surfaceHigh); g.setColorAt(1, t.surfaceRaised); rim = t.frame.lighter(135); }
    else if (solid)
    {
        g.setColorAt(0, colour.lighter(108));
        g.setColorAt(1, Mix(colour, QColor(0, 0, 0), 0.25));
        rim = colour.lighter(130);
        text = colour.lightness() > 150 ? QColor(0x1a, 0x1c, 0x25) : t.onAccent;
    }
    else
    {
        g.setColorAt(0, Mix(t.surfaceHigh, colour, 0.40));
        g.setColorAt(1, Mix(t.surfaceRaised, colour, 0.20));
    }
    p.fillPath(path, g);
    if (focused) DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
    else { p.setPen(QPen(rim, std::max<qreal>(1, c.u(3)))); p.setBrush(Qt::NoBrush); p.drawPath(path); }
    Font(p, c, c.phone ? 19 : 17);
    Text(p, centre ? r : r.adjusted(c.u(18), 0, -c.u(10), 0), (centre ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter, label, text);
    p.restore();
}

class MenuCard : public Menu
{
public:
    bool read(const MenuReader& r) override
    {
        const u32 card = r.d32(CardData::OffCard), save = r.d32(CardData::OffCardSave);
        if (!MenuReader::ram(card) || !MenuReader::ram(save)) return false;
        Data d;
        u8 b[CardSize];
        r.read(card, b, CardSize);
        auto u16at = [&](u32 o) { return u32(b[o] | b[o + 1] << 8); };
        auto u32at = [&](u32 o) { return u32(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | u32(b[o + 3]) << 24); };
        d.card = card;
        d.rank = b[3];
        d.badges = u16at(0x08);
        {
            u16 name[9] = {};
            for (int i = 0; i < 8; i++) name[i] = u16(u16at(0x0A + 2 * i));
            d.name = GameData::Name(name, 8);
        }
        d.money = u32at(0x20);
        d.dex = u32at(0x24);
        d.id = u16at(0x28);
        d.started = {b[0x2F], b[0x30], b[0x31]};
        d.hof = {b[0x32], b[0x33], b[0x34], int(u16at(0x2C)), b[0x35]};
        for (const Record& rec : Records) d.records.push_back(rec.bytes == 4 ? u32at(rec.off) : u16at(rec.off));
        for (int i = 0; i < SigW * SigH; i++)
        {
            const int x = i % SigW, y = i / SigW;
            const int tile = (y / 8) * (SigW / 8) + x / 8, byte = tile * 8 + (y % 8);
            d.sig[i] = (b[CardSignature + byte] >> (x % 8)) & 1;
        }
        for (int i = 0; i < 8; i++)
        {
            const u32 v = r.rd32(save + BadgeDates + 4 * i);
            d.badgeDate[i] = {int(v & 0xFF), int(v >> 8 & 0xFF), int(v >> 16 & 0xFF)};
        }
        d.editable = r.d8(CardData::OffEditable) != 0;
        d.rosa = r.d8(CardData::OffSex) == 1;
        d.results = r.d32(CardData::OffResults);
        d.levelCap = r.d8(CardData::OffLevelCap);
        d.capOff = r.d8(CardData::OffCapOff) != 0;
        // the play time: the card data +0x1C points at the game's live play time (GameData +0x2F0;
        // the card's TIME row reads it there, overlay 186 0x21AADE0): u16 hours, u8 minutes, u8 seconds
        if (u32 pt = u32at(0x1C); MenuReader::ram(pt)) { d.hours = r.rd16(pt); d.minutes = r.rd8(pt + 2); d.seconds = r.rd8(pt + 3); }
        // the player's picture: the game's own intro art (PokeSprite::introArt), once per ROM
        if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr)
            if (cart->GetROM() != artRom)
            {
                PokeSprite ps;
                ps.setRom(cart->GetROM(), cart->GetROMLength());
                for (int g = 0; g < 2; g++)
                {
                    QImage img = PokeSprite::Trim(ps.introArt(g));
                    artIntro[g] = !img.isNull();
                    PokeSprite::Anim a;
                    if (img.isNull() && ps.renderTrainer(g, a)) img = PokeSprite::Trim(PokeSprite::Picture(a, 1, -1));
                    art[g] = img;
                }
                artRom = cart->GetROM();
            }
        // a signature written: back to the card's back
        if (signSent && d.results != data.results)
        {
            signSent = false;
            view = ViewBack;
            message = "Signature saved. Save the game to keep it.";
        }
        data = d;
        return true;
    }

    void opened() override
    {
        view = ViewFront;
        focus = 0;
        padShown = false;
        backScroll.reset();
        badgeSel = 0;
        message.clear();
        signSent = false;
        playStart = 0;
    }

    // ---- input ---------------------------------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override
    {
        host = &h;
        if (view == ViewSign) { padSign(h, p); return; }
        if (p.x && view != ViewBadges) { openBadges(); return; }
        if (p.start) { h.close(); return; }
        if (view == ViewBadges)
        {
            if (p.b) { view = ViewFront; h.redraw(); return; }
            if (p.dx || p.dy)
            {
                const int col = badgeSel % 4, row = badgeSel / 4;
                badgeSel = std::clamp(row + p.dy, 0, 1) * 4 + std::clamp(col + p.dx, 0, 3);
                h.redraw();
            }
            if (p.a) { view = ViewFront; h.redraw(); }
            return;
        }
        if (p.b) { h.answer(CmdCardBack); return; }
        const std::vector<Btn> bs = buttons();
        if (p.dy)
        {
            if (!padShown) { padShown = true; h.redraw(); return; }
            focus = std::clamp(focus + p.dy, 0, int(bs.size()) - 1);
            h.redraw();
        }
        if (p.dx && view == ViewBack) { backScroll.wheel(p.dx); h.redraw(); }
        if (p.l || p.r) { flip(); h.redraw(); }
        if (p.a)
        {
            padShown = true;
            if (focus >= 0 && focus < int(bs.size())) press(h, bs[focus].key);
        }
    }

    void press(MenuHost& h, QPointF at) override
    {
        host = &h;
        // the back's rows follow the finger (MenuScroll: docs/MENUS.md "Scrolling")
        if (view == ViewBack && backScroll.press(at, keptBackList, keptBackBar)) { h.redraw(); return; }
        if (view != ViewSign) return;
        const QPoint px = sigPixel(at);
        if (px.x() < 0) return;
        pushUndo();
        drawing = true;
        lastPx = px;
        stroke(px, px);
        h.redraw();
    }

    void drag(MenuHost& h, QPointF from, QPointF at) override
    {
        (void)from;
        if (backScroll.drag(at)) { h.redraw(); return; }
        if (view != ViewSign || !drawing) return;
        QPoint px = sigPixel(at, true);
        stroke(lastPx, px);
        lastPx = px;
        h.redraw();
    }

    void lost(MenuHost& h) override { backScroll.letGo(); drawing = false; h.redraw(); }

    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        host = &h;
        if (backScroll.lift(to)) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
        if (view == ViewSign && drawing) { drag(h, from, to); drawing = false; return; }
        const Hit a = hit(from), b = hit(to);
        if (a.kind != b.kind || a.index != b.index || a.key != b.key) return;
        if (a.kind == HitButton) press(h, a.key);
        else if (a.kind == HitBadge) { badgeSel = a.index; h.redraw(); }
        else if (a.kind == HitCard) { flip(); h.redraw(); }
        else if (a.kind == HitClose)
        {
            if (h.phone()) h.close();                       // (the phone's X: straight to the map)
            else { MenuPad p; p.b = true; pad(h, p); }      // (the desk's Back: one step back, as B)
        }
        else if (a.kind == HitOutside && view != ViewSign) h.answer(CmdCardBack);
    }

    void wheel(MenuHost& h, int steps) override { if (view == ViewBack) { backScroll.wheel(steps); h.redraw(); } }
    bool animating() override { return view == ViewBack && backScroll.moving(); }

    bool key(MenuHost& h, int qtKey, const QString& text) override
    {
        (void)text;
        if (qtKey == Qt::Key_Escape) { MenuPad p; p.b = true; pad(h, p); return true; }
        if (view == ViewSign && (qtKey == Qt::Key_Z || qtKey == Qt::Key_U)) { undo(); h.redraw(); return true; }
        return false;
    }

    void refused(int why) override
    {
        signSent = false;
        message = why == WhyCardLocked ? QString("The card can't be changed here.") : QString("The game didn't take that (reason %1).").arg(why);
        if (host) host->redraw();
    }

    bool keepWhileWaiting() const override { return false; }

    // ---- paint ---------------------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        host = &h;
        const Theme& t = h.theme();
        const Layout L = layout(c);
        Hits hits;
        p.setRenderHint(QPainter::Antialiasing);
        Dim(p, c);
        Panel(p, c, L.panel, t);
        const QColor acc = t.accent(AccentTrainer);

        // the header: the player's name in the card's yellow, what this page is
        Font(p, c, 26);
        const QString title = view == ViewBadges ? QString("Badges") : view == ViewSign ? QString("Signature") : data.name;
        Text(p, L.title, Qt::AlignLeft | Qt::AlignVCenter, title, acc);
        const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(title);
        Font(p, c, 14);
        const QString sub = view == ViewBack ? "Trainer Card · back" : view == ViewBadges ? QString("Trainer Card · %1 of 8").arg(__builtin_popcount(data.badges & 0xFF))
                                                                               : QString("Trainer Card");
        Text(p, L.title.adjusted(tw + c.u(16), 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, sub, t.textDim);

        if (view == ViewFront) paintFront(p, c, t, L, hits);
        else if (view == ViewBack) paintBack(p, c, t, L, hits);
        else if (view == ViewBadges) paintBadges(p, c, t, L, hits);
        else paintSign(p, c, t, L, hits);

        // the buttons on the right
        if (view != ViewBadges)
        {
            const std::vector<Btn> bs = buttons();
            for (size_t i = 0; i < bs.size(); i++)
            {
                const QRectF r = L.button(int(i), view == ViewSign);
                hits.buttons.push_back({bs[i].key, r});
                const bool foc = padShown && focus == int(i);
                if (bs[i].toggle)
                {
                    // the pen / eraser pair: a tab, white when chosen
                    const bool on = (bs[i].key == "pen") == !eraser;
                    QPainterPath path;
                    path.addRoundedRect(r, c.u(10), c.u(10));
                    p.fillPath(path, on ? QColor(0xf6, 0xf3, 0xee) : t.surfaceRaised);
                    p.setPen(QPen(on ? acc : t.frame, std::max<qreal>(1, c.u(on ? 3 : 2))));
                    p.setBrush(Qt::NoBrush);
                    p.drawPath(path);
                    if (foc) DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
                    Font(p, c, 16);
                    Text(p, r, Qt::AlignCenter, bs[i].label, on ? QColor(0x1a, 0x1c, 0x25) : t.textDim);
                }
                else MenuAccentButton(p, c, t, r, bs[i].label, bs[i].colour, bs[i].solid, foc, bs[i].centre, bs[i].enabled);
            }
        }

        // the bottom row: the message, the hints, Close / Back (a phone: the X at the top)
        const QString hint = view == ViewFront ? "A choose · L R flip · X badges · B back"
                             : view == ViewBack ? "◀ ▶ scroll · L R flip · B back"
                             : view == ViewBadges ? "D-pad choose · B back"
                                              : "D-pad pen · A down / up · Y eraser · X undo";
        Strip(p, c, L.strip, t, message.isEmpty() ? stripText() : message);
        if (!c.phone)
        {
            Font(p, c, 10);
            Text(p, L.hint, Qt::AlignRight | Qt::AlignVCenter | Qt::TextWordWrap, hint, t.textDim);
            MenuAccentButton(p, c, t, L.close, "Back", QColor(), false, false, true, true);
        }
        else
        {
            Flat(p, c, L.close, c.u(14), t);
            p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
            const QRectF x = L.close.adjusted(L.close.width() * 0.32, L.close.height() * 0.32, -L.close.width() * 0.32, -L.close.height() * 0.32);
            p.drawLine(x.topLeft(), x.bottomRight());
            p.drawLine(x.topRight(), x.bottomLeft());
        }
        hits.close = L.close;
        hits.panel = L.panel;
        if (keep) lastHits = hits;
        if (playStart) h.redraw();   // (the signature playing back)
    }

    QJsonObject state() const override
    {
        QJsonArray recs;
        for (size_t i = 0; i < data.records.size() && i < std::size(Records); i++)
            recs.append(QJsonObject{{"label", Records[i].label}, {"value", qint64(data.records[i])}});
        QJsonArray buttons;
        for (const auto& b : lastHits.buttons) buttons.append(QJsonObject{{"key", b.first}, {"rect", RectJson(b.second)}});
        QJsonArray badges;
        for (int i = 0; i < 8; i++)
            badges.append(QJsonObject{{"earned", bool(data.badges >> i & 1)}, {"date", Date(data.badgeDate[i].y, data.badgeDate[i].m, data.badgeDate[i].d)},
                                      {"cap", badgeCap(i)}, {"rect", i < int(lastHits.badges.size()) ? RectJson(lastHits.badges[i]) : QJsonArray()}});
        int bits = 0;
        for (u8 v : data.sig) bits += v;
        static const char* views[] = {"front", "back", "badges", "sign"};
        return QJsonObject{{"view", views[view]}, {"name", data.name}, {"id", int(data.id)}, {"money", qint64(data.money)},
                           {"dex", int(data.dex)}, {"badges", int(data.badges)}, {"rank", data.rank},
                           {"play_time", QString("%1:%2:%3").arg(data.hours).arg(data.minutes, 2, 10, QChar('0')).arg(data.seconds, 2, 10, QChar('0'))},
                           {"started", Date(data.started.y, data.started.m, data.started.d)},
                           {"hof", data.hof.m ? Date(data.hof.y, data.hof.m, data.hof.d) : QString()},
                           {"records", recs}, {"signature_pixels", bits}, {"edit_pixels", editPixels()},
                           {"editable", data.editable}, {"rosa", data.rosa}, {"art", !art[data.rosa ? 1 : 0].isNull()},
                           {"card", int(data.card)}, {"results", int(data.results)}, {"message", message},
                           {"focus", focus}, {"pad_shown", padShown}, {"buttons", buttons}, {"badge_case", badges},
                           {"badge_sel", badgeSel}, {"level_cap_now", capNow()}, {"cap_off", data.capOff}, {"cap_line", capLine()},
                           {"sig_box", RectJson(lastHits.sig)}, {"card_box", RectJson(lastHits.card)},
                           {"close", RectJson(lastHits.close)}, {"pen", QJsonArray{pen.x(), pen.y()}}, {"pen_down", penDown},
                           {"eraser", eraser}, {"back_scroll", backScroll.top()}, {"scroller", backScroll.json()}, {"scroll_list", RectJson(keptBackList)}, {"scroll_bar", RectJson(keptBackBar)}};
    }

    // menu_act: {"act": "view", "to": "front|back|badges|sign"}, {"act": "button", "key": ...},
    // {"act": "draw", "points": [[x, y], ...]} (signature pixels, a stroke), {"act": "clear"},
    // {"act": "save_signature"}, {"act": "back"}, {"act": "badge", "index": n}
    QString act(MenuHost& h, const QJsonObject& a) override
    {
        host = &h;
        const QString what = a["act"].toString();
        if (what == "view")
        {
            const QString to = a["to"].toString();
            if (to == "front") view = ViewFront;
            else if (to == "back") view = ViewBack;
            else if (to == "badges") openBadges();
            else if (to == "sign") press(h, "sign");
            else return "views: front, back, badges, sign";
            h.redraw();
            return {};
        }
        if (what == "button") { press(h, a["key"].toString()); return {}; }
        if (what == "badge") { openBadges(); badgeSel = std::clamp(a["index"].toInt(), 0, 7); h.redraw(); return {}; }
        if (what == "draw")
        {
            if (view != ViewSign) return "not in the signature editor";
            const QJsonArray pts = a["points"].toArray();
            pushUndo();
            QPoint last(-1, -1);
            for (const QJsonValue& v : pts)
            {
                const QJsonArray xy = v.toArray();
                const QPoint pt(xy[0].toInt(), xy[1].toInt());
                stroke(last.x() < 0 ? pt : last, pt);
                last = pt;
            }
            h.redraw();
            return {};
        }
        if (what == "clear") { press(h, "clear"); return {}; }
        if (what == "save_signature") { press(h, "save"); return {}; }
        if (what == "back") { MenuPad p; p.b = true; pad(h, p); return {}; }
        return "unknown act (view, button, badge, draw, clear, save_signature, back, close)";
    }

private:
    enum View { ViewFront = 0, ViewBack, ViewBadges, ViewSign };
    struct Ymd { int y = 0, m = 0, d = 0; };
    struct Hof { int y = 0, m = 0, d = 0, h = 0, mi = 0; };
    struct Data
    {
        u32 card = 0, money = 0, dex = 0, id = 0, badges = 0, results = 0;
        int rank = 0, hours = 0, minutes = 0, seconds = 0;
        QString name;
        Ymd started;
        Hof hof;
        std::vector<u32> records;
        std::array<u8, SigW * SigH> sig{};
        Ymd badgeDate[8];
        bool editable = false, rosa = false;
        int levelCap = 0;      // CardData.levelCap: IronLevelCap() (100 = none); 0 = the game didn't write it
        bool capOff = false;   // CardData.capOff: the save has no level cap at all
    };
    struct Btn { QString key, label; QColor colour; bool solid = false, centre = false, enabled = true, toggle = false; };
    enum HitKind { HitNone, HitButton, HitBadge, HitCard, HitClose, HitOutside };
    struct Hit { HitKind kind = HitNone; int index = -1; QString key; };
    struct Hits
    {
        std::vector<std::pair<QString, QRectF>> buttons;
        std::vector<QRectF> badges;
        QRectF card, sig, close, panel;
    };
    struct BtnHit { QString key; QRectF rect; };
    struct Layout
    {
        QRectF panel, title, card, side, strip, hint, close;
        qreal bx = 0, bw = 0, by = 0, bh = 0, gap = 0;
        QRectF button(int i, bool sign) const
        {
            if (sign && i < 2) return QRectF(bx + i * (bw / 2 + gap / 2), by, bw / 2 - gap / 2, bh * 0.8);
            const int j = sign ? i - 1 : i;
            return QRectF(bx, by + j * (bh + gap) + (sign ? gap * 0.6 : 0), bw, bh);
        }
    };

    Layout layout(const Canvas& c) const
    {
        Layout L;
        const qreal W = c.phone ? 1280 : 1024, x0 = c.phone ? 68 : 20;
        auto R = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(c.area.left() + x * c.k, c.area.top() + y * c.k, w * c.k, h * c.k); };
        const qreal pw = W - x0 - 20;
        const qreal E = c.extraH();   // (height past the 576 design: the card and the buttons' column get it, the strip stays on the bottom)
        L.panel = R(x0, c.phone ? 16 : 20, pw, (c.phone ? 544 : 536) + E);
        const qreal in = x0 + 20, top = c.phone ? 36 : 40;
        L.title = R(in, top, pw - 140, 34);
        const qreal cardW = c.phone ? 720 : 620;
        L.card = R(in, 92, cardW, 386 + E);
        const qreal sideX = in + cardW + 14, sideW = x0 + pw - 20 - sideX;
        L.side = R(sideX, 92, sideW, 386 + E);
        L.bx = L.side.left();
        L.bw = L.side.width();
        L.by = L.side.top();
        L.bh = c.u(c.phone ? 62 : 52);
        L.gap = c.u(c.phone ? 14 : 12);
        if (c.phone)
        {
            L.strip = R(in, 492 + E, pw - 40, 46);
            L.close = R(x0 + pw - 20 - 56, 26, 56, 56);
        }
        else
        {
            L.strip = R(in, 492 + E, 470, 46);
            L.hint = R(in + 478, 492 + E, pw - 40 - 478 - 150, 46);
            L.close = R(x0 + pw - 20 - 140, 492 + E, 140, 46);
        }
        return L;
    }

    std::vector<Btn> buttons() const
    {
        const Theme t = host ? host->theme() : ForPlayer(false);
        const QColor acc = t.accent(AccentTrainer), amber(0xff, 0xc6, 0x6e);
        std::vector<Btn> bs;
        if (view == ViewFront)
        {
            bs.push_back({"flip", "Flip  ⟲", acc});
            bs.push_back({"badges", "Badges", amber});
            bs.push_back({"sign", "Signature", acc, false, false, data.editable});
        }
        else if (view == ViewBack)
        {
            bs.push_back({"flip", "Flip  ⟲", acc});
            bs.push_back({"sign", "✎ Edit signature", acc, false, false, data.editable});
            bs.push_back({"play", "▶ Play it back", QColor()});
        }
        else if (view == ViewSign)
        {
            Btn pen{"pen", "✎ Pen", QColor()};
            pen.toggle = true;
            Btn er{"eraser", "⌫ Eraser", QColor()};
            er.toggle = true;
            bs.push_back(pen);
            bs.push_back(er);
            bs.push_back({"undo", "↶ Undo", QColor(), false, true, !undoStack.empty()});
            bs.push_back({"clear", "Clear", MenuStyle::Danger, false, true});
            bs.push_back({"preview", "▶ Preview", QColor(), false, true});
            bs.push_back({"save", "Save signature", acc, true, true});
            bs.push_back({"cancel", "Cancel", QColor(), false, true});
        }
        return bs;
    }

    void press(MenuHost& h, const QString& key)
    {
        message.clear();
        if (key == "flip") flip();
        else if (key == "badges") openBadges();
        else if (key == "sign")
        {
            if (!data.editable) { message = "The card can't be changed here."; h.redraw(); return; }
            edit = data.sig;
            undoStack.clear();
            eraser = false;
            penDown = false;
            pen = QPoint(SigW / 2, SigH / 2);
            view = ViewSign;
            focus = 0;
        }
        else if (key == "play") playStart = QDateTime::currentMSecsSinceEpoch();
        else if (key == "pen") eraser = false;
        else if (key == "eraser") eraser = true;
        else if (key == "undo") undo();
        else if (key == "clear") { pushUndo(); edit.fill(0); }
        else if (key == "preview") playStart = QDateTime::currentMSecsSinceEpoch();
        else if (key == "cancel") { view = ViewBack; focus = 0; }
        else if (key == "save")
        {
            // the picture into the card data's copy, then the game's side copies it to the save block
            std::vector<u8> bytes(SignatureSize, 0);
            for (int y = 0; y < SigH; y++)
                for (int x = 0; x < SigW; x++)
                    if (edit[y * SigW + x]) bytes[((y / 8) * (SigW / 8) + x / 8) * 8 + (y % 8)] |= u8(1 << (x % 8));
            h.writeRam(data.card + CardSignature, bytes);
            signSent = true;
            h.answer(CmdCardSign);
        }
        h.redraw();
    }

    void flip() { view = view == ViewBack ? ViewFront : ViewBack; focus = 0; message.clear(); }
    void openBadges()
    {
        view = ViewBadges;
        const int n = __builtin_popcount(data.badges & 0xFF);
        badgeSel = std::clamp(n > 0 ? n - 1 : 0, 0, 7);
        message.clear();
    }

    // ---- the signature editor ------------------------------------------------------------------
    void padSign(MenuHost& h, const MenuPad& p)
    {
        if (p.b) { view = ViewBack; focus = 0; h.redraw(); return; }
        if (p.start) { press(h, "save"); return; }
        if (p.y) { eraser = !eraser; h.redraw(); }
        if (p.x) { undo(); h.redraw(); }
        if (p.l || p.r) { const std::vector<Btn> bs = buttons(); padShown = true; focus = std::clamp(focus + (p.r ? 1 : -1), 0, int(bs.size()) - 1); h.redraw(); }
        if (p.select && padShown) { const std::vector<Btn> bs = buttons(); if (focus >= 0 && focus < int(bs.size())) press(h, bs[focus].key); return; }
        if (p.a) { penDown = !penDown; if (penDown) { pushUndo(); stroke(pen, pen); } h.redraw(); }
        if (p.dx || p.dy)
        {
            const QPoint to(std::clamp(pen.x() + p.dx * 2, 0, SigW - 1), std::clamp(pen.y() + p.dy * 2, 0, SigH - 1));
            if (penDown) stroke(pen, to);
            pen = to;
            h.redraw();
        }
    }
    void pushUndo()
    {
        undoStack.push_back(edit);
        if (undoStack.size() > 24) undoStack.erase(undoStack.begin());
    }
    void undo()
    {
        if (undoStack.empty()) return;
        edit = undoStack.back();
        undoStack.pop_back();
    }
    // a line of the pen (2 x 2) or the eraser (7 x 7) from a to b
    void stroke(QPoint a, QPoint b)
    {
        const int r = eraser ? 3 : 1;
        const int n = std::max(std::abs(b.x() - a.x()), std::abs(b.y() - a.y()));
        for (int i = 0; i <= n; i++)
        {
            const int x = a.x() + (n ? (b.x() - a.x()) * i / n : 0), y = a.y() + (n ? (b.y() - a.y()) * i / n : 0);
            for (int dy = eraser ? -r : 0; dy <= (eraser ? r : 1); dy++)
                for (int dx = eraser ? -r : 0; dx <= (eraser ? r : 1); dx++)
                {
                    const int px = x + dx, py = y + dy;
                    if (px >= 0 && px < SigW && py >= 0 && py < SigH) edit[py * SigW + px] = eraser ? 0 : 1;
                }
        }
    }
    // a window point -> a signature pixel ((-1, -1) outside; `clamp` keeps it on the edge)
    QPoint sigPixel(QPointF at, bool clamp = false) const
    {
        const QRectF r = lastHits.sig;
        if (r.isEmpty()) return QPoint(-1, -1);
        const int x = int((at.x() - r.left()) / r.width() * SigW), y = int((at.y() - r.top()) / r.height() * SigH);
        if (clamp) return QPoint(std::clamp(x, 0, SigW - 1), std::clamp(y, 0, SigH - 1));
        if (x < 0 || x >= SigW || y < 0 || y >= SigH) return QPoint(-1, -1);
        return QPoint(x, y);
    }
    int editPixels() const { int n = 0; for (u8 v : edit) n += v; return n; }

    // ---- painting --------------------------------------------------------------------------------
    void paintCardFrame(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r) const
    {
        QPainterPath path;
        path.addRoundedRect(r, c.u(20), c.u(20));
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0, Mix(t.surfaceRaised, t.you, 0.22));
        g.setColorAt(1, Mix(t.surface, t.youDark, 0.12));
        p.fillPath(path, g);
        p.save();
        p.setClipPath(path);
        QLinearGradient top(r.topLeft(), r.topRight());
        top.setColorAt(0, t.youDark);
        top.setColorAt(0.5, t.you);
        top.setColorAt(1, t.youLight);
        p.fillRect(QRectF(r.left(), r.top(), r.width(), c.u(8)), top);
        p.restore();
        p.setPen(QPen(t.you, std::max<qreal>(1, c.u(3))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    void paintDiamond(QPainter& p, QPointF ctr, qreal s, const QColor& fill, const QColor& line, qreal lw) const
    {
        QPolygonF dia({QPointF(ctr.x(), ctr.y() - s / 2), QPointF(ctr.x() + s / 2, ctr.y()), QPointF(ctr.x(), ctr.y() + s / 2), QPointF(ctr.x() - s / 2, ctr.y())});
        p.setBrush(fill.isValid() ? QBrush(fill) : Qt::NoBrush);
        p.setPen(line.isValid() ? QPen(line, lw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin) : Qt::NoPen);
        p.drawPolygon(dia);
    }
    // the player's picture framed for the card's box, exactly `size` device pixels, sharp (whole
    // device pixels per DS pixel), cached per size and picture. Framed like the save card
    // (SaveSelect::portrait, keep the two alike): the intro picture (128 x 256, the whole figure)
    // head to hips: k = the whole number that makes ~56% of the figure fill the box's height, the
    // crop starting just above the hair, centred on the head (the top fifth's pixels). The battle
    // sprite (no intro art in the ROM) stands whole on the box's floor.
    const QImage& bust(int g, QSize size)
    {
        const QImage& src = art[g];
        if (src.isNull() || size.isEmpty()) { bustImg[g] = QImage(); bustFor[g] = QSize(); return bustImg[g]; }
        if (bustFor[g] == size && bustKey[g] == src.cacheKey()) return bustImg[g];
        bustFor[g] = size;
        bustKey[g] = src.cacheKey();
        QImage& out = bustImg[g];
        out = QImage(size, QImage::Format_ARGB32_Premultiplied);
        out.fill(0);
        QPainter q(&out);
        q.setRenderHint(QPainter::SmoothPixmapTransform, false);
        if (artIntro[g])
        {
            // (a box too small for 2 device pixels per DS pixel (a 1x screen): the exact scale,
            // smoothed, so it stays a bust instead of the whole figure at 1:1)
            const qreal want = size.height() / (src.height() * 0.56);
            const qreal k = want >= 1.5 ? qreal(std::lround(want)) : want;
            if (want < 1.5) q.setRenderHint(QPainter::SmoothPixmapTransform, true);
            int hx0 = src.width(), hx1 = -1;
            for (int y = 0; y < src.height() / 5; y++)
            {
                const QRgb* row = (const QRgb*)src.constScanLine(y);
                for (int x = 0; x < src.width(); x++)
                    if (qAlpha(row[x])) { hx0 = std::min(hx0, x); hx1 = std::max(hx1, x); }
            }
            const int head = hx1 >= 0 ? (hx0 + hx1 + 1) / 2 : src.width() / 2;
            const int top = std::max(2, int(size.height() / k / 24));   // DS pixels of room above the hair
            q.drawImage(QRectF(std::round(size.width() / 2 - head * k), std::round(top * k), src.width() * k, src.height() * k), src);
        }
        else
        {
            const qreal fit = std::min(size.width() * 0.92 / src.width(), size.height() * 0.95 / src.height());
            const qreal k = fit >= 1 ? std::floor(fit) : fit;
            const int w = int(src.width() * k), h = int(src.height() * k);
            q.drawImage(QRect((size.width() - w) / 2, size.height() - h - size.height() / 40, w, h), src);
        }
        return out;
    }

    void paintFront(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
    {
        const QRectF r = L.card;
        hits.card = r;
        paintCardFrame(p, c, t, r);
        Font(p, c, 22);
        Text(p, QRectF(r.left() + c.u(28), r.top() + c.u(24), r.width() * 0.6, c.u(32)), Qt::AlignLeft | Qt::AlignVCenter, "TRAINER CARD", t.youLight);
        // the card's rank: stars (the game's own rank: Hall of Fame, the National Pokedex ...)
        {
            const QRectF sr(r.right() - c.u(28) - c.u(150), r.top() + c.u(26), c.u(150), c.u(28));
            QPainterPath sp;
            sp.addRoundedRect(sr, c.u(14), c.u(14));
            p.fillPath(sp, QColor(0, 0, 0, 70));
            Font(p, c, 18);
            QString stars;
            for (int i = 0; i < 5; i++) stars += i < data.rank ? QString("★") : QString("☆");
            Text(p, sr, Qt::AlignCenter, stars, QColor(0xff, 0xc6, 0x6e));
        }
        // the facts (label left, value right) and the picture
        const qreal ex = std::max<qreal>(0, r.height() - c.u(386));   // (a taller card: a taller picture, the rows spread)
        const QRectF pic(r.right() - c.u(28) - c.u(190), r.top() + c.u(70), c.u(190), c.u(236) + ex);
        const qreal lx = r.left() + c.u(28), vx = pic.left() - c.u(24);
        struct Row { const char* label; QString value; QColor colour; int size; };
        const Row rows[] = {
            {"NAME", data.name, t.text, 26},
            {"ID NO.", QString("%1").arg(data.id, 5, 10, QChar('0')), t.text, 20},
            {"POKÉDEX", QString::number(data.dex), t.text, 20},
            {"MONEY", QString("₽ %L1").arg(data.money), QColor(0xff, 0xc6, 0x6e), 20},
            {"PLAY TIME", Clock(data.hours, data.minutes), t.text, 20},
            {"STARTED", Date(data.started.y, data.started.m, data.started.d), t.text, 20}};
        qreal y = r.top() + c.u(74);
        for (const Row& row : rows)
        {
            const QRectF line(lx, y, vx - lx, c.u(36));
            Font(p, c, 12);
            Text(p, line, Qt::AlignLeft | Qt::AlignVCenter, row.label, t.textDim);
            Font(p, c, row.size);
            Text(p, line, Qt::AlignRight | Qt::AlignVCenter, row.value, row.colour);
            y += c.u(38) + ex / 6;
        }
        QPainterPath pp;
        pp.addRoundedRect(pic, c.u(16), c.u(16));
        p.fillPath(pp, QColor(0, 0, 0, 60));
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(pp);
        // the player: the save card's portrait (head to hips, SaveSelect::portrait), made once per
        // box size in device pixels (bust()); the battle sprite (a ROM without the intro art) stands
        // whole on the box's floor
        const qreal dv = PanelStyle::DeviceScale(p);
        const QImage& img = bust(data.rosa ? 1 : 0, QSize(int(pic.width() * dv), int(pic.height() * dv)));
        if (!img.isNull())
        {
            p.save();
            p.setClipPath(pp);
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.drawImage(QRectF(std::round(pic.left() * dv) / dv, std::round(pic.top() * dv) / dv, img.width() / dv, img.height() / dv), img);
            p.restore();
        }
        // the badges along the bottom
        const qreal by = r.bottom() - c.u(40);
        for (int i = 0; i < 8; i++)
        {
            const QPointF ctr(lx + c.u(14) + i * c.u(38), by);
            const bool on = data.badges >> i & 1;
            paintDiamond(p, ctr, c.u(26), on ? QColor(Badges[i].colour) : QColor(), on ? QColor(Badges[i].colour).lighter(125) : t.frame, std::max<qreal>(1, c.u(2)));
        }
        Font(p, c, 13);
        Text(p, QRectF(lx + c.u(14) + 8 * c.u(38), by - c.u(12), c.u(160), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter,
             QString("BADGES %1 / 8").arg(__builtin_popcount(data.badges & 0xFF)), t.textDim);
    }

    struct BackRow { QString label, value; };
    std::vector<BackRow> backRows() const
    {
        std::vector<BackRow> rows;
        rows.push_back({"ID No.", QString("%1").arg(data.id, 5, 10, QChar('0'))});
        rows.push_back({"Time", Clock(data.hours, data.minutes)});
        rows.push_back({"Adventure started", Date(data.started.y, data.started.m, data.started.d)});
        rows.push_back({"Hall of Fame debut", data.hof.m ? QString("%1 %2").arg(Date(data.hof.y, data.hof.m, data.hof.d), Clock(data.hof.h, data.hof.mi)) : QString("—")});
        for (size_t i = 0; i < data.records.size() && i < std::size(Records); i++)
            if (Records[i].always || data.records[i]) rows.push_back({Records[i].label, QString("%L1").arg(data.records[i])});
        return rows;
    }
    int visibleRows() const { return 5; }
    int maxScroll() const { return std::max(0, int(backRows().size()) - visibleRows()); }

    void paintSignature(QPainter& p, const Canvas& c, const QRectF& box, const std::array<u8, SigW * SigH>& bits, qreal reveal) const
    {
        QPainterPath path;
        path.addRoundedRect(box, c.u(14), c.u(14));
        p.fillPath(path, QColor(0xf5, 0xee, 0xe6));
        // the picture: a crisp 1-bit image scaled up (whole pixels where it fits)
        QImage img(SigW, SigH, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        const int cols = int(SigW * std::clamp<qreal>(reveal, 0, 1));
        for (int y = 0; y < SigH; y++)
            for (int x = 0; x < cols; x++)
                if (bits[y * SigW + x]) img.setPixel(x, y, qRgb(0x14, 0x16, 0x1c));
        const QRectF in = box.adjusted(c.u(8), c.u(8), -c.u(8), -c.u(8));
        p.save();
        p.setClipPath(path);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(in, img);
        p.restore();
    }
    QRectF sigBoxIn(const QRectF& area) const
    {
        // 3 : 1 (192 x 64), as wide as fits
        qreal w = area.width(), h = (w - 0) / 3;
        if (h > area.height()) { h = area.height(); w = h * 3; }
        return QRectF(area.center().x() - w / 2, area.top(), w, h);
    }
    qreal playback() const
    {
        if (!playStart) return 1;
        const qint64 ms = QDateTime::currentMSecsSinceEpoch() - playStart;
        if (ms > 1600) { playStart = 0; return 1; }
        return ms / 1600.0;
    }

    void paintBack(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
    {
        const QRectF r = L.card;
        hits.card = QRectF();
        paintCardFrame(p, c, t, r);
        const std::vector<BackRow> rows = backRows();
        const qreal rh = c.u(36), lx = r.left() + c.u(28), rx = r.right() - c.u(36);
        const QRectF list(r.left(), r.top() + c.u(16), r.width(), rh * visibleRows());
        backScroll.layout(rh, visibleRows(), int(rows.size()));
        backScroll.step();
        keptBackList = list;
        keptBackBar = QRectF();
        p.save();
        p.setClipRect(list.adjusted(0, 0, 0, c.u(2)));
        for (int i = 0; i < backScroll.drawCount() && backScroll.top() + i < int(rows.size()); i++)
        {
            const BackRow& row = rows[backScroll.top() + i];
            const QRectF line = QRectF(lx, list.top() + i * rh, rx - lx, rh).translated(0, -backScroll.offsetPx());
            Font(p, c, 16);
            Text(p, line, Qt::AlignLeft | Qt::AlignVCenter, row.label, t.text);
            Font(p, c, 18);
            Text(p, line, Qt::AlignRight | Qt::AlignVCenter, row.value, t.text);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.drawLine(QPointF(lx, line.bottom()), QPointF(rx, line.bottom()));
        }
        p.restore();
        // the scroll bar
        if (maxScroll() > 0)
        {
            const QRectF track(r.right() - c.u(22), list.top(), c.u(6), list.height());
            QPainterPath tp;
            tp.addRoundedRect(track, c.u(3), c.u(3));
            p.fillPath(tp, QColor(0, 0, 0, 80));
            keptBackBar = track.adjusted(-c.u(10), 0, c.u(10), 0);   // (grab it: wider than it's drawn)
            QPainterPath thumb;
            thumb.addRoundedRect(backScroll.thumb(track, c.u(12)), c.u(3), c.u(3));
            p.fillPath(thumb, t.textDim);
        }
        Font(p, c, 12);
        const QRectF sigLabel(lx, list.bottom() + c.u(10), c.u(200), c.u(18));
        Text(p, sigLabel, Qt::AlignLeft | Qt::AlignVCenter, "SIGNATURE", t.textDim);
        const QRectF box = sigBoxIn(QRectF(lx, sigLabel.bottom() + c.u(6), r.right() - c.u(28) - lx, r.bottom() - c.u(16) - sigLabel.bottom() - c.u(6)));
        hits.sig = box;
        paintSignature(p, c, box, data.sig, playback());
        hits.card = QRectF(r.left(), r.top(), r.width(), list.height() + c.u(16));   // (a tap on the rows flips)
    }

    void paintBadges(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
    {
        const QRectF area = L.card;
        const qreal gap = c.u(12), tw = (area.width() - 3 * gap) / 4, th = (area.height() - gap) / 2;
        for (int i = 0; i < 8; i++)
        {
            const QRectF r(area.left() + (i % 4) * (tw + gap), area.top() + (i / 4) * (th + gap), tw, th);
            hits.badges.push_back(r);
            const bool on = data.badges >> i & 1, sel = badgeSel == i;
            Tile(p, c, r, c.u(14), t, true, sel);
            const QColor col(Badges[i].colour);
            paintDiamond(p, QPointF(r.center().x(), r.top() + th * 0.40), std::min(tw, th) * 0.42, on ? col : QColor(0, 0, 0, 60),
                         on ? col.lighter(130) : t.frame, std::max<qreal>(1, c.u(3)));
            if (on)
            {
                // a shine on the earned badge
                p.setPen(QPen(QColor(255, 255, 255, 150), std::max<qreal>(1, c.u(2)), Qt::SolidLine, Qt::RoundCap));
                const QPointF ctr(r.center().x(), r.top() + th * 0.40);
                const qreal s = std::min(tw, th) * 0.42;
                p.drawLine(QPointF(ctr.x() - s * 0.18, ctr.y() - s * 0.20), QPointF(ctr.x() + s * 0.02, ctr.y() - s * 0.32));
            }
            Font(p, c, 15);
            Text(p, QRectF(r.left(), r.top() + th * 0.66, r.width(), c.u(22)), Qt::AlignCenter, on ? QString(Badges[i].leader) : QString("?????"), on ? t.text : t.textDim);
            Font(p, c, 11);
            Text(p, QRectF(r.left(), r.top() + th * 0.66 + c.u(22), r.width(), c.u(18)), Qt::AlignCenter, data.capOff ? QString("No cap") : QString("Cap %1").arg(CapText(badgeCap(i))), t.textDim);
        }
        // the chosen badge's details
        const QRectF d = L.side;
        QPainterPath dp;
        dp.addRoundedRect(d, c.u(18), c.u(18));
        p.fillPath(dp, t.surfaceBand);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(dp);
        const int i = badgeSel;
        const bool on = data.badges >> i & 1;
        const qreal x = d.left() + c.u(22), w = d.width() - c.u(44);
        Font(p, c, 22);
        Text(p, QRectF(x, d.top() + c.u(20), w, c.u(32)), Qt::AlignLeft | Qt::AlignVCenter, Badges[i].name, on ? t.accent(AccentTrainer) : t.textDim);
        Font(p, c, 14);
        Text(p, QRectF(x, d.top() + c.u(56), w, c.u(22)), Qt::AlignLeft | Qt::AlignVCenter,
             on ? QString("%1 · %2").arg(Badges[i].leader, Badges[i].gym) : QString(Badges[i].gym), t.text);
        auto fact = [&](qreal y, const QString& k, const QString& v, const QColor& col) {
            Font(p, c, 12);
            Text(p, QRectF(x, y, w, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, k, t.textDim);
            Font(p, c, 17);
            Text(p, QRectF(x, y, w, c.u(26)), Qt::AlignRight | Qt::AlignVCenter, v, col);
        };
        const Ymd& dt = data.badgeDate[i];
        fact(d.top() + c.u(96), "EARNED", on ? Date(dt.y, dt.m, dt.d) : QString("Not yet"), t.text);
        fact(d.top() + c.u(130), "LEVEL CAP WITH IT", CapText(badgeCap(i)), QColor(0xff, 0xc6, 0x6e));
        fact(d.top() + c.u(164), "LEVEL CAP NOW", CapText(capNow()), QColor(0xff, 0xc6, 0x6e));
        Font(p, c, 13);
        const QString obey = Badges[i].obey ? QString("Traded Pokémon up to Lv. %1 will obey you.").arg(Badges[i].obey)
                                            : QString("All traded Pokémon, regardless of level, will obey you.");
        Text(p, QRectF(x, d.top() + c.u(206), w, c.u(60)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, obey, t.textDim);
        Text(p, QRectF(x, d.bottom() - c.u(80), w, c.u(64)), Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap,
             capLine(), t.textDim);
    }

    void paintSign(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits)
    {
        const QRectF area = L.card;
        const QRectF box = sigBoxIn(QRectF(area.left(), area.top(), area.width(), area.height() - c.u(40)));
        hits.sig = box;
        paintSignature(p, c, box, edit, playback());
        QPainterPath bp;
        bp.addRoundedRect(box, c.u(14), c.u(14));
        p.setPen(QPen(t.you, std::max<qreal>(1, c.u(3))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(bp);
        // the controller's pen
        if (padShown || penDown)
        {
            const QRectF in = box.adjusted(c.u(8), c.u(8), -c.u(8), -c.u(8));
            const QPointF at(in.left() + (pen.x() + 0.5) * in.width() / SigW, in.top() + (pen.y() + 0.5) * in.height() / SigH);
            p.setPen(QPen(penDown ? t.you : t.textDim, std::max<qreal>(1, c.u(2))));
            p.drawEllipse(at, c.u(eraser ? 10 : 6), c.u(eraser ? 10 : 6));
        }
        Font(p, c, 11);
        Text(p, QRectF(box.left() + c.u(6), box.bottom() + c.u(6), box.width(), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
             "192 × 64, one bit a pixel, as the game keeps it", t.textDim);
    }

    QString stripText() const
    {
        if (view == ViewFront) return "Your Trainer Card. Tap it to flip it over.";
        if (view == ViewBack) return data.editable ? "The back of your card." : "The back of your card. It can't be changed here.";
        if (view == ViewBadges)
        {
            const BadgeInfo& b = Badges[badgeSel];
            return data.badges >> badgeSel & 1 ? QString("%1, from %2.").arg(b.name, b.leader) : QString("The %1 isn't yours yet.").arg(b.name);
        }
        return "Draw with the mouse or a finger. The game's card shows it on the back.";
    }

    Hit hit(QPointF pt) const
    {
        Hit h;
        for (const auto& [key, r] : lastHits.buttons) if (r.contains(pt)) { h.kind = HitButton; h.key = key; return h; }
        for (size_t i = 0; i < lastHits.badges.size(); i++) if (lastHits.badges[i].contains(pt)) { h.kind = HitBadge; h.index = int(i); return h; }
        if (lastHits.close.contains(pt)) { h.kind = HitClose; return h; }
        if (!lastHits.card.isEmpty() && lastHits.card.contains(pt)) { h.kind = HitCard; return h; }
        if (!lastHits.panel.isEmpty() && !lastHits.panel.contains(pt)) h.kind = HitOutside;
        return h;
    }

    // the level cap with n badges (battle_data.tsv L lines, through the game data reader; 0 unknown)
    static int capWith(int n) { return GameData::LevelCapNow(0, n); }
    // The cap the battles and Rare Candies obey now: the game's IronLevelCap(); a game too old to
    // write it, the L line for the badges earned (that one can't see the Champion or the setting).
    int capNow() const { return GameData::LevelCapNow(data.levelCap, __builtin_popcount(data.badges & 0xFF)); }
    // The cap badge i (0-7) brings: none (100) when the save has no cap at all.
    int badgeCap(int i) const { return data.capOff ? 100 : capWith(i + 1); }
    // The badge case's last line. Not capOff with no cap = the Champion beaten (IronLevelCap()'s
    // only other "none"); capOff covers the new-game setting and a build without the cap alike.
    QString capLine() const
    {
        if (data.capOff) return "This adventure has no level cap.";
        if (capNow() >= 100) return "No level cap any more: you beat the Champion.";
        return "Your Pokémon can't grow past the level cap until you earn the next badge.";
    }
    // A cap as the card writes it: 100 or more = none; 0 = unknown (no L line).
    static QString CapText(int cap) { return cap >= 100 ? QString("None") : cap > 0 ? QString::number(cap) : QString("?"); }

    MenuHost* host = nullptr;
    Data data;
    View view = ViewFront;
    int focus = 0, badgeSel = 0;
    mutable MenuScroll backScroll;   // the back's rows (MenuScroll.h)
    mutable QRectF keptBackList, keptBackBar;
    bool padShown = false, signSent = false;
    QString message;
    mutable qint64 playStart = 0;
    // the editor
    std::array<u8, SigW * SigH> edit{};
    std::vector<std::array<u8, SigW * SigH>> undoStack;
    bool eraser = false, drawing = false, penDown = false;
    QPoint pen{SigW / 2, SigH / 2}, lastPx;
    // the picture, the level caps
    const u8* artRom = nullptr;
    QImage art[2];
    bool artIntro[2] = {false, false};   // art[g] is the intro picture (else the battle sprite)
    QImage bustImg[2];                   // painting thread: art[g] framed for the box (bust())
    QSize bustFor[2];
    qint64 bustKey[2] = {0, 0};
    Hits lastHits;
};

DUO_MENU_SCREEN(ScreenCard, "card", MenuCard);
