/*
    Duotone: a currency item used from our Bag on a party Pokemon (GPL-3.0, same as melonDS).
    CurrencyPick.h.
*/
#include "CurrencyPick.h"

#include <QJsonArray>
#include <QPainterPath>
#include <algorithm>

#include "AffixRead.h"
#include "AffixRoom.h"
#include "AffixScreens.h"
#include "DsRam.h"
#include "IRONSAVE_reader.h"
#include "IronEngine.h"
#include "MenuAffixes.h"
#include "MenuGadgets.h"
#include "MenuIcons.h"
#include "NDS.h"
#include "NewGameSetup.h"
#include "PanelStyle.h"
#include "duo_engine.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;

namespace
{
// Every job's words (DRAFT: Playwright's to settle; settled, 2026-12-27: the Startled Heart's, and the
// Fragments' for a full Pokemon and one that has it already).
// %n = how many affixes it has, %who = the Pokemon, %r = its new rarity, %affix = the affix the item puts on.
struct JobWords
{
    int job;
    const char* does;    // what will happen to the Pokemon picked
    const char* needs;   // why it can't when its rarity isn't the one the item works on, or it has the item's affix
    const char* done;    // the result card's headline
    bool takes = false;  // it can take an affix it has
};
const JobWords Words[] = {
    {DUO_CURRENCY_REROLL_ONE, "One of its affixes (%n now) becomes a new one. Which one is luck.", "", "One of %who's affixes changed.", true},
    {DUO_CURRENCY_REROLL_ALL, "All of its affixes (%n now) are rolled again.", "", "%who's affixes were rolled again.", true},
    {DUO_CURRENCY_ADD_ONE, "It gains one random affix (%n now).", "", "%who gained an affix."},
    {DUO_CURRENCY_REMOVE_ONE, "It loses one of its affixes (%n now). Which one is luck.", "", "%who lost an affix.", true},
    {DUO_CURRENCY_CHANCE, "It becomes Gifted or, with luck, Champion or Legendary. All its affixes are rolled again.",
     "Only a Trained Pokémon can take it.", "%who is now %r!", true},
    {DUO_CURRENCY_STEP_TRAINED, "It becomes Trained and gets its first affixes.", "Only a Pokémon with no rarity can take it.", "%who is now %r!"},
    {DUO_CURRENCY_STEP_GIFTED, "It becomes Gifted. It keeps its affixes and may gain more.", "Only a Trained Pokémon can take it.", "%who is now %r!"},
    {DUO_CURRENCY_STEP_CHAMPION, "It becomes a Champion. It keeps its affixes and may gain more.", "Only a Gifted Pokémon can take it.", "%who is now %r!"},
    {DUO_CURRENCY_STEP_LEGENDARY, "It becomes Legendary. It keeps its affixes and may gain more.", "Only a Champion Pokémon can take it.", "%who is now %r!"},
    {DUO_CURRENCY_RAISE_GRADE, "One of its affixes (%n now) becomes one grade stronger. Which one is luck.", "", "One of %who's affixes is stronger."},
    // (the Fragments: without room for theirs `says` tells which affix makes way first)
    {DUO_CURRENCY_PUT_TIME, "It gets %affix.", "It's %affix already.", "%who is %affix!"},
    {DUO_CURRENCY_PUT_SPACE, "It gets %affix.", "It's %affix already.", "%who is %affix!"},
};
const JobWords* WordsOf(int job)
{
    for (const JobWords& w : Words) if (w.job == job) return &w;
    return nullptr;
}
// Its words with the affix it puts on named as the tables name it
QString Said(int job, const char* words) { return QString(words).replace("%affix", AffixScreens::NameOf(duo_currency_puts(job))); }
const char* const NotReady = "Duotone is still getting ready. Try again in a moment: nothing was used.";
const char* const NoRarity = "No rarity";

u32 Pack4(const u8* ids) { return ids[0] | ids[1] << 8 | ids[2] << 16 | u32(ids[3]) << 24; }

// What the save says about the next use of `job` (Duotone's docs/CURRENCY_ITEMS.md "The luck of a
// use"): none = the save block isn't found (yet), or not a job
std::optional<CurrencyPick::Luck> NextUse(NDS* nds, int job)
{
    namespace Save = IronMailbox::Save;
    const u32 box = NewGameSetup::SaveMailbox(nds);
    const u32 record = box ? Rd32(nds, box + Save::OffCurrency) : 0;
    if (!InMainRam(record) || job < 1 || job > int(Save::CurrencyRecord::UsesCount)) return std::nullopt;
    return CurrencyPick::Luck{Rd32(nds, box + Save::OffTrainerId), Rd16(nds, record + Save::CurrencyRecord::OffUses + 2 * u32(job - 1))};
}

// The game's number for what a use does to the four moves (src/code/include/mon_affixes.h: 0 nothing,
// 1-4 the taught move into slot 0-3, 5-8 the move in slot 0-3 goes)
u32 StepOf(const DuoCurrencyUse& u)
{
    return u.step == DUO_TAUGHT_PUT ? 1u + u.slot : u.step == DUO_TAUGHT_FORGET ? 5u + u.slot : 0u;
}

// ... and in words, for the result card ("": its moves stay)
QString MovesSaid(const DuoCurrencyUse& u)
{
    const QString learned = GameData::MoveNamed(u.learned), gone = GameData::MoveNamed(u.gone);
    switch (u.step)
    {
    case DUO_TAUGHT_PUT: return u.gone ? QString("It forgot %1 and learned %2.").arg(gone, learned) : QString("It learned %1.").arg(learned);
    case DUO_TAUGHT_FORGET: return QString("It forgot %1.").arg(gone);
    case DUO_TAUGHT_WAIT: return QString("It knows four moves, so %1 waits on its Moves page.").arg(learned);
    default: return {};
    }
}

int gradeOf(const std::vector<AffixLines::Line>& affixes, const QString& name)
{
    for (const AffixLines::Line& l : affixes) if (l.plain.name == name) return l.grade;
    return 0;
}

QString RarityWord(int rarity) { return rarity > 0 ? AffixScreens::TierName(rarity) : QString(NoRarity); }

// the tier's word on its colour, or "No rarity"
void PaintRarity(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int rarity)
{
    QColor fill = rarity > 0 ? AffixScreens::TierColor(rarity) : t.textDim;
    const QColor ink = fill;
    fill.setAlphaF(0.18);
    MenuGadgets::Chip(p, c, r, rarity > 0 ? RarityWord(rarity).toUpper() : QString(NoRarity), fill, ink);
}
}  // namespace

