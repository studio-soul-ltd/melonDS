/*
    Duotone: the run card and its badge (RunCard.h).
*/
#include "RunCard.h"

#include <algorithm>

#include <QFontMetricsF>
#include <QJsonArray>
#include <QPainterPath>

#include "FieldPopups.h"
#include "GameData.h"
#include "IRONRUNS_reader.h"
#include "IronEngine.h"
#include "MenuScreens.h"
#include "PanelStyle.h"

using melonDS::u16;
using melonDS::u32;
using namespace PanelStyle;

namespace
{
// the DS buttons that close the card (Select opens it: see buttons())
const u32 OkButtons = DsButton::A | DsButton::B | DsButton::Start | DsButton::X;

// An effect's colour (Q9): its list's
QColor ListColour(const QString& list)
{
    if (list == "buff") return Duo::Green;
    if (list == "debuff") return Duo::Pink;
    return Duo::Dim;
}

// The card's size in canvas units (MenuStyle's 1024 x 576): wide enough for an effect's line on
// two lines at most (the "card's real width": tools/debug/dungeon_roll.py "widths" shows every
// effect through it)
constexpr qreal CardW = 560, Pad = 26;
constexpr qreal TitlePx = 24, NotePx = 15, NamePx = 18, TextPx = 15, HeldPx = 15, OkPx = 18;
// the badge: from the window's top-left corner (a phone: its safe area's, clear of the cutout),
// below the place banner's band and, in battle, below the round menu button, its left edge on the
// button's; our HP boxes are at the bottom left, the foes' at the top right
constexpr qreal BadgeX = 16, BadgeY = 80, BadgeH = 34;
}  // namespace

bool RunCard::badgeUp() const
{
    if (!link.run().on) return false;
    // on the map while the player stands free (not over the game's own field menus, the Bag, a
    // talk: run-roll review findings 2 and 16), and in battle with its menu
    return freeOnMap() || host.game().scene == GameScene::Battle;
}

bool RunCard::freeOnMap() const
{
    const GameFacts& g = host.game();
    return g.field && !g.fieldEvent && !g.seasonCard && !g.training && !g.naming;
}

void RunCard::show(bool on)
{
    if (open == on) return;
    open = on;
    if (on) { openIn = host.game().scene; openInEvent = host.game().fieldEvent; }
    if (!on && content != Content::Run) { content = Content::Run; rebuild = true; }
    ver++;
    host.redraw();
}

// The card's words for a run (the engine's view: the effects and the run's words), and the loot.
void RunCard::words(u16 dungeon, const u16 codes[4], const std::vector<RunLink::Loot>& loot, u32 money)
{
    const QJsonObject v = IronEngine::RunView(dungeon, codes);
    const QJsonObject w = v["words"].toObject();
    if (!w.isEmpty()) lines = w;   // (kept from the last run's view: the payout comes after it)
    if (v.contains("materials")) materialNames = v["materials"].toObject();
    title = v["dungeon"].toString();
    if (!title.isEmpty()) lastTitle = title;
    effects.clear();
    for (const QJsonValue& e : v["effects"].toArray())
    {
        const QJsonObject o = e.toObject();
        effects.push_back(Effect{o["list"].toString(), o["name"].toString(), o["text"].toString()});
    }
    note = effects.empty() ? w["card_none"].toString() : v["fixed"].toBool() ? w["card_fixed"].toString() : w["card_rolled"].toString();
    badgeWord = w["badge"].toString();
    okWord = w["card_ok"].toString();
    Section held{w["card_held"].toString(), {}};
    for (const RunLink::Loot& l : loot) held.lines << lootLine(l);
    if (money) held.lines << QString(w["card_money"].toString()).replace("{money}", QString::number(money));
    if (held.lines.isEmpty()) held.lines << w["card_nothing_held"].toString();
    sections = {held};
    ver++;
}

QString RunCard::lootName(const RunLink::Loot& l) const
{
    const QString name = l.kind == IronMailbox::Runs::LootMaterial ? materialNames[QString::number(l.id)].toString()
                                                                   : GameData::ItemName(l.id);
    return name.isEmpty() ? QString("#%1").arg(l.id) : name;
}

QString RunCard::lootLine(const RunLink::Loot& l) const
{
    return QString("%1 \u00d7%2").arg(lootName(l)).arg(l.count);
}

