/*
    Duotone: a candy used from our Bag on a party Pokemon (GPL-3.0, same as melonDS). CandyPick.h.
*/
#include "CandyPick.h"

#include <algorithm>

#include "AffixStats.h"
#include "DsRam.h"
#include "EvFacts.h"
#include "MenuGadgets.h"
#include "MenuIcons.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using EvFacts::StatNames;
using IronMailbox::Menu::CmdPartyEvs;

namespace
{
// The words (DRAFT: Playwright's to settle). %n = the EVs it gets, %a = the EVs the candy has, %s = the
// stat, %c = the EVs it has there now, %t = the most in all six stats (510), %who = the Pokemon.
const char* const Gains = "It gains %n EVs in %s.";
const char* const GainsPart = "It gains %n EVs in %s. The candy has %a, but no more fit.";
const char* const AtCeiling = "Its %s has %c EVs, the most for now. Another badge raises that.";
const char* const StatFull = "Its %s has all the EVs it can hold.";
const char* const TotalFull = "It has all the EVs it can hold (%t in all).";
const char* const NoEgg = "An Egg can't take it.";
const char* const NoMon = "There's no Pokémon there.";
const char* const Done = "%who gained %n EVs in %s.";
}  // namespace

QJsonObject CandyPick::Numbers::json() const { return {{"evs", evs}, {"total", total}, {"stat", stat}, {"hp", hp}}; }

bool CandyPick::Is(int item)
{
    u8 stat, amount;
    return duo_candy(u16(item), &stat, &amount) != 0;
}

CandyPick::Numbers CandyPick::numbersOf(const DuoMon& m) const
{
    Numbers n;
    n.evs = m.evs[stat];
    for (u8 e : m.evs) n.total += e;
    n.stat = AffixStats::Of(m, affixesOn).shown[stat];   // (as the battle has it: its affixes in)
    n.hp = m.hp;
    return n;
}

void CandyPick::read(const Source& s)
{
    using GameRam::RecordBytes;
    const int most = EvFacts::Ceiling(s.nds, s.gameData, s.trainerCard);
    if (s.records == asked && s.item == item && most == ceiling && s.affixesOn == affixesOn) return;
    asked = s.records;
    item = s.item;
    ceiling = most;
    affixesOn = s.affixesOn;
    offers = {};
    u8 of = 0, gives = 0, gains[6] = {}, why[6];
    std::fill(std::begin(why), std::end(why), u8(DUO_CANDY_NO_POKEMON));
    duo_candy(u16(item), &of, &gives);
    stat = of;
    amount = gives;
    duo_candy_gains(u16(item), asked.data(), int(asked.size() / RecordBytes), u16(ceiling), gains, why);
    for (size_t i = 0; i < offers.size(); i++)
    {
        Offer& o = offers[i];
        o.gain = gains[i];
        o.why = why[i];
        if (i >= s.mons.size() || !s.mons[i].species) continue;
        o.now = o.then = numbersOf(s.mons[i]);
        if (!o.gain) continue;
        // the same change to a copy of its record: the stats as they will be
        std::vector<u8> copy(asked.begin() + i * RecordBytes, asked.begin() + (i + 1) * RecordBytes);
        u8 evs[6];
        std::copy(std::begin(s.mons[i].evs), std::end(s.mons[i].evs), evs);
        evs[stat] = u8(evs[stat] + o.gain);
        DuoMon changed;
        if (duo_record_set_evs(copy.data(), copy.size(), evs) && GameData::Decode(copy.data(), changed)) o.then = numbersOf(changed);
    }
}

bool CandyPick::able(int slot) const { return slot >= 0 && slot < int(offers.size()) && offers[slot].gain > 0; }