QStringList CurrencyPick::Affixed::names() const
{
    QStringList out;
    for (const AffixLines::Line& l : affixes) out << l.plain.name;
    return out;
}

QJsonObject CurrencyPick::Affixed::json() const
{
    return QJsonObject{{"rarity", rarity}, {"affixes", names().join(" | ")}, {"count", int(affixes.size())}};
}

CurrencyPick::Affixed CurrencyPick::Of(const DuoMon& m)
{
    const bool knows = m.taught && std::find(std::begin(m.moves), std::end(m.moves), m.taught) != std::end(m.moves);
    return {m.rarity, AffixRead::Of(m), m.taught ? GameData::MoveNamed(m.taught) : QString(), knows};
}

CurrencyPick::Change CurrencyPick::Changed(const AffixLines::Line& line, const Affixed& other)
{
    // (by name: a Veteran of another type is another affix)
    const auto same = std::find_if(other.affixes.begin(), other.affixes.end(), [&](const AffixLines::Line& l) { return l.plain.name == line.plain.name; });
    return same == other.affixes.end() ? Change::Whole : same->grade != line.grade ? Change::Grade : Change::None;
}

const CurrencyPick::Affixed& CurrencyPick::mon(int slot) const
{
    static const Affixed none;
    return slot >= 0 && slot < int(affixed.size()) ? affixed[slot] : none;
}