// The payout card's words (a run won: RunLink::Payout), by where things went.
void RunCard::payoutWords(const RunLink::Payout& p)
{
    title = word("pay_title");
    note = p.money ? word("pay_money").replace("{money}", QString::number(p.money)) : QString();
    effects.clear();
    sections.clear();
    auto add = [&](const char* head, const std::vector<RunLink::Loot>& ls) {
        if (ls.empty()) return;
        Section s{word(head), {}};
        for (const RunLink::Loot& l : ls) s.lines << lootLine(l);
        sections.push_back(s);
    };
    add("pay_bag", p.bag);
    add("pay_materials", p.materials);
    add("pay_crates", p.crates);
    // what waits: the items for room in the Bag, the Materials for the island's store
    std::vector<RunLink::Loot> items, materials;
    for (const RunLink::Loot& l : p.waiting) (l.kind == IronMailbox::Runs::LootMaterial ? materials : items).push_back(l);
    add("pay_waiting", items);
    add("pay_waiting_store", materials);
    if (sections.empty() && !p.money) sections.push_back(Section{QString(), {word("pay_nothing")}});
    ver++;
}

// A run loot event as a note (Q12: "+1 Potion (held)"), under the dungeon's name.
void RunCard::noteEvent(const RunLink::Event& e)
{
    QString line;
    if (e.kind == RunLink::Event::Money)
        line = word("note_money").replace("{money}", QString::number(e.money));
    else if (e.kind == RunLink::Event::Held)
        line = word("note_held").replace("{count}", QString::number(e.loot.count)).replace("{item}", lootName(e.loot));
    else
        line = word(e.crates ? "pay_crates" : "pay_materials") + " " + lootLine(e.loot);
    popups.boxNote(lastTitle, line);
    notesShown << line;
    while (notesShown.size() > 6) notesShown.removeFirst();
}

void RunCard::frame(const AppFrame& f)
{
    (void)f;
    if (content == Content::Run && (rebuild || seen != link.version()))
    {
        seen = link.version();
        rebuild = false;
        const RunLink::Run& r = link.run();
        words(r.dungeon, r.codes, r.held, r.money);
        if (!r.on) show(false);
        host.redraw();
    }
    // the run loot: notes, and a run won's payout once the player stands free on the map
    for (const RunLink::Event& e : link.takeEvents()) noteEvent(e);
    if (link.payoutVersion() != payoutSeen)
    {
        payoutSeen = link.payoutVersion();
        payoutDue = link.payout().run != 0;
    }
    if (payoutDue && !open && freeOnMap())
    {
        payoutDue = false;
        payoutWords(link.payout());
        content = Content::Payout;
        show(true);
    }
    // the card belongs where it opened: a scene that starts behind it (a battle, a script that
    // starts on the map: a timed event, or a test's input that goes round the App screens) closes
    // it, so it never hides what the game is doing (the badge reopens it)
    if (open && content != Content::Preview)
    {
        const GameFacts& g = host.game();
        if (g.scene != openIn || (g.fieldEvent && !openInEvent)) show(false);
    }
    // the badge comes and goes with the game's own field menus and scripts (badgeUp): paint again
    // when it does (the window keeps the last picture, and its tap area, until a screen changes)
    if (badgeUp() != badgeShown)
    {
        badgeShown = !badgeShown;
        ver++;
        host.redraw();
    }
    // a roll that just arrived: once, at the first free moment on the map
    if (link.freshRoll() && freeOnMap())
    {
        link.rollShown();
        show(true);
    }
}

bool RunCard::buttons(const AppFrame& f, u32& mask, const AppButtons& b)
{
    (void)f;
    // Select pressed and let go with no other button meanwhile opens the card (watched while hidden
    // too, so a Select held before the badge showed doesn't count)
    // (any other button held with it spoils it, pressed in the same frame too: Select + L at once)
    if (b.pressed & DsButton::Select) { selectDown = true; selectSpoilt = false; }
    if (selectDown && (b.held & DsButton::All & ~DsButton::Select)) selectSpoilt = true;
    const bool selectLetGo = selectDown && !(b.held & DsButton::Select);
    if (selectLetGo) selectDown = false;
    if (cardUp())
    {
        mask |= DsButton::All;   // (nothing moves behind the card)
        if (b.pressed & OkButtons) show(false);
        return true;
    }
    if (selectLetGo && !selectSpoilt && badgeUp()) show(true);
    return false;
}