QString CandyPick::says(int slot) const
{
    const Offer none{0, DUO_CANDY_NO_POKEMON, {}, {}};
    const Offer& o = slot >= 0 && slot < int(offers.size()) ? offers[slot] : none;
    const char* words = o.gain == amount ? Gains : o.gain > 0 ? GainsPart
                        : o.why == DUO_CANDY_EGG ? NoEgg
                        : o.why == DUO_CANDY_STAT_FULL ? StatFull
                        : o.why == DUO_CANDY_AT_CEILING ? AtCeiling
                        : o.why == DUO_CANDY_TOTAL_FULL ? TotalFull
                        : NoMon;
    // (at the ceiling: the EVs it has, which an old save may have above it)
    return QString(words).replace("%n", QString::number(o.gain)).replace("%s", StatNames[stat]).replace("%a", QString::number(amount))
        .replace("%c", QString::number(o.now.evs)).replace("%t", QString::number(duo_ev_total_max()));
}

std::optional<MonUse::Command> CandyPick::use(int slot, const QString& who, QString& why)
{
    if (!able(slot)) { why = says(slot); return std::nullopt; }
    const Offer& o = offers[slot];
    result = {item, o.gain, who, o.now, {}};
    return Command{CmdPartyEvs, u32(slot) | u32(stat) << 8 | u32(o.now.evs + o.gain) << 16};
}

void CandyPick::used(int slot)
{
    if (slot < 0 || slot >= int(offers.size())) return;
    result.after = offers[slot].now;   // (read back from the game, not what was worked out)
    result.gain = result.after.evs - result.before.evs;
}

void CandyPick::paintOnCard(const Paint& on, const QRectF& card, int slot) const
{
    auto& [p, c, t] = on;
    const bool yes = able(slot);
    if (yes)
    {
        QColor fill = Duo::Green;
        fill.setAlphaF(0.18);
        MenuGadgets::Chip(p, c, QRectF(card.right() - c.u(112), card.top() + c.u(37), c.u(98), c.u(19)), QString("+%1 EVs").arg(offers[slot].gain), fill, Duo::Green);
    }
    const QRectF lines(card.left() + c.u(14), card.top() + c.u(66), card.width() - c.u(28), card.height() - c.u(74));
    Font(p, c, 11);
    if (!yes) { Text(p, lines, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, says(slot), t.text); return; }
    const Offer& o = offers[slot];
    Text(p, lines, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
         QString("%1 EVs %2 → %3\n%1 %4 → %5").arg(StatNames[stat]).arg(o.now.evs).arg(o.then.evs).arg(o.now.stat).arg(o.then.stat), t.textDim);
}

std::array<CandyPick::Count, 3> CandyPick::counts(const Numbers& before, const Numbers& after) const
{
    return {{{QString("%1 EVs").arg(StatNames[stat]), before.evs, after.evs},
             {stat == DUO_EV_HP ? QString("Max. HP") : QString(StatNames[stat]), before.stat, after.stat},
             {QString("All EVs (of %1)").arg(duo_ev_total_max()), before.total, after.total}}};
}

// ---- the new look: the words on its paper -----------------------------------------------------------
void CandyPick::addCounts(MonPaper& paper, const std::array<Count, 3>& counts)
{
    for (const Count& n : counts) paper.push_back(n.to > n.from ? PaperPart::Number(n.label, QString::number(n.from), QString::number(n.to)) : PaperPart::Number(n.label, QString::number(n.to)));
}

MonUse::OnCard CandyPick::onCard(int slot) const { return {-1, able(slot) ? QString("+%1 EVs").arg(offers[slot].gain) : QString()}; }

MonPaper CandyPick::target(int slot, const QString& who) const
{
    MonPaper paper{PaperPart::Who(who), PaperPart::Words(says(slot), able(slot) ? PaperPart::Tone::Plain : PaperPart::Tone::Alarm)};
    if (slot >= 0 && slot < int(offers.size()) && offers[slot].why != DUO_CANDY_EGG) addCounts(paper, counts(offers[slot].now, offers[slot].then));
    return paper;
}

QString CandyPick::headline() const
{
    return QString(Done).replace("%n", QString::number(result.gain)).replace("%s", StatNames[stat]).replace("%who", result.who);
}

