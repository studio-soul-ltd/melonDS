/*
    Duotone: what the summary says in the new look, and where it was drawn (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md "The Summary". The members are declared in AffixScreens.h; the data, the input and
    the state are both looks', the paint is SummaryLook.h's.
*/
#include "SummaryLook.h"

#include <algorithm>
#include <cmath>

#include "AffixScreens.h"
#include "AffixStats.h"
#include "EvPage.h"
#include "GameData.h"
#include "SpriteCredits.h"
#include "SummaryToday.h"
#include "TouchControls.h"

using namespace melonDS;
using SummaryToday::Natures;
using SummaryToday::ShowOrder;

namespace
{
constexpr int HopHigh = 9;                 // the figure's hop, its own pixels
constexpr qint64 NoteMs = 2500;
const QString Slash = QStringLiteral(" / ");
}

void AffixScreens::readLook()
{
    const Mon& m = summary.mon;
    // (an Egg can learn nothing yet: the list of the one before it goes)
    const std::array<int, 7> of = m.egg ? std::array<int, 7>{} : std::array<int, 7>{m.species, m.form, m.level, m.moves[0], m.moves[1], m.moves[2], m.moves[3]};
    if (of == learnsOf) return;
    learnsOf = of;
    learns = learnsOfMon(m);
    ver++;
}

// ---- CHANGE, by the EVs -------------------------------------------------------------------------------
namespace
{
// (DRAFT: Playwright's to settle; an Egg's and a place's are the Stats page's own)
const char* const InThePc = "Take it out of the PC first.";
const char* const NotFromParty = "Open it from your party to change this.";
}

// (somebody else's Pokemon has none)
bool AffixScreens::hasEvsButton() const { return look && summaryShown() && tabNow() == TabInfo && summaryMode() == 0 && (summary.mon.boxForm || ownParty); }

QString AffixScreens::whyNoStats() const
{
    const Mon& m = summary.mon;
    if (trip.leaving()) return {};   // (as it was: the party doesn't wait behind it any more)
    const QString why = EvPage::WhyNot(m.egg, true);
    if (!why.isEmpty()) return why;
    return m.boxForm ? InThePc : !trip.door().open ? NotFromParty : EvPage::WhyNot(false, trip.door().mayChange);
}

void AffixScreens::toStats()
{
    ver++;
    const QString why = whyNoStats();
    noteIsWhy = !why.isEmpty();
    if (noteIsWhy)
    {
        note = why;
        noteAt = clock.elapsed();
        return;
    }
    noteAt = -1;
    moveMode = markMode = false;
    placeKept = scroll.at();
    trip.go(summary.pos);
    if (trip.over()) steps = {};   // (another Pokemon or back, still asked for: not behind the Stats page; its key is let go now)
    else steps.leave();
}

std::vector<MoveRow> AffixScreens::learnsOfMon(const Mon& m) const
{
    std::vector<MoveRow> learns = learnable && !m.egg ? learnable(m.species, m.form, m.level) : std::vector<MoveRow>{};
    learns.erase(std::remove_if(learns.begin(), learns.end(), [&](const MoveRow& row) { return std::find(m.moves, m.moves + 4, row.move) != m.moves + 4; }), learns.end());
    return learns;
}

QString AffixScreens::noteNow() const { return noteAt >= 0 && clock.elapsed() - noteAt < NoteMs ? note : QString(); }