void CurrencyPick::read(const Source& s)
{
    const bool off = !s.affixesOn;
    if (s.item != askedItem) job = duo_currency_job(u16(s.item));
    luck = NextUse(s.nds, job);   // (before the return below: a use may leave the party as it was)
    if (s.records == askedFor && s.item == askedItem && off == affixesOff) return;
    askedFor = s.records;
    askedItem = s.item;
    affixesOff = off;
    if (duo_currency_verdicts(job, askedFor.data(), int(askedFor.size() / GameRam::RecordBytes), off, verdicts) != 0)
        std::fill(std::begin(verdicts), std::end(verdicts), u8(DUO_CURRENCY_BROKEN));   // (not a currency item: the game never sends one)
    affixed = {};
    for (size_t i = 0; i < affixed.size() && i < s.mons.size(); i++) if (s.mons[i].species) affixed[i] = Of(s.mons[i]);
}

bool CurrencyPick::able(int slot) const { return slot >= 0 && slot < 6 && verdicts[slot] == DUO_CURRENCY_ABLE; }

QString CurrencyPick::whyNot(int code, const Affixed& mon) const
{
    const QString tier = AffixScreens::TierName(mon.rarity);
    const JobWords* w = WordsOf(job);
    switch (code)
    {
    case DUO_CURRENCY_NO_POKEMON: return "There's no Pokémon there.";
    case DUO_CURRENCY_EGG: return "An Egg can't take it.";
    case DUO_CURRENCY_AFFIXES_OFF: return "This game is played without affixes.";
    case DUO_CURRENCY_PLAIN: return "It has no rarity, so it has no affixes.";
    case DUO_CURRENCY_WRONG_RARITY:
    case DUO_CURRENCY_HAS_IT: return w ? Said(job, w->needs) : QString();
    case DUO_CURRENCY_NO_AFFIX: return "It has no affix to change.";
    case DUO_CURRENCY_FULL: return QString("It's full: %1 is the most for %2.").arg(mon.affixes.size()).arg(tier);
    case DUO_CURRENCY_AT_FEWEST: return QString("It can't lose one: %1 is the fewest for %2.").arg(mon.affixes.size()).arg(tier);
    case DUO_CURRENCY_ONLY_MOVE: return QString("It could forget %1, the only move it knows. Teach it another first.").arg(mon.taught);
    case DUO_CURRENCY_AT_TOP: return "Its affixes can't get any stronger.";
    default: return "It can't be used right now.";
    }
}

QString CurrencyPick::says(int slot) const
{
    const Affixed& mon = this->mon(slot);
    if (!able(slot)) return whyNot(slot >= 0 && slot < 6 ? verdicts[slot] : DUO_CURRENCY_NO_POKEMON, mon);
    const JobWords* w = WordsOf(job);
    if (!w) return {};
    QString words = Said(job, w->does).replace("%n", QString::number(mon.affixes.size()));
    // (which one goes is the engine's to say: DUO_CURRENCY_WAY_*)
    const int way = duo_currency_makes_way(job, &askedFor[size_t(slot) * GameRam::RecordBytes]);
    if (way == DUO_CURRENCY_WAY_FULL) words = "Its affixes are full. One is replaced at random.";
    if (way == DUO_CURRENCY_WAY_SIDE_FULL) words = "Four legendary affixes is the most. One of them is replaced at random.";
    if ((job == DUO_CURRENCY_PUT_TIME || job == DUO_CURRENCY_PUT_SPACE) && mon.rarity == 0) words += " It becomes Trained.";
    const QString mews = AffixScreens::NameOf(AffixScreens::Mews);
    if ((w->takes || way != DUO_CURRENCY_WAY_NONE) && mon.knows) words += QString(" Without %1 it forgets %2.").arg(mews, mon.taught);
    // (Mew teaches a move of the affix's grade: a stronger one teaches another, also in place of one that waits)
    const bool mewCanRise = std::any_of(mon.affixes.begin(), mon.affixes.end(), [](const AffixLines::Line& l) { return l.taught && l.grade < l.grades; });
    if (job == DUO_CURRENCY_RAISE_GRADE && mewCanRise && !mon.taught.isEmpty())
        words += QString(" If %1 gets stronger, another move takes %2's place.").arg(mews, mon.taught);
    return words;
}

