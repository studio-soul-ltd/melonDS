/*
    Duotone: the currency screen (GPL-3.0, same as melonDS). CurrencyPage.h.
*/
#include "CurrencyPage.h"

#include <QJsonArray>
#include <algorithm>
#include <cstdlib>

#include "GameData.h"
#include "MenuGadgets.h"
#include "duo_engine.h"

using namespace melonDS;

namespace
{
// The words (DRAFT: Playwright's to settle)
const char* const NoneLeft = "You have none.";
const char* const Sure = "All of %1's affixes are rolled again. Are you sure?";
const char* const Another = " Press A to use another.";
const char* const NotDone = "The game didn't take that (reason %1). Nothing was used.";

// The slots' rows, as they stand on the page, left to right
const std::vector<std::vector<int>>& Rows()
{
    static const std::vector<std::vector<int>> rows = {
        {DUO_CURRENCY_STEP_TRAINED, DUO_CURRENCY_STEP_GIFTED, DUO_CURRENCY_STEP_CHAMPION, DUO_CURRENCY_STEP_LEGENDARY, DUO_CURRENCY_CHANCE},
        {DUO_CURRENCY_REROLL_ONE, DUO_CURRENCY_REROLL_ALL, DUO_CURRENCY_ADD_ONE, DUO_CURRENCY_REMOVE_ONE},
        {DUO_CURRENCY_RAISE_GRADE, DUO_CURRENCY_PUT_TIME, DUO_CURRENCY_PUT_SPACE},
    };
    return rows;
}

QString Roman(int n)
{
    static const char* const roman[] = {"", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X"};
    return n > 0 && n <= 10 ? QString(roman[n]) : QString::number(n);
}
}  // namespace

int CurrencyPage::ItemOf(int job)
{
    static const std::array<int, Jobs> items = [] {
        std::array<int, Jobs> found{};
        for (int item = 1; item < 1000; item++)
        {
            const int j = duo_currency_job(u16(item));
            if (j >= 1 && j <= Jobs && !found[j - 1]) found[j - 1] = item;
        }
        return found;
    }();
    return job >= 1 && job <= Jobs ? items[job - 1] : 0;
}

void CurrencyPage::open(int partySlot, int item)
{
    slot = partySlot;
    job = item ? duo_currency_job(u16(item)) : 0;
    asking = yes = sent = marked = false;
    message.clear();
    before.clear();
    mons.clear();   // (until the next read)
    drawn.clear();
    counts = {};
}

void CurrencyPage::read(const MonUse::Source& s, const Counts& held)
{
    if (!up()) return;
    mons = s.mons;
    counts = held;
    noAffixes = !s.affixesOn;
    MonUse::Source one = s;
    for (int j = 1; j <= Jobs; j++)
    {
        one.item = ItemOf(j);
        rules[j - 1].read(one);
    }
    if (job < 1)   // (opened from the Pokemon menu: the first item held, as the slots stand)
    {
        for (const auto& row : Rows())
            for (int j : row) if (job < 1 && counts[j - 1]) job = j;
        if (job < 1) job = Rows()[0][0];
    }
}

void CurrencyPage::quiet()
{
    message.clear();
    asking = false;
}

void CurrencyPage::pick(int to)
{
    if (to < 1 || to > Jobs) return;
    quiet();
    job = to;
}

void CurrencyPage::flip(int step)
{
    const int n = int(mons.size());
    for (int i = 1; i < n; i++)
    {
        const int to = ((slot + step * i) % n + n) % n;
        if (!held(to) || mons[to].egg) continue;   // (an Egg takes nothing)
        quiet();
        marked = false;
        slot = to;
        return;
    }
}

std::optional<MonUse::Command> CurrencyPage::use(const QString& name)
{
    quiet();
    if (!counts[job - 1]) { message = NoneLeft; return std::nullopt; }
    QString why;
    const std::optional<MonUse::Command> send = rules[job - 1].use(slot, name, why);
    if (!send) { message = why; return std::nullopt; }
    before = AffixRead::Of(mons[slot]);
    marked = false;
    sent = true;
    return send;
}

// A on the picked slot
std::optional<MonUse::Command> CurrencyPage::act(bool calm, const QString& name)
{
    if (sent || !held(slot) || !calm) return std::nullopt;
    if (job == DUO_CURRENCY_REROLL_ALL && counts[job - 1] && rules[job - 1].able(slot))
    {
        quiet();
        asking = true;
        yes = false;   // (A pressed over and over answers No)
        return std::nullopt;
    }
    return use(name);
}

std::optional<MonUse::Command> CurrencyPage::pad(const MenuPad& p, bool calm, const QString& name)
{
    if (asking)
    {
        if (p.dx) yes = p.dx < 0;
        else if (p.a && calm)
        {
            if (yes) return use(name);
            asking = false;
        }
        return std::nullopt;
    }
    if (p.l || p.r) { flip(p.l ? -1 : 1); return std::nullopt; }
    if (p.dx || p.dy)
    {
        const auto& rows = Rows();
        for (int row = 0; row < int(rows.size()); row++)
        {
            const auto at = std::find(rows[row].begin(), rows[row].end(), job);
            if (at == rows[row].end()) continue;
            if (p.dx)
            {
                const int to = std::clamp(int(at - rows[row].begin()) + p.dx, 0, int(rows[row].size()) - 1);
                pick(rows[row][to]);
            }
            else if (row + p.dy >= 0 && row + p.dy < int(rows.size()))
            {
                const int x = CurrencyPageLook::SlotAt(job).x();
                const auto nearer = [&](int a, int b) { return std::abs(CurrencyPageLook::SlotAt(a).x() - x) < std::abs(CurrencyPageLook::SlotAt(b).x() - x); };
                pick(*std::min_element(rows[row + p.dy].begin(), rows[row + p.dy].end(), nearer));
            }
            break;
        }
        return std::nullopt;
    }
    if (p.a) return act(calm, name);
    return std::nullopt;
}

std::optional<MonUse::Command> CurrencyPage::press(const QString& key, bool calm, const QString& name)
{
    if (asking)
    {
        if (key == "yes" && calm) return use(name);
        if (key == "no") asking = false;
        return std::nullopt;
    }
    if (key == "prev" || key == "next") { flip(key == "prev" ? -1 : 1); return std::nullopt; }
    if (!key.startsWith("job:")) return std::nullopt;
    const int to = key.mid(4).toInt();
    if (to == job) return act(calm, name);   // (the picked slot again: use it)
    pick(to);
    return std::nullopt;
}

bool CurrencyPage::back()
{
    if (!asking) return false;
    asking = false;
    return true;
}

void CurrencyPage::used()
{
    if (!sent) return;
    sent = false;
    marked = true;
    rules[job - 1].used(slot);
    QStringList said{rules[job - 1].headline()};
    if (!rules[job - 1].moved().isEmpty()) said << rules[job - 1].moved();
    message = said.join(" ");
    if (counts[job - 1] > 0) message += Another;   // (the counts are the read's after the use)
}

void CurrencyPage::refused(int why)
{
    sent = false;
    message = QString(NotDone).arg(why);
}

QString CurrencyPage::says() const
{
    if (!held(slot) || job < 1) return {};
    if (asking) return QString(Sure).arg(who);
    if (!message.isEmpty()) return message;
    if (!counts[job - 1]) return NoneLeft;
    return rules[job - 1].says(slot);
}

QString CurrencyPage::keyAt(QPointF from, QPointF to) const
{
    for (const Control& k : drawn)
        if (k.at.contains(from) && k.at.contains(to)) return k.key;
    return {};
}

CurrencyPageView CurrencyPage::view(const QString& name, bool numbers, const u8* rom, u32 romLen)
{
    CurrencyPageView v;
    who = name;
    if (!held(slot) || job < 1) return v;
    const DuoMon& mon = mons[slot];
    v.read = true;
    v.figure = sprite.now(rom, romLen, mon);
    v.name = name;
    v.gender = mon.gender;
    v.level = mon.level;
    v.rarity = noAffixes ? -1 : mon.rarity;
    v.job = job;
    v.item = GameData::ItemName(ItemOf(job));
    for (int j = 1; j <= Jobs; j++)
        v.held[j - 1] = {GameData::ItemIcon(ItemOf(j)), counts[j - 1], counts[j - 1] > 0 && rules[j - 1].able(slot)};
    int prefixes = 0, suffixes = 0;
    for (const AffixLines::Line& line : AffixRead::Of(mon))
    {
        if (noAffixes) break;
        int& at = line.prefix ? prefixes : suffixes;
        if (at >= CurrencyPageView::Side) continue;
        const AffixLines::Shown& shown = line.shown(numbers);
        CurrencyPageView::Affix& out = (line.prefix ? v.prefixes : v.suffixes)[at++];
        out.filled = true;
        out.name = line.plain.name;
        out.subtitle = shown.subtitle;
        out.text = shown.split.isEmpty() ? shown.text : QString("%1 (%2)").arg(shown.text, shown.split);
        if (line.grades > 1) out.grade = Roman(line.grade);
        out.changed = marked && std::none_of(before.begin(), before.end(), [&](const AffixLines::Line& was) {
            return was.plain.name == line.plain.name && was.grade == line.grade;
        });
    }
    v.count = prefixes + suffixes;
    v.asking = asking;
    v.yes = yes;
    v.said = says();
    return v;
}

void CurrencyPage::drew(const UiTargets& targets)
{
    drawn.clear();
    const auto add = [&](const QString& key) {
        if (const QRectF at = targets.rect(CurrencyPageLook::Target + key); !at.isEmpty()) drawn.push_back({key, at});
    };
    if (asking) { add("yes"); add("no"); return; }
    add("prev");
    add("next");
    for (int j = 1; j <= Jobs; j++) add(QString("job:%1").arg(j));
}

QJsonObject CurrencyPage::json() const
{
    QJsonArray items, controls;
    for (int j = 1; j <= Jobs; j++)
        items.append(QJsonObject{{"job", j}, {"item", ItemOf(j)}, {"count", counts[j - 1]}, {"able", counts[j - 1] > 0 && rules[j - 1].able(slot)}});
    for (const Control& k : drawn) controls.append(QJsonObject{{"key", k.key}, {"rect", MenuGadgets::RectJson(k.at)}});
    QStringList names;
    if (held(slot)) for (const AffixLines::Line& line : AffixRead::Of(mons[slot])) names << line.plain.name;
    return {{"slot", slot}, {"job", job}, {"asking", asking}, {"yes", yes}, {"sent", sent}, {"says", says()}, {"items", items},
            {"rarity", held(slot) ? mons[slot].rarity : -1}, {"affixes", names.join(" | ")}, {"controls", controls}};
}
