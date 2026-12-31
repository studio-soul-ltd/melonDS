/*
    Duotone: the run card and its badge (RunCard.h).
*/
#include "RunCard.h"

#include <algorithm>
#include <cmath>

#include <QFontMetricsF>
#include <QJsonArray>
#include <QPainterPath>
#include <QTransform>

#include "BattlePanel.h"
#include "GameData.h"
#include "IRONRUNS_reader.h"
#include "IronEngine.h"
#include "MenuScreens.h"
#include "PanelStyle.h"
#include "PropNames.h"
#include "RoundMenu.h"
#include "UiLook.h"

using melonDS::u8;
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
// ... and with a column a Roll (two or three)
constexpr qreal ColumnW = 286, ColumnGap = 24;
constexpr qreal TitlePx = 24, NotePx = 15, NamePx = 18, TextPx = 15, HeldPx = 15, OkPx = 18;
// how many of the notes' lines the tests can read back (more than one battle's)
constexpr int NotesKept = 12;
// the badge: from the window's top-left corner (a phone: its safe area's, clear of the cutout),
// below the place banner's band and, in battle, below the menu button (badgeTop), its left edge near
// the button's; our HP boxes are at the bottom left, the foes' at the top right
constexpr qreal BadgeX = 16, BadgeY = 80, BadgeH = 34;
}  // namespace

bool RunCard::badgeUp() const
{
    if (!link.run().on) return false;
    // on the map while the player stands free (not over the game's own field menus, the Bag, a
    // talk: run-roll review findings 2 and 16), and in battle with its menu
    return freeOnMap() || host.game().scene == GameScene::Battle;
}

bool RunCard::badgeShows() const
{
    return badgeUp() && !cardUp() && !(host.game().scene == GameScene::Battle && battle.cornerTaken());
}

// How long the map must be quiet before a run's end card opens (half a second): a blackout leaves the
// player free for a moment before the nurse speaks, and her script would close it again.
constexpr int QuietFrames = 30;

bool RunCard::freeOnMap() const
{
    const GameFacts& g = host.game();
    return g.field && !g.fieldEvent && !g.seasonCard && !g.dungeonTitle && !g.training && !g.naming;
}

void RunCard::show(bool on)
{
    if (open == on) return;
    open = on;
    picked = 0;
    if (on) { openIn = host.game().scene; openInEvent = host.game().fieldEvent; }
    if (!on && (content != Content::Run || newRolls)) { content = Content::Run; newRolls = 0; rebuild = true; }
    ver++;
    host.redraw();
}

// The card's words for a run (the engine's view: the effects and the run's words), and the loot.
void RunCard::words(melonDS::NDS* nds, const RunLink::Run& r)
{
    const QJsonObject v = IronEngine::RunView(r.dungeon, r.codes, RunLink::MaxCodes);
    const QJsonObject w = v["words"].toObject();
    if (!w.isEmpty()) lines = w;   // (kept from the last run's view: the payout comes after it)
    if (v.contains("materials")) materialNames = v["materials"].toObject();
    title = v["dungeon"].toString();
    effects.clear();
    std::vector<int> rolls;   // the Rolls that brought effects, a column each
    for (const QJsonValue& e : v["effects"].toArray())
    {
        const QJsonObject o = e.toObject();
        const int roll = o["roll"].toInt();
        if (rolls.empty() || rolls.back() != roll) rolls.push_back(roll);
        effects.push_back({o["list"].toString(), o["name"].toString(), o["text"].toString(), int(rolls.size()) - 1});
    }
    const bool fixed = v["fixed"].toBool();
    rollHeads(rolls, fixed);
    note = effects.empty() ? w["card_none"].toString() : fixed && heads.isEmpty() ? w["card_fixed"].toString() : w["card_rolled"].toString();
    int drawn = 0;
    for (int i = 0; i < RunLink::MaxRolls; i++) drawn += r.drawn() >> i & 1;
    more = !effects.empty() && u32(drawn) < r.rolls ? w["card_more"].toString() : QString();
    badgeWord = w["badge"].toString();
    okWord = w["card_ok"].toString();
    Section held{w["card_held"].toString(), {}, false};
    for (const RunLink::Loot& l : r.held) held.lines << lootLine(nds, l.id, l.kind, l.count);
    if (r.money) held.lines << QString(w["card_money"].toString()).replace("{money}", QString::number(r.money));
    if (held.lines.isEmpty()) held.lines << w["card_nothing_held"].toString();
    sections = {held};
    ver++;
}