std::optional<MonUse::Command> CurrencyPick::use(int slot, const QString& who, QString& why)
{
    using GameRam::RecordBytes;
    if (!able(slot)) { why = says(slot); return std::nullopt; }
    // -1 from duo_currency_use is also "bad arguments": ask about the engine first, so that only a
    // real "not ready" says so
    const DuoEngine* engine = IronEngine::LoadedEngine();
    if (!engine || !luck) { why = NotReady; return std::nullopt; }
    DuoCurrencyUse out{};   // (its `affixes`: the nine record bytes: the rarity, the prefixes, the suffixes)
    const int answer = duo_currency_use(engine, job, &askedFor[size_t(slot) * RecordBytes], affixesOff, luck->trainer, luck->uses, &out);
    if (answer != DUO_CURRENCY_ABLE) { why = whyNot(answer, mon(slot)); return std::nullopt; }
    result = {askedItem, who, MovesSaid(out), mon(slot), {}};
    asked.reset();
    // (the job: the game counts its use)
    const u32 a = u32(slot) | StepOf(out) << 3 | u32(out.affixes[0]) << 8 | u32(job) << 16 | u32(out.taught) << 22;
    return Command{IronMailbox::Menu::CmdPartyCurrency, a, Pack4(out.affixes + 1), Pack4(out.affixes + 5)};
}

// (read back from the game, not what was rolled)
void CurrencyPick::used(int slot) { result.after = mon(slot); }

QJsonObject CurrencyPick::monJson(int slot) const
{
    QJsonObject o{{"affixed", mon(slot).json()}, {"says", says(slot)}};
    // (not the last pick's card, before this one is painted)
    if (slot == seen.slot && seen.said == says(slot)) o["card"] = QJsonObject{{"words", seen.words}, {"affixes", seen.affixes}, {"window", QJsonArray{seen.window.width(), seen.window.height()}}};
    return o;
}

QJsonObject CurrencyPick::resultJson() const
{
    static const char* const changes[] = {"", "grade", "whole"};
    QJsonArray lines;   // the NOW side's affixes as they say themselves now
    for (size_t i = 0; i < result.after.affixes.size(); i++)
    {
        QJsonObject o = AffixLines::Json(result.after.affixes[i].shown(asked.numbers(int(i))));
        o["changed"] = changes[int(Changed(result.after.affixes[i], result.before))];
        if (i < cut.size()) o["cut"] = bool(cut[i]);
        if (i < asked.places().size()) o["rect"] = MenuGadgets::RectJson(asked.places()[i]);
        lines.append(o);
    }
    return {{"item", result.item}, {"who", result.who}, {"moves", result.moves}, {"before", result.before.json()}, {"after", result.after.json()}, {"lines", lines},
            {"help", AffixLines::HelpFor(affixKey, "an affix").full()}};
}

void CurrencyPick::paintOnCard(const Paint& on, const QRectF& card, int slot) const
{
    auto& [p, c, t] = on;
    const Affixed& mon = this->mon(slot);
    PaintRarity(p, c, t, QRectF(card.right() - c.u(112), card.top() + c.u(37), c.u(98), c.u(19)), mon.rarity);
    const QRectF lines(card.left() + c.u(14), card.top() + c.u(66), card.width() - c.u(28), card.height() - c.u(74));
    Font(p, c, 11);
    const QString text = !able(slot) ? says(slot) : mon.affixes.empty() ? QString("No affixes yet") : mon.names().join(" · ");
    Text(p, lines, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, text, able(slot) ? t.textDim : t.text);
}

