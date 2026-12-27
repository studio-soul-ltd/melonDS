/*
    Duotone: a party Pokemon's Stats page (GPL-3.0, same as melonDS). EvPage.h.
*/
#include "EvPage.h"

#include <algorithm>

#include "MenuGadgets.h"

using namespace melonDS;
using namespace IronMailbox::Menu;
using EvFacts::StatNames;

namespace
{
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

QStringList EvPage::affixesOf(int stat) const { return AffixLines::EvLines(affixes, stat, with.by[stat], with.line(stat)); }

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
