/*
    Duotone: a party Pokemon's Stats page (GPL-3.0, same as melonDS). EvPage.h.
*/
#include "EvPage.h"

#include <algorithm>

#include "MenuGadgets.h"
#include "MenuIcons.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;
using EvFacts::StatNames;

namespace
{
const int Shown[EvFacts::Stats] = {DUO_EV_HP, DUO_EV_ATK, DUO_EV_DEF, DUO_EV_SPA, DUO_EV_SPD, DUO_EV_SPE};   // the summary's order

// A row's four controls: their keys ("less:1" = one press less Attack) and labels
struct Step { const char* key; const char* label; int to; };
enum { ToNone, ToLess, ToMore, ToMost };
const Step Steps[] = {{"none", "0", ToNone}, {"less", "−", ToLess}, {"more", "+", ToMore}, {"most", "Max", ToMost}};

int Target(const DuoEvRow& r, int to) { return to == ToNone ? 0 : to == ToLess ? r.less : to == ToMore ? r.more : r.most; }

// The words (DRAFT: Playwright's to settle). %s = the stat, %n = the most it may have now, %r = the
// most it ever had, %t = the most in all six stats (510).
const char* const CanRise = "%s can go back up to %n EVs.";
const char* const AtReached = "%s never had more than this. Battles and candies raise it.";
const char* const Never = "%s has no EVs yet. Battles and candies give them.";
const char* const AtCeiling = "%s once had %r EVs. %n is the most for now: another badge raises that.";
const char* const AtTotal = "%s once had %r EVs, but a Pokémon can't have more than %t in all. Lower another stat first.";
const char* const NotHere = "EVs can't be changed during a dungeon run or in a Rift.";
const char* const TooHurt = "It's too hurt for fewer HP EVs. Heal it first.";
const char* const NotDone = "The game didn't take that (reason %1).";
}  // namespace

void EvPage::open(int partySlot)
{
    slot = partySlot;
    focus = refusal = 0;
    readable = false;   // (until the next read: these are the last Pokemon's numbers)
    drawn.clear();
}

void EvPage::read(const MonUse::Source& s, bool mayChange)
{
    using GameRam::RecordBytes;
    if (!up()) return;
    readable = false;
    if (slot >= int(s.mons.size()) || s.records.size() < (slot + 1) * RecordBytes) return;
    allowed = mayChange;
    ceiling = EvFacts::Ceiling(s.nds, s.gameData, s.trainerCard);
    mon = s.mons[slot];
    if (NewGameSetup::CurrentSettings(s.nds, GameRam::PlayerStateOf(s.gameData)) & NewGameSetup::NoAffixes) mon.prefix_count = mon.suffix_count = 0;
    with = AffixStats::Of(mon);
    affixes = AffixRead::Of(mon);
    readable = duo_ev_rows(s.records.data() + slot * RecordBytes, RecordBytes, u16(ceiling), rows.data()) != 0;
}

std::optional<MonUse::Command> EvPage::set(int stat, int evs)
{
    refusal = 0;
    if (!readable || !allowed || evs == rows[stat].now) return std::nullopt;
    return MonUse::Command{CmdPartyEvs, u32(slot) | u32(stat) << 8 | u32(evs) << 16};
}

std::optional<MonUse::Command> EvPage::pad(const MenuPad& p)
{
    if (p.dy) { focus = std::clamp(focus + p.dy, 0, EvFacts::Stats - 1); refusal = 0; return std::nullopt; }
    const int to = p.dx < 0 ? ToLess : p.dx > 0 ? ToMore : p.l ? ToNone : p.r ? ToMost : -1;
    if (to < 0) return std::nullopt;
    return set(Shown[focus], Target(rows[Shown[focus]], to));
}

std::optional<MonUse::Command> EvPage::press(const QString& key)
{
    const int stat = key.section(':', 1).toInt();
    if (stat < 0 || stat >= EvFacts::Stats) return std::nullopt;
    focus = int(std::find(std::begin(Shown), std::end(Shown), stat) - std::begin(Shown));
    for (const Step& step : Steps)
        if (key.section(':', 0, 0) == step.key) return set(stat, Target(rows[stat], step.to));
    refusal = 0;   // ("row": only the focus)
    return std::nullopt;
}

QString EvPage::keyAt(QPointF from, QPointF to) const
{
    for (const Control& k : drawn)   // (a row's controls come before the row)
        if (k.at.contains(from) && k.at.contains(to)) return k.key;
    return {};
}