void AffixScreens::viewColumn(SummaryView& v, const Mon& m) const
{
    const Turn turn = turnNow();
    const PokeSprite::Anim& side = turn.back && back.ok ? back : front;
    if (spriteOk && side.ok && !side.frames.empty())
    {
        v.figure.picture = side.frames[std::clamp(side.frameAt(spriteStep()), 0, int(side.frames.size()) - 1)];
        v.figure.at = side.box.topLeft();
        v.figure.room = back.ok ? front.box.united(back.box) : front.box;
    }
    else v.figure = MonFigure::Of(GameData::MonIcon(m.species));   // (no ROM to read it from yet)
    v.figure.wide = turn.wide;
    v.figure.high = turn.high;
    v.figure.hop = qRound(turn.up * HopHigh);

    v.plate.ball = GameData::BallIcon(m.ball);
    v.plate.name = m.nicknamed ? m.nickname : speciesName(m.species);
    v.plate.gender = m.gender;
    v.plate.shiny = m.shiny && !m.egg;
    v.plate.species = speciesName(m.species);
    if (!m.prefixes.empty()) v.plate.before = affixName(m, m.prefixes.front());
    if (!m.suffixes.empty()) v.plate.behind = affixName(m, m.suffixes.front());
    v.plate.level = m.level;
    v.plate.rarity = affixesOn ? m.rarity : -1;

    v.strips.ability = GameData::AbilityName(m.ability);
    if (m.ability > 0 && m.ability < int(abilityText.size())) v.strips.abilityWords = abilityText[m.ability].simplified();
    if (m.item)
    {
        v.strips.item = GameData::ItemName(m.item);
        v.strips.itemPicture = GameData::ItemIcon(m.item);
        v.strips.itemWords = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, m.item).simplified();
    }
    if (m.boxForm || summary.count <= 0) v.place = QString("In the PC, place %1").arg(summary.pos + 1);
    v.shown = summary.pos;
    v.count = summary.count;
    for (int i = 0; i < int(v.party.size()) && i < summary.count && i < int(summary.strip.size()); i++)
    {
        const int species = summary.strip[i];
        v.party[i] = {true, species < 0, species > 0 ? GameData::MonIcon(species) : QImage()};
    }
    const SpriteCredits::Card made = SpriteCredits::CardFor(m.species, m.form, turn.back, m.shiny, m.egg);
    v.credit = made.ours ? made.lines.join(". ") + "." : QString("Sprite and animation: the original game.");
}

void AffixScreens::viewInfo(SummaryView& v, const Mon& m) const
{
    using Fact = SummaryView::Fact;
    v.facts.push_back({"Dex No.", QString::number(m.species).rightJustified(3, '0')});
    Fact types{"Type"};
    if (DuoSpeciesFacts facts; duo_data_species(u16(m.species), &facts))
    {
        types.signs[0] = GameData::TypeIcon(facts.types[0]);
        if (facts.types[1] != facts.types[0]) types.signs[1] = GameData::TypeIcon(facts.types[1]);
    }
    v.facts.push_back(types);
    v.facts.push_back({"OT", m.ot.isEmpty() ? QString("?") : m.ot, m.otFemale ? UiInks::Red : UiInks::Name});
    v.facts.push_back({"ID No.", QString("%1").arg(m.tid, 5, 10, QChar('0'))});
    v.facts.push_back(MonTables::NatureFact(m.nature));
    const auto date = [&](const int d[3]) { const QString s = dateText(d); return s.isEmpty() ? QString("-") : s; };
    if (m.eggPlace)
    {
        v.facts.push_back({"Hatched in", placeName(m.metPlace), UiInks::Name});
        v.facts.push_back({"Hatched on", date(m.metDate)});
        v.facts.push_back({"Egg from", placeName(m.eggPlace), UiInks::Name, dateText(m.eggDate)});
    }
    else
    {
        v.facts.push_back({"Met in", m.metPlace ? placeName(m.metPlace) : QString("-"), UiInks::Name});
        v.facts.push_back({"Met on", date(m.metDate)});
        v.facts.push_back({"Met at", QString("Lv. %1").arg(m.metLevel), UiInks::Soft, m.fateful ? QString("a fateful encounter") : QString()});
    }
    v.facts.push_back({"Trait", characteristic(m)});
    const int strain = m.pokerus >> 4, days = m.pokerus & 15;
    v.facts.push_back({QStringLiteral("Pokérus"), !strain ? QString("None") : days ? QString("Infected") : QString("Cured"), !strain ? UiInks::Soft : days ? UiInks::Red : UiInks::Green});

    if (const Cap cap = capOf(m); cap.level)
    {
        v.cap = cap.reached ? QString("Capped") : QString("Cap Lv. %1").arg(cap.level);
        v.until = cap.until;
        v.full = cap.reached;
    }
    v.exp.push_back({"Exp. Points", QString::number(m.exp), UiInks::Soft, m.banked ? QString("+%1 banked").arg(m.banked) : QString()});
    QString next = v.full ? QString("held at the cap") : QString("-");
    v.expNow = v.expMost = 1;
    if (!v.full && m.level < 100)
    {
        const u32 from = duo_data_level_exp(u16(m.species), u8(m.level)), to = duo_data_level_exp(u16(m.species), u8(m.level + 1));
        next = QString::number(to - std::min(m.exp, to));
        if (to > from)
        {
            v.expMost = int(to - from);
            v.expNow = int(std::min(m.exp, to) - std::min(m.exp, from));
        }
    }
    v.exp.push_back({"To Next Lv.", next});

    const AffixStats with = AffixStats::Of(m.record, affixesOn);   // (the battle's numbers)
    int evs = 0;
    QStringList ivs;
    for (int i = 0; i < 6; i++)
    {
        const int stat = ShowOrder[i];
        SummaryView::Stat& s = v.stats[i];
        s.name = SummaryToday::StatShort[stat];
        s.value = stat == 0 ? QString::number(m.hp) + Slash + QString::number(m.stats[0]) : QString::number(with.shown[stat]);
        s.why = with.line(stat);
        s.nature = MonTables::NatureMoves(m.nature, stat);
        s.evs = m.evs[stat];
        evs += m.evs[stat];
        ivs << QString::number(m.ivs[stat]);
    }
    v.hp = m.hp;
    v.maxHp = m.stats[0];
    v.evs = QString::number(evs) + Slash + QString::number(duo_ev_total_max());
    v.ivs = std::all_of(m.ivs, m.ivs + 6, [](int iv) { return iv == 31; }) ? QString("31 in every stat") : ivs.join(' ');
    v.markings = m.markings;
    v.mark = markMode ? markFocus : -1;
    v.ribbons = m.ribbons;
    v.evsChange = !hasEvsButton() ? SummaryView::Evs::None : !whyNoStats().isEmpty() ? SummaryView::Evs::Shut
                  : trip.leaving() || (touch.on && touch.kind == 4) ? SummaryView::Evs::Pressed : SummaryView::Evs::Open;
    if (noteIsWhy) v.said = noteNow();
}

