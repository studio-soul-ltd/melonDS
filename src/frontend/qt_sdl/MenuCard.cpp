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
#include "MenuCardPage.h"

#include <QDateTime>
#include <QJsonArray>

#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "UiLook.h"

namespace
{
bool g_cardWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_CARD");
QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
}

bool MenuCardWanted() { return g_cardWanted; }
void MenuCardSetWanted(bool on) { g_cardWanted = on; }

namespace CardScreen
{
bool MenuCard::read(const MenuReader& r)
{
    look = UiLook::For(UiLook::Screen::Card, TouchControls::PhoneLayout());
    const u32 card = r.d32(CardData::OffCard), save = r.d32(CardData::OffCardSave);
    if (!MenuReader::ram(card) || !MenuReader::ram(save)) return false;
    Data d;
    u8 b[CardSize];
    r.read(card, b, CardSize);
    auto u16at = [&](u32 o) { return u32(b[o] | b[o + 1] << 8); };
    auto u32at = [&](u32 o) { return u32(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | u32(b[o + 3]) << 24); };
    d.card = card;
    d.rank = b[3];
    // the Trainer's kind: +0x06 (0-7 a boy's, 8-15 a girl's) through the game's own list; a card whose kind was never
    // changed (its save block +0x602) says the first line's, as the game's card does. The nature: +0x48
    d.kind = r.rd8(save + KindChosen) ? r.rd8(KindClasses + 4 * (b[6] & 15)) : 0;
    d.nature = std::min<int>(b[0x48], 24);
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
    d.changes = d.editable && r.d8(CardData::OffChanges) != 0;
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
    if (auto* cart = look && r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr) readForLook(cart->GetROM(), cart->GetROMLength());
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

void MenuCard::opened()
{
    view = ViewFront;
    focus = 0;
    padShown = false;
    backScroll.reset();
    badgeSel = 0;
    message.clear();
    signSent = false;
    playStart = 0;
    more.opened();
    targets.lost();
    line = LineKind;
    changing = false;
}

void MenuCard::paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    host = &h;
    if (look) paintLook(p, c, h, keep);
    else paintToday(p, c, h, keep);
}

// ---- input ---------------------------------------------------------------------------------
void MenuCard::pad(MenuHost& h, const MenuPad& p)
{
    host = &h;
    if (view == ViewSign) { padSign(h, p); return; }
    if (look) { padLook(h, p); return; }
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

void MenuCard::press(MenuHost& h, QPointF at)
{
    host = &h;
    if (look) { targets.press(at); h.redraw(); }
    // the back's rows follow the finger (MenuScroll: docs/MENUS.md "Scrolling")
    if (view == ViewBack && backScroll.press(at, keptBackList, keptBackBar)) { h.redraw(); return; }
    if (view != ViewSign) return;
    const QPoint px = sigPixel(at);
    if (px.x() < 0) return;
    if (look) { padShown = false; focus = -1; message.clear(); }   // (the finger draws: the controller's pen goes)
    pushUndo();
    drawing = true;
    lastPx = px;
    stroke(px, px);
    h.redraw();
}

void MenuCard::drag(MenuHost& h, QPointF from, QPointF at)
{
    (void)from;
    if (look) targets.drag(at);
    if (backScroll.drag(at)) { targets.lost(); h.redraw(); return; }
    if (view != ViewSign || !drawing) return;
    QPoint px = sigPixel(at, true);
    stroke(lastPx, px);
    lastPx = px;
    h.redraw();
}

void MenuCard::lift(MenuHost& h, QPointF from, QPointF to)
{
    host = &h;
    if (backScroll.lift(to)) { h.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    if (view == ViewSign && drawing) { drag(h, from, to); drawing = false; targets.lost(); return; }
    if (look)
    {
        if (const QString name = tappedInLook(from, to); !name.isEmpty()) tap(h, name);
        h.redraw();
        return;
    }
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

void MenuCard::lost(MenuHost& h)
{
    targets.lost();
    if (!look) return;
    backScroll.letGo();
    drawing = false;
    h.redraw();
}

bool MenuCard::key(MenuHost& h, int qtKey, const QString& text)
{
    (void)text;
    if (qtKey == Qt::Key_Escape) { MenuPad p; p.b = true; pad(h, p); return true; }
    if (view == ViewSign && (qtKey == Qt::Key_Z || qtKey == Qt::Key_U)) { undo(); h.redraw(); return true; }
    return false;
}

void MenuCard::refused(int why)
{
    signSent = false;
    message = why == WhyCardLocked ? QString("The card can't be changed here.") : QString("The game didn't take that (reason %1).").arg(why);
    if (host) host->redraw();
}

QJsonObject MenuCard::state() const
{
    QJsonArray recs;
    for (size_t i = 0; i < data.records.size() && i < std::size(Records); i++)
        recs.append(QJsonObject{{"label", Records[i].label}, {"value", qint64(data.records[i])}});
    QJsonArray buttons;
    for (const auto& b : lastHits.buttons) buttons.append(QJsonObject{{"key", b.first}, {"rect", RectJson(b.second)}});
    for (const char* key : {"flip", "badges", "card", "sign", "play", "pen", "eraser", "undo", "clear", "save", "back", "kind", "nature", "cap"})   // (the new look's)
        if (const QRectF r = targets.rect(QString("card.") + key); look && !r.isEmpty()) buttons.append(QJsonObject{{"key", key}, {"rect", RectJson(r)}});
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
                       {"eraser", eraser}, {"back_scroll", backScroll.top()}, {"scroller", backScroll.json()}, {"scroll_list", RectJson(keptBackList)}, {"scroll_bar", RectJson(keptBackBar)},
                       {"look", look != nullptr}, {"held", targets.pressed()}, {"more", more.state()}, {"kind", data.kind}, {"nature", data.nature}, {"changes", data.changes}, {"line", line},
                       {"undo", int(undoStack.size())}, {"playing", playStart != 0}};
}

// menu_act: {"act": "view", "to": "front|back|badges|sign"}, {"act": "button", "key": ...},
// {"act": "draw", "points": [[x, y], ...]} (signature pixels, a stroke), {"act": "clear"},
// {"act": "save_signature"}, {"act": "back"}, {"act": "badge", "index": n}
QString MenuCard::act(MenuHost& h, const QJsonObject& a)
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

void MenuCard::press(MenuHost& h, const QString& key)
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
        focus = look ? -1 : 0;   // (the new look's stands on none until L or R)
        if (look) padShown = false;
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
        changing = look != nullptr;
        h.answer(CmdCardSign);
    }
    h.redraw();
}

void MenuCard::openBadges()
{
    view = ViewBadges;
    const int n = __builtin_popcount(data.badges & 0xFF);
    badgeSel = std::clamp(n > 0 ? n - 1 : 0, 0, 7);
    message.clear();
}

// ---- the signature editor ------------------------------------------------------------------
void MenuCard::padSign(MenuHost& h, const MenuPad& p)
{
    if (p.b) { view = ViewBack; focus = 0; h.redraw(); return; }
    if (p.start) { press(h, "save"); return; }
    if (p.y) { eraser = !eraser; h.redraw(); }
    if (p.x) { undo(); h.redraw(); }
    if (look)
    {
        if (p.any()) message.clear();
        if (p.dx || p.dy || p.a) padShown = true;   // (the pen shows)
        if (p.l || p.r) { walkButtons(p.r ? 1 : -1); h.redraw(); }
        if (p.select && focus >= 0) { press(h, QString(CardLook::Buttons[focus]).mid(5)); return; }
    }
    else if (p.l || p.r) { const std::vector<Btn> bs = buttons(); padShown = true; focus = std::clamp(focus + (p.r ? 1 : -1), 0, int(bs.size()) - 1); h.redraw(); }
    if (!look && p.select && padShown) { const std::vector<Btn> bs = buttons(); if (focus >= 0 && focus < int(bs.size())) press(h, bs[focus].key); return; }
    if (p.a) { penDown = !penDown; if (penDown) { pushUndo(); stroke(pen, pen); } h.redraw(); }
    if (p.dx || p.dy)
    {
        const QPoint to(std::clamp(pen.x() + p.dx * 2, 0, SigW - 1), std::clamp(pen.y() + p.dy * 2, 0, SigH - 1));
        if (penDown) stroke(pen, to);
        pen = to;
        h.redraw();
    }
}

void MenuCard::pushUndo()
{
    undoStack.push_back(edit);
    if (undoStack.size() > 24) undoStack.erase(undoStack.begin());
}

void MenuCard::undo()
{
    if (undoStack.empty()) return;
    edit = undoStack.back();
    undoStack.pop_back();
}

void MenuCard::stroke(QPoint a, QPoint b)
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

QPoint MenuCard::sigPixel(QPointF at, bool clamp) const
{
    const QRectF r = lastHits.sig;
    if (r.isEmpty()) return QPoint(-1, -1);
    const int x = int((at.x() - r.left()) / r.width() * SigW), y = int((at.y() - r.top()) / r.height() * SigH);
    if (clamp) return QPoint(std::clamp(x, 0, SigW - 1), std::clamp(y, 0, SigH - 1));
    if (x < 0 || x >= SigW || y < 0 || y >= SigH) return QPoint(-1, -1);
    return QPoint(x, y);
}

MenuCard::Hit MenuCard::hit(QPointF pt) const
{
    Hit h;
    for (const auto& [key, r] : lastHits.buttons) if (r.contains(pt)) { h.kind = HitButton; h.key = key; return h; }
    for (size_t i = 0; i < lastHits.badges.size(); i++) if (lastHits.badges[i].contains(pt)) { h.kind = HitBadge; h.index = int(i); return h; }
    if (lastHits.close.contains(pt)) { h.kind = HitClose; return h; }
    if (!lastHits.card.isEmpty() && lastHits.card.contains(pt)) { h.kind = HitCard; return h; }
    if (!lastHits.panel.isEmpty() && !lastHits.panel.contains(pt)) h.kind = HitOutside;
    return h;
}

// The badge case's last line. Not capOff with no cap = the Champion beaten (IronLevelCap()'s
// only other "none"); capOff covers the new-game setting and a build without the cap alike.
QString MenuCard::capLine() const
{
    if (data.capOff) return "This adventure has no level cap.";
    if (capNow() >= 100) return "No level cap any more: you beat the Champion.";
    return "Your Pokémon can't grow past the level cap until you earn the next badge.";
}

QString MenuCard::capMeans() const
{
    if (data.capOff) return "This adventure has no level cap.";
    if (capNow() >= 100) return "No level cap any more: you beat the Champion.";
    return "No Pokémon grows past this level until the next badge.";
}
}  // namespace CardScreen

using CardScreen::MenuCard;
DUO_MENU_SCREEN(IronMailbox::Menu::ScreenCard, "card", MenuCard);