// The columns' heads: the dungeon's own effect, else which of the Rolls it is by the order the card
// shows them; a new one says so. One Roll alone needs none.
void RunCard::rollHeads(const std::vector<int>& rolls, bool fixed)
{
    static const char* const Nth[RunLink::MaxRolls] = {"card_first", "card_second", "card_third"};
    heads.clear();
    if (rolls.size() < 2) return;
    for (size_t i = 0; i < rolls.size(); i++)
    {
        const QString head = word(fixed && rolls[i] == 0 ? "card_own" : Nth[i]);
        heads << (newRolls >> rolls[i] & 1 ? word("card_new").replace("{roll}", head) : head);
    }
}

QString RunCard::lootName(melonDS::NDS* nds, melonDS::u16 id, melonDS::u8 kind) const
{
    const QString name = kind == IronMailbox::Runs::LootMaterial ? materialNames[QString::number(id)].toString()
                                                                 : PropNames::OfFind(nds, id);
    return name.isEmpty() ? QString("#%1").arg(id) : name;
}

QString RunCard::lootLine(melonDS::NDS* nds, melonDS::u16 id, melonDS::u8 kind, melonDS::u32 count) const
{
    return QString("%1 \u00d7%2").arg(lootName(nds, id, kind)).arg(count);
}

// The payout card's words (a run won: RunLink::Payout), by where things went.
void RunCard::payoutWords(melonDS::NDS* nds, const RunLink::Payout& p)
{
    title = word("pay_title");
    note = p.money ? word("pay_money").replace("{money}", QString::number(p.money)) : QString();
    effects.clear();
    heads.clear();
    more.clear();
    sections.clear();
    auto add = [&](const char* head, const std::vector<RunLink::Loot>& ls, bool waits = false) {
        if (ls.empty()) return;
        Section s{head ? word(head) : QString(), {}, waits};
        for (const RunLink::Loot& l : ls) s.lines << lootLine(nds, l.id, l.kind, l.count);
        sections.push_back(s);
    };
    add("pay_bag", p.bag);
    add(nullptr, p.props);   // (they are in no place of the player's that has a name: no head)
    add("pay_materials", p.materials);
    add("pay_crates", p.crates);
    // what waits: the items for room in the Bag, the Materials for the island's store
    std::vector<RunLink::Loot> items, materials;
    for (const RunLink::Loot& l : p.waiting) (l.kind == IronMailbox::Runs::LootMaterial ? materials : items).push_back(l);
    add("pay_waiting", items, true);
    add("pay_waiting_store", materials, true);
    if (sections.empty() && !p.money) sections.push_back(Section{QString(), {word("pay_nothing")}, false});
    ver++;
}

// The lost card's words (a run that ended without its boss beaten: RunLink::Lost).
void RunCard::lostWords(melonDS::NDS* nds, const RunLink::Lost& l)
{
    title = word("lost_title");
    note = word("lost_note");
    effects.clear();
    heads.clear();
    more.clear();
    Section went{word("lost_head"), {}, false};
    for (const RunLink::Loot& one : l.loot) went.lines << lootLine(nds, one.id, one.kind, one.count);
    if (l.money) went.lines << word("card_money").replace("{money}", QString::number(l.money));
    sections = {went};
    ver++;
}

// What happened to the run's loot since the last time, into the toast: a line for each, in the order they
// came (Q12: "+1 Potion", "+1 Potion (held)").
void RunCard::noteEvents(melonDS::NDS* nds, const std::vector<RunEvent>& events)
{
    using Kind = RunEvent::Kind;
    if (events.empty()) return;
    QStringList said;
    for (const RunEvent& e : events)
    {
        const QString amount = QString::number(e.amount);
        const bool held = e.ofTheRun();
        if (e.kind == Kind::Money || e.kind == Kind::MoneyPaid) said << word(held ? "note_money" : "note_paid").replace("{money}", amount);
        else if (e.kind == Kind::Held || e.kind == Kind::Gained)
            said << word(held ? "note_held" : "note_gained").replace("{count}", amount).replace("{item}", lootName(nds, e.id, e.lootKind));
        else said << word(e.kind == Kind::ToCrates ? "pay_crates" : "pay_materials") + " " + lootLine(nds, e.id, e.lootKind, e.amount);
    }
    toast.add(said, host.clock().nowMs());
    notesShown << said;
    while (notesShown.size() > NotesKept) notesShown.removeFirst();
}