void AffixScreens::viewMoves(SummaryView& v, const Mon& m, const std::vector<MoveRow>& learns, int moveFocus) const
{
    // while one is dragged the two are shown traded already
    int order[4] = {0, 1, 2, 3};
    const bool touched = touch.on && touch.kind == 1, dragging = touched && touch.dragging && touch.over >= 0 && touch.over != touch.index;
    if (dragging) std::swap(order[touch.index], order[touch.over]);
    v.move = std::clamp(touched ? (touch.over >= 0 ? touch.over : touch.index) : moveFocus, 0, 3);
    const auto named = [](int move) { const QString name = GameData::MoveName(move); return name.isEmpty() ? QString("?") : name; };
    for (int i = 0; i < 4; i++)
    {
        const int from = order[i], move = m.moves[from];
        if (!move) continue;
        GameData::MoveInfo info;
        GameData::Move(move, info);
        v.moves[i] = {true, grab == from || (dragging && from == touch.index), named(move), QString("%1/%2").arg(m.pp[from]).arg(info.pp * (5 + m.ppUps[from]) / 5), GameData::TypeIcon(info.type)};
    }
    if (const int move = m.moves[order[v.move]])
    {
        GameData::MoveInfo info;
        GameData::Move(move, info);
        const auto number = [](int n, bool known) { return known ? QString::number(n) : QString("-"); };
        v.facing.name = named(move);
        v.facing.category = GameData::CategoryIcon(info.category);
        v.facing.power = number(info.power, info.power > 1);
        v.facing.accuracy = number(info.accuracy, info.accuracy > 0 && info.accuracy <= 100);
        v.facing.priority = info.priority > 0 ? QString("+%1").arg(info.priority) : QString::number(info.priority);
        v.facing.target = SummaryToday::Capital(SummaryToday::TargetWords(info.target));
        v.facing.words = info.description.simplified();
    }
    const int all = int(learns.size()), rows = all > SummaryLook::Learns ? SummaryLook::Learns - 1 : all;
    for (int i = 0; i < rows; i++)
    {
        GameData::MoveInfo info;
        GameData::Move(learns[i].move, info);
        v.learns.push_back({named(learns[i].move), learns[i].level > 0 ? QString("Lv. %1").arg(learns[i].level) : QString("evolving"), GameData::TypeIcon(info.type)});
    }
    v.learnsMore = all - rows;
    if (!extrasOn()) return;
    v.change = !m.boxForm;
    if (const QString now = noteNow(); !now.isEmpty()) v.said = now;
    else if (grab >= 0) v.said = QString("Now pick where %1 goes.").arg(named(m.moves[grab]));
    else v.said = moveMode ? QString("Pick a move up to swap it.") : QString("Tap a move for its details, again to pick it up. Or drag it onto another.");
}

