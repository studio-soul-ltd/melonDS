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
            line.plain = {typed(w->name), typed(w->text), {}, false};
        }
        else line.plain = {QString("Affix %1").arg(line.id), {}, {}, false};
        line.grade = o["grade"].toInt();
        line.grades = o["grades"].toInt();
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
        if (const auto w = words(line.plain.name))
        {
            line.prefix = w->prefix;
            line.weight = w->weight;
            line.plain.text = w->text;
        }
        // (one per name, or none at all)
        if (numbers.size() == names.size())
        {
            const QJsonObject n = numbers[i].toObject();
            line.numbered = {n["name"].toString(), n["detail"].toString(), n["split"].toString(), true};
        }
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

void Asked::release(qint64 nowMs)
{
    if (pressed >= 0 && nowMs - pressedAt < TapMs) toggle(pressed);
    pressed = -1;
}

Help HelpFor(const Key& key, const QString& what, const QString& shows)
{
    const bool pad = key.hint.device == KeyBindings::Controller;
    Help h;
    // (a phone has no keyboard of its own: a finger, until a controller is what they play with. On
    // Android the hint is empty: a finger there too)
    if (key.phone && (!pad || key.hint.name.isEmpty())) h.full = QString("Hold %1: %2").arg(what, shows);
    else if (key.hint.name.isEmpty()) h.full = QString("%1: choose a key on the Keys page").arg(Capital(shows));
    else
    {
        h.full = QString("Hold %1: %2").arg(key.hint.name, shows);
        h.pictures = key.hint.pictures;
        h.style = key.hint.style;
        h.before = "Hold";
        h.after = ": " + shows;
    }
    return h;
}

QJsonObject Json(const Shown& s)
{
    return {{"name", s.name}, {"text", s.text}, {"split", s.split}, {"numbers", s.numbers}};
}
}