void RunCard::frame(const AppFrame& f)
{
    if (content == Content::Run && (rebuild || seen != link.version()))
    {
        seen = link.version();
        rebuild = false;
        const RunLink::Run& r = link.run();
        words(f.nds, r);
        if (!r.on) show(false);
        host.redraw();
    }
    // a run's end, once the map is quiet: what it paid, or what it lost
    quiet = freeOnMap() ? quiet + 1 : 0;
    // (no run: another game now, whose card isn't this one: RunLink::forgetGame)
    const auto told = [this](u32 version, u32 run, u32& seenVersion, bool& due, Content its)
    {
        if (version == seenVersion) return;
        seenVersion = version;
        due = run != 0;
        if (!due && open && content == its) show(false);
    };
    told(link.payoutVersion(), link.payout().run, payoutSeen, payoutDue, Content::Payout);
    told(link.lostVersion(), link.lost().run, lostSeen, lostDue, Content::Lost);
    if (payoutDue && !open && quiet >= QuietFrames)
    {
        payoutDue = false;
        payoutWords(f.nds, link.payout());
        content = Content::Payout;
        show(true);
    }
    if (lostDue && !open && quiet >= QuietFrames)
    {
        lostDue = false;
        lostWords(f.nds, link.lost());
        content = Content::Lost;
        show(true);
    }
    // the card belongs where it opened: a scene that starts behind it (a battle, a script that
    // starts on the map: a timed event, or a test's input that goes round the App screens) closes
    // it, so it never hides what the game is doing (the badge reopens a run's; an end card not yet
    // answered comes back by itself at the next quiet moment)
    if (open && content != Content::Preview)
    {
        const GameFacts& g = host.game();
        if (g.scene != openIn || (g.fieldEvent && !openInEvent))
        {
            payoutDue |= content == Content::Payout;
            lostDue |= content == Content::Lost;
            show(false);
        }
    }
    // the badge comes and goes with the game's own field menus and scripts, and with what lies over a battle's corner (badgeShows): paint again
    // when it does (the window keeps the last picture, and its tap area, until a screen changes)
    if (badgeShows() != badgeShown)
    {
        badgeShown = !badgeShown;
        ver++;
        host.redraw();
    }
    // a Roll that just arrived: once, at the first free moment on the map (an end card is answered first)
    if (link.freshRolls() && freeOnMap() && !(open && content != Content::Run))
    {
        newRolls |= link.freshRolls();
        rebuild = true;
        link.rollShown();
        show(true);
    }
    // what came meanwhile (a battle's drops, its money, an outfit prop: not all in one frame), with no card over it or about to open
    if (freeOnMap() && !open && !payoutDue && !lostDue) noteEvents(f.nds, link.takeEvents());
    const qreal alpha = host.game().field ? toast.alpha(host.clock().nowMs()) : 0;
    if (alpha != toastAlpha)
    {
        toastAlpha = alpha;
        ver++;
        host.redraw();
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
    const MenuPad step = pad.step(~b.held & DsButton::All);   // (every frame: a held direction repeats as in the menus)
    if (cardUp())
    {
        mask |= DsButton::All;   // (nothing moves behind the card)
        if (looks && !heads.isEmpty() && (step.dx || step.dy)) pick(RunLook::Step(effects, picked, step.dx, step.dy));
        if (b.pressed & OkButtons) show(false);
        return true;
    }
    if (selectLetGo && !selectSpoilt && badgeUp()) show(true);
    return false;
}

qreal RunCard::badgeTop(const AppView& v, qreal density) const
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(v.winW, v.winH, v.phone);
    const qreal top = (v.phone ? c.safe.top() : c.window.top()) + c.u(BadgeY);
    if (host.game().scene != GameScene::Battle || v.upright) return top;
    return std::max(top, RoundMenu::battleButton(QSizeF(v.winW, v.winH), v.phone, density).bottom() + c.u(8));
}