void AffixScreens::viewAffixes(SummaryView& v, const std::vector<AffixLines::Line>& lines, const AffixLines::Asked& asked)
{
    for (size_t i = 0; i < lines.size(); i++)
    {
        const AffixLines::Shown& now = lines[i].shown(asked.numbers(int(i)));
        v.affixes.push_back({lines[i].prefix, now.name, lines[i].weight, now.text, now.split, lines[i].plain.text, lines[i].numbered.text, lines[i].numbered.split, now.subtitle});
    }
}

SummaryView AffixScreens::view(bool buttons) const
{
    SummaryView v;
    viewColumn(v, summary.mon);
    v.buttons = buttons;
    constexpr u32 Keys[] = {SummarySteps::Up, SummarySteps::Down, SummarySteps::B};
    for (int i = 0; i < 3; i++)
        if (steps.pressing() == Keys[i]) v.held = i;
    const int now = tabNow();
    v.tab = now == TabMoves ? SummaryView::Tab::Moves : now == TabAffixes ? SummaryView::Tab::Affixes : SummaryView::Tab::Info;
    if (now == TabMoves) { viewMoves(v, summary.mon, learns, moveFocus); return v; }   // (its white box has the note)
    v.foot = noteNow();
    v.done = !v.foot.isEmpty();
    if (now != TabAffixes) { viewInfo(v, summary.mon); return v; }
    viewAffixes(v, affixLines.of(summary.mon.record), asked);
    // (a computer's key for the numbers is among the prompts; a finger, or no key, is told here)
    const KeyBindings::Hint key = controlHint ? controlHint(KeyBindings::Buttons + HK_AffixNumbers) : KeyBindings::Hint();
    if (!v.done && !v.affixes.empty() && UiPrompts([&](int) { return key; }, {{{0}, "NUMBERS"}}).empty()) v.foot = AffixLines::HelpFor(affixKey, "an affix").full();
    return v;
}

// (the figure, the affixes and the prompts are the caller's; nothing of it can be changed)
SummaryView AffixScreens::viewOf(const DuoMon& record, int moveFocus) const
{
    SummaryView v;
    Mon m;
    if (!fill(record, false, m)) return v;
    viewColumn(v, m);
    v.figure = {};
    v.party = {};
    v.shown = v.count = 0;
    v.place.clear();
    viewInfo(v, m);
    v.mark = -1;
    viewMoves(v, m, learnsOfMon(m), moveFocus);
    v.change = false;
    v.said.clear();
    return v;
}

// The most needed first: the last ones go where there is little room
std::vector<UiPrompt> AffixScreens::prompts() const
{
    using namespace UiButton;
    const int now = tabNow();
    if (now == TabMoves && moveMode)
        return grab >= 0 ? std::vector<UiPrompt>{{{A}, "SWAP"}, {{B}, "CANCEL"}, {{Up, Down}, "CHOOSE"}} : std::vector<UiPrompt>{{{A}, "PICK UP"}, {{B}, "DONE"}, {{Up, Down}, "CHOOSE"}};
    if (now == TabInfo && markMode) return {{{A}, "MARK"}, {{B}, "DONE"}, {{Left, Right}, "CHOOSE"}};
    std::vector<UiPrompt> tips;
    if (extrasOn() && now == TabMoves) tips.push_back({{A}, "REORDER"});
    if (extrasOn() && now == TabInfo) tips.push_back({{A}, "MARKINGS"});
    if (hasEvsButton()) tips.push_back({{Y}, "CHANGE EVS"});
    tips.push_back({{L, R}, "TABS"});
    tips.push_back({{B}, "BACK"});
    if (now == TabAffixes && summary.mon.rarity) tips.push_back({{KeyBindings::Buttons + HK_AffixNumbers}, "HOLD FOR NUMBERS"});
    if (!hasEvsButton()) tips.push_back({{Y}, "TURN IT ROUND"});
    return tips;
}

