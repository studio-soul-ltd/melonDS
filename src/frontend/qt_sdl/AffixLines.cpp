/*
    Duotone: what a screen says of a Pokemon's affixes (GPL-3.0, same as melonDS): AffixLines.h.
*/
#include "AffixLines.h"

#include <algorithm>
#include <array>
#include <chrono>

#include <QJsonDocument>

namespace AffixLines
{
namespace
{
// The engine's names of the stats, in the game's order
constexpr std::array<const char*, 6> StatKeys = {"hp", "atk", "def", "spe", "spa", "spd"};

int StatOf(const QString& key)
{
    const auto at = std::find_if(StatKeys.begin(), StatKeys.end(), [&](const char* k) { return key == QLatin1String(k); });
    return at == StatKeys.end() ? -1 : int(at - StatKeys.begin());
}

// The affix's plain text: the tables' own, but what the engine says in its place (`text`: it does
// nothing on this Pokemon now, as a Prodigy at its last form; or it names this one's move)
QString PlainText(const QJsonObject& engine, const QString& tables)
{
    const QString now = engine["text"].toString();
    return now.isEmpty() ? tables : now;
}

QString Capital(QString words)
{
    if (!words.isEmpty()) words[0] = words[0].toUpper();
    return words;
}
}

bool Line::fedBy(int stat) const { return std::find(evStats.begin(), evStats.end(), stat) != evStats.end(); }

std::vector<Line> Read(const QByteArray& strengths, const Lookup& words, const QString& type)
{
    const auto typed = [&](QString s) { return s.replace("%type%", type); };
    std::vector<Line> lines;
    for (const QJsonValue& v : QJsonDocument::fromJson(strengths).array())
    {
        const QJsonObject o = v.toObject();
        Line line;
        line.id = o["id"].toInt();
        line.numbered = {typed(o["name"].toString()), typed(o["detail"].toString()), o["split"].toString(), true};
        const auto w = words(line.id);
        if (w)
        {
            line.prefix = w->prefix;
            line.weight = w->weight;
            line.plain = {typed(w->name), typed(PlainText(o, w->text)), {}, false};
            line.plain.subtitle = line.numbered.subtitle = w->subtitle;
        }
        else line.plain = {QString("Affix %1").arg(line.id), {}, {}, false};
        line.grade = o["grade"].toInt();
        line.grades = o["grades"].toInt();
        line.taught = o["taught"].toInt();
        for (const QJsonValue& s : o["ev_stats"].toArray())
            if (const int stat = StatOf(s.toString()); stat >= 0) line.evStats.push_back(stat);
        line.now = o["now"].toString();
        line.most = o["most"].toString();
        lines.push_back(line);
    }
    return lines;
}

std::vector<Line> ReadView(const QJsonArray& names, const QJsonArray& numbers, const LookupName& words)
{
    std::vector<Line> lines;
    for (int i = 0; i < names.size(); i++)
    {
        Line line;
        line.plain.name = names[i].toString();
        const auto w = words(line.plain.name);
        if (w)
        {
            line.prefix = w->prefix;
            line.weight = w->weight;
            line.plain.text = w->text;
        }
        // (one per name, or none at all)
        if (numbers.size() == names.size())
        {
            const QJsonObject n = numbers[i].toObject();
            line.plain.text = PlainText(n, line.plain.text);
            line.numbered = {n["name"].toString(), n["detail"].toString(), n["split"].toString(), true};
        }
        if (w) line.plain.subtitle = line.numbered.subtitle = w->subtitle;
        lines.push_back(line);
    }
    return lines;
}

QStringList EvLines(const std::vector<Line>& lines, int stat, int by, const QString& adds)
{
    QStringList out;
    QString first = adds;
    for (const Line& l : lines)
    {
        if (!l.fedBy(stat) || l.now.isEmpty()) continue;
        const QString numbers = l.now == l.most ? QString("%1, the most it can be").arg(l.now) : QString("%1 now, %2 at most").arg(l.now, l.most);
        if (!adds.isEmpty() && l.id == by) first = adds + QString::fromUtf8(" · ") + numbers;
        else out << QString("%1: %2").arg(Capital(l.plain.name), numbers);
    }
    if (!first.isEmpty()) out.prepend(first);
    return out;
}

qint64 NowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

int Asked::at(QPointF p) const
{
    const auto on = std::find_if(drawn.begin(), drawn.end(), [&](const QRectF& r) { return r.contains(p); });
    return on == drawn.end() ? -1 : int(on - drawn.begin());
}

bool Asked::press(QPointF p, qint64 nowMs)
{
    press(at(p), nowMs);
    return pressed >= 0;
}

bool Asked::release(bool lost, qint64 nowMs)
{
    if (pressed < 0) return false;
    if (!lost && !heldLong(nowMs)) toggle(pressed);
    pressed = -1;
    return true;
}

qreal WordsHeight(const Shown& s, const Measure& height, qreal gap)
{
    const auto of = [&](const QString& words) { return words.isEmpty() ? 0 : height(words); };
    return of(s.subtitle) + of(s.text) + (s.split.isEmpty() ? 0 : gap + height(s.split));
}

qreal WordsHeight(const Line& l, const Measure& height, qreal gap)
{
    return std::max(WordsHeight(l.shown(false), height, gap), WordsHeight(l.shown(true), height, gap));
}

void PaintWords(const QRectF& r, const Shown& s, const Measure& height, const DrawWords& draw, qreal gap)
{
    qreal down = 0;
    const auto next = [&](const QString& words, bool quiet) {
        if (words.isEmpty()) return;
        draw(r.adjusted(0, down, 0, 0), words, quiet);
        down += height(words);
    };
    next(s.subtitle, true);
    next(s.text, false);
    down += gap;
    next(s.split, true);
}

// (a hair of room before the colon: at some sizes the game's font runs "t:" together. "the Keys
// page" stays on one line)
static constexpr char16_t Hair = 0x200A, NoBreak = 0xA0;

QString Help::drawn() const { return what.isEmpty() ? before : before + " " + what + QChar(Hair) + after; }
QString Help::full() const { return drawn().remove(QChar(Hair)).replace(QChar(NoBreak), ' '); }

Help HelpFor(const Key& key, const QString& what, const QString& shows)
{
    const bool pad = key.hint.device == KeyBindings::Controller;
    Help h{"Hold", {}, ": " + shows, {}, key.hint.style};
    // (a phone has no keyboard of its own: a finger, until a controller is what they play with. On
    // Android the hint is empty: a finger there too)
    if (key.phone && (!pad || key.hint.name.isEmpty())) h.what = what;
    else if (key.hint.name.isEmpty()) h.before = QString("%1: choose a key on the%2Keys%2page").arg(Capital(shows), QChar(NoBreak));
    else
    {
        h.what = key.hint.name;
        h.pictures = key.hint.pictures;
    }
    return h;
}

QJsonObject Json(const Shown& s)
{
    return {{"name", s.name}, {"subtitle", s.subtitle}, {"text", s.text}, {"split", s.split}, {"numbers", s.numbers}};
}
}