qreal RunCard::badgeFoot(const AppView& v, qreal density) const
{
    // (the new look's is painted on the menu button's page: paintLook)
    if (!v.upright && UiLook::For(UiLook::Screen::Run, v.phone))
        return RoundMenu::grid(QSizeF(v.winW, v.winH), v.phone, density).toWindow(QRect(0, RunLook::BadgeTop, 1, RunLook::BadgeHigh)).bottom();
    return badgeTop(v, density) + MenuStyle::MakeCanvas(v.winW, v.winH, v.phone).u(BadgeH);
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
    const qreal left = v.phone ? c.safe.left() : c.window.left();
    const QRectF r(left + c.u(BadgeX), badgeTop(v, DeviceScale(p)), w, c.u(BadgeH));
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

// The toast under the badge's place, a line for each thing.
void RunCard::paintToast(QPainter& p, const AppView& v)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(v.winW, v.winH, v.phone);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(p.opacity() * toastAlpha);
    MenuStyle::Font(p, c, NotePx);
    const QFontMetricsF fm(p.font());
    const QRectF room = v.phone ? c.safe : c.window;
    const qreal pad = c.u(12), lineH = fm.lineSpacing(), most = room.width() - 2 * (c.u(BadgeX) + pad);
    qreal wide = 0;
    for (const QString& l : toast.lines()) wide = std::max(wide, fm.horizontalAdvance(l));
    wide = std::min(std::ceil(wide) + 1, most);
    const QRectF r(room.left() + c.u(BadgeX), badgeFoot(v, DeviceScale(p)) + c.u(8), wide + 2 * pad, toast.lines().size() * lineH + 2 * c.u(8));
    DuoCard(p, r, c.u(10));
    qreal y = r.top() + c.u(8);
    for (const QString& l : toast.lines())
    {
        MenuStyle::Text(p, QRectF(r.left() + pad, y, wide, lineH), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(l, Qt::ElideRight, wide), Duo::Text);
        y += lineH;
    }
    if (v.keeps()) hits.toast = r.toRect();
    p.restore();
}