void AffixScreens::paintLook(QPainter& p, qreal winW, qreal winH, bool keepRects)
{
    // all of the window: the game's own summary is behind it
    const QRectF window(0, 0, winW, winH);
    if (Phone() && keepRects)
    {
        UiPage page(p, UiRoom::Phone(TouchControls::ContentArea(int(winW), int(winH)), UiPage::Low), *look, rosa, targets, keepRects);
        scrollView = SummaryLook::PaintPhone(p, page, *look, rosa, view(true), scroll, scrollSign, clock.elapsed(), keepRects);
        return keepPlaces(window);
    }
    const bool buttons = keepRects && !bottomArea.isEmpty();
    UiPage page(p, window, *look, rosa, targets, keepRects);
    const auto hint = [&](int action) { return controlHint ? controlHint(action) : KeyBindings::Hint(); };
    SummaryLook::Paint(page, *look, rosa, view(buttons), UiPrompts(hint, prompts()));
    if (keepRects) keepPlaces(window);
}

// Where today's page keeps its own, from what the look drew: the input is the same for both
void AffixScreens::keepPlaces(const QRectF& window)
{
    const auto at = [&](const QString& name) { return targets.rect("summary." + name); };
    drawnArea = window;
    tabRects[TabInfo] = at("tab.info");
    tabRects[TabStats] = QRectF();
    tabRects[TabMoves] = at("tab.moves");
    tabRects[TabAffixes] = at("tab.affixes");
    cardRect = at("card");
    spriteRect = at("figure");
    detailRect = at("words");
    changeButton = at("change");
    evsButton = at("evs");
    swapButton = tipRect = QRectF();
    phoneButtons[0] = at("up");
    phoneButtons[1] = at("down");
    phoneButtons[2] = at("back");
    for (int i = 0; i < 4; i++) moveRects[i] = at(QString("move.%1").arg(i));
    for (int i = 0; i < 6; i++)
    {
        markRects[i] = at(QString("mark.%1").arg(i));
        stripRects[i] = at(QString("party.%1").arg(i));
    }
    for (TypeHit& type : typeRects) type = TypeHit();   // (the look's signs have their words on them)
    inkRects.clear();
    affixCardsInk.clear();
    std::vector<QRectF> affixes;
    // (on a phone the first ones may have scrolled away: each keeps its number)
    for (size_t i = 0; i < summary.mon.prefixes.size() + summary.mon.suffixes.size(); i++) affixes.push_back(at(QString("affix.%1").arg(i)));
    while (!affixes.empty() && affixes.back().isEmpty()) affixes.pop_back();
    asked.setPlaces(std::move(affixes));
}

// ---- a phone's page, which scrolls ------------------------------------------------------------------
// The computer's has all of it at once and nothing here changes it

bool AffixScreens::scrolls() const { return look && Phone() && summaryShown() && scroll.scrolls(); }

void AffixScreens::showPart()
{
    if (!scrolls()) return;
    const int now = tabNow();
    if (now == TabInfo) scroll.go(markMode ? scroll.end() : 0);
    if (now == TabMoves && moveMode) scroll.go(SummaryLook::MoveTop(moveFocus));
    ver++;
}

// A: the Affixes tab's end, and its top again (a player with the D-pad alone reads it all)
bool AffixScreens::otherEnd()
{
    if (!scrolls()) return false;
    scroll.go(scroll.at() * 2 < scroll.end() ? scroll.end() : 0);
    ver++;
    return true;
}

bool AffixScreens::scrollStick(float y)
{
    if (trip.moves()) return true;
    if (!scrolls()) return false;
    if (scroll.stick(y, clock.elapsed())) ver++;
    return true;
}

// The finger began to scroll: it doesn't press anything any more
void AffixScreens::dropTouch()
{
    touch = Touch();
    asked.release(true, AffixLines::NowMs());
    flipOnLift = false;
    ver++;
}

void AffixScreens::newPage()
{
    scroll.reset();
    scrollSign.opened();
}

QPointF AffixScreens::felt(QPointF at) const
{
    const QRectF r = targets.rect(targets.at(at));
    if (r.isEmpty() || r.contains(at)) return at;
    return {std::clamp(at.x(), r.left() + 1, r.right() - 1), std::clamp(at.y(), r.top() + 1, r.bottom() - 1)};
}