MonPaper CandyPick::outcome(bool) const
{
    MonPaper paper{PaperPart::Who(result.who)};
    addCounts(paper, counts(result.before, result.after));
    return paper;
}

void CandyPick::paintNumbers(const Paint& on, const QRectF& r, const Numbers& before, const Numbers& after, qreal size) const
{
    auto& [p, c, t] = on;
    const std::array<Count, 3> rows = counts(before, after);
    const qreal h = std::min(r.height() / 3, c.u(size * 2.2)), half = r.width() * 0.52;
    for (int i = 0; i < 3; i++)
    {
        const QRectF row(r.left(), r.top() + i * h, r.width(), h);
        Font(p, c, size);
        Text(p, QRectF(row.left(), row.top(), half, h), Qt::AlignLeft | Qt::AlignVCenter, rows[i].label, t.textDim);
        const bool more = rows[i].to > rows[i].from;
        Text(p, QRectF(row.left() + half, row.top(), row.width() - half, h), Qt::AlignRight | Qt::AlignVCenter,
             more ? QString("%1 → %2").arg(rows[i].from).arg(rows[i].to) : QString::number(rows[i].to), more ? Duo::Green : t.text);
    }
}

void CandyPick::paintTarget(const Paint& on, const QRectF& r, int slot, const QString& who) const
{
    auto& [p, c, t] = on;
    MenuGadgets::Card(p, c, r, t);
    const qreal pad = c.u(14), w = r.width() - 2 * pad;
    Font(p, c, 16);
    Text(p, QRectF(r.left() + pad, r.top() + c.u(8), w, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, who, t.text);
    Font(p, c, 12);
    Text(p, QRectF(r.left() + pad, r.top() + c.u(40), w, c.u(50)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, says(slot),
         able(slot) ? t.text : MenuStyle::Danger);
    if (slot < 0 || slot >= int(offers.size()) || offers[slot].why == DUO_CANDY_EGG) return;
    const qreal top = r.top() + c.u(94);
    paintNumbers(on, QRectF(r.left() + pad, top, w, r.bottom() - top - c.u(6)), offers[slot].now, offers[slot].then, 12);
}

QRectF CandyPick::paintResult(const Paint& on, const QRectF& whole, bool) const
{
    auto& [p, c, t] = on;
    // (three rows: half the box's height is enough)
    const QRectF box(whole.left() + whole.width() * 0.14, whole.top() + whole.height() * 0.2, whole.width() * 0.72, whole.height() * 0.6);
    MenuStyle::Panel(p, c, box, t);
    const qreal pad = c.u(22);
    const QRectF pic(box.left() + pad, box.top() + c.u(14), c.u(40), c.u(40));
    MenuIcons::Draw(p, pic, GameData::ItemIcon(result.item));
    const QString head = headline();
    Font(p, c, 17);
    Text(p, QRectF(pic.right() + c.u(12), pic.top(), box.right() - pic.right() - c.u(12) - pad, pic.height()), Qt::AlignLeft | Qt::AlignVCenter, head, t.title);
    const QRectF ok(box.right() - pad - c.u(140), box.bottom() - c.u(62), c.u(140), c.u(46));
    const qreal top = pic.bottom() + c.u(16);
    paintNumbers(on, QRectF(box.left() + pad, top, box.width() - 2 * pad, ok.top() - top - c.u(8)), result.before, result.after, 15);
    MenuGadgets::Button(p, c, ok, t, "OK", true, true);
    return ok;
}

QJsonObject CandyPick::monJson(int slot) const
{
    if (slot < 0 || slot >= int(offers.size())) return {};
    const Offer& o = offers[slot];
    return {{"says", says(slot)}, {"gain", o.gain}, {"why", o.why}, {"numbers", o.now.json()}, {"numbers_then", o.then.json()},
            {"ceiling", ceiling}, {"stat", stat}};
}

QJsonObject CandyPick::resultJson() const
{
    return {{"item", result.item}, {"who", result.who}, {"gain", result.gain}, {"stat", stat}, {"before", result.before.json()}, {"after", result.after.json()}};
}