// The card in the middle of the window; returns its size (window pixels).
QSizeF RunCard::paintCard(QPainter& p, const AppView& v)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(v.winW, v.winH, v.phone);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Dim(p, c, 0.45);
    const int columns = std::max(1, int(heads.size()));
    const qreal fullW = columns == 1 ? CardW : 2 * Pad + columns * ColumnW + (columns - 1) * ColumnGap;
    const qreal pad = c.u(Pad), w = std::min(c.u(fullW), c.safe.width() - c.u(32)), textW = w - 2 * pad;
    const qreal gap = c.u(ColumnGap), columnW = (textW - (columns - 1) * gap) / columns;
    const int wrap = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
    // the heights first (the card's height comes from its words)
    auto measure = [&](qreal px, const QString& s, int* lines, qreal width) {
        MenuStyle::Font(p, c, px);
        const QFontMetricsF fm(p.font());
        const qreal h = fm.boundingRect(QRectF(0, 0, width, 1e5), wrap, s).height();
        if (lines) *lines = int(std::lround(h / fm.lineSpacing()));
        return h;
    };
    textLines.clear();
    nameLines.clear();
    const qreal titleH = c.u(36), noteH = measure(NotePx, note, nullptr, textW);
    const qreal headH = heads.isEmpty() ? 0 : c.u(26), moreH = more.isEmpty() ? 0 : measure(NotePx, more, nullptr, textW) + c.u(10);
    std::vector<std::pair<qreal, qreal>> effectH;
    std::vector<qreal> columnH(columns, 0);   // the columns' effects, one under the other
    for (const Effect& e : effects)
    {
        int nl = 0, tl = 0;
        const qreal nh = measure(NamePx, e.name, &nl, columnW), th = measure(TextPx, e.text, &tl, columnW);
        nameLines.push_back(nl);
        textLines.push_back(tl);
        effectH.push_back({nh, th});
        columnH[e.column] += nh + c.u(2) + th + c.u(12);
    }
    const qreal effectsH = headH + *std::max_element(columnH.begin(), columnH.end()) + moreH;
    // (the loot's lines go across the same columns; a row is as high as its highest line)
    auto heldRow = [&](const Section& sec, qsizetype first) {
        qreal rowH = 0;
        for (qsizetype i = first; i < sec.lines.size() && i < first + columns; i++)
            rowH = std::max(rowH, measure(HeldPx, sec.lines[i], nullptr, columnW - c.u(12)));
        return rowH;
    };
    qreal heldH = 0;
    for (const Section& sec : sections)
    {
        if (!sec.head.isEmpty()) heldH += measure(HeldPx, sec.head, nullptr, textW) + c.u(4);
        for (qsizetype i = 0; i < sec.lines.size(); i += columns) heldH += heldRow(sec, i) + c.u(2);
        heldH += c.u(6);
    }
    const qreal okH = c.u(v.phone ? 52 : 44);
    const qreal h = pad + titleH + c.u(4) + noteH + c.u(14) + effectsH + c.u(6) + heldH + c.u(10) + okH + pad;
    const QRectF card(c.safe.center().x() - w / 2, c.safe.center().y() - h / 2, w, h);
    // too high for the window (three full Rolls and much loot): the whole card smaller
    fit = std::min<qreal>(1, (c.safe.height() - c.u(16)) / h);
    QTransform shrink;
    shrink.translate(card.center().x(), card.center().y());
    shrink.scale(fit, fit);
    shrink.translate(-card.center().x(), -card.center().y());
    p.setTransform(shrink, true);
    DuoCard(p, card, c.u(18));
    const qreal x = card.left() + pad;
    qreal y = card.top() + pad;
    MenuStyle::Font(p, c, TitlePx);
    MenuStyle::Text(p, QRectF(x, y, textW, titleH), Qt::AlignLeft | Qt::AlignVCenter, title, Duo::Amber);
    y += titleH + c.u(4);
    MenuStyle::Font(p, c, NotePx);
    MenuStyle::Text(p, QRectF(x, y, textW, noteH + 1), wrap, note, Duo::Dim);
    y += noteH + c.u(14);
    auto columnX = [&](int column) { return x + column * (columnW + gap); };
    MenuStyle::Font(p, c, HeldPx);
    for (int i = 0; i < heads.size(); i++)
        MenuStyle::Text(p, QRectF(columnX(i), y, columnW, headH), Qt::AlignLeft | Qt::AlignTop, heads[i], Duo::Amber);
    std::vector<qreal> columnY(columns, y + headH);
    for (size_t i = 0; i < effects.size(); i++)
    {
        const qreal ex = columnX(effects[i].column);
        qreal& ey = columnY[effects[i].column];
        MenuStyle::Font(p, c, NamePx);
        MenuStyle::Text(p, QRectF(ex, ey, columnW, effectH[i].first + 1), wrap, effects[i].name, ListColour(effects[i].list));
        ey += effectH[i].first + c.u(2);
        MenuStyle::Font(p, c, TextPx);
        MenuStyle::Text(p, QRectF(ex, ey, columnW, effectH[i].second + 1), wrap, effects[i].text, Duo::Text);
        ey += effectH[i].second + c.u(12);
    }
    y += effectsH;
    if (moreH > 0)
    {
        MenuStyle::Font(p, c, NotePx);
        MenuStyle::Text(p, QRectF(x, y - moreH, textW, moreH), wrap, more, Duo::Dim);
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
            const qreal hh = measure(HeldPx, sec.head, nullptr, textW);
            MenuStyle::Text(p, QRectF(x, y, textW, hh + 1), wrap, sec.head, Duo::Dim);
            y += hh + c.u(4);
        }
        for (qsizetype i = 0; i < sec.lines.size(); i += columns)
        {
            const qreal rowH = heldRow(sec, i);
            for (int k = 0; k < columns && i + k < sec.lines.size(); k++)
                MenuStyle::Text(p, QRectF(columnX(k) + c.u(12), y, columnW - c.u(12), rowH + 1), wrap, sec.lines[i + k], Duo::Text);
            y += rowH + c.u(2);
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
    if (v.keeps()) { hits.ok = shrink.mapRect(okR); hits.card = shrink.mapRect(card).toRect(); }
    p.restore();
    return card.size() * fit;
}

