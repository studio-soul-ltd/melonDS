/*
    Duotone: an EXP candy used from our Bag on a party Pokemon (GPL-3.0, same as melonDS). ExpPick.h.
*/
#include "ExpPick.h"

#include <QLocale>

#include "DsRam.h"
#include "MenuGadgets.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;

namespace
{
// The words (DRAFT: Playwright's to settle). %n = the EXP it gets, %l = the level it reaches, %c = the
// level cap.
const char* const Gains = "It gains %n Exp. Points.";
const char* const Grows = "It gains %n Exp. Points and grows to Lv. %l.";
const char* const Stops = " The level cap stops the rest.";   // (after either, when not all of it fits)
const char* const AtCap = "It's at the level cap, Lv. %c. Another badge raises that.";
const char* const AtTop = "It can't grow past Lv. 100.";
const char* const NoEgg = "An Egg can't take it.";
const char* const NoMon = "There's no Pokémon there.";

QString Number(u32 n) { return QLocale(QLocale::English).toString(n); }   // ("4,000", as the Bag's text)
}  // namespace

DuoExpGain ExpPick::offer(int slot) const
{
    return slot >= 0 && slot < int(offers.size()) ? offers[slot] : DuoExpGain{0, 0, 0, DUO_EXP_CANDY_NO_POKEMON};
}

void ExpPick::read(const Source& s)
{
    amount = int(duo_exp_candy(u16(s.item)));
    // (the badges' bits follow the money; only for a game that hasn't said its cap)
    const int badges = MenuReader::ram(s.trainerCard) ? __builtin_popcount(Rd32(s.nds, s.trainerCard + 4) & 0xFF) : -1;
    const int now = GameData::LevelCapNow(s.levelCap, badges);
    cap = now >= 1 && now <= 100 ? now : 100;
    offers.fill({0, 0, 0, DUO_EXP_CANDY_NO_POKEMON});
    duo_exp_candy_gains(u16(s.item), s.records.data(), int(s.records.size() / GameRam::RecordBytes), u8(cap), offers.data());
}

QString ExpPick::says(int slot) const
{
    const DuoExpGain o = offer(slot);
    QString words = o.exp ? (o.level_then > o.level ? Grows : Gains)
                    : o.why == DUO_EXP_CANDY_EGG ? NoEgg
                    : o.why == DUO_EXP_CANDY_AT_CAP ? (cap < 100 ? AtCap : AtTop)
                    : NoMon;
    if (o.exp && int(o.exp) < amount) words += Stops;
    return words.replace("%n", Number(o.exp)).replace("%l", QString::number(o.level_then)).replace("%c", QString::number(cap));
}

std::optional<MonUse::Command> ExpPick::use(int slot, const QString&, QString& why)
{
    if (!able(slot)) { why = says(slot); return std::nullopt; }
    Command c{IronMailbox::Menu::CmdPartyPick, u32(slot)};
    c.leaves = true;
    return c;
}

void ExpPick::paintOnCard(const Paint& on, const QRectF& card, int slot) const
{
    auto& [p, c, t] = on;
    const DuoExpGain o = offer(slot);
    if (o.exp)
    {
        QColor fill = Duo::Green;
        fill.setAlphaF(0.18);
        MenuGadgets::Chip(p, c, QRectF(card.right() - c.u(112), card.top() + c.u(37), c.u(98), c.u(19)), QString("+%1 EXP").arg(Number(o.exp)), fill, Duo::Green);
    }
    const QRectF lines(card.left() + c.u(14), card.top() + c.u(66), card.width() - c.u(28), card.height() - c.u(74));
    Font(p, c, 11);
    const QString line = !o.exp ? says(slot) : o.level_then > o.level ? QString("Lv. %1 → %2").arg(o.level).arg(o.level_then) : QString("Stays at Lv. %1").arg(o.level);
    Text(p, lines, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, line, o.exp ? t.textDim : t.text);
}

void ExpPick::paintTarget(const Paint& on, const QRectF& r, int slot, const QString& who) const
{
    auto& [p, c, t] = on;
    MenuGadgets::Card(p, c, r, t);
    const DuoExpGain o = offer(slot);
    const qreal pad = c.u(14), w = r.width() - 2 * pad;
    Font(p, c, 16);
    Text(p, QRectF(r.left() + pad, r.top() + c.u(8), w, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, who, t.text);
    Font(p, c, 12);
    Text(p, QRectF(r.left() + pad, r.top() + c.u(40), w, c.u(50)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, says(slot),
         o.exp ? t.text : MenuStyle::Danger);
    if (!o.level || o.why == DUO_EXP_CANDY_EGG) return;
    const bool grows = o.level_then > o.level;
    const struct { QString label, value; bool more; } rows[] = {
        {"Level", grows ? QString("%1 → %2").arg(o.level).arg(o.level_then) : QString::number(o.level), grows},
        {"Level cap", cap < 100 ? QString::number(cap) : QString("none"), false},
    };
    const qreal top = r.top() + c.u(94), h = std::min((r.bottom() - top - c.u(6)) / 2, c.u(26));
    for (int i = 0; i < 2; i++)
    {
        const QRectF row(r.left() + pad, top + i * h, w, h);
        Text(p, row, Qt::AlignLeft | Qt::AlignVCenter, rows[i].label, t.textDim);
        Text(p, row, Qt::AlignRight | Qt::AlignVCenter, rows[i].value, rows[i].more ? Duo::Green : t.text);
    }
}

MonUse::OnCard ExpPick::onCard(int slot) const { return {-1, able(slot) ? QString("+%1 EXP").arg(Number(offer(slot).exp)) : QString()}; }

MonPaper ExpPick::target(int slot, const QString& who) const
{
    const DuoExpGain o = offer(slot);
    MonPaper paper{PaperPart::Who(who), PaperPart::Words(says(slot), o.exp ? PaperPart::Tone::Plain : PaperPart::Tone::Alarm)};
    if (!o.level || o.why == DUO_EXP_CANDY_EGG) return paper;
    paper.push_back(PaperPart::Number("Level", QString::number(o.level), o.level_then > o.level ? QString::number(o.level_then) : QString()));
    paper.push_back(PaperPart::Number("Level cap", cap < 100 ? QString::number(cap) : QString("none")));
    return paper;
}

QJsonObject ExpPick::monJson(int slot) const
{
    const DuoExpGain o = offer(slot);
    return {{"says", says(slot)}, {"gain", int(o.exp)}, {"level_then", o.level_then}, {"why", o.why}, {"level_cap", cap}};
}