void EvPage::refused(int why) { refusal = why; }

QString EvPage::says() const
{
    if (!readable) return {};
    if (!allowed || refusal == WhyPartyPlace) return NotHere;
    if (refusal == WhyPartyHurt) return TooHurt;
    if (refusal) return QString(NotDone).arg(refusal);
    const DuoEvRow& r = rows[Shown[focus]];
    const char* words = r.most > r.now ? CanRise
                        : r.stop == DUO_EV_STOP_CEILING ? AtCeiling
                        : r.stop == DUO_EV_STOP_TOTAL ? AtTotal
                        : r.reached ? AtReached : Never;
    return QString(words).replace("%s", StatNames[Shown[focus]]).replace("%n", QString::number(r.most)).replace("%r", QString::number(r.reached))
        .replace("%t", QString::number(duo_ev_total_max()));
}

void EvPage::paint(const MonUse::Paint& on, const QRectF& body, const QString& who, bool keepRects)
{
    const Canvas& c = on.c;
    std::vector<Control> controls;
    const QRectF left(body.left(), body.top(), c.u(c.phone ? 260 : 226), body.height());
    paintMon(on, left, who);
    const qreal x = left.right() + c.u(16), h = body.height() / EvFacts::Stats;
    if (readable)
        for (int i = 0; i < EvFacts::Stats; i++)
            paintRow(on, QRectF(x, body.top() + i * h, body.right() - x, h - c.u(6)), Shown[i], controls);
    if (keepRects) drawn = controls;
}

// The Pokemon and its six stats' EVs together
void EvPage::paintMon(const MonUse::Paint& on, const QRectF& r, const QString& who) const
{
    auto& [p, c, t] = on;
    MenuGadgets::Card(p, c, r, t);
    const qreal pad = c.u(14), w = r.width() - 2 * pad;
    const QRectF pic(r.center().x() - c.u(48), r.top() + c.u(14), c.u(96), c.u(96));
    p.setPen(Qt::NoPen);
    p.setBrush(t.surface);
    p.drawEllipse(pic);
    MenuIcons::Draw(p, pic.adjusted(c.u(4), 0, -c.u(4), -c.u(8)), GameData::MonIcon(mon.species));
    auto line = [&](qreal y, qreal h, qreal size, const QString& s, const QColor& col) {
        Font(p, c, size);
        Text(p, QRectF(r.left() + pad, r.top() + c.u(y), w, c.u(h)), Qt::AlignCenter, s, col);
    };
    line(118, 28, 18, who, t.text);
    line(144, 20, 13, QString("Lv %1").arg(mon.level), t.textDim);
    line(168, 20, 13, QString("HP %1/%2").arg(mon.hp).arg(mon.stats[0]), t.textDim);
    if (!readable) return;
    int total = 0;
    for (const DuoEvRow& row : rows) total += row.now;
    line(216, 18, 11, "ALL EVs", t.textDim);
    line(236, 32, 22, QString("%1 / %2").arg(total).arg(duo_ev_total_max()), t.text);
    line(286, 18, 11, "MOST IN ONE STAT", t.textDim);
    line(306, 32, 22, QString::number(ceiling), t.text);
    if (ceiling < duo_ev_stat_max()) line(336, 18, 11, "until the next badge", t.textDim);
}

QStringList EvPage::affixesOf(int stat) const { return AffixLines::EvLines(affixes, stat, with.by[stat], with.line(stat)); }