void CurrencyPick::paintTarget(const Paint& on, const QRectF& r, int slot, const QString& who) const
{
    auto& [p, c, t] = on;
    const Affixed& mon = this->mon(slot);
    MenuGadgets::Card(p, c, r, t);
    const qreal pad = c.u(14), w = r.width() - 2 * pad;
    Font(p, c, 16);
    Text(p, QRectF(r.left() + pad, r.top() + c.u(8), w - c.u(104), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, who, t.text);
    PaintRarity(p, c, t, QRectF(r.right() - pad - c.u(98), r.top() + c.u(11), c.u(98), c.u(20)), mon.rarity);
    Font(p, c, 12);
    // (all of the words: a long warning, or a phone's bigger text, moves the affixes down)
    const int wrapped = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
    const QString words = says(slot);
    const qreal wordsH = std::max(c.u(50), QFontMetricsF(p.font()).boundingRect(QRectF(0, 0, w, r.height()), wrapped, words).height());
    Text(p, QRectF(r.left() + pad, r.top() + c.u(40), w, wordsH), wrapped, words, able(slot) ? t.text : MenuStyle::Danger);
    // its affixes now, in two columns of four; one after the other where a name or a row has no room for that
    // (a phone's text has a smallest size: "..." after the last that fits, all of them are in the held affixes)
    Font(p, c, 10);
    const QFontMetricsF fm(p.font());
    QStringList names;
    for (const AffixLines::Line& affix : mon.affixes) names << affix.shown(affixKey.held).name;
    const int down = std::clamp(int(names.size()), 1, 4);
    const qreal top = r.top() + c.u(44) + wordsH, left = r.bottom() - c.u(6) - top;
    const qreal row = std::min(std::max(c.u(20), fm.height()), left / down), column = w / 2 - c.u(6);
    const bool columns = names.size() <= 8 && row >= fm.height() && std::all_of(names.begin(), names.end(), [&](const QString& name) { return fm.horizontalAdvance(name) <= column; });
    const QString joined = names.join(" · ");
    const qreal needs = columns ? row * down : names.isEmpty() ? 0 : fm.boundingRect(QRectF(0, 0, w, r.height()), wrapped, joined).height();
    seen = {slot, words, r.top() + c.u(40) + wordsH <= r.bottom(), needs <= left, c.screen.size().toSize()};
    if (!columns)
    {
        if (left > 0) Text(p, QRectF(r.left() + pad, top, w, left), wrapped, joined, t.textDim);
        return;
    }
    for (int i = 0; i < int(names.size()); i++)
        Text(p, QRectF(r.left() + pad + (i / 4) * (w / 2), top + (i % 4) * row, column, row), Qt::AlignLeft | Qt::AlignVCenter, names[i], t.textDim);
}

QString CurrencyPick::headline() const
{
    const JobWords* w = WordsOf(job);
    return w ? Said(job, w->done).replace("%who", result.who).replace("%r", AffixScreens::TierName(result.after.rarity)) : QString();
}

// ---- the new look: the words on its paper -----------------------------------------------------------
MonPaper CurrencyPick::target(int slot, const QString& who) const
{
    const Affixed& mon = this->mon(slot);
    QStringList names;
    for (const AffixLines::Line& l : mon.affixes) names << l.shown(affixKey.held).name;
    MonPaper paper{PaperPart::Who(who, RarityWord(mon.rarity)), PaperPart::Words(says(slot), able(slot) ? PaperPart::Tone::Plain : PaperPart::Tone::Alarm)};
    if (!names.isEmpty()) paper.push_back(PaperPart::Words(names.join(", "), PaperPart::Tone::Now));
    return paper;
}

// BEFORE: the affixes that are gone; AFTER: first the new ones, then those that are stronger or weaker, then the rest
MonPaper CurrencyPick::outcome(bool every) const
{
    using Tone = PaperPart::Tone;
    const bool risen = result.before.rarity != result.after.rarity;
    MonPaper paper{PaperPart::Who(result.who, RarityWord(risen ? result.before.rarity : result.after.rarity), risen ? RarityWord(result.after.rarity) : QString())};
    if (!result.moves.isEmpty()) paper.push_back(PaperPart::Words(result.moves));   // (as today's card, under its headline)
    MonPaper gone, parts[3];
    for (const AffixLines::Line& l : result.before.affixes)
        if (Changed(l, result.after) == Change::Whole) gone.push_back(PaperPart::Affix(l.shown(every || affixKey.held).name, Tone::Gone));
    if (result.before.affixes.empty()) gone.push_back(PaperPart::Words("No affixes"));
    if (!gone.empty())
    {
        paper.push_back(PaperPart::Section("BEFORE", Tone::Gone));
        paper.insert(paper.end(), gone.begin(), gone.end());
    }
    paper.push_back(PaperPart::Section("AFTER", Tone::Now));
    if (result.after.affixes.empty()) paper.push_back(PaperPart::Words("No affixes"));
    for (size_t i = 0; i < result.after.affixes.size(); i++)
    {
        const AffixLines::Line& l = result.after.affixes[i];
        const AffixLines::Shown& shown = l.shown(every || asked.numbers(int(i)));
        const Change change = Changed(l, result.before);
        PaperPart part = PaperPart::Affix(shown.name, l.prefix ? Tone::Prefix : Tone::Suffix);
        part.affix = int(i);
        if (change == Change::None) part.behind = "stays.";
        if (change == Change::Grade) part.behind = gradeOf(result.before.affixes, l.plain.name) < l.grade ? "is stronger." : "is weaker.";
        if (change != Change::None || shown.numbers) { part.subtitle = shown.subtitle; part.text = shown.text; part.split = shown.split; }
        parts[change == Change::Whole ? 0 : change == Change::Grade ? 1 : 2].push_back(part);
    }
    for (const MonPaper& some : parts) paper.insert(paper.end(), some.begin(), some.end());
    return paper;
}

void CurrencyPick::placeAffixes(const std::vector<std::pair<int, QRectF>>& at, bool fits)
{
    std::vector<QRectF> places(result.after.affixes.size());
    for (const auto& [affix, r] : at) if (affix >= 0 && affix < int(places.size())) places[affix] = r;
    asked.setPlaces(std::move(places));
    cut.assign(result.after.affixes.size(), !fits);
}

// A phone's words have a smallest size, so from four affixes on the card takes nearly the whole page
QRectF CurrencyPick::resultBox(const Canvas& c, const QRectF& usual, const QRectF& page) const
{
    return c.phone && result.after.affixes.size() >= 4 ? page.adjusted(c.u(20), c.u(12), -c.u(20), -c.u(12)) : usual;
}

QRectF CurrencyPick::paintResult(const Paint& on, const QRectF& box, bool keep) const
{
    QPainter& p = on.p;   // (plain names: the lambda below takes them)
    const Canvas& c = on.c;
    const Theme& t = on.t;
    MenuStyle::Panel(p, c, box, t);
    const qreal pad = c.u(22);
    // the headline
    const QRectF pic(box.left() + pad, box.top() + c.u(14), c.u(40), c.u(40));
    MenuIcons::Draw(p, pic, GameData::ItemIcon(result.item));
    const QString head = headline();
    // (what became of its moves under it, when something did)
    const QRectF said(pic.right() + c.u(12), pic.top() - c.u(2), box.right() - pic.right() - pad, pic.height() + c.u(6));
    const qreal headH = result.moves.isEmpty() ? said.height() : said.height() * 0.55;
    Font(p, c, 17);
    Text(p, QRectF(said.left(), said.top(), said.width(), headH), Qt::AlignLeft | Qt::AlignVCenter, head, t.title);
    Font(p, c, 13);
    Text(p, QRectF(said.left(), said.top() + headH, said.width(), said.height() - headH), Qt::AlignLeft | Qt::AlignVCenter, result.moves, t.text);

    const QRectF ok(box.right() - pad - c.u(140), box.bottom() - c.u(62), c.u(140), c.u(46));
    const qreal top = box.top() + c.u(66), bottom = ok.top() - c.u(10);
    const qreal split = box.left() + std::min(box.width() * 0.36, c.u(290));   // (BEFORE has only names: a wide card's room is NOW's)
    std::vector<QRectF> rows;   // the NOW side's
    std::vector<bool> tooLong;
    // one side: BEFORE / NOW, the rarity, an affix a row; `other` = the side it is compared with
    auto side = [&](const QRectF& r, const QString& title, const Affixed& mon, const Affixed& other, bool now) {
        MenuGadgets::Caption(p, c, QRectF(r.left(), r.top(), r.width() * 0.5, c.u(22)), t, title);
        PaintRarity(p, c, t, QRectF(r.right() - c.u(100), r.top() + c.u(1), c.u(96), c.u(20)), mon.rarity);
        const qreal first = r.top() + c.u(28);
        const int n = int(mon.affixes.size());
        if (n == 0)
        {
            Font(p, c, 13);
            Text(p, QRectF(r.left(), first, r.width(), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, "No affixes", t.textDim);
            return;
        }
        // (many on the NOW side: two columns, so there's room for what one does)
        const int columns = now && n > 4 ? 2 : 1, down = (n + columns - 1) / columns;
        const qreal gap = c.u(14), width = (r.width() - (columns - 1) * gap) / columns, row = std::min(c.u(c.phone ? 96 : columns > 1 ? 72 : 56), (r.bottom() - first) / down);
        for (int i = 0; i < n; i++)
        {
            const QRectF cell(r.left() + i % columns * (width + gap), first + i / columns * row, width, row);
            const AffixLines::Shown& affix = mon.affixes[i].shown(now ? asked.numbers(i) : affixKey.held);
            const Change change = Changed(mon.affixes[i], other);
            // (one that was there before and is stronger or weaker now says so on the NOW side)
            const bool marked = change == Change::Whole || (now && change == Change::Grade);
            const bool stronger = marked && change == Change::Grade && gradeOf(other.affixes, mon.affixes[i].plain.name) < mon.affixes[i].grade;
            const qreal mark = c.u(change == Change::Grade ? 76 : 46);
            // what a new affix does, or the one asked about, while the rows are tall enough for it
            const bool texts = now && row >= c.u(26) && (marked || affix.numbers);
            if (now) rows.push_back(cell);
            Font(p, c, 13);
            const QRectF name(cell.left(), cell.top(), cell.width() - (marked ? mark + c.u(6) : 0), now && row >= c.u(26) ? std::min(row * 0.6, c.u(24)) : std::min(row, c.u(24)));
            Text(p, name, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(affix.name, Qt::ElideRight, int(name.width())),
                 marked && now ? Duo::Green : marked ? t.textDim : t.text);
            if (marked)
            {
                const QColor ink = now && (change == Change::Whole || stronger) ? Duo::Green : MenuStyle::Danger;
                QColor fill = ink;
                fill.setAlphaF(0.18);
                MenuGadgets::Chip(p, c, QRectF(cell.right() - mark, name.center().y() - c.u(9), mark, c.u(18)),
                                  change == Change::Grade ? (stronger ? "STRONGER" : "WEAKER") : now ? "NEW" : "GONE", fill, ink);
            }
            if (!now) continue;
            const QRectF room(cell.left(), name.bottom(), cell.width(), cell.bottom() - name.bottom());
            auto textOf = [](const AffixLines::Shown& a) { return a.split.isEmpty() ? a.text : QString("%1 (%2)").arg(a.text, a.split); };
            // the font for `words`, smaller until they fit; false: they don't, even so
            auto fit = [&](const QString& words) {
                auto high = [&] { return p.fontMetrics().boundingRect(room.toRect(), Qt::TextWordWrap, words).height() > room.height(); };
                qreal size = 10;
                for (Font(p, c, size); size > 7.5 && high(); Font(p, c, size)) size -= 0.5;
                return !high();
            };
            // its words as they go under the name, and a subtitle that has to go beside it (AffixRoom.h)
            struct Laid { AffixLines::Shown under; QString beside; bool fits; };
            const qreal space = c.u(8);
            auto lay = [&](const AffixLines::Shown& a, const AffixRoom& as) {
                Laid laid{{a.name, textOf(a), {}, a.numbers, a.subtitle}, {}, false};
                if (as.beside && !a.subtitle.isEmpty())
                {
                    Font(p, c, 13);
                    // (with its grade or without: it doesn't come and go with the numbers)
                    const qreal longest = std::max(p.fontMetrics().horizontalAdvance(mon.affixes[i].shown(false).name), p.fontMetrics().horizontalAdvance(mon.affixes[i].shown(true).name));
                    Font(p, c, 10);
                    if (longest + space + p.fontMetrics().horizontalAdvance(a.subtitle) <= name.width()) laid.beside = a.subtitle;
                    laid.under.subtitle.clear();
                }
                if (as.unbroken) laid.under.text.replace('\n', ' ');
                laid.fits = fit(laid.under.subtitle.isEmpty() ? laid.under.text : laid.under.subtitle + '\n' + laid.under.text);
                return laid;
            };
            // (the painter's font is then the one it was laid in)
            auto laidOf = [&](const AffixLines::Shown& a) {
                const Laid laid = lay(a, {});
                return AffixRoom::CanGive(a.subtitle, a.text) ? AffixRoom::GiveWay(laid, [&](const AffixRoom& step) { return lay(a, step); }) : laid;
            };
            if (keep) tooLong.push_back(!laidOf(mon.affixes[i].shown(false)).fits || !laidOf(mon.affixes[i].shown(true)).fits);
            if (!texts) continue;
            const Laid laid = laidOf(affix);
            if (!laid.beside.isEmpty())
            {
                p.save();
                Font(p, c, 13);
                const qreal after = p.fontMetrics().horizontalAdvance(affix.name) + space;
                Font(p, c, 10);
                Text(p, name.adjusted(after, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, laid.beside, t.textDim);
                p.restore();
            }
            const auto high = [&](const QString& words) { return p.fontMetrics().boundingRect(room.toRect(), Qt::TextWordWrap, words).height(); };
            AffixLines::PaintWords(room, laid.under, high, [&](const QRectF& at, const QString& words, bool quiet) {
                Text(p, at, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, words, quiet || affix.subtitle.isEmpty() ? t.textDim : t.text);
            });
        }
    };
    if (!result.after.affixes.empty())
        MenuAffixes::Help(p, c, QRectF(box.left() + pad, ok.top(), ok.left() - box.left() - 2 * pad, ok.height()), t, false, affixKey, "an affix");
    side(QRectF(box.left() + pad, top, split - box.left() - pad - c.u(14), bottom - top), "BEFORE", result.before, result.after, false);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.drawLine(QPointF(split, top), QPointF(split, bottom));
    side(QRectF(split + c.u(16), top, box.right() - pad - split - c.u(16), bottom - top), "NOW", result.after, result.before, true);
    if (keep) { asked.setPlaces(std::move(rows)); cut = std::move(tooLong); }
    MenuGadgets::Button(p, c, ok, t, "OK", true, true);
    return ok;
}