void RunCard::paintBadge(QPainter& p, const AppView& v)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(v.winW, v.winH, v.phone);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Font(p, c, 15);
    const QFontMetricsF fm(p.font());
    const qreal dot = c.u(10), gap = c.u(6), padX = c.u(12);
    const qreal dotsW = effects.empty() ? 0 : effects.size() * dot + (effects.size() - 1) * gap + c.u(10);
    const qreal w = padX + dotsW + fm.horizontalAdvance(badgeWord) + padX;
    // (the desk's `safe` is the menus' centred frame: the badge goes by the window's corner)
    const QPointF corner = v.phone ? c.safe.topLeft() : c.window.topLeft();
    const QRectF r(corner.x() + c.u(BadgeX), corner.y() + c.u(BadgeY), w, c.u(BadgeH));
    GameButton(p, r.toRect(), Duo::Violet, c.u(10));
    qreal x = r.left() + padX;
    for (const Effect& e : effects)
    {
        p.setPen(QPen(Duo::Edge, c.u(1.5)));
        p.setBrush(ListColour(e.list));
        p.drawEllipse(QRectF(x, r.center().y() - dot / 2, dot, dot));
        x += dot + gap;
    }
    if (!effects.empty()) x += c.u(10) - gap;
    MenuStyle::Text(p, QRectF(x, r.top(), r.right() - x, r.height()), Qt::AlignLeft | Qt::AlignVCenter, badgeWord, Duo::Text);
    if (v.keeps()) hits.badge = r.toRect();
    p.restore();
}

// The card in the middle of the window; returns its size (window pixels).
QSizeF RunCard::paintCard(QPainter& p, const AppView& v)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(v.winW, v.winH, v.phone);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Dim(p, c, 0.45);
    const qreal pad = c.u(Pad), w = std::min(c.u(CardW), c.safe.width() - c.u(32)), textW = w - 2 * pad;
    const int wrap = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
    // the heights first (the card's height comes from its words)
    auto measure = [&](qreal px, const QString& s, int* lines) {
        MenuStyle::Font(p, c, px);
        const QFontMetricsF fm(p.font());
        const qreal h = fm.boundingRect(QRectF(0, 0, textW, 1e5), wrap, s).height();
        if (lines) *lines = int(std::lround(h / fm.lineSpacing()));
        return h;
    };
    textLines.clear();
    nameLines.clear();
    const qreal titleH = c.u(36), noteH = measure(NotePx, note, nullptr);
    std::vector<std::pair<qreal, qreal>> effectH;
    qreal effectsH = 0;
    for (const Effect& e : effects)
    {
        int nl = 0, tl = 0;
        const qreal nh = measure(NamePx, e.name, &nl), th = measure(TextPx, e.text, &tl);
        nameLines.push_back(nl);
        textLines.push_back(tl);
        effectH.push_back({nh, th});
        effectsH += nh + c.u(2) + th + c.u(12);
    }
    qreal heldH = 0;
    for (const Section& sec : sections)
    {
        if (!sec.head.isEmpty()) heldH += measure(HeldPx, sec.head, nullptr) + c.u(4);
        for (const QString& l : sec.lines) heldH += measure(HeldPx, l, nullptr) + c.u(2);
        heldH += c.u(6);
    }
    const qreal okH = c.u(v.phone ? 52 : 44);
    const qreal h = pad + titleH + c.u(4) + noteH + c.u(14) + effectsH + c.u(6) + heldH + c.u(10) + okH + pad;
    const QRectF card(c.safe.center().x() - w / 2, c.safe.center().y() - h / 2, w, h);
    DuoCard(p, card, c.u(18));
    const qreal x = card.left() + pad;
    qreal y = card.top() + pad;
    MenuStyle::Font(p, c, TitlePx);
    MenuStyle::Text(p, QRectF(x, y, textW, titleH), Qt::AlignLeft | Qt::AlignVCenter, title, Duo::Amber);
    y += titleH + c.u(4);
    MenuStyle::Font(p, c, NotePx);
    MenuStyle::Text(p, QRectF(x, y, textW, noteH + 1), wrap, note, Duo::Dim);
    y += noteH + c.u(14);
    for (size_t i = 0; i < effects.size(); i++)
    {
        MenuStyle::Font(p, c, NamePx);
        MenuStyle::Text(p, QRectF(x, y, textW, effectH[i].first + 1), wrap, effects[i].name, ListColour(effects[i].list));
        y += effectH[i].first + c.u(2);
        MenuStyle::Font(p, c, TextPx);
        MenuStyle::Text(p, QRectF(x, y, textW, effectH[i].second + 1), wrap, effects[i].text, Duo::Text);
        y += effectH[i].second + c.u(12);
    }
    // the run loot held so far (Q12), or a payout's parts (each under its head)
    p.setPen(QPen(Duo::Line, c.u(1.5)));
    p.drawLine(QPointF(x, y), QPointF(x + textW, y));
    y += c.u(6);
    MenuStyle::Font(p, c, HeldPx);
    for (const Section& sec : sections)
    {
        if (!sec.head.isEmpty())
        {
            const qreal hh = measure(HeldPx, sec.head, nullptr);
            MenuStyle::Text(p, QRectF(x, y, textW, hh + 1), wrap, sec.head, Duo::Dim);
            y += hh + c.u(4);
        }
        for (const QString& l : sec.lines)
        {
            const qreal lh = measure(HeldPx, l, nullptr);
            MenuStyle::Text(p, QRectF(x + c.u(12), y, textW - c.u(12), lh + 1), wrap, l, Duo::Text);
            y += lh + c.u(2);
        }
        y += c.u(6);
    }
    // OK: the only button, so the controller is always on it
    const qreal okW = c.u(140);
    const QRect okR(int(card.right() - pad - okW), int(card.bottom() - pad - okH), int(okW), int(okH));
    GameButton(p, okR, Duo::Blue, c.u(10));
    DuoHighlight(p, QRectF(okR).adjusted(-c.u(4), -c.u(4), c.u(4), c.u(4)), c.u(13), c.u(3));
    MenuStyle::Font(p, c, OkPx);
    MenuStyle::Text(p, okR, Qt::AlignCenter, okWord, Duo::Text);
    if (v.keeps()) { hits.ok = okR; hits.card = card.toRect(); }
    p.restore();
    return card.size();
}