void RunCard::paint(QPainter& p, const AppView& v)
{
    const RomArt* art = sideways.at(QSizeF(v.winW, v.winH), v.phone, v.keeps());
    if (v.keeps()) looks = art;
    if (art) { paintLook(p, v, *art); return; }
    if (badgeShows()) paintBadge(p, v);
    if (toastShows()) paintToast(p, v);
    if (cardUp()) paintCard(p, v);
}

bool RunCard::press(QPoint at)
{
    if (cardUp())
    {
        if (looks) targets.press(at);
        else if (hits.ok.contains(at)) show(false);
        return true;
    }
    if (badgeUp() && hits.badge.contains(at))
    {
        show(true);
        return true;
    }
    return false;
}

void RunCard::drag(QPoint at)
{
    targets.drag(at);
}

void RunCard::release(QPoint at, bool lost)
{
    if (lost) { targets.lost(); return; }
    const QString name = targets.lift(at);
    if (!cardUp() || name.isEmpty()) return;
    if (name == RunLook::OkTarget) { show(false); return; }
    for (int i = 0; i < int(effects.size()); i++) if (name == RunLook::EffectTarget(i)) pick(i);
}

void RunCard::pick(int effect)
{
    if (effect == picked) return;
    picked = effect;
    ver++;
    host.redraw();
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
                                {"roll", effects[i].column},
                                {"text_lines", i < textLines.size() ? textLines[i] : -1},
                                {"name_lines", i < nameLines.size() ? nameLines[i] : -1}});
    QJsonArray secs;
    for (const Section& sec : sections)
        secs.append(QJsonObject{{"head", sec.head}, {"lines", QJsonArray::fromStringList(sec.lines)}});
    QJsonArray rows;
    for (int i = 0; looks && cardUp() && i < int(effects.size()); i++)
        if (const QRect r = targets.rect(RunLook::EffectTarget(i)).toRect(); !r.isEmpty()) rows.append(rect(r));
    const Section first = sections.empty() ? Section{} : sections.front();
    const char* mode = content == Content::Payout ? "payout" : content == Content::Lost ? "lost" : content == Content::Preview ? "preview" : "run";
    return QJsonObject{{"badge", badgeShows()}, {"card", cardUp()}, {"preview", content == Content::Preview},
                       {"mode", mode}, {"title", title}, {"note", note}, {"effects", list},
                       {"heads", QJsonArray::fromStringList(heads)}, {"more", more}, {"fit", fit},
                       {"held_title", first.head}, {"held", QJsonArray::fromStringList(first.lines)}, {"sections", secs},
                       {"notes", QJsonArray::fromStringList(notesShown)}, {"badge_word", badgeWord},
                       {"toast", QJsonObject{{"up", toastShows()}, {"lines", QJsonArray::fromStringList(toastShows() ? toast.lines() : QStringList())}, {"rect", rect(hits.toast)}}},
                       {"badge_rect", rect(hits.badge)}, {"card_rect", rect(hits.card)}, {"ok", rect(hits.ok)},
                       {"look", looks}, {"picked", picked}, {"rows", rows}};
}

QString RunCard::act(const QJsonObject& args)
{
    const QString a = args["act"].toString();
    if (a == "open") { if (!badgeUp()) return "no run on"; show(true); return QString(); }
    if (a == "close") { show(false); return QString(); }
#ifndef IRON_RELEASE   // (a preview of any roll: a developer's look at the words, not the player's)
    if (a == "preview")
    {
        RunLink::Run r;
        r.dungeon = u16(args["dungeon"].toInt());
        r.rolls = u32(args["rolls"].toInt());
        const QJsonArray in = args["codes"].toArray();
        for (int i = 0; i < RunLink::MaxCodes && i < in.size(); i++)
        {
            r.codes[i] = u16(in[i].toInt());
            r.rollStates[i / RunLink::RollSlots] = IronMailbox::Runs::RollDrawn;
        }
        for (const QJsonValue& item : args["held"].toArray())
            r.held.push_back({u16(item.toInt()), 1, IronMailbox::Runs::LootItem});
        newRolls = u8(args["new"].toInt());
        words(nullptr, r);   // (Bag items only)
        content = Content::Preview;
        open = true;
        picked = 0;
        ver++;
        host.redraw();
        return QString();
    }
#endif
    return "the run card's acts: open, close, preview (developer builds)";
}