// One stat: its value, its EVs on a bar up to 252 (paler: as far as they once were; the mark: the
// ceiling), less and more
void EvPage::paintRow(const MonUse::Paint& on, const QRectF& r, int stat, std::vector<Control>& controls) const
{
    auto& [p, c, t] = on;
    const DuoEvRow& row = rows[stat];
    const bool focused = Shown[focus] == stat;
    QPainterPath path;
    path.addRoundedRect(r, c.u(14), c.u(14));
    p.fillPath(path, focused ? QBrush(SelectionFill(r, t)) : QBrush(t.surfaceRaised));
    if (focused) DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
    else
    {
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    const qreal unit = r.width() / 696;   // (the row laid out as 696 wide, on every screen)
    // what the affixes add to it and how strong the ones its EVs feed are, along the foot
    QRectF top = r;
    if (QStringList said = affixesOf(stat); !said.isEmpty())
    {
        for (QString& one : said) one.replace(' ', QChar(0xA0));   // (over two lines: broken between them, never inside one)
        QRectF foot(r.left() + 14 * unit, r.top() + c.u(24), 398 * unit, r.height() - c.u(24 + 5));
        const auto words = [&](int most) {
            return said.mid(0, most).join(QString::fromUtf8(" · ")) + (most < said.size() ? QString::fromUtf8(" · %1 more").arg(said.size() - most) : QString());
        };
        const auto high = [&](int most) { return qreal(p.fontMetrics().boundingRect(foot.toRect(), Qt::TextWordWrap, words(most)).height()); };
        // smaller until they all fit; then (a phone's words stay big) the first ones and how many more
        int most = int(said.size());
        qreal size = 12;
        for (Font(p, c, size); size > 9 && high(most) > foot.height(); Font(p, c, size)) size--;
        while (most > 1 && high(most) > foot.height()) most--;
        foot.setTop(foot.bottom() - high(most));
        Text(p, foot, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, words(most), Duo::Pink);
        top.setBottom(foot.top());
    }
    auto at = [&](qreal x, qreal w) { return QRectF(r.left() + x * unit, top.top(), w * unit, top.height()); };
    Font(p, c, 16);
    Text(p, at(14, 96), Qt::AlignLeft | Qt::AlignVCenter, StatNames[stat], t.text);
    Font(p, c, 18);
    Text(p, at(100, 64), Qt::AlignRight | Qt::AlignVCenter, QString::number(with.shown[stat]), with.changed(stat) ? Duo::Pink : t.text);
    // the bar
    const QRectF where = at(180, 176);
    const qreal most = duo_ev_stat_max(), high = c.u(10);
    const QRectF bar(where.left(), top.center().y() - high / 2, where.width(), high);
    auto part = [&](qreal evs, const QColor& col) {
        if (evs <= 0) return;
        QPainterPath fill;
        fill.addRoundedRect(QRectF(bar.left(), bar.top(), std::max(high, bar.width() * std::min<qreal>(1, evs / most)), high), high / 2, high / 2);
        p.fillPath(fill, col);
    };
    QColor once = Duo::Green;
    once.setAlphaF(0.35);
    part(most, t.surface);
    part(row.reached, once);
    part(row.now, Duo::Green);
    if (ceiling < most)
    {
        const qreal x = bar.left() + bar.width() * ceiling / most;
        p.fillRect(QRectF(x - c.u(1), bar.top() - c.u(5), c.u(2), high + c.u(10)), t.text);
    }
    Font(p, c, 18);
    Text(p, at(362, 50), Qt::AlignRight | Qt::AlignVCenter, QString::number(row.now), t.text);
    // the controls
    const qreal widths[] = {48, 58, 58, 70}, high4 = std::min(r.height() - c.u(12), c.u(48));
    qreal x = 426;
    for (int i = 0; i < 4; i++)
    {
        const QRectF place = at(x, widths[i]);
        const QRectF button(place.left(), r.center().y() - high4 / 2, place.width(), high4);
        const bool able = allowed && Target(row, Steps[i].to) != row.now;
        MenuGadgets::Button(p, c, button, t, Steps[i].label, able, false, false, i == ToNone || i == ToMost ? 14 : 22);
        controls.push_back({QString("%1:%2").arg(Steps[i].key).arg(stat), button, able});
        x += widths[i] + 6;
    }
    controls.push_back({QString("row:%1").arg(stat), r, true});
}

QJsonObject EvPage::json() const
{
    QJsonArray stats, controls;
    for (int stat = 0; stat < EvFacts::Stats; stat++)
    {
        const DuoEvRow& r = rows[stat];
        stats.append(QJsonObject{{"stat", stat}, {"evs", r.now}, {"reached", r.reached}, {"most", r.most}, {"less", r.less}, {"more", r.more},
                                 {"stop", r.stop}, {"value", mon.stats[stat]}, {"shown", with.shown[stat]}, {"line", with.line(stat)},
                                 {"affixes", QJsonArray::fromStringList(affixesOf(stat))}});
    }
    for (const Control& k : drawn) controls.append(QJsonObject{{"key", k.key}, {"rect", MenuGadgets::RectJson(k.at)}, {"enabled", k.on}});
    return {{"slot", slot}, {"readable", readable}, {"allowed", allowed}, {"ceiling", ceiling}, {"focus", Shown[focus]}, {"stats", stats},
            {"hp", mon.hp}, {"says", says()}, {"refusal", refusal}, {"controls", controls}};
}