void RunCard::paint(QPainter& p, const AppView& v)
{
    if (badgeUp() && !cardUp()) paintBadge(p, v);
    if (cardUp()) paintCard(p, v);
}

bool RunCard::press(QPoint at)
{
    if (cardUp())
    {
        if (hits.ok.contains(at)) show(false);
        return true;
    }
    if (badgeUp() && hits.badge.contains(at))
    {
        show(true);
        return true;
    }
    return false;
}

bool RunCard::key(int qtKey, const QString& text)
{
    (void)text;
    if (!cardUp()) return false;
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter || qtKey == Qt::Key_Space || qtKey == Qt::Key_Escape)
    {
        show(false);
        return true;
    }
    return false;
}

QJsonObject RunCard::state() const
{
    auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    QJsonArray list;
    for (size_t i = 0; i < effects.size(); i++)
        list.append(QJsonObject{{"list", effects[i].list}, {"name", effects[i].name}, {"text", effects[i].text},
                                {"text_lines", i < textLines.size() ? textLines[i] : -1},
                                {"name_lines", i < nameLines.size() ? nameLines[i] : -1}});
    QJsonArray secs;
    for (const Section& sec : sections)
        secs.append(QJsonObject{{"head", sec.head}, {"lines", QJsonArray::fromStringList(sec.lines)}});
    const Section first = sections.empty() ? Section{} : sections.front();
    const char* mode = content == Content::Payout ? "payout" : content == Content::Preview ? "preview" : "run";
    return QJsonObject{{"badge", badgeUp() && !cardUp()}, {"card", cardUp()}, {"preview", content == Content::Preview},
                       {"mode", mode}, {"title", title}, {"note", note}, {"effects", list},
                       {"held_title", first.head}, {"held", QJsonArray::fromStringList(first.lines)}, {"sections", secs},
                       {"notes", QJsonArray::fromStringList(notesShown)}, {"badge_word", badgeWord},
                       {"badge_rect", rect(hits.badge)}, {"card_rect", rect(hits.card)}, {"ok", rect(hits.ok)}};
}

QString RunCard::act(const QJsonObject& args)
{
    const QString a = args["act"].toString();
    if (a == "open") { if (!badgeUp()) return "no run on"; show(true); return QString(); }
    if (a == "close") { show(false); return QString(); }
#ifndef IRON_RELEASE   // (a preview of any roll: a developer's look at the words, not the player's)
    if (a == "preview")
    {
        u16 codes[4] = {};
        const QJsonArray in = args["codes"].toArray();
        for (int i = 0; i < 4 && i < in.size(); i++) codes[i] = u16(in[i].toInt());
        words(u16(args["dungeon"].toInt()), codes, {}, 0);
        content = Content::Preview;
        open = true;
        ver++;
        host.redraw();
        return QString();
    }
#endif
    return "the run card's acts: open, close, preview (developer builds)";
}
